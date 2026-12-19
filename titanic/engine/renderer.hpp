#pragma once
#include "engine/render_types.hpp"
#include "engine/pass_timers.hpp"
#include "engine/decals.hpp"
#include "engine/gtao.hpp"
#include "engine/light_env.hpp"
#include "engine/particles.hpp"
#include "engine/probes.hpp"
#include "engine/ssr.hpp"
#include "engine/water.hpp"
#include "engine/shader.hpp"
#include "engine/mesh.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"
#include "engine/atmosphere.hpp"
#include "engine/post.hpp"
#include "scene/scene.hpp"

#include <array>
#include <string>
#include <vector>

// Frame graph (all scene-linear RGBA16F until the camera chain):
//   1. shadow maps      4 active 2048^2 depth layers (helmet pair and Argus pair)
//   2. opaque           PBR surfaces, PCSS shadows, spectral water attenuation  -> scene
//   3. volumetrics      half-res single scattering                              -> fog
//   4. composite        scene + fog, camera white balance                       -> composite
//   5. temporal filter  jittered projection, reprojection, variance clipping    -> history + out
//   6. marine snow      additive particles on top of the resolved image         -> out
//   7. camera           pyramid, exposure meter, glare, lens, noise, tone map   -> final (RGBA8)
//   8. overlay          OSD + ImGui straight into the final target
class Renderer {
public:
    bool init(int width, int height);
    void shutdown();
    void resize(int width, int height);
    void reloadShaders();

    void render(const FrameInput& frame, const Scene& scene, const RenderParams& params);

    // Overlay drawing (OSD, ImGui) happens directly in the final LDR target.
    void beginOverlay();
    void endOverlay();

    void blitToScreen(int windowWidth, int windowHeight);
    // Reads the final LDR RGBA8 target, rows top-down.
    void captureRGBA8(std::vector<uint8_t>& pixels);

    // Last completed centre-depth sample in metres. 0 = open water or pending.
    float centerRangeMeters() const { return m_centerRange; }
    // Exposure multiplier in use (GPU readback: debug panel / logs only).
    float currentExposure() const { return m_post.currentExposure(m_params); }

    PassTimers& passTimers() { return m_timers; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    float aspect() const { return m_height > 0 ? (float)m_width / (float)m_height : 1.0f; }
    const std::array<SpotLight, kMaxLights>& lights() const { return m_lights; }
    const Camera& camera() const { return m_camera; }
    const water::Optics& waterOptics() const { return m_water; }

private:
    bool createTargets(int width, int height);
    void destroyTargets();
    void updateLights(const FrameInput& frame, const RenderParams& params);
    void bakeProbes(const RenderParams& params);
    void shadowPass(const Scene& scene);
    void opaquePass(const Scene& scene, const RenderParams& params, float time);
    void temporalPass(int mode);
    void readCenterRange(bool interactive);
    void submitCenterRange();
    void measureStill(const Scene& scene, float time);
    void selectItems(const Scene& scene);
    void drawDepth(const Scene& scene, float time);
    void resetCenterRange();

    PassTimers m_timers;
    struct InView {
        int room = -1;
        Mesh::Ranges ranges;
    };
    std::vector<InView> m_inView;
    std::vector<size_t> m_visible;
    std::vector<uint8_t> m_roomVisible;
    int m_width = 0, m_height = 0;

    GLuint m_sceneColor = 0, m_sceneDepth = 0;
    GLuint m_gbuffer = 0;               // RGBA16F: world normal*0.5+0.5 (rgb), roughness (a)
    Framebuffer m_sceneFbo;
    Framebuffer m_decalFbo;            // sceneColor as the only attachment (decal multiply pass)
    GLuint m_compositeColor = 0;
    Framebuffer m_compositeFbo;
    GLuint m_history[2] = {0, 0};
    GLuint m_outColor = 0;
    Framebuffer m_temporalFbo[2];       // MRT: history[i] + out
    Framebuffer m_outFbo;               // out + scene depth (marine snow)
    GLuint m_finalColor = 0;
    Framebuffer m_finalFbo;

    GLuint m_shadowArray = 0;
    Framebuffer m_shadowFbo[kMaxLights];
    GLuint m_shadowCompareSampler = 0;
    GLuint m_shadowRawSampler = 0;
    struct ShadowCaster {
        uint64_t uploadId;
        glm::mat4 model;
    };
    std::vector<ShadowCaster> m_shadowCasters;
    std::array<glm::mat4, kMaxLights> m_shadowMatrices{};
    std::array<glm::mat4, kMaxLights> m_casterClip{};
    std::array<bool, kMaxLights> m_shadowValid{};

    GLuint m_rangePbo = 0;
    GLsync m_rangeFence = nullptr;
    const void* m_rangeMapped = nullptr;
    float m_rangeNear = 0.0f, m_rangeFar = 0.0f;
    float m_centerRange = 0.0f;
    float m_lampRange = 0.f, m_lampFold = 0.f;
    bool m_lampSample = false;

    Shader m_shadowShader;
    Shader m_prepassShader;
    Shader m_surfaceShader;
    Shader m_temporalShader;
    GLuint m_whiteTexture = 0;
    GLuint m_noisePlane = 0, m_noiseVolume = 0;
    GLuint m_flatNormalTexture = 0;

    FullscreenTriangle m_fullscreen;
    Atmosphere m_atmosphere;
    PostChain m_post;
    water::Optics m_water;

    std::array<SpotLight, kMaxLights> m_lights;
    LightEnv m_lightEnv;
    ProbeGrid m_probes;              // 8x4x8 L1 SH irradiance probes (v2 6.3)
    Gtao m_gtao;                     // half-res GTAO (v2 10) applied before the fog composite
    Ssr m_ssr;                       // screen-space reflections on wet metal/glass (v2 10)
    Camera m_camera;
    RenderParams m_params;

    // temporal state
    glm::mat4 m_viewProj{1.0f};            // jittered
    glm::mat4 m_invViewProj{1.0f};
    glm::mat4 m_viewProjNoJitter{1.0f};
    glm::mat4 m_prevViewProjNoJitter{1.0f};
    int m_historyIndex = 0;                // history[m_historyIndex] holds the last resolved frame
    bool m_historyValid = false;
    int m_frameIndex = 0;
    int m_stillSamples = 0;
};
