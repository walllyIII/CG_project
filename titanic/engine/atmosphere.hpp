#pragma once
#include "engine/render_types.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"
#include <array>

// Screen-space single-scattering participating medium + instanced marine snow.
// Owned by the atmosphere pass; renderer feeds it the scene depth and lights.
//
// Fog target contract (m_fogColor, half resolution, RGBA16F):
//   rgb = in-scattered radiance (linear HDR, per channel)
//   a   = view transmittance T_view = exp(-sigma_t * marched_distance)   (NOT 1-T)
// The composite pass upsamples it with a depth-aware bilateral filter and writes
//   dst = sceneColor * T + scatter
// into the renderer's HDR-B target (which the renderer already filled with the
// opaque radiance). Marine snow is then alpha-blended into HDR-B, i.e. it also
// receives exposure/tonemapping in post.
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
    bool loadShaders();
    void parseEnvCalibration();
    void createSnowInstances();
    void destroySnowInstances();

    int m_width = 0, m_height = 0;
    int m_fogWidth = 0, m_fogHeight = 0;
    GLuint m_fogColor = 0;
    Framebuffer m_fogFbo;

    Shader m_fogShader;
    Shader m_compositeShader;
    Shader m_snowShader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;

    // Static per-instance marine-snow data (never touched after creation).
    GLuint m_snowVao = 0;
    GLuint m_snowVbo = 0;

    // Saved from the fog pass so the composite can linearise depth consistently.
    float m_lastNear = 0.05f;
    float m_lastFar = 500.0f;

    // Artist calibration, overridable at startup (parsed once in init):
    //   TITANIC_SCATTER=<float>   fog in-scatter scale (per-channel, linear)
    //   TITANIC_SNOWGAIN=<float>  marine-snow radiance scale
    //   TITANIC_SNOWSIZE=<float>  global snow size/alpha multiplier
    glm::vec3 m_scatterScale{0.0040f, 0.0040f, 0.0040f};
    float m_snowGain = 3.0f;
    float m_snowSizeScale = 1.0f;
};
