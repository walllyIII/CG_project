#pragma once
#include "engine/render_types.hpp"
#include "engine/light_env.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"

// The water column: volumetric single scattering of the lamp beams (half
// resolution ray march + depth-aware upsample) and the marine snow particles.
class Atmosphere {
public:
    // Camera state shared by the three passes.
    struct View {
        glm::mat4 invViewProj{1.0f};        // jittered, matches the scene depth buffer
        glm::mat4 viewProjNoJitter{1.0f};
        glm::mat4 prevViewProjNoJitter{1.0f};
        glm::vec3 cameraPos{0.0f};
        float fovY = 0.96f;
        float time = 0.0f;
        float dt = 1.0f / 60.0f;
        int frameIndex = 0;
    };

    bool init(int width, int height);
    void resize(int width, int height);
    void shutdown();
    void reloadShaders();
    bool ready() const { return m_ready; }

    // Half-resolution in-scatter (rgb) + marched distance (a) into the fog target.
    void renderFog(const View& view, const LightEnv& env, const glm::vec3& scatter, GLuint depthTexture);

    // dst = (scene + upsampled fog) * whiteBalance. Runs even with the fog disabled
    // (it is also where the camera white balance is applied).
    void composite(const View& view, GLuint sceneTexture, GLuint depthTexture, GLuint dstFbo,
                   int width, int height, const glm::vec3& whiteBalance, bool fogOn);

    // Additive marine snow into dstFbo (depth-tested against its depth attachment).
    void renderSnow(const View& view, const LightEnv& env, GLuint dstFbo, int width, int height,
                    const glm::vec3& whiteBalance, float amount);

private:
    void createTargets(int width, int height);
    void destroyTargets();
    void createSnow();
    void destroySnow();

    int m_width = 0, m_height = 0;
    int m_fogWidth = 0, m_fogHeight = 0;
    GLuint m_fogColor = 0;
    Framebuffer m_fogFbo;

    Shader m_fogShader;
    Shader m_compositeShader;
    Shader m_snowShader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;

    GLuint m_snowVao = 0;
    GLuint m_snowVbo = 0;
    int m_snowCount = 0;
};
