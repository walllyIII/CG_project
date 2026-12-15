#pragma once
#include "engine/render_types.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"

// The camera chain: image pyramid -> exposure meter + lens glare (bloom) ->
// lens distortion / chromatic aberration / vignette -> sensor noise -> tone
// mapping (AgX or ACES) -> display encoding. The display encode happens here and
// only here.
class PostChain {
public:
    struct FrameInfo {
        float dt = 1.0f / 60.0f;
        int frameIndex = 0;
        bool snapExposure = false;            // camera cut / still: no adaptation lag
        glm::vec3 whiteBalance{1.0f};         // gains applied upstream (scale the sensor noise)
        // Range to whatever is under the reticle in metres (0 = nothing / not wired).
        // Drives the auto depth of field: near work (< ~3.5 m) defocuses the background.
        float focusDistance = 0.0f;
        float nearZ = 0.05f;                  // camera clip planes, for depth linearisation
        float farZ = 500.0f;
    };

    bool init(int width, int height);
    void resize(int width, int height);
    void shutdown();
    void reloadShaders();
    bool ready() const { return m_ready; }

    // depthTexture may be 0 (depth of field then stays off). It must match hdrTexture.
    void render(GLuint hdrTexture, GLuint depthTexture, int width, int height,
                const RenderParams& params, const FrameInfo& info, GLuint dstFbo);
    // Backwards-compatible overload: no depth -> depth of field stays off.
    void render(GLuint hdrTexture, int width, int height, const RenderParams& params,
                const FrameInfo& info, GLuint dstFbo) {
        render(hdrTexture, 0, width, height, params, info, dstFbo);
    }

    // Exposure multiplier the camera is currently using. Reads the 1x1 meter target
    // back from the GPU (a pipeline stall), so only call it for the debug panel,
    // captures and logs.
    float currentExposure(const RenderParams& params) const;

private:
    static constexpr int kLevels = 6;

    void createTargets(int width, int height);
    void destroyTargets();

    int m_width = 0, m_height = 0;
    int m_levelWidth[kLevels] = {};
    int m_levelHeight[kLevels] = {};
    GLuint m_down[kLevels] = {};
    Framebuffer m_downFbo[kLevels];
    GLuint m_up[kLevels] = {};          // levels 0 .. kLevels-2 are used
    Framebuffer m_upFbo[kLevels];
    GLuint m_meter[2] = {};             // 1x1 R32F ping-pong: adapted scene luminance
    Framebuffer m_meterFbo[2];
    // depth of field (W6): half-res prefilter (rgb + coc in a), half-res blur, full-res result
    GLuint m_dofHalf = 0, m_dofBlur = 0, m_dofColor = 0;
    Framebuffer m_dofHalfFbo, m_dofBlurFbo, m_dofColorFbo;
    int m_meterIndex = 0;
    bool m_meterValid = false;

    Shader m_downShader;
    Shader m_upShader;
    Shader m_meterShader;
    Shader m_dofShader;
    Shader m_tonemapShader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;
};