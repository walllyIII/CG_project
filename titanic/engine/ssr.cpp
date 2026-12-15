#include "engine/ssr.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

#include <algorithm>

bool Ssr::init(int width, int height) {
    m_fullscreen.create();
    m_ready = m_shader.load("fullscreen.vert", "ssr.frag");
    if (!m_ready) logger::error("ssr: shader load failed");
    createTargets(width, height);
    logger::info("ssr: half-res G-buffer reflections ready (ssr.frag)");
    return m_ready;
}

void Ssr::createTargets(int width, int height) {
    destroyTargets();
    m_width = std::max(1, width);
    m_height = std::max(1, height);
    m_halfWidth = std::max(1, m_width / 2);
    m_halfHeight = std::max(1, m_height / 2);

    m_reflection = tex::create2D(m_halfWidth, m_halfHeight, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    tex::setFilter(m_reflection, GL_LINEAR, GL_LINEAR);
    m_reflectionFbo.create();
    m_reflectionFbo.attachColor(m_reflection);
    m_reflectionFbo.width = m_halfWidth;
    m_reflectionFbo.height = m_halfHeight;
    m_reflectionFbo.complete("ssr reflection");

    m_output = tex::create2D(m_width, m_height, GL_RGBA16F, GL_RGBA, GL_FLOAT, nullptr, false, false);
    m_outputFbo.create();
    m_outputFbo.attachColor(m_output);
    m_outputFbo.width = m_width;
    m_outputFbo.height = m_height;
    m_outputFbo.complete("ssr output");
}

void Ssr::destroyTargets() {
    tex::destroy(m_reflection);
    tex::destroy(m_output);
    m_reflectionFbo.destroy();
    m_outputFbo.destroy();
}

void Ssr::shutdown() {
    destroyTargets();
    m_shader.destroy();
    m_fullscreen.destroy();
    m_ready = false;
}

void Ssr::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void Ssr::reloadShaders() {
    m_shader.reload();
    m_ready = m_shader.valid();
}

void Ssr::render(GLuint sceneColor, GLuint sceneDepth, GLuint gbuffer, const glm::mat4& invViewProj,
                 const glm::mat4& viewProj, const glm::vec3& cameraPos, const glm::vec3& cameraForward,
                 int width, int height, int frameIndex, float maxRoughness, float strength) {
    if (!m_ready || sceneColor == 0 || sceneDepth == 0 || gbuffer == 0) return;
    if (width != m_width || height != m_height) resize(width, height);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);

    // pass 0: half-res screen-space ray march
    m_reflectionFbo.bindForDraw();
    m_shader.use();
    glBindTextureUnit(0, sceneColor);
    glBindTextureUnit(1, sceneDepth);
    glBindTextureUnit(2, gbuffer);
    m_shader.setInt("uPass", 0);
    m_shader.setInt("uScene", 0);
    m_shader.setInt("uDepth", 1);
    m_shader.setInt("uGBuffer", 2);
    m_shader.setMat4("uInvViewProj", invViewProj);
    m_shader.setMat4("uViewProj", viewProj);
    m_shader.setVec3("uCameraPos", cameraPos);
    m_shader.setVec3("uCameraForward", glm::normalize(cameraForward));
    m_shader.setVec2("uResolution", glm::vec2((float)m_width, (float)m_height));
    m_shader.setFloat("uMaxRoughness", std::max(0.02f, maxRoughness));
    m_shader.setFloat("uStrength", std::max(0.0f, strength));
    m_shader.setInt("uFrameIndex", frameIndex);
    m_fullscreen.draw();

    // pass 1: full-res bilateral upsample + additive composite
    m_outputFbo.bindForDraw();
    glBindTextureUnit(0, sceneColor);
    glBindTextureUnit(1, sceneDepth);
    glBindTextureUnit(2, m_reflection);
    m_shader.setInt("uPass", 1);
    m_shader.setInt("uScene", 0);
    m_shader.setInt("uDepth", 1);
    m_shader.setInt("uReflection", 2);
    m_fullscreen.draw();
}
