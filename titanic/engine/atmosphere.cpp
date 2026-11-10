#include "engine/atmosphere.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <cmath>
#include <cstdlib>
#include <random>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Marine snow constants.
// ---------------------------------------------------------------------------
constexpr int kSnowCount = 40000;      // instanced quads
constexpr float kSnowCube = 40.0f;     // metres, camera-centred cube (seamless wrap)
constexpr float kSnowDrift = 0.15f;    // m/s along +X
constexpr float kSnowFadeStart = 13.0f;// metres; hides the cube-wrap pop
constexpr float kSnowFadeEnd = 19.5f;
constexpr float kSnowDepthSoftness = 0.35f;   // metres of soft fade in front of geometry

// ---------------------------------------------------------------------------
// Fog calibration.
// ---------------------------------------------------------------------------
// The raw single-scattering integral (sigma_s * TTHG * I/d^2) is orders of
// magnitude brighter than the lit subject in the near field, so the artist-facing
// calibration scale is applied once at the end of the march. Defaults are tuned
// for turbidity 0.010 m^-1 (clear deep water); all three are env-overridable (see
// parseEnvCalibration) so look-dev needs no rebuild.
constexpr glm::vec3 kDefaultScatterScale(0.0025f, 0.0025f, 0.0025f);
constexpr float kDefaultSnowGain = 1.2f;
constexpr float kDefaultSnowSizeScale = 0.9f;
constexpr float kMaxFogDistance = 60.0f;
// The composite multiplies the opaque scene by the view transmittance. Set this to
// 0 if the surface shader ever applies water extinction itself (avoids T^2).
constexpr int kCompositeAppliesTransmittance = 0;

struct SnowInstance {
    glm::vec4 basePosSize;   // xyz = base position in [0,cube)^3, w = diameter (m)
    glm::vec4 params;        // x = seed, y = alpha, zw = spare
};

void fillLightArrays(const std::array<SpotLight, 2>& lights,
                     glm::vec3 lightPos[2], glm::vec3 lightDir[2], glm::vec3 lightColor[2],
                     float cosInner[2], float cosOuter[2], float range[2],
                     glm::mat4 lightViewProj[2]) {
    for (int i = 0; i < 2; ++i) {
        lightPos[i] = lights[i].position;
        lightDir[i] = lights[i].direction;
        lightColor[i] = lights[i].color;
        cosInner[i] = lights[i].cosInner;
        cosOuter[i] = lights[i].cosOuter;
        range[i] = lights[i].range;
        lightViewProj[i] = lights[i].viewProj;
    }
}

float envFloat(const char* name, float fallback) {
    const char* value = std::getenv(name);
    if (!value || value[0] == '\0') return fallback;
    char* end = nullptr;
    float parsed = std::strtof(value, &end);
    return (end && end != value) ? parsed : fallback;
}

}  // namespace

void Atmosphere::parseEnvCalibration() {
    m_scatterScale = glm::vec3(envFloat("TITANIC_SCATTER", kDefaultScatterScale.x));
    m_snowGain = envFloat("TITANIC_SNOWGAIN", kDefaultSnowGain);
    m_snowSizeScale = envFloat("TITANIC_SNOWSIZE", kDefaultSnowSizeScale);
    logger::info("atmosphere calibration: scatter=%.4f  snowGain=%.2f  snowSize=%.2f  "
                 "(override with TITANIC_SCATTER / TITANIC_SNOWGAIN / TITANIC_SNOWSIZE)",
                 m_scatterScale.x, m_snowGain, m_snowSizeScale);
}

void Atmosphere::init(int width, int height) {
    createTargets(width, height);
    m_fullscreen.create();
    parseEnvCalibration();
    createSnowInstances();

    m_ready = loadShaders();
    if (m_ready) {
        logger::info("atmosphere: volumetric fog + marine snow ready (fog %dx%d, %d snow instances)",
                     m_fogWidth, m_fogHeight, kSnowCount);
    } else {
        logger::warn("atmosphere: shaders unavailable, renderer falls back to plain copy");
    }
}

bool Atmosphere::loadShaders() {
    bool ok = true;
    ok &= m_fogShader.load("fog.vert", "fog.frag");
    ok &= m_compositeShader.load("fog.vert", "fog_composite.frag");
    ok &= m_snowShader.load("snow.vert", "snow.frag");
    return ok;
}

void Atmosphere::createTargets(int width, int height) {
    destroyTargets();
    m_width = width;
    m_height = height;
    m_fogWidth = width / 2;
    m_fogHeight = height / 2;
    if (width <= 0 || height <= 0) return;
    m_fogColor = tex::create2D(m_fogWidth, m_fogHeight, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    m_fogFbo.create();
    m_fogFbo.attachColor(m_fogColor);
    m_fogFbo.width = m_fogWidth;
    m_fogFbo.height = m_fogHeight;
    m_fogFbo.complete("fog half-res");
}

void Atmosphere::destroyTargets() {
    tex::destroy(m_fogColor);
    m_fogFbo.destroy();
}

void Atmosphere::createSnowInstances() {
    destroySnowInstances();
    std::vector<SnowInstance> instances(kSnowCount);
    std::mt19937 rng(0x7A17C0DEu);   // deterministic: captures are reproducible
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int i = 0; i < kSnowCount; ++i) {
        SnowInstance& s = instances[(size_t)i];
        s.basePosSize = glm::vec4(unit(rng) * kSnowCube, unit(rng) * kSnowCube,
                                  unit(rng) * kSnowCube, 0.0f);
        // Mostly small flakes with a few larger aggregates: 2 mm .. 15 mm.
        float u = unit(rng);
        float diameter = 0.002f + 0.013f * std::pow(u, 2.2f);
        s.basePosSize.w = diameter;
        s.params = glm::vec4(unit(rng), 0.22f + 0.5f * unit(rng), 0.0f, 0.0f);
    }

    glCreateVertexArrays(1, &m_snowVao);
    glCreateBuffers(1, &m_snowVbo);
    glNamedBufferData(m_snowVbo, (GLsizeiptr)(sizeof(SnowInstance) * (size_t)kSnowCount),
                      instances.data(), GL_STATIC_DRAW);

    glVertexArrayVertexBuffer(m_snowVao, 0, m_snowVbo, 0, sizeof(SnowInstance));
    glEnableVertexArrayAttrib(m_snowVao, 0);
    glVertexArrayAttribFormat(m_snowVao, 0, 4, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(m_snowVao, 0, 0);
    glEnableVertexArrayAttrib(m_snowVao, 1);
    glVertexArrayAttribFormat(m_snowVao, 1, 4, GL_FLOAT, GL_FALSE, sizeof(glm::vec4));
    glVertexArrayAttribBinding(m_snowVao, 1, 0);
    glVertexArrayBindingDivisor(m_snowVao, 0, 1);
}

void Atmosphere::destroySnowInstances() {
    if (m_snowVbo) { glDeleteBuffers(1, &m_snowVbo); m_snowVbo = 0; }
    if (m_snowVao) { glDeleteVertexArrays(1, &m_snowVao); m_snowVao = 0; }
}

void Atmosphere::resize(int width, int height) {
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void Atmosphere::shutdown() {
    destroyTargets();
    destroySnowInstances();
    m_fullscreen.destroy();
    m_fogShader.destroy();
    m_compositeShader.destroy();
    m_snowShader.destroy();
    m_ready = false;
}

void Atmosphere::reloadShaders() {
    loadShaders();
    m_ready = m_fogShader.valid() && m_compositeShader.valid() && m_snowShader.valid();
}

void Atmosphere::renderFog(const FrameInput& frame, const RenderParams& params,
                           const std::array<SpotLight, 2>& lights, GLuint depthTexture) {
    if (!m_ready || m_fogColor == 0 || m_fogWidth <= 0 || m_fogHeight <= 0) return;

    const float aspect = (m_height > 0) ? (float)m_width / (float)m_height : 1.0f;
    const glm::mat4 viewProj = frame.camera.viewProj(aspect);
    const glm::mat4 invViewProj = glm::inverse(viewProj);
    m_lastNear = frame.camera.nearZ;
    m_lastFar = frame.camera.farZ;

    const float density = params.fogDensityScale;
    const glm::vec3 sigmaS = params.sigmaScattering() * density;
    const glm::vec3 sigmaT = params.sigmaExtinction() * density;

    glm::vec3 lightPos[2], lightDir[2], lightColor[2];
    float cosInner[2], cosOuter[2], range[2];
    glm::mat4 lightViewProj[2];
    fillLightArrays(lights, lightPos, lightDir, lightColor, cosInner, cosOuter, range, lightViewProj);

    m_fogFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);

    Shader& s = m_fogShader;
    s.use();
    glBindTextureUnit(0, depthTexture);
    glBindTextureUnit(1, lights[0].shadowTex);
    glBindTextureUnit(2, lights[1].shadowTex);
    s.setInt("uSceneDepth", 0);
    s.setInt("uShadowMap0", 1);
    s.setInt("uShadowMap1", 2);
    s.setInt("uShadowsOn", params.shadowsOn ? 1 : 0);

    s.setMat4("uInvViewProj", invViewProj);
    s.setVec3("uCameraPos", frame.camera.position);
    s.setMat4Array("uLightViewProj[0]", lightViewProj, 2);
    s.setVec3Array("uLightPos[0]", lightPos, 2);
    s.setVec3Array("uLightDir[0]", lightDir, 2);
    s.setVec3Array("uLightColor[0]", lightColor, 2);
    s.setFloatArray("uLightCosInner[0]", cosInner, 2);
    s.setFloatArray("uLightCosOuter[0]", cosOuter, 2);
    s.setFloatArray("uLightRange[0]", range, 2);

    s.setVec3("uSigmaS", sigmaS);
    s.setVec3("uSigmaT", sigmaT);
    s.setVec3("uScatterScale", m_scatterScale);
    s.setFloat("uG1", params.g1);
    s.setFloat("uG2", params.g2);
    s.setFloat("uPhaseW", params.phaseW);
    s.setFloat("uTime", frame.time);

    m_fullscreen.draw();
}

void Atmosphere::composite(GLuint sceneHdrTexture, GLuint depthTexture, GLuint dstFbo,
                           int width, int height, const RenderParams& params) {
    if (!m_ready || dstFbo == 0 || width <= 0 || height <= 0) return;

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);

    const float density = params.fogDensityScale;
    const glm::vec3 sigmaT = params.sigmaExtinction() * density;

    Shader& s = m_compositeShader;
    s.use();
    glBindTextureUnit(0, sceneHdrTexture);
    glBindTextureUnit(1, m_fogColor);
    glBindTextureUnit(2, depthTexture);
    s.setInt("uSceneHdr", 0);
    s.setInt("uFog", 1);
    s.setInt("uSceneDepth", 2);
    s.setVec3("uSigmaT", sigmaT);
    s.setFloat("uNear", m_lastNear);
    s.setFloat("uFar", m_lastFar);
    s.setFloat("uMaxDist", kMaxFogDistance);
    s.setInt("uApplyTransmittance", kCompositeAppliesTransmittance);

    m_fullscreen.draw();
}

void Atmosphere::renderSnow(const FrameInput& frame, const RenderParams& params,
                            const std::array<SpotLight, 2>& lights, GLuint dstFbo,
                            GLuint depthTexture, int width, int height) {
    if (!m_ready || !m_snowVao || dstFbo == 0 || width <= 0 || height <= 0) return;

    const float aspect = (float)width / (float)height;
    const glm::mat4 viewProj = frame.camera.viewProj(aspect);
    const glm::vec3 camRight = frame.camera.right();
    const glm::vec3 camUp = frame.camera.up();
    const glm::vec3 camForward = frame.camera.forward();

    const float density = params.fogDensityScale;
    const glm::vec3 sigmaT = params.sigmaExtinction() * density;

    glm::vec3 lightPos[2], lightDir[2], lightColor[2];
    float cosInner[2], cosOuter[2], range[2];
    glm::mat4 lightViewProj[2];
    fillLightArrays(lights, lightPos, lightDir, lightColor, cosInner, cosOuter, range, lightViewProj);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // premultiplied
    glDisable(GL_CULL_FACE);

    Shader& s = m_snowShader;
    s.use();
    glBindTextureUnit(0, depthTexture);
    s.setInt("uSceneDepth", 0);
    s.setMat4("uViewProj", viewProj);
    s.setVec3("uCameraPos", frame.camera.position);
    s.setVec3("uCameraForward", camForward);
    s.setVec3("uCameraRight", camRight);
    s.setVec3("uCameraUp", camUp);
    s.setFloat("uTime", frame.time);
    s.setFloat("uCubeSize", kSnowCube);
    s.setFloat("uDriftSpeed", kSnowDrift);
    s.setFloat("uRadiansPerPixel", 2.0f * std::tan(0.5f * frame.camera.fovY) / (float)height);
    s.setVec3("uSigmaT", sigmaT);
    s.setVec3Array("uLightPos[0]", lightPos, 2);
    s.setVec3Array("uLightDir[0]", lightDir, 2);
    s.setVec3Array("uLightColor[0]", lightColor, 2);
    s.setFloatArray("uLightCosInner[0]", cosInner, 2);
    s.setFloatArray("uLightCosOuter[0]", cosOuter, 2);
    s.setFloat("uSpriteGain", m_snowGain);
    s.setFloat("uSnowSizeScale", m_snowSizeScale);
    s.setFloat("uFadeStart", kSnowFadeStart);
    s.setFloat("uFadeEnd", kSnowFadeEnd);
    s.setFloat("uDepthSoftness", kSnowDepthSoftness);
    s.setFloat("uNear", m_lastNear);
    s.setFloat("uFar", m_lastFar);

    glBindVertexArray(m_snowVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, kSnowCount);
    glBindVertexArray(0);

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
}
