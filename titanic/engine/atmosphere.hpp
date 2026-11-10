#pragma once
#include "engine/render_types.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"
#include <array>

// Screen-space single-scattering participating medium + instanced marine snow.
// Owned by the atmosphere pass; renderer feeds it the scene depth and lights.
class Atmosphere {
public:
    void init(int width, int height);
    void resize(int width, int height);
    void shutdown();

    // Half-resolution ray-march into the internal fog target (rgb = in-scattered
    // radiance, a = view transmittance).
    void renderFog(const FrameInput& frame, const RenderParams& params,
                   const std::array<SpotLight, 2>& lights, GLuint depthTexture);

    // Depth-aware bilateral up-sample and composite: dst = scene * T + scatter.
    void composite(GLuint sceneHdrTexture, GLuint depthTexture, GLuint dstFbo,
                   int width, int height, const RenderParams& params);

    // Instanced marine snow, alpha blended into the HDR target after fog.
    void renderSnow(const FrameInput& frame, const RenderParams& params,
                    const std::array<SpotLight, 2>& lights, GLuint dstFbo,
                    GLuint depthTexture, int width, int height);

    GLuint fogTexture() const { return m_fogColor; }

    // False until the pass shaders have loaded; renderer falls back to a plain copy.
    bool ready() const { return m_ready; }
    void reloadShaders();

private:
    void createTargets(int width, int height);
    void destroyTargets();

    int m_width = 0, m_height = 0;
    int m_fogWidth = 0, m_fogHeight = 0;
    GLuint m_fogColor = 0;
    Framebuffer m_fogFbo;

    Shader m_fogShader;
    Shader m_compositeShader;
    Shader m_snowShader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;
};
