#include "engine/atmosphere.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"

// PLACEHOLDER implementation so the renderer runs before the atmosphere pass lands.
// The atmosphere pass agent replaces this file (and adds shaders/fog*.frag etc).
// ready() stays false until the real implementation loads its shaders, so the
// renderer falls back to a straight copy of the opaque HDR target.

void Atmosphere::init(int width, int height) {
    createTargets(width, height);
    m_fullscreen.create();
    logger::info("atmosphere: placeholder (volumetric pass not ready)");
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

void Atmosphere::resize(int width, int height) {
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void Atmosphere::shutdown() {
    destroyTargets();
    m_fullscreen.destroy();
    m_fogShader.destroy();
    m_compositeShader.destroy();
    m_snowShader.destroy();
    m_ready = false;
}

void Atmosphere::reloadShaders() {
    m_fogShader.reload();
    m_compositeShader.reload();
    m_snowShader.reload();
}

void Atmosphere::renderFog(const FrameInput&, const RenderParams&, const std::array<SpotLight, 2>&, GLuint) {}

void Atmosphere::composite(GLuint, GLuint, GLuint, int, int, const RenderParams&) {}

void Atmosphere::renderSnow(const FrameInput&, const RenderParams&, const std::array<SpotLight, 2>&, GLuint, GLuint, int, int) {}
