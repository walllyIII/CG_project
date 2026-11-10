#include "engine/post.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

// Full post chain: 5-level bloom -> exposure -> ACES (Hill fitted RRT+ODT) -> vignette +
// grain -> exact sRGB. ready() flips true once all four shaders link; the renderer then
// stops using its own fallback tonemap and draws the final LDR target through us.
//
// Calibration constants (the teaser's "camera"):
//
//   kExposureCalibration
//     exposure = C * 2^EV. The scene is physically lit (6500 K LED spots, 1/d^2) and the
//     brief's calibration makes an albedo-0.2 Lambertian surface at 5 m read 0.18
//     scene-linear, but at the teaser's 4-45 m standoff water extinction leaves the far
//     radiance 1-2 orders of magnitude lower. C = 2.0 was frozen jointly with the
//     per-view EV compensation (view0/1/3 +4.2, view2 +0.5) so the bow reads mid-grey at
//     10-18 m. It also restores a correctly exposed mid grey under ACES, which maps 0.18
//     to ~0.10 display-linear (~0.36 sRGB). EV remains the photographer's control.
//
//   kBloomThreshold / kBloomSoftKnee  (1.0 / 0.5)
//     Threshold is in the same exposure-normalised display-linear units ACES sees, so
//     1.0 means "diffuse white". Only specular highlights and lamp entries exceed it; the
//     dark water (scene radiance far below 1 even after exposure) contributes exactly 0.
//
//   kVignettePortCoefficient
//     Spherical ROV camera port: cos^4(theta) transmission, tan^2(theta) = k * r^2.
//     k = 0.05 gives ~17% darkening in the extreme corners, invisible in the frame centre.
//
//   kGrainStrength / kGrainShadowLuma
//     Display-linear noise amplitude. Real deep-sea cameras run huge exposure gain, so the
//     near-black water is where read noise shows: the shader boosts amplitude as luma falls.
//     Applied before the sRGB encode (grain is part of the signal), amp ~0.0035 linear.
namespace {

// Final teaser calibration constant, frozen after joint exposure calibration against the
// integrated scene (lightIntensity 70, turbidity 0.004, per-view EV: view0/1/3 +4.2,
// view2 +0.5). It is deliberately independent of ACES: EV remains the photographer's
// control and this constant only sets what EV 0 means. Can be overridden for tuning via
// the TITANIC_POST_K environment variable (read in init()).
constexpr float kExposureCalibration = 2.0f;
constexpr float kBloomThreshold = 1.0f;
constexpr float kBloomSoftKnee = 0.5f;
constexpr float kBloomMaxInput = 64.0f;   // fireflies beyond this are sensor-saturated
constexpr float kBloomUpWeight = 1.0f;    // tent-filter contribution per pyramid level
constexpr float kVignettePortCoefficient = 0.05f;
constexpr float kGrainStrength = 0.0035f;
constexpr float kGrainShadowLuma = 0.09f;

int halfSize(int v) { return std::max(1, v / 2); }

}  // namespace

void PostChain::init(int width, int height) {
    m_fullscreen.create();

    // Documented constant above, with a dev override so exposure can be joint-tuned
    // against light intensity / fog density without a rebuild.
    m_exposureCalibration = kExposureCalibration;
    if (const char* env = std::getenv("TITANIC_POST_K")) {
        char* end = nullptr;
        const float value = std::strtof(env, &end);
        if (end != env && *end == '\0' && value > 0.01f && value < 10000.0f) {
            m_exposureCalibration = value;
            logger::info("post: exposure calibration overridden: K=%.4f (compiled default %.4f)",
                         value, kExposureCalibration);
        } else {
            logger::warn("post: ignoring invalid TITANIC_POST_K='%s'", env);
        }
    }

    createTargets(width, height);
    loadAllShaders();
    if (m_ready) {
        logger::info("post: bloom chain ready (%d levels: %dx%d -> %dx%d), exposure calib %.2f, "
                     "threshold %.2f",
                     kBloomLevels, m_mipWidth[0], m_mipHeight[0],
                     m_mipWidth[kBloomLevels - 1], m_mipHeight[kBloomLevels - 1],
                     m_exposureCalibration, kBloomThreshold);
    } else {
        logger::warn("post: shaders unavailable, renderer keeps its fallback tonemap");
    }
}

void PostChain::createTargets(int width, int height) {
    destroyTargets();
    m_width = std::max(0, width);
    m_height = std::max(0, height);
    if (m_width <= 0 || m_height <= 0) return;

    int w = m_width;
    int h = m_height;
    for (int i = 0; i < kBloomLevels; ++i) {
        // Floor-halve every level and clamp to >= 1 texel: works from 2560x1440 down to
        // tiny preview windows, where the smallest levels collapse to a single texel.
        w = halfSize(w);
        h = halfSize(h);
        m_mipWidth[i] = w;
        m_mipHeight[i] = h;
        m_bloomMips[i] = tex::create2D(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
        m_bloomFbos[i].create();
        m_bloomFbos[i].attachColor(m_bloomMips[i]);
        m_bloomFbos[i].width = w;
        m_bloomFbos[i].height = h;
        if (!m_bloomFbos[i].complete("post bloom mip")) {
            logger::error("post: bloom mip %d (%dx%d) incomplete", i, w, h);
        }
    }
}

void PostChain::destroyTargets() {
    for (int i = 0; i < kBloomLevels; ++i) {
        tex::destroy(m_bloomMips[i]);
        m_bloomFbos[i].destroy();
        m_mipWidth[i] = 0;
        m_mipHeight[i] = 0;
    }
}

bool PostChain::loadAllShaders() {
    bool prefilter = m_prefilterShader.load("fullscreen.vert", "post_prefilter.frag");
    bool down = m_downShader.load("fullscreen.vert", "post_down.frag");
    bool up = m_upShader.load("fullscreen.vert", "post_up.frag");
    bool tonemap = m_tonemapShader.load("fullscreen.vert", "post_tonemap.frag");
    m_ready = prefilter && down && up && tonemap && m_width > 0 && m_height > 0;
    return m_ready;
}

bool PostChain::allShadersValid() const {
    return m_prefilterShader.valid() && m_downShader.valid() && m_upShader.valid() &&
           m_tonemapShader.valid();
}

void PostChain::shutdown() {
    destroyTargets();
    m_fullscreen.destroy();
    m_prefilterShader.destroy();
    m_downShader.destroy();
    m_upShader.destroy();
    m_tonemapShader.destroy();
    m_width = 0;
    m_height = 0;
    m_frameCounter = 0;
    m_ready = false;
}

void PostChain::reloadShaders() {
    m_prefilterShader.reload();
    m_downShader.reload();
    m_upShader.reload();
    m_tonemapShader.reload();
    m_ready = allShadersValid() && m_width > 0 && m_height > 0;
    logger::info("post: shaders reloaded (ready=%d)", (int)m_ready);
}

void PostChain::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void PostChain::bindTarget(GLuint fbo, int width, int height) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
}

void PostChain::render(GLuint hdrTexture, int width, int height, const RenderParams& params,
                       GLuint dstFbo) {
    if (!m_ready || !allShadersValid() || hdrTexture == 0 || dstFbo == 0) return;
    if (width != m_width || height != m_height) resize(width, height);
    if (m_width <= 0 || m_height <= 0) return;

    ++m_frameCounter;

    // Exposure-normalised display-linear scaling shared by bloom prefilter and tonemap.
    const float exposureScale = m_exposureCalibration * std::exp2(params.exposureEV);

    // Explicit state: the HDR scene passes leave depth/cull/blend in various states.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_FRAMEBUFFER_SRGB);   // sRGB is encoded by us, exactly once, in the tonemap
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    // --- 1. prefilter: threshold + 13-tap downsample into half-res mip 0 -----------------
    bindTarget(m_bloomFbos[0].fbo, m_mipWidth[0], m_mipHeight[0]);
    m_prefilterShader.use();
    glBindTextureUnit(0, hdrTexture);
    m_prefilterShader.setInt("uHdr", 0);
    m_prefilterShader.setVec2("uTexelSize", glm::vec2(1.0f / (float)m_width, 1.0f / (float)m_height));
    m_prefilterShader.setFloat("uExposureScale", exposureScale);
    m_prefilterShader.setFloat("uThreshold", kBloomThreshold);
    m_prefilterShader.setFloat("uSoftKnee", kBloomSoftKnee);
    m_prefilterShader.setFloat("uMaxInput", kBloomMaxInput);
    m_fullscreen.draw();

    // --- 2. downsample pyramid: mip 0 -> mip 1 -> ... -> mip 4 --------------------------
    m_downShader.use();
    m_downShader.setInt("uSource", 0);
    for (int i = 1; i < kBloomLevels; ++i) {
        bindTarget(m_bloomFbos[i].fbo, m_mipWidth[i], m_mipHeight[i]);
        glBindTextureUnit(0, m_bloomMips[i - 1]);
        m_downShader.setVec2("uTexelSize",
                             glm::vec2(1.0f / (float)m_mipWidth[i - 1], 1.0f / (float)m_mipHeight[i - 1]));
        m_fullscreen.draw();
    }

    // --- 3. upsample pyramid: additive 9-tap tent, smallest -> larger -------------------
    m_upShader.use();
    m_upShader.setInt("uSource", 0);
    m_upShader.setFloat("uWeight", kBloomUpWeight);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);   // add the blurred level onto its own downsampled level
    for (int i = kBloomLevels - 1; i >= 1; --i) {
        bindTarget(m_bloomFbos[i - 1].fbo, m_mipWidth[i - 1], m_mipHeight[i - 1]);
        glBindTextureUnit(0, m_bloomMips[i]);
        m_upShader.setVec2("uTexelSize",
                           glm::vec2(1.0f / (float)m_mipWidth[i], 1.0f / (float)m_mipHeight[i]));
        m_fullscreen.draw();
    }
    glDisable(GL_BLEND);

    // --- 4. tonemap + vignette + grain + sRGB into the final RGBA8 target ----------------
    bindTarget(dstFbo, m_width, m_height);
    m_tonemapShader.use();
    glBindTextureUnit(0, hdrTexture);
    glBindTextureUnit(1, m_bloomMips[0]);
    m_tonemapShader.setInt("uHdr", 0);
    m_tonemapShader.setInt("uBloom", 1);
    m_tonemapShader.setFloat("uExposureScale", exposureScale);
    m_tonemapShader.setInt("uTonemapOn", params.tonemapOn ? 1 : 0);
    m_tonemapShader.setInt("uBloomOn", params.bloomOn ? 1 : 0);
    m_tonemapShader.setFloat("uBloomStrength", params.bloomStrength);
    m_tonemapShader.setInt("uVignetteOn", params.vignetteOn ? 1 : 0);
    m_tonemapShader.setFloat("uVignettePort", kVignettePortCoefficient);
    m_tonemapShader.setInt("uGrainOn", params.grainOn ? 1 : 0);
    m_tonemapShader.setFloat("uGrainStrength", kGrainStrength);
    m_tonemapShader.setFloat("uGrainShadowLuma", kGrainShadowLuma);
    m_tonemapShader.setFloat("uFrame", (float)(m_frameCounter % 4096U));
    m_fullscreen.draw();
}