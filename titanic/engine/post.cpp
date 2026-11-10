#include "engine/post.hpp"
#include "engine/log.hpp"
#include "engine/texture.hpp"
#include <cmath>

// PLACEHOLDER post chain: exposure + ACES + sRGB only, no bloom yet.
// The post-processing agent replaces this file with the full 5-level bloom chain.
// ready() stays false until then; the renderer then uses its fallback tonemap.

void PostChain::init(int width, int height) {
    m_fullscreen.create();
    createTargets(width, height);
    logger::info("post: placeholder (bloom chain not ready)");
}

void PostChain::createTargets(int width, int height) {
    destroyTargets();
    m_width = width;
    m_height = height;
}

void PostChain::destroyTargets() {
    for (int i = 0; i < kBloomLevels; ++i) {
        tex::destroy(m_bloomMips[i]);
        m_bloomFbos[i].destroy();
    }
}

void PostChain::resize(int width, int height) {
    if (width == m_width && height == m_height) return;
    createTargets(width, height);
}

void PostChain::shutdown() {
    destroyTargets();
    m_fullscreen.destroy();
    m_prefilterShader.destroy();
    m_downShader.destroy();
    m_upShader.destroy();
    m_tonemapShader.destroy();
    m_ready = false;
}

void PostChain::reloadShaders() {
    m_prefilterShader.reload();
    m_downShader.reload();
    m_upShader.reload();
    m_tonemapShader.reload();
}

void PostChain::render(GLuint, int, int, const RenderParams&, GLuint) {}
