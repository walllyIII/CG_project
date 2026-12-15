#include "engine/post.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <algorithm>
#include <cmath>

namespace {

// The metered (highlight-leaning) luminance is exposed to this scene-linear value;
// 0.18 would be a classic mid grey. Slightly higher because the subject is a small
// lit island in black water and should read as "lit by floodlights".
constexpr float kExposureKey = 0.20f;
// Iris + gain range of the camera. Below the minimum nothing in the scene is that
// bright; the maximum (RenderParams::maxGain) is where a real camera runs out of
// gain - which is what keeps empty water dark instead of amplifying the backscatter
// of the lamps to a grey wall.
constexpr float kMinExposure = 0.01f;
constexpr float kMeterPower = 2.5f;

// Lens glare kernel: weight of each pyramid level (level 0 = half resolution).
const float kLevelWeights[6] = {0.30f, 0.22f, 0.17f, 0.13f, 0.10f, 0.08f};

}  // namespace

bool PostChain::init(int width, int height) {
    m_fullscreen.create();
    bool ok = true;
    ok = m_downShader.load("fullscreen.vert", "post_down.frag") && ok;
    ok = m_upShader.load("fullscreen.vert", "post_up.frag") && ok;
    ok = m_meterShader.load("fullscreen.vert", "post_meter.frag") && ok;
    ok = m_dofShader.load("fullscreen.vert", "dof.frag") && ok;
    ok = m_tonemapShader.load("fullscreen.vert", "post_tonemap.frag") && ok;
    m_ready = ok;
    if (!ok) logger::error("post: shader load failed");

    for (int i = 0; i < 2; ++i) {
        const float initial[1] = {0.0f};
        m_meter[i] = tex::create2D(1, 1, GL_R32F, GL_RED, GL_FLOAT, initial, false, false);
        tex::setFilter(m_meter[i], GL_NEAREST, GL_NEAREST);
        m_meterFbo[i].create();
        m_meterFbo[i].attachColor(m_meter[i]);
        m_meterFbo[i].width = 1;
        m_meterFbo[i].height = 1;
        m_meterFbo[i].complete("exposure meter");
    }
    m_meterValid = false;
    createTargets(width, height);
    return ok;
}

namespace {
GLuint createColorTarget(Framebuffer& fbo, int width, int height, const char* name) {
    const GLuint texture = tex::create2D(width, height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    fbo.create();
    fbo.attachColor(texture);
    fbo.width = width;
    fbo.height = height;
    fbo.complete(name);
    return texture;
}
}  // namespace

void PostChain::createTargets(int width, int height) {
    destroyTargets();
    m_width = width;
    m_height = height;
    int w = width, h = height;
    for (int i = 0; i < kLevels; ++i) {
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
        m_levelWidth[i] = w;
        m_levelHeight[i] = h;
        m_down[i] = tex::create2D(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
        m_downFbo[i].create();
        m_downFbo[i].attachColor(m_down[i]);
        m_downFbo[i].width = w;
        m_downFbo[i].height = h;
        m_downFbo[i].complete("pyramid down");
        if (i < kLevels - 1) {
            m_up[i] = tex::create2D(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
            m_upFbo[i].create();
            m_upFbo[i].attachColor(m_up[i]);
            m_upFbo[i].width = w;
            m_upFbo[i].height = h;
            m_upFbo[i].complete("pyramid up");
        }
    }
    // depth of field: half-res prefilter (rgb + coc) and blur, full-res composite
    if (m_width > 0 && m_height > 0) {
        const int halfW = std::max(1, m_width / 2);
        const int halfH = std::max(1, m_height / 2);
        m_dofHalf = createColorTarget(m_dofHalfFbo, halfW, halfH, "dof half");
        m_dofBlur = createColorTarget(m_dofBlurFbo, halfW, halfH, "dof blur");
        m_dofColor = createColorTarget(m_dofColorFbo, m_width, m_height, "dof colour");
    }
}

void PostChain::destroyTargets() {
    for (int i = 0; i < kLevels; ++i) {
        tex::destroy(m_down[i]);
        tex::destroy(m_up[i]);
        m_downFbo[i].destroy();
        m_upFbo[i].destroy();
    }
    tex::destroy(m_dofHalf);
    tex::destroy(m_dofBlur);
    tex::destroy(m_dofColor);
    m_dofHalfFbo.destroy();
    m_dofBlurFbo.destroy();
    m_dofColorFbo.destroy();
}

void PostChain::resize(int width, int height) {
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void PostChain::shutdown() {
    destroyTargets();
    for (int i = 0; i < 2; ++i) {
        tex::destroy(m_meter[i]);
        m_meterFbo[i].destroy();
    }
    m_downShader.destroy();
    m_upShader.destroy();
    m_meterShader.destroy();
    m_dofShader.destroy();
    m_tonemapShader.destroy();
    m_fullscreen.destroy();
    m_ready = false;
}

void PostChain::reloadShaders() {
    m_downShader.reload();
    m_upShader.reload();
    m_meterShader.reload();
    m_dofShader.reload();
    m_tonemapShader.reload();
    m_ready = m_downShader.valid() && m_upShader.valid() && m_meterShader.valid() &&
              m_dofShader.valid() && m_tonemapShader.valid();
}

void PostChain::render(GLuint hdrTexture, GLuint depthTexture, int width, int height,
                       const RenderParams& params, const FrameInfo& info, GLuint dstFbo) {
    if (!m_ready) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);

    // --- depth of field: thin-lens blur, automatically gated to close work (W6) ---------
    // Focus comes from the range under the reticle (info.focusDistance), or from the manual
    // RenderParams override. The effect ramps in between 3.5 m and 1.2 m focus distance so
    // normal survey shots stay sharp; it is fully off if the renderer does not pass depth.
    GLuint sourceTexture = hdrTexture;
    const float focus = info.focusDistance > 0.05f ? info.focusDistance : params.dofFocusDistance;
    float nearWork = 0.0f;
    if (focus > 0.05f) nearWork = clampf((3.5f - focus) / (3.5f - 1.2f), 0.0f, 1.0f);
    if (params.dofOn && depthTexture != 0 && nearWork > 0.001f && m_dofHalf != 0 && m_dofBlur != 0 &&
        m_dofColor != 0) {
        m_dofShader.use();
        m_dofShader.setVec2("uFullRes", glm::vec2((float)width, (float)height));
        m_dofShader.setFloat("uNear", std::max(0.001f, info.nearZ));
        m_dofShader.setFloat("uFar", std::max(info.nearZ + 0.1f, info.farZ));
        m_dofShader.setFloat("uFocus", focus);
        m_dofShader.setFloat("uAperture", std::max(0.0f, params.dofAperture) * nearWork);
        m_dofShader.setFloat("uMaxCoc", std::max(0.0f, params.dofMaxCoc));
        m_dofShader.setInt("uFrameIndex", info.frameIndex);
        // pass 0: full-res HDR + depth -> half-res colour + CoC
        m_dofHalfFbo.bindForDraw();
        glBindTextureUnit(0, hdrTexture);
        glBindTextureUnit(1, depthTexture);
        m_dofShader.setInt("uScene", 0);
        m_dofShader.setInt("uDepth", 1);
        m_dofShader.setInt("uPass", 0);
        m_fullscreen.draw();
        // pass 1: half-res gather blur with near-field protection
        m_dofBlurFbo.bindForDraw();
        glBindTextureUnit(0, m_dofHalf);
        m_dofShader.setInt("uHalf", 0);
        m_dofShader.setInt("uPass", 1);
        m_fullscreen.draw();
        // pass 2: full-res composite by full-res CoC
        m_dofColorFbo.bindForDraw();
        glBindTextureUnit(0, hdrTexture);
        glBindTextureUnit(1, depthTexture);
        glBindTextureUnit(2, m_dofBlur);
        m_dofShader.setInt("uScene", 0);
        m_dofShader.setInt("uDepth", 1);
        m_dofShader.setInt("uBlur", 2);
        m_dofShader.setInt("uPass", 2);
        m_fullscreen.draw();
        sourceTexture = m_dofColor;
    }

    // --- image pyramid --------------------------------------------------------
    m_downShader.use();
    m_downShader.setInt("uSource", 0);
    for (int i = 0; i < kLevels; ++i) {
        m_downFbo[i].bindForDraw();
        const int srcW = i == 0 ? width : m_levelWidth[i - 1];
        const int srcH = i == 0 ? height : m_levelHeight[i - 1];
        glBindTextureUnit(0, i == 0 ? sourceTexture : m_down[i - 1]);
        m_downShader.setVec2("uSourceTexel", glm::vec2(1.0f / (float)srcW, 1.0f / (float)srcH));
        m_downShader.setInt("uFirst", i == 0 ? 1 : 0);
        m_fullscreen.draw();
    }

    // --- exposure meter (1x1) ---------------------------------------------------
    const int previous = m_meterIndex;
    const int current = 1 - m_meterIndex;
    m_meterFbo[current].bindForDraw();
    m_meterShader.use();
    glBindTextureUnit(0, m_down[kLevels - 1]);
    glBindTextureUnit(1, m_meter[previous]);
    m_meterShader.setInt("uSmall", 0);
    m_meterShader.setInt("uPrevious", 1);
    m_meterShader.setFloat("uDt", info.dt);
    m_meterShader.setFloat("uSnap", (info.snapExposure || !m_meterValid) ? 1.0f : 0.0f);
    m_meterShader.setFloat("uPower", kMeterPower);
    m_fullscreen.draw();
    m_meterIndex = current;
    m_meterValid = true;

    // --- lens glare: accumulate the pyramid back up ------------------------------
    if (params.bloomOn) {
        m_upShader.use();
        m_upShader.setInt("uLevel", 0);
        m_upShader.setInt("uLower", 1);
        for (int i = kLevels - 2; i >= 0; --i) {
            m_upFbo[i].bindForDraw();
            const bool first = (i == kLevels - 2);
            glBindTextureUnit(0, m_down[i]);
            glBindTextureUnit(1, first ? m_down[i + 1] : m_up[i + 1]);
            m_upShader.setVec2("uLowerTexel", glm::vec2(1.0f / (float)m_levelWidth[i + 1],
                                                        1.0f / (float)m_levelHeight[i + 1]));
            m_upShader.setFloat("uLevelWeight", kLevelWeights[i]);
            m_upShader.setFloat("uLowerScale", first ? kLevelWeights[i + 1] : 1.0f);
            m_fullscreen.draw();
        }
    }

    // --- camera: lens, sensor, tone mapping -----------------------------------------
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    m_tonemapShader.use();
    glBindTextureUnit(0, sourceTexture);
    glBindTextureUnit(1, m_up[0]);
    glBindTextureUnit(2, m_meter[m_meterIndex]);
    m_tonemapShader.setInt("uHdr", 0);
    m_tonemapShader.setInt("uBloom", 1);
    m_tonemapShader.setInt("uMeter", 2);
    m_tonemapShader.setVec2("uResolution", glm::vec2((float)width, (float)height));
    m_tonemapShader.setInt("uAutoExposure", params.autoExposure ? 1 : 0);
    m_tonemapShader.setFloat("uManualExposure", std::exp2(params.manualEV));
    m_tonemapShader.setFloat("uExposureComp", std::exp2(params.exposureComp));
    m_tonemapShader.setFloat("uKey", kExposureKey);
    m_tonemapShader.setVec2("uExposureLimits", glm::vec2(kMinExposure, std::max(kMinExposure, params.maxGain)));
    m_tonemapShader.setInt("uTonemapper", params.tonemapOn ? params.tonemapper : 2);
    m_tonemapShader.setInt("uBloomOn", params.bloomOn ? 1 : 0);
    m_tonemapShader.setFloat("uBloomStrength", params.bloomStrength);
    m_tonemapShader.setInt("uLensOn", params.lensOn ? 1 : 0);
    m_tonemapShader.setInt("uVignetteOn", params.vignetteOn ? 1 : 0);
    m_tonemapShader.setInt("uGrainOn", params.grainOn ? 1 : 0);
    m_tonemapShader.setVec3("uWhiteBalance", info.whiteBalance);
    m_tonemapShader.setInt("uFrame", info.frameIndex);
    m_tonemapShader.setInt("uGradeOn", params.gradeOn ? 1 : 0);
    m_tonemapShader.setFloat("uGradeLift", params.gradeLift);
    m_tonemapShader.setFloat("uGradeGamma", std::max(0.05f, params.gradeGamma));
    m_tonemapShader.setFloat("uGradeGain", params.gradeGain);
    m_tonemapShader.setFloat("uGradeTemperature", params.gradeTemperature);
    m_tonemapShader.setFloat("uGradeSplit", params.gradeSplit);
    m_tonemapShader.setInt("uFlareOn", params.flareOn ? 1 : 0);
    m_tonemapShader.setFloat("uFlareStrength", std::max(0.0f, params.flareStrength));
    m_fullscreen.draw();
}

float PostChain::currentExposure(const RenderParams& params) const {
    float exposure = std::exp2(params.manualEV);
    if (params.autoExposure && m_meterValid) {
        float metered = 0.0f;
        glGetTextureImage(m_meter[m_meterIndex], 0, GL_RED, GL_FLOAT, sizeof(metered), &metered);
        if (std::isfinite(metered) && metered > 1e-7f) {
            exposure = clampf(kExposureKey / metered, kMinExposure, std::max(kMinExposure, params.maxGain));
        } else {
            exposure = params.maxGain;
        }
    }
    return exposure * std::exp2(params.exposureComp);
}