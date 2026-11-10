#pragma once
#include "engine/render_types.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"

// Bloom -> exposure -> ACES (Hill fitted RRT+ODT) -> vignette + film grain -> sRGB.
// The sRGB encode happens here and ONLY here.
class PostChain {
public:
    void init(int width, int height);
    void resize(int width, int height);
    void shutdown();

    void render(GLuint hdrTexture, int width, int height, const RenderParams& params, GLuint dstFbo);

    // False until the post shaders have loaded; renderer falls back to a basic tonemap.
    bool ready() const { return m_ready; }
    void reloadShaders();

private:
    static constexpr int kBloomLevels = 5;

    void createTargets(int width, int height);
    void destroyTargets();
    bool loadAllShaders();
    bool allShadersValid() const;
    void bindTarget(GLuint fbo, int width, int height);

    int m_width = 0, m_height = 0;
    int m_mipWidth[kBloomLevels] = {};
    int m_mipHeight[kBloomLevels] = {};
    GLuint m_bloomMips[kBloomLevels] = {};
    Framebuffer m_bloomFbos[kBloomLevels];

    Shader m_prefilterShader;
    Shader m_downShader;
    Shader m_upShader;
    Shader m_tonemapShader;
    FullscreenTriangle m_fullscreen;

    unsigned int m_frameCounter = 0;   // frame-varying grain seed
    float m_exposureCalibration = 0.0f; // set in init(): documented constant or TITANIC_POST_K
    bool m_ready = false;
};