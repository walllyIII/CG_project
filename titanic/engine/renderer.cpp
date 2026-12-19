#include "engine/renderer.hpp"
#include "engine/log.hpp"
#include "engine/particles.hpp"
#include "engine/probes.hpp"
#include "scene/deformation.hpp"
#include "engine/texture.hpp"
#include "engine/material_noise.hpp"
#include "engine/work_lamps.hpp"
#include "scene/talus.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>

namespace {

// Multiply-scattered / inter-reflected light, as a fraction of the direct
// irradiance arriving at a point. Deep-water footage has almost black shadows;
// this only keeps them from being a mathematically perfect zero.
constexpr float kFill = 0.035f;
constexpr float kWhiteBalanceReference = 3.0f;   // only for the start-up log; the live gains follow RenderParams

float halton(int index, int base) {
    float f = 1.0f;
    float r = 0.0f;
    while (index > 0) {
        f /= (float)base;
        r += f * (float)(index % base);
        index /= base;
    }
    return r;
}

// Builds the shadow frustum of a spot light (square, symmetric).
// Approximate blackbody RGB (Tanner Helland), normalised so the brightest channel is 1.
glm::vec3 kelvinRgb(float kelvin) {
    const float t = clampf(kelvin, 1000.0f, 12000.0f) / 100.0f;
    float r, g, b;
    if (t <= 66.0f) {
        r = 255.0f;
        g = 99.4708025861f * std::log(t) - 161.1195681661f;
    } else {
        r = 329.698727446f * std::pow(t - 60.0f, -0.1332047592f);
        g = 288.1221695283f * std::pow(t - 60.0f, -0.0755148492f);
    }
    if (t >= 66.0f) b = 255.0f;
    else if (t <= 19.0f) b = 0.0f;
    else b = 138.5177312231f * std::log(t - 10.0f) - 305.0447927307f;
    r = clampf(r, 0.0f, 255.0f) / 255.0f;
    g = clampf(g, 0.0f, 255.0f) / 255.0f;
    b = clampf(b, 0.0f, 255.0f) / 255.0f;
    const float m = std::max(1e-3f, std::max(r, std::max(g, b)));
    return glm::vec3(r / m, g / m, b / m);
}

// The lamp only illuminates a cone inside its square projection. Cull
// cells against that cone's circumscribed square, with guard bands for
// the 1.20 m PCSS penumbra, blocker search, normal offset and PCF taps.
// The actual shadow projection, sampling pattern and resolution are unchanged.
glm::mat4 casterClip(const SpotLight& light) {
    static const bool full = [] {
        const char* v = std::getenv("TITANIC_BEAM_CULL");
        return v && *v == '0';
    }();
    if (full || light.cosOuter <= 0.f) return light.viewProj;
    const float slope = std::sqrt(std::max(0.f,1.f-light.cosOuter*light.cosOuter))/light.cosOuter;
    const float ratio = slope/light.tanHalfFov + 24.f/kShadowMapSize;
    if (ratio >= 1.f) return light.viewProj;
    const float pad = (std::max(1.2f,2.f*light.sourceRadius)+.12f) / light.tanHalfFov;
    // Alter only the culling half-spaces. Expanding W also extends the
    // near/far planes, so apply the same linear transform to Z to keep
    // both depth clips exact.
    auto rows=glm::transpose(light.viewProj);
    const auto w=rows[3];
    const float a=(light.farZ+light.nearZ)/(light.farZ-light.nearZ);
    const float b=2.f*light.nearZ*light.farZ/(light.farZ-light.nearZ);
    rows[2]=(ratio*a + 2.f*pad/(light.farZ-light.nearZ))*w;
    rows[2].w-=ratio*b+pad*a;
    rows[3]=ratio*w;
    rows[3].w+=pad;
    return glm::transpose(rows);
}

void finishLight(SpotLight& light, const glm::vec3& upHint) {
    glm::vec3 hint = upHint;
    if (std::abs(glm::dot(light.direction, hint)) > 0.97f) {
        hint = std::abs(light.direction.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
    }
    light.right = glm::normalize(glm::cross(light.direction, hint));
    light.up = glm::cross(light.right, light.direction);
    const glm::mat4 view = glm::lookAt(light.position, light.position + light.direction, light.up);
    const glm::mat4 proj = glm::perspective(2.0f * std::atan(light.tanHalfFov), 1.0f, light.nearZ, light.farZ);
    light.viewProj = proj * view;
}

}  // namespace

bool Renderer::init(int width, int height) {
    m_width = width;
    m_height = height;
    m_fullscreen.create();

    if (!m_shadowShader.load("shadow.vert", "shadow.frag")) return false;
    if (!m_prepassShader.load("surface.vert", "depth_only.frag")) return false;
    if (!m_surfaceShader.load("surface.vert", "surface.frag")) return false;
    if (!m_temporalShader.load("fullscreen.vert", "taa.frag")) return false;

    // --- shadow maps: one layer per lamp that casts shadows ------
    m_shadowValid.fill(false);
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &m_shadowArray);
    glTextureStorage3D(m_shadowArray, 1, GL_DEPTH_COMPONENT32F, kShadowMapSize, kShadowMapSize, LightEnv::kShadowLayers);
    glTextureParameteri(m_shadowArray, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(m_shadowArray, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(m_shadowArray, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(m_shadowArray, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    for (int i = 0; i < kMaxLights; ++i) {
        const auto layer = LightEnv::layer(i);
        if (layer < 0) continue;
        m_shadowFbo[i].create();
        glNamedFramebufferTextureLayer(m_shadowFbo[i].fbo, GL_DEPTH_ATTACHMENT, m_shadowArray, 0, layer);
        glNamedFramebufferDrawBuffer(m_shadowFbo[i].fbo, GL_NONE);
        glNamedFramebufferReadBuffer(m_shadowFbo[i].fbo, GL_NONE);
        m_shadowFbo[i].width = kShadowMapSize;
        m_shadowFbo[i].height = kShadowMapSize;
        if (!m_shadowFbo[i].complete("shadow layer")) return false;
        // Start out "nothing in the way" so a light that never rendered casts no shadow.
        const float one = 1.0f;
        glClearNamedFramebufferfv(m_shadowFbo[i].fbo, GL_DEPTH, 0, &one);
    }
    const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glCreateSamplers(1, &m_shadowCompareSampler);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glSamplerParameterfv(m_shadowCompareSampler, GL_TEXTURE_BORDER_COLOR, border);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(m_shadowCompareSampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glCreateSamplers(1, &m_shadowRawSampler);
    glSamplerParameteri(m_shadowRawSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(m_shadowRawSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(m_shadowRawSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glSamplerParameteri(m_shadowRawSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glSamplerParameterfv(m_shadowRawSampler, GL_TEXTURE_BORDER_COLOR, border);
    glSamplerParameteri(m_shadowRawSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);

    // Neutral fallbacks so a missing detail map never samples an unbound unit.
    const uint8_t grey[4] = {128, 128, 128, 128};
    const uint8_t flatNormal[4] = {128, 128, 255, 255};
    m_whiteTexture = tex::create2D(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, grey, false, true);
    m_flatNormalTexture = tex::create2D(1, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, flatNormal, false, true);

    material_noise::init(m_noisePlane, m_noiseVolume);
    glCreateBuffers(1, &m_rangePbo);
    // Only nine floats. A coherent mapping avoids a fresh synchronous
    // buffer read while the next frame's scene is already in flight.
    constexpr GLbitfield access=GL_MAP_READ_BIT|GL_MAP_PERSISTENT_BIT|GL_MAP_COHERENT_BIT;
    glNamedBufferStorage(m_rangePbo,sizeof(work_lamps::DepthPatch),nullptr,access);
    m_rangeMapped=glMapNamedBufferRange(m_rangePbo,0,sizeof(work_lamps::DepthPatch),access);
    if(!m_rangeMapped) logger::warn("range mapping unavailable, using buffered depth reads");

    if (!createTargets(width, height)) return false;

    if (!m_atmosphere.init(width, height) || !m_post.init(width, height)) return false;
    m_water.update(m_params.cdom, m_params.turbidity, kWhiteBalanceReference);
    m_probes.init();
    m_gtao.init(width, height);
    m_ssr.init(width, height);
    decals::init();
    particles::init();

    logger::info("renderer ready: %dx%d RGBA16F scene + temporal history, %d shadow layers (%dx%d, PCSS)",
                 width, height, LightEnv::kShadowLayers, kShadowMapSize, kShadowMapSize);
    return true;
}

bool Renderer::createTargets(int width, int height) {
    destroyTargets();
    if (width <= 0 || height <= 0) return true;
    m_width = width;
    m_height = height;

    auto hdr = [&]() { return tex::create2D(width, height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false); };
    m_sceneColor = hdr();
    m_gbuffer = hdr();
    m_sceneDepth = tex::createDepth2D(width, height, false);
    m_compositeColor = hdr();
    m_history[0] = hdr();
    m_history[1] = hdr();
    m_outColor = hdr();
    m_finalColor = tex::create2D(width, height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, false, false);

    auto size = [&](Framebuffer& f) { f.width = width; f.height = height; };

    m_sceneFbo.create();
    m_sceneFbo.attachColor(m_sceneColor);
    glNamedFramebufferTexture(m_sceneFbo.fbo, GL_COLOR_ATTACHMENT1, m_gbuffer, 0);
    const GLenum sceneBuffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glNamedFramebufferDrawBuffers(m_sceneFbo.fbo, 2, sceneBuffers);
    m_sceneFbo.attachDepth(m_sceneDepth);
    size(m_sceneFbo);
    if (!m_sceneFbo.complete("scene")) return false;

    // Deferred decal target: the scene colour as its ONLY attachment (no depth attachment,
    // so the decal shader can sample the scene depth while multiplying the colour).
    m_decalFbo.create();
    m_decalFbo.attachColor(m_sceneColor);
    size(m_decalFbo);
    if (!m_decalFbo.complete("decals")) return false;

    m_compositeFbo.create();
    m_compositeFbo.attachColor(m_compositeColor);
    size(m_compositeFbo);
    if (!m_compositeFbo.complete("composite")) return false;

    for (int i = 0; i < 2; ++i) {
        m_temporalFbo[i].create();
        glNamedFramebufferTexture(m_temporalFbo[i].fbo, GL_COLOR_ATTACHMENT0, m_history[i], 0);
        glNamedFramebufferTexture(m_temporalFbo[i].fbo, GL_COLOR_ATTACHMENT1, m_outColor, 0);
        const GLenum buffers[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glNamedFramebufferDrawBuffers(m_temporalFbo[i].fbo, 2, buffers);
        size(m_temporalFbo[i]);
        if (!m_temporalFbo[i].complete("temporal")) return false;
    }

    m_outFbo.create();
    m_outFbo.attachColor(m_outColor);
    m_outFbo.attachDepth(m_sceneDepth);
    size(m_outFbo);
    if (!m_outFbo.complete("resolved hdr")) return false;

    m_finalFbo.create();
    m_finalFbo.attachColor(m_finalColor);
    size(m_finalFbo);
    if (!m_finalFbo.complete("final LDR")) return false;

    m_historyValid = false;
    m_stillSamples = 0;
    resetCenterRange();
    return true;
}

void Renderer::destroyTargets() {
    m_decalFbo.destroy();
    tex::destroy(m_sceneColor);
    tex::destroy(m_gbuffer);
    tex::destroy(m_sceneDepth);
    tex::destroy(m_compositeColor);
    tex::destroy(m_history[0]);
    tex::destroy(m_history[1]);
    tex::destroy(m_outColor);
    tex::destroy(m_finalColor);
    m_sceneFbo.destroy();
    m_compositeFbo.destroy();
    m_temporalFbo[0].destroy();
    m_temporalFbo[1].destroy();
    m_outFbo.destroy();
    m_finalFbo.destroy();
}

void Renderer::shutdown() {
    m_timers.end();
    particles::shutdown();
    decals::shutdown();
    m_ssr.shutdown();
    m_gtao.shutdown();
    m_probes.shutdown();
    m_atmosphere.shutdown();
    m_post.shutdown();
    m_water.destroy();
    destroyTargets();
    for (int i = 0; i < kMaxLights; ++i) m_shadowFbo[i].destroy();
    tex::destroy(m_shadowArray);
    if (m_shadowCompareSampler) { glDeleteSamplers(1, &m_shadowCompareSampler); m_shadowCompareSampler = 0; }
    if (m_shadowRawSampler) { glDeleteSamplers(1, &m_shadowRawSampler); m_shadowRawSampler = 0; }
    resetCenterRange();
    if (m_rangeMapped) { glUnmapNamedBuffer(m_rangePbo); m_rangeMapped=nullptr; }
    if (m_rangePbo) { glDeleteBuffers(1, &m_rangePbo); m_rangePbo = 0; }
    tex::destroy(m_noisePlane);
    tex::destroy(m_noiseVolume);
    tex::destroy(m_whiteTexture);
    tex::destroy(m_flatNormalTexture);
    m_shadowShader.destroy();
    m_prepassShader.destroy();
    m_surfaceShader.destroy();
    m_temporalShader.destroy();
    m_fullscreen.destroy();
}

void Renderer::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    logger::info("renderer resize: %dx%d -> %dx%d", m_width, m_height, width, height);
    if (!createTargets(width, height)) return;
    m_atmosphere.resize(width, height);
    m_gtao.resize(width, height);
    m_ssr.resize(width, height);
    m_post.resize(width, height);
}

void Renderer::reloadShaders() {
    logger::info("hot reload: recompiling all shaders");
    m_shadowShader.reload();
    m_shadowValid.fill(false);
    m_historyValid = false;
    m_prepassShader.reload();
    m_surfaceShader.reload();
    m_temporalShader.reload();
    m_atmosphere.reloadShaders();
    m_gtao.reloadShaders();
    m_ssr.reloadShaders();
    particles::reloadShaders();
    m_post.reloadShaders();
}

// The 6-light rig of v2 section 6.1:
//   0/1  ARGONAUT down-lights   - key: the tonal structure of the shot
//   2/3  ARGONAUT side lights   - wide rim light that makes the vehicle visible
//   4/5  helmet lamps           - follow the gaze; 5 becomes the aimable hand lamp
// Argus light arrives from far off the lens axis, so it lights the subject without
// lighting the water between the subject and the lens. The helmets are for close work.
void Renderer::updateLights(const FrameInput& frame, const RenderParams& params) {
    const glm::vec3 forward = glm::normalize(frame.rovForward);
    const glm::vec3 right = glm::normalize(frame.rovRight);
    const glm::vec3 up = glm::normalize(frame.rovUp);
    const glm::vec3 lens = frame.camera.position;
    const float lampDim = clampf(frame.lampDim, 0.0f, 1.0f);

    // Argus frame: the bank hangs above, nosing down at the subject.
    glm::vec3 argusDir = frame.argusTarget - frame.argusPosition;
    argusDir = glm::dot(argusDir, argusDir) > 1e-4f ? glm::normalize(argusDir) : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 argusRight = work_lamps::floodAxis(argusDir);
    const glm::vec3 argusUp = glm::normalize(glm::cross(-argusDir, argusRight));
    const bool argusOn = params.argusOn && params.argusIntensity > 0.0f;
    const glm::vec3 argusColor = kelvinRgb(5600.0f);

    // 0/1: the two HMI down-lights, the key of the picture.
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.0f : 1.0f;
        SpotLight& light = m_lights[i];
        light.position = frame.argusPosition + argusRight * (side * 2.2f) - argusDir * 0.25f;
        light.direction = argusDir;
        light.intensity = argusColor * (params.argusIntensity * (side > 0.f ? 1.19f : .31f));
        light.cosInner = std::cos(params.argusInnerDeg * kDegToRad);
        light.cosOuter = std::cos(std::max(params.argusInnerDeg + 1.0f, params.argusOuterDeg) * kDegToRad);
        light.nearZ = 1.0f;
        light.farZ = 80.0f;
        light.tanHalfFov = std::tan(60.0f * kDegToRad);
        light.sourceRadius = 0.32f;             // a bank of HMI heads: wide, soft penumbrae
        light.enabled = argusOn;
        light.shadowStrength = 1.0f;
        finishLight(light, argusUp);
    }

    // 2/3: wide side lights (v2: 70 deg) for the silhouette of the DSV and the wreck edge.
    for (int i = 2; i < 4; ++i) {
        const float side = i == 2 ? -1.0f : 1.0f;
        SpotLight& light = m_lights[i];
        light.position = frame.argusPosition + argusRight * (side * 3.0f);
        light.direction = glm::normalize(argusRight * side + argusDir * 0.35f - argusUp * 0.55f);
        light.intensity = argusColor * (params.argusIntensity * (90.0f / 420.0f));
        light.cosInner = std::cos(40.0f * kDegToRad);
        light.cosOuter = std::cos(70.0f * kDegToRad);
        light.nearZ = 1.0f;
        light.farZ = 50.0f;
        light.tanHalfFov = std::tan(80.0f * kDegToRad);
        light.sourceRadius = 0.5f;
        light.enabled = argusOn;
        light.shadowStrength = 0.0f;            // cheap filler: no shadow layer
        finishLight(light, argusUp);
    }

    // 4/5: helmet lamps; 6500 K, battery-coupled dimmer and colour temperature. Lamp 5
    // becomes the aimable hand-held lamp when the pilot holds the middle mouse button.
    const glm::vec3 helmetColor = kelvinRgb(frame.lampTempK) *
                                  (params.lampIntensity * 1.6f * lampDim);
    const bool lampsOn = params.lightsOn && params.lampIntensity > 0.0f;
    for (int i = 4; i < 6; ++i) {
        const float side = i == 4 ? -1.0f : 1.0f;
        const bool hand = (i == 5 && frame.handLampOn);
        SpotLight& light = m_lights[i];
        // The suit uses a measured offset. The ROV's arms fold up and out together.
        float offset = params.lightSeparation;
        float rise = 0.06f;
        if (frame.rovRig) {
            const float arm = work_lamps::extend(clampf(params.lightSeparation, 0.f, 1.f), m_lampFold);
            offset = 0.16f + arm * 0.45f;
            rise += arm * params.lampRise * .50f;
        }
        light.position = lens + right * (side * offset) + up * rise - forward * 0.08f;
        light.direction = hand ? glm::normalize(frame.handLampDir) : forward;
        light.intensity = helmetColor * (hand ? 2.2f : 1.0f);
        light.cosInner = std::cos((hand ? 10.0f : 18.0f) * kDegToRad);
        light.cosOuter = std::cos((hand ? 20.0f : 32.0f) * kDegToRad);
        light.nearZ = 0.12f;
        light.farZ = hand ? 45.0f : 30.0f;
        light.tanHalfFov = std::tan((hand ? 25.0f : 40.0f) * kDegToRad);
        light.sourceRadius = 0.05f;
        light.enabled = lampsOn;
        light.shadowStrength = 1.0f;
        finishLight(light, up);
    }

    m_lightEnv.lights = m_lights.data();
    m_lightEnv.shadowArray = m_shadowArray;
    m_lightEnv.compareSampler = m_shadowCompareSampler;
    m_lightEnv.rawSampler = m_shadowRawSampler;
    m_lightEnv.waterLut = m_water.lut;
    m_lightEnv.shadowsOn = params.shadowsOn;
}

// The probe bake is cheap (CPU, analytic, a few 0.01 ms) and re-runs every frame because
// the helmet lamps ride on the camera and the Argus pair tracks its target.
void Renderer::bakeProbes(const RenderParams& params) {
    static const glm::vec3 probeMin(-60.0f, -24.0f, -30.0f);
    static const glm::vec3 probeMax(60.0f, 36.0f, 150.0f);
    m_probes.bake(m_lights, m_water, params, probeMin, probeMax);
}

void Renderer::shadowPass(const Scene& scene) {
    // Only casters affect shadow depth. Animation of non-casting fish, the
    // vehicle and camera jitter must not invalidate a stationary light.
    size_t count = 0;
    for (const DrawItem& item : scene.opaqueItems()) {
        if (!item.castShadow || !item.mesh || !item.mesh->valid()) continue;
        const ShadowCaster caster{item.mesh->uploadId(), item.model};
        if (count == m_shadowCasters.size()) {
            m_shadowCasters.push_back(caster);
            m_shadowValid.fill(false);
        } else if (m_shadowCasters[count].uploadId != caster.uploadId || m_shadowCasters[count].model != caster.model) {
            m_shadowCasters[count] = caster;
            m_shadowValid.fill(false);
        }
        ++count;
    }
    if (count != m_shadowCasters.size()) {
        m_shadowCasters.resize(count);
        m_shadowValid.fill(false);
    }

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);      // open shells and thin strands: rasterise both faces
    m_shadowShader.use();
    for (int i = 0; i < kMaxLights; ++i) {
        if (!m_lights[i].enabled || LightEnv::layer(i)<0 || m_lights[i].shadowStrength <= 0.0f) continue;
        const auto clip = casterClip(m_lights[i]);
        if (m_shadowValid[i] && m_shadowMatrices[i] == m_lights[i].viewProj && m_casterClip[i] == clip) continue;
        m_shadowFbo[i].bindForDraw();
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        m_shadowShader.setMat4("uLightViewProj", m_lights[i].viewProj);
        for (const DrawItem& item : scene.opaqueItems()) {
            if (!item.castShadow || !item.mesh || !item.mesh->valid()) continue;
            m_shadowShader.setMat4("uModel", item.model);
            item.mesh->drawVisible(clip * item.model);
        }
        m_casterClip[i] = clip;
        m_shadowMatrices[i] = m_lights[i].viewProj;
        m_shadowValid[i] = true;
    }
}

void Renderer::opaquePass(const Scene& scene, const RenderParams& params, float time) {
    m_sceneFbo.bindForDraw();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClearDepth(1.0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);      // the shader lights back faces of open shells correctly

    Shader& s = m_surfaceShader;
    s.use();
    m_lightEnv.bind(s);
    m_probes.bind(s);
    s.setMat4("uViewProj", m_viewProj);
    s.setVec3("uCameraPos", m_camera.position);
    s.setVec3("uCameraForward", m_camera.forward());
    s.setVec3("uCameraRight", m_camera.right());
    s.setFloat("uPixelAngle", 2.0f * std::tan(0.5f * m_camera.fovY) / (float)m_height);
    s.setInt("uFrameIndex", m_frameIndex);
    s.setInt("uDebugView", params.debugView);
    s.setFloat("uFill", kFill);
    {
        // Interior fill light for the W3 rooms (camera inside a room AABB).
        float interiorFill = 0.0f;
        for (const Room& room : scene.rooms()) {
            const glm::vec3 p = m_camera.position;
            if (glm::all(glm::greaterThanEqual(p, room.boundsMin - 0.3f)) &&
                glm::all(glm::lessThanEqual(p, room.boundsMax + 0.3f))) {
                interiorFill = 1.0f;
                break;
            }
        }
        s.setFloat("uInteriorFill", interiorFill);
    }
    s.setInt("uLaserOn", (params.laserOn && params.debugView == 0) ? 1 : 0);
    s.setFloat("uLaserExtinction", m_water.laserExtinction);
    s.setInt("uAlbedoTex", 2);
    s.setInt("uNormalTex", 3);
    s.setFloat("uWaterTime", time);
    s.setInt("uSurveyColor", 4);
    s.setInt("uSurveyRelief", 5);
    glBindSampler(0, 0);
    glBindTextureUnit(0, scene.sedimentContact());
    s.setInt("uBedPrint", 0);
    s.setVec4("uBedRect", glm::vec4(talus::minX, talus::minZ, talus::sizeX, talus::sizeZ));
    s.setInt("uNoisePlane", 6);
    s.setInt("uNoiseVolume", 7);
    glBindSampler(6, 0);
    glBindSampler(7, 0);
    glBindTextureUnit(6, m_noisePlane);
    glBindTextureUnit(7, m_noiseVolume);
    glBindSampler(4, 0);
    glBindSampler(5, 0);
    glBindTextureUnit(4, scene.materials().surveyColor());
    glBindTextureUnit(5, scene.materials().surveyRelief());
    // Sediment deformation heightfield (dug craters, footprints, silt blower).
    const GLuint deformTex = deformation::texture();
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(GL_TEXTURE_2D, deformTex);
    glActiveTexture(GL_TEXTURE0);
    s.setInt("uDeformTex", 15);
    const glm::vec2 deformOrigin = deformation::uvOrigin();
    s.setVec4("uDeformRect", glm::vec4(deformOrigin.x, deformOrigin.y, deformation::worldSize(),
                                      deformation::worldSize()));
    s.setInt("uDeformOn", deformTex != 0 ? 1 : 0);

    const auto& items=scene.opaqueItems();
    const auto& rooms=scene.rooms();
    static const bool earlyDepth = [] {
        const char* value = std::getenv("TITANIC_PREPASS");
        return !value || *value != '0';
    }();
    selectItems(scene);
    if (earlyDepth) {
        // A single unit *behind* the surface keeps GL_LESS and the original
        // tie order, even for coplanar rivets. The expensive weathering and
        // shadow lookups now skip fragments hidden by other parts of the ship.
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(0.0f, 1.0f);
        drawDepth(scene,time);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        s.use();
    }
    m_timers.mark(PassTimers::Depth);
    int boundMaterial = -1;
    for (size_t itemIndex : m_visible) {
        const DrawItem& item = items[itemIndex];
        const int roomIndex = m_inView[itemIndex].room;
        s.setMat4("uModel", item.model);
        s.setInt("uSurveyReady", params.surveyOn && scene.materials().surveyColor() != 0 &&
                                 (roomIndex >= 0 || scene.weatherable(itemIndex)));
        s.setInt("uMovingCase", scene.movingCase(itemIndex) || item.sourceRoom>=0);
        s.setFloat("uResidue",item.residue);
        s.setInt("uRoomId", roomIndex >= 0 ? rooms[size_t(roomIndex)].roomId : std::max(0,item.sourceRoom));
        if (boundMaterial != item.material) {
            const Material& material = scene.materials().get(item.material);
            s.setFloat("uTiling", material.tiling);
            glBindTextureUnit(2, material.albedoTex ? material.albedoTex : m_whiteTexture);
            glBindTextureUnit(3, material.normalTex ? material.normalTex : m_flatNormalTexture);
            boundMaterial = item.material;
        }
        item.mesh->draw(m_inView[itemIndex].ranges);
    }
}

void Renderer::selectItems(const Scene& scene) {
    // Use a conservative frustum test for each entrance, once per room.
    // Case props and structural geometry share the same result.
    auto portalVisible=[&](const glm::vec4* quad) {
        // Each bit is a clipping plane. Reject only if all four corners
        // are outside the same plane, including views across the near plane.
        unsigned outside=63u;
        for(int k=0;k<4;++k) {
            const auto c=m_viewProj*quad[k];
            unsigned mask=(c.x<-c.w?1u:0u) | (c.x>c.w?2u:0u) |
                          (c.y<-c.w?4u:0u) | (c.y>c.w?8u:0u) |
                          (c.z<-c.w?16u:0u) | (c.z>c.w?32u:0u);
            outside&=mask;
            if(!outside)return true;
        }
        return false;
    };
    auto roomVisible=[&](const Room& room) {
        const auto cam=m_camera.position;
        if(glm::all(glm::greaterThanEqual(cam,room.boundsMin-.20f)) &&
           glm::all(glm::lessThanEqual(cam,room.boundsMax+.20f)))return true;
        if(portalVisible(room.portal))return true;
        for(const auto& extra:room.otherPortals)if(portalVisible(extra.data()))return true;
        return false;
    };
    const auto& roomItems=scene.roomItemIndices();
    const auto& rooms=scene.rooms();
    m_roomVisible.resize(rooms.size());
    for(size_t r=0;r<rooms.size();++r)m_roomVisible[r]=roomVisible(rooms[r]);
    auto itemInRoom = [&](size_t index) {
        for (size_t r = 0; r < roomItems.size() && r < rooms.size(); ++r) {
            if ((size_t)roomItems[r] == index) return (int)r;
        }
        return scene.caseRoom(index);
    };

    const auto& items = scene.opaqueItems();
    auto visibleItem = [&](size_t i, int roomIndex) {
        const DrawItem& item = items[i];
        return item.mesh && item.mesh->valid() &&
               (roomIndex < 0 || m_roomVisible[size_t(roomIndex)]);
    };
    m_visible.clear();
    if(m_inView.size()<items.size())m_inView.resize(items.size());
    for(size_t i=0;i<items.size();++i) {
        auto& cmd=m_inView[i];
        cmd.room=itemInRoom(i);
        if(!visibleItem(i,cmd.room))continue;
        items[i].mesh->select(m_viewProj*items[i].model,cmd.ranges);
        if(!cmd.ranges.empty())m_visible.push_back(i);
    }
}

void Renderer::drawDepth(const Scene& scene,float time) {
    const auto& items=scene.opaqueItems();
    const auto deformTex=deformation::texture();
    const auto deformOrigin=deformation::uvOrigin();
    Shader& d = m_prepassShader;
    d.use();
    d.setMat4("uViewProj", m_viewProj);
    d.setFloat("uWaterTime", time);
    d.setInt("uDeformOn", deformTex != 0 ? 1 : 0);
    d.setInt("uDeformTex", 15);
    d.setVec4("uDeformRect", glm::vec4(deformOrigin.x, deformOrigin.y, deformation::worldSize(),
                                       deformation::worldSize()));
    for (size_t i : m_visible) {
        const DrawItem& item = items[i];
        d.setMat4("uModel", item.model);
        item.mesh->draw(m_inView[i].ranges);
    }
}

// A converged still must use the same lighting for every subpixel sample,
// even at one sample per pixel. Only offline captures take this synchronous
// 3x3 probe. Play and video keep their existing asynchronous PBO pipeline.
void Renderer::measureStill(const Scene& scene,float time) {
    if (m_width<3 || m_height<3) return;
    const auto x=m_width/2-1, y=m_height/2-1;
    m_sceneFbo.bindForDraw();
    glEnable(GL_SCISSOR_TEST);
    glScissor(x,y,3,3);
    glClearDepth(1.0);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    glBindTextureUnit(15,deformation::texture());
    selectItems(scene);
    drawDepth(scene,time);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,m_sceneFbo.fbo);
    work_lamps::DepthPatch d{};
    glReadPixels(x,y,3,3,GL_DEPTH_COMPONENT,GL_FLOAT,d.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    m_centerRange=work_lamps::metres(d[4],m_camera.nearZ,m_camera.farZ);
    m_lampRange=work_lamps::median(d,m_camera.nearZ,m_camera.farZ);
    m_lampSample=true;
}

void Renderer::temporalPass(int mode) {
    const int write = 1 - m_historyIndex;
    m_temporalFbo[write].bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    Shader& s = m_temporalShader;
    s.use();
    glBindTextureUnit(0, m_compositeColor);
    glBindTextureUnit(1, m_history[m_historyIndex]);
    glBindTextureUnit(2, m_sceneDepth);
    s.setInt("uCurrent", 0);
    s.setInt("uHistory", 1);
    s.setInt("uDepth", 2);
    s.setMat4("uInvViewProj", m_invViewProj);
    s.setMat4("uViewProjNoJitter", m_viewProjNoJitter);
    s.setMat4("uPrevViewProj", m_prevViewProjNoJitter);
    s.setVec2("uTexel", glm::vec2(1.0f / (float)m_width, 1.0f / (float)m_height));
    s.setInt("uMode", mode);
    s.setInt("uStationary", m_viewProjNoJitter == m_prevViewProjNoJitter);
    s.setInt("uSampleIndex", m_stillSamples);
    m_fullscreen.draw();
    m_historyIndex = write;
}

void Renderer::resetCenterRange() {
    if (m_rangeFence) glDeleteSync(m_rangeFence);
    m_rangeFence = nullptr;
    m_centerRange = 0.0f;
    m_lampSample = false;
    m_lampRange = m_lampFold = 0.f;
}

void Renderer::readCenterRange(bool interactive) {
    if (!m_rangeFence) return;
    // Never overwrite an unread patch in play. Offline frames always use
    // their immediate predecessor so consecutive exports remain identical.
    const GLenum state=glClientWaitSync(m_rangeFence,interactive ? 0 : GL_SYNC_FLUSH_COMMANDS_BIT,
                                       interactive ? 0 : GL_TIMEOUT_IGNORED);
    if (state==GL_TIMEOUT_EXPIRED) return;
    glDeleteSync(m_rangeFence);
    m_rangeFence=nullptr;
    work_lamps::DepthPatch d{};
    if(m_rangeMapped && state!=GL_WAIT_FAILED)
        std::memcpy(d.data(),m_rangeMapped,sizeof(d));
    else
        glGetNamedBufferSubData(m_rangePbo,0,sizeof(d),d.data());
    m_centerRange=work_lamps::metres(d[4],m_rangeNear,m_rangeFar);
    m_lampRange=work_lamps::median(d,m_rangeNear,m_rangeFar);
    m_lampSample=true;
}

void Renderer::submitCenterRange() {
    if (m_rangeFence || m_width<3 || m_height<3) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_sceneFbo.fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_rangePbo);
    glReadPixels(m_width/2-1, m_height/2-1, 3, 3, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    m_rangeFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    m_rangeNear = m_camera.nearZ;
    m_rangeFar = m_camera.farZ;
}

void Renderer::render(const FrameInput& frame, const Scene& scene, const RenderParams& userParams) {
    if (m_width <= 0 || m_height <= 0) return;

    RenderParams params = userParams;
    const bool debug = params.debugView != 0;
    if (debug) {
        // Diagnostic views show raw shader outputs: no water, no camera response.
        params.fogOn = false;
        params.snowOn = false;
        params.bloomOn = false;
        params.grainOn = false;
        params.lensOn = false;
        params.vignetteOn = false;
        params.autoExposure = false;
        params.manualEV = 0.0f;
        params.exposureComp = 0.0f;
        params.tonemapOn = false;
        params.ssrOn = false;
        params.decalsOn = false;
        params.siltOn = false;
        params.dofOn = false;
        params.gradeOn = false;
    }
    if (params.debugView != m_params.debugView || params.taaOn != m_params.taaOn) m_historyValid = false;
    m_params = params;
    m_camera = frame.camera;

    if (frame.cameraCut) {
        resetCenterRange();
        m_historyValid = false;
        m_stillSamples = 0;
    }
    if (!frame.still) m_stillSamples = 0;

    m_water.update(params.cdom, params.turbidity, kWhiteBalanceReference);

    // --- camera matrices, sub-pixel jitter for the temporal filter -----------------
    const glm::mat4 view = m_camera.view();
    const glm::mat4 proj = m_camera.proj(aspect());
    glm::mat4 projJittered = proj;
    if (params.taaOn) {
        const int index = (frame.still ? m_stillSamples : (m_frameIndex % 16)) + 1;
        const float jx = halton(index, 2) - 0.5f;
        const float jy = halton(index, 3) - 0.5f;
        projJittered[2][0] += 2.0f * jx / (float)m_width;
        projJittered[2][1] += 2.0f * jy / (float)m_height;
    }
    m_viewProjNoJitter = proj * view;
    m_viewProj = projJittered * view;
    m_invViewProj = glm::inverse(m_viewProj);
    if (!m_historyValid) m_prevViewProjNoJitter = m_viewProjNoJitter;

    if (frame.still && frame.cameraCut) measureStill(scene,frame.time);
    if (!frame.rovRig || !params.lampAuto) m_lampFold=0.f;
    else if (frame.still) {
        if (frame.cameraCut) m_lampFold=work_lamps::target(m_lampRange);
    } else if (m_lampSample) {
        m_lampFold=work_lamps::follow(m_lampFold,m_lampRange,frame.dt);
    }
    // Keep the original one-tick lag between range display and lamp arms.
    // Consume the old patch before queuing any new shadow or surface work.
    readCenterRange(frame.interactive);
    updateLights(frame,params);
    bakeProbes(params);

    // The camera re-balances continuously (the app steers the distance it balances for),
    // so the gains come straight from the transmittance table, not from the cached LUT build.
    const glm::vec3 whiteBalance = debug ? glm::vec3(1.0f) : m_water.whiteBalanceFor(params.whiteBalanceDistance);

    Atmosphere::View av;
    av.invViewProj = m_invViewProj;
    av.viewProjNoJitter = m_viewProjNoJitter;
    av.prevViewProjNoJitter = m_prevViewProjNoJitter;
    av.cameraPos = m_camera.position;
    av.fovY = m_camera.fovY;
    av.time = frame.time;
    av.dt = frame.dt;
    av.frameIndex = m_frameIndex;

    m_timers.mark(PassTimers::Start);
    // 1. shadow maps
    if (params.shadowsOn) shadowPass(scene);

    m_timers.mark(PassTimers::Shadows);
    // 2. opaque surfaces
    opaquePass(scene, params, frame.time);
    m_timers.mark(PassTimers::Surfaces);
    submitCenterRange();

    // 2a. deferred decals: rust run-off, silt piles, drag grooves, footprints. They
    // multiply the lit colour, so they inherit the local lighting and vanish in the dark.
    if (params.decalsOn && decals::ready()) {
        decals::update(frame.dt);              // age/fade lifetime decals (footprints, jet marks)
        decals::setEnabled(true);
        glBindFramebuffer(GL_FRAMEBUFFER, m_decalFbo.fbo);
        glViewport(0, 0, m_width, m_height);
        decals::draw(m_sceneDepth, m_viewProj, m_decalFbo.fbo);
    }

    m_timers.mark(PassTimers::Decals);
    // 2b. ambient occlusion (GTAO on the depth buffer, applied before the fog composite
    // so the occlusion is part of the lit image).
    GLuint sceneForAtmosphere = m_sceneColor;
    if (params.aoOn && params.aoStrength > 0.0f && !debug && m_gtao.ready()) {
        m_gtao.render(m_sceneDepth, m_invViewProj, m_camera.position, m_camera.forward(), m_camera.right(),
                      m_camera.fovY, m_width, m_height, m_frameIndex, params.aoRadius, 1.0f);
        m_gtao.apply(m_sceneColor, m_sceneDepth, m_width, m_height, params.aoStrength);
        sceneForAtmosphere = m_gtao.outputTexture();
    }

    m_timers.mark(PassTimers::Occlusion);
    // 2c. screen-space reflections on wet metal/glass (roughness-masked, miss = probe GI).
    if (params.ssrOn && params.ssrStrength > 0.0f && m_ssr.ready()) {
        m_ssr.render(sceneForAtmosphere, m_sceneDepth, m_gbuffer, m_invViewProj, m_viewProj,
                     m_camera.position, m_camera.forward(), m_width, m_height, m_frameIndex,
                     params.ssrMaxRoughness, params.ssrStrength);
        sceneForAtmosphere = m_ssr.outputTexture();
    }

    m_timers.mark(PassTimers::Reflections);
    // 3-4. water column
    const bool fog = params.fogOn && m_atmosphere.ready();
    if (fog) m_atmosphere.renderFog(av, m_lightEnv, m_water.scatter, m_sceneDepth);
    m_atmosphere.composite(av, sceneForAtmosphere, m_sceneDepth, m_compositeFbo.fbo, m_width, m_height,
                           whiteBalance, fog);

    m_timers.mark(PassTimers::Water);
    // 5. temporal filter
    int mode = 0;
    if (params.taaOn && m_historyValid) mode = frame.still ? 2 : 1;
    temporalPass(mode);
    m_historyValid = true;
    if (frame.still) ++m_stillSamples;

    m_timers.mark(PassTimers::History);
    // 6. unified GPU particles (silt clouds, dust, bubbles): after the resolve, before snow
    particles::View pv;
    pv.viewProj = m_viewProjNoJitter;
    pv.cameraPos = m_camera.position;
    pv.whiteBalance = whiteBalance;
    pv.viewport = glm::vec2((float)m_width, (float)m_height);
    pv.time = frame.time;
    pv.dt = frame.dt;
    pv.pixelsPerRadian = (float)m_height / (2.0f * std::tan(0.5f * m_camera.fovY));
    pv.focusDistance = m_centerRange > 0.0f ? m_centerRange : 3.0f;
    pv.cocScale = 6.2f * (float)m_height / 1440.0f;
    particles::update(pv);
    if (particles::ready()) {
        particles::draw(pv, m_lightEnv, m_outFbo.fbo, m_width, m_height, params.siltOn ? 1.0f : 0.0f);
    }

    // 6b. marine snow on top of the resolved image
    if (params.snowOn && m_atmosphere.ready()) {
        m_atmosphere.renderSnow(av, m_lightEnv, m_outFbo.fbo, m_width, m_height, whiteBalance, params.snowAmount);
    }

    m_timers.mark(PassTimers::Particles);
    // 7. camera
    PostChain::FrameInfo info;
    info.dt = frame.dt;
    info.frameIndex = m_frameIndex;
    info.snapExposure = frame.cameraCut || frame.still;
    info.whiteBalance = whiteBalance;
    info.focusDistance = frame.dofFocusOverride > 0.0f ? frame.dofFocusOverride : m_centerRange;
    info.nearZ = m_camera.nearZ;
    info.farZ = m_camera.farZ;
    m_post.render(m_outColor, m_sceneDepth, m_width, m_height, params, info, m_finalFbo.fbo);

    m_timers.mark(PassTimers::Camera);
    m_prevViewProjNoJitter = m_viewProjNoJitter;
    ++m_frameIndex;
}

void Renderer::beginOverlay() {
    m_finalFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
}

void Renderer::endOverlay() {
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

void Renderer::blitToScreen(int windowWidth, int windowHeight) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_finalFbo.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    const bool same = windowWidth == m_width && windowHeight == m_height;
    glBlitFramebuffer(0, 0, m_width, m_height, 0, 0, windowWidth, windowHeight, GL_COLOR_BUFFER_BIT,
                      same ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::captureRGBA8(std::vector<uint8_t>& pixels) {
    pixels.resize((size_t)m_width * m_height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_finalFbo.fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_width, m_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // GL origin is bottom-left; PNG rows are top-down.
    std::vector<uint8_t> row((size_t)m_width * 4);
    for (int y = 0; y < m_height / 2; ++y) {
        uint8_t* a = pixels.data() + (size_t)y * m_width * 4;
        uint8_t* b = pixels.data() + (size_t)(m_height - 1 - y) * m_width * 4;
        std::memcpy(row.data(), a, row.size());
        std::memcpy(a, b, row.size());
        std::memcpy(b, row.data(), row.size());
    }
}
