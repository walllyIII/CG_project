#include "engine/gtao.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <algorithm>
#include <cmath>

namespace {

// Horizon-search radius (world metres) and the number of screen pixels the search may
// span at most (keeps the AO stable at grazing angles / very close surfaces).
constexpr float kMaxScreenRadiusFraction = 0.20f;

}  // namespace

bool Gtao::init(int width, int height) {
    m_fullscreen.create();
    const bool aoOk = m_aoShader.load("fullscreen.vert", "gtao.frag");
    const bool applyOk = m_applyShader.load("fullscreen.vert", "gtao_apply.frag");
    m_ready = aoOk && applyOk;
    if (!m_ready) logger::error("gtao: shader load failed");
    createTargets(width, height);
    logger::info("gtao: half-res horizon-search AO ready (sources gtao.frag + gtao_apply.frag)");
    return m_ready;
}

void Gtao::createTargets(int width, int height) {
    destroyTargets();
    m_width = std::max(1, width);
    m_height = std::max(1, height);
    m_halfWidth = std::max(1, m_width / 2);
    m_halfHeight = std::max(1, m_height / 2);

    m_ao = tex::create2D(m_halfWidth, m_halfHeight, GL_R16F, GL_RED, GL_FLOAT, nullptr, false, false);
    tex::setFilter(m_ao, GL_LINEAR, GL_LINEAR);
    m_aoFbo.create();
    m_aoFbo.attachColor(m_ao);
    m_aoFbo.width = m_halfWidth;
    m_aoFbo.height = m_halfHeight;
    m_aoFbo.complete("gtao ao");

    m_output = tex::create2D(m_width, m_height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    m_outputFbo.create();
    m_outputFbo.attachColor(m_output);
    m_outputFbo.width = m_width;
    m_outputFbo.height = m_height;
    m_outputFbo.complete("gtao output");
}

void Gtao::destroyTargets() {
    tex::destroy(m_ao);
    tex::destroy(m_output);
    m_aoFbo.destroy();
    m_outputFbo.destroy();
}

void Gtao::shutdown() {
    destroyTargets();
    m_aoShader.destroy();
    m_applyShader.destroy();
    m_fullscreen.destroy();
    m_ready = false;
}

void Gtao::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void Gtao::reloadShaders() {
    m_aoShader.reload();
    m_applyShader.reload();
    m_ready = m_aoShader.valid() && m_applyShader.valid();
}

void Gtao::render(GLuint depthTexture, const glm::mat4& invViewProj, const glm::vec3& cameraPos,
                  const glm::vec3& cameraForward, const glm::vec3& cameraRight, float fovY,
                  int width, int height, int frameIndex, float radius, float intensity) {
    if (!m_ready || depthTexture == 0) return;
    if (width != m_width || height != m_height) resize(width, height);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_aoFbo.fbo);
    glViewport(0, 0, m_halfWidth, m_halfHeight);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);

    m_aoShader.use();
    glBindTextureUnit(0, depthTexture);
    m_aoShader.setInt("uDepth", 0);
    m_aoShader.setMat4("uInvViewProj", invViewProj);
    m_aoShader.setVec3("uCameraPos", cameraPos);
    m_aoShader.setVec3("uCameraForward", glm::normalize(cameraForward));
    m_aoShader.setVec3("uCameraRight", glm::normalize(cameraRight));
    m_aoShader.setFloat("uProjScale", (0.5f * (float)m_height) / std::tan(0.5f * fovY));
    m_aoShader.setVec2("uFullRes", glm::vec2((float)m_width, (float)m_height));
    m_aoShader.setFloat("uMaxScreenRadius",
                        kMaxScreenRadiusFraction * (float)std::min(m_width, m_height));
    m_aoShader.setFloat("uRadius", std::max(0.05f, radius));
    m_aoShader.setFloat("uIntensity", std::max(0.0f, intensity));
    m_aoShader.setInt("uFrameIndex", frameIndex);
    m_fullscreen.draw();
}

void Gtao::apply(GLuint sceneTexture, GLuint depthTexture, int width, int height, float strength) {
    if (!m_ready || sceneTexture == 0 || depthTexture == 0) return;
    if (width != m_width || height != m_height) resize(width, height);

    m_outputFbo.bindForDraw();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);

    m_applyShader.use();
    glBindTextureUnit(0, sceneTexture);
    glBindTextureUnit(1, m_ao);
    glBindTextureUnit(2, depthTexture);
    m_applyShader.setInt("uScene", 0);
    m_applyShader.setInt("uAo", 1);
    m_applyShader.setInt("uDepth", 2);
    m_applyShader.setVec2("uFullRes", glm::vec2((float)m_width, (float)m_height));
    m_applyShader.setVec2("uHalfRes", glm::vec2((float)m_halfWidth, (float)m_halfHeight));
    m_applyShader.setFloat("uStrength", clampf(strength, 0.0f, 1.0f));
    m_fullscreen.draw();
}