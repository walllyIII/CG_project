#include "engine/atmosphere.hpp"
#include "engine/log.hpp"
#include "engine/noise.hpp"
#include "engine/texture.hpp"

#include <cmath>
#include <vector>

namespace {

constexpr float kFogMaxDistance = 48.0f;   // beyond this the lamps add nothing visible
constexpr int kSnowParticles = 90000;
constexpr float kSnowBox = 16.0f;          // side of the camera-centred wrapping volume (m)
constexpr float kFocusDistance = 3.0f;     // the fixed-focus lens is set for the working range

struct SnowInstance {
    glm::vec4 seed;     // xyz position in the unit cube, w random
    glm::vec4 params;   // x radius (m), y reflectance, z phase, w unused
};

}  // namespace

bool Atmosphere::init(int width, int height) {
    m_fullscreen.create();
    bool ok = true;
    ok = m_fogShader.load("fullscreen.vert", "fog.frag") && ok;
    ok = m_compositeShader.load("fullscreen.vert", "fog_composite.frag") && ok;
    ok = m_snowShader.load("snow.vert", "snow.frag") && ok;
    m_ready = ok;
    if (!ok) logger::error("atmosphere: shader load failed");
    createTargets(width, height);
    createSnow();
    return ok;
}

void Atmosphere::createTargets(int width, int height) {
    destroyTargets();
    m_width = width;
    m_height = height;
    m_fogWidth = std::max(1, (width + 1) / 2);
    m_fogHeight = std::max(1, (height + 1) / 2);
    m_fogColor = tex::create2D(m_fogWidth, m_fogHeight, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    tex::setFilter(m_fogColor, GL_NEAREST, GL_NEAREST);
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

void Atmosphere::resize(int width, int height) {
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void Atmosphere::shutdown() {
    destroyTargets();
    destroySnow();
    m_fogShader.destroy();
    m_compositeShader.destroy();
    m_snowShader.destroy();
    m_fullscreen.destroy();
    m_ready = false;
}

void Atmosphere::reloadShaders() {
    m_fogShader.reload();
    m_compositeShader.reload();
    m_snowShader.reload();
    m_ready = m_fogShader.valid() && m_compositeShader.valid() && m_snowShader.valid();
}

void Atmosphere::createSnow() {
    destroySnow();
    std::vector<SnowInstance> instances((size_t)kSnowParticles);
    for (int i = 0; i < kSnowParticles; ++i) {
        SnowInstance& p = instances[(size_t)i];
        p.seed = glm::vec4(noise::hash1(i * 7 + 1), noise::hash1(i * 7 + 2), noise::hash1(i * 7 + 3),
                           noise::hash1(i * 7 + 4));
        // Size distribution: lots of sub-millimetre dust, a few big flocs.
        const float u = noise::hash1(i * 7 + 5);
        const float u2 = u * u;
        const float radius = 0.00025f + 0.0032f * u2 * u2 * u2;
        // Flocs are loose, mostly water: they return far less light than a solid would.
        const float reflectance = 0.12f + 0.38f * noise::hash1(i * 7 + 6);
        p.params = glm::vec4(radius, reflectance, 6.2831853f * noise::hash1(i * 7 + 7), 0.0f);
    }
    glCreateVertexArrays(1, &m_snowVao);
    glCreateBuffers(1, &m_snowVbo);
    glNamedBufferData(m_snowVbo, (GLsizeiptr)(instances.size() * sizeof(SnowInstance)), instances.data(),
                      GL_STATIC_DRAW);
    glVertexArrayVertexBuffer(m_snowVao, 0, m_snowVbo, 0, sizeof(SnowInstance));
    glVertexArrayBindingDivisor(m_snowVao, 0, 1);
    glEnableVertexArrayAttrib(m_snowVao, 0);
    glVertexArrayAttribFormat(m_snowVao, 0, 4, GL_FLOAT, GL_FALSE, offsetof(SnowInstance, seed));
    glVertexArrayAttribBinding(m_snowVao, 0, 0);
    glEnableVertexArrayAttrib(m_snowVao, 1);
    glVertexArrayAttribFormat(m_snowVao, 1, 4, GL_FLOAT, GL_FALSE, offsetof(SnowInstance, params));
    glVertexArrayAttribBinding(m_snowVao, 1, 0);
    m_snowCount = kSnowParticles;
}

void Atmosphere::destroySnow() {
    if (m_snowVbo) { glDeleteBuffers(1, &m_snowVbo); m_snowVbo = 0; }
    if (m_snowVao) { glDeleteVertexArrays(1, &m_snowVao); m_snowVao = 0; }
    m_snowCount = 0;
}

void Atmosphere::renderFog(const View& view, const LightEnv& env, const glm::vec3& scatter,
                           GLuint depthTexture) {
    if (!m_fogShader.valid()) return;
    m_fogFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    m_fogShader.use();
    env.bind(m_fogShader);
    glBindTextureUnit(0, depthTexture);
    m_fogShader.setInt("uDepth", 0);
    m_fogShader.setMat4("uInvViewProj", view.invViewProj);
    m_fogShader.setVec3("uCameraPos", view.cameraPos);
    m_fogShader.setVec3("uScatter", scatter);
    m_fogShader.setFloat("uMaxDistance", kFogMaxDistance);
    m_fogShader.setInt("uFrameIndex", view.frameIndex);
    m_fullscreen.draw();
}

void Atmosphere::composite(const View& view, GLuint sceneTexture, GLuint depthTexture, GLuint dstFbo,
                           int width, int height, const glm::vec3& whiteBalance, bool fogOn) {
    if (!m_compositeShader.valid()) return;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    m_compositeShader.use();
    glBindTextureUnit(0, sceneTexture);
    glBindTextureUnit(1, m_fogColor);
    glBindTextureUnit(2, depthTexture);
    m_compositeShader.setInt("uScene", 0);
    m_compositeShader.setInt("uFog", 1);
    m_compositeShader.setInt("uDepth", 2);
    m_compositeShader.setMat4("uInvViewProj", view.invViewProj);
    m_compositeShader.setVec3("uCameraPos", view.cameraPos);
    m_compositeShader.setVec3("uWhiteBalance", whiteBalance);
    m_compositeShader.setFloat("uMaxDistance", kFogMaxDistance);
    m_compositeShader.setInt("uFogOn", fogOn ? 1 : 0);
    m_fullscreen.draw();
}

void Atmosphere::renderSnow(const View& view, const LightEnv& env, GLuint dstFbo, int width, int height,
                            const glm::vec3& whiteBalance, float amount) {
    if (!m_snowShader.valid() || m_snowCount <= 0 || amount <= 0.0f) return;
    const int count = std::min(m_snowCount, (int)std::lround((float)m_snowCount * std::min(amount, 1.0f)));
    if (count <= 0) return;

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDisable(GL_CULL_FACE);

    m_snowShader.use();
    env.bind(m_snowShader);
    m_snowShader.setMat4("uViewProj", view.viewProjNoJitter);
    m_snowShader.setMat4("uPrevViewProj", view.prevViewProjNoJitter);
    m_snowShader.setVec3("uCameraPos", view.cameraPos);
    m_snowShader.setFloat("uTime", view.time);
    m_snowShader.setFloat("uDt", view.dt);
    m_snowShader.setFloat("uBoxSize", kSnowBox);
    // Gentle bottom current plus the slow sinking of the flakes.
    m_snowShader.setVec3("uCurrent", glm::vec3(0.022f, -0.006f, 0.011f));
    m_snowShader.setVec2("uViewport", glm::vec2((float)width, (float)height));
    const float pixelsPerRadian = (float)height / (2.0f * std::tan(0.5f * view.fovY));
    m_snowShader.setFloat("uPixelsPerRadian", pixelsPerRadian);
    m_snowShader.setFloat("uFocusDistance", kFocusDistance);
    // Circle of confusion: ~6 px of blur radius per dioptre of defocus at 1440p.
    m_snowShader.setFloat("uCocScale", 6.2f * (float)height / 1440.0f);
    m_snowShader.setFloat("uShutter", 0.5f);          // 180 degree shutter
    m_snowShader.setVec3("uWhiteBalance", whiteBalance);
    m_snowShader.setFloat("uGain", std::max(1.0f, amount));

    glBindVertexArray(m_snowVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, count);
    glBindVertexArray(0);

    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
}
