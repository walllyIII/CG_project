#pragma once
#include "engine/render_types.hpp"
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

class Renderer {
public:
    bool init(int width, int height);
    void shutdown();
    void resize(int width, int height);
    void reloadShaders();

    void render(const FrameInput& frame, const Scene& scene, const RenderParams& params);

    // Overlay drawing (OSD, laser dots, ImGui) happens directly in the final LDR target.
    void beginOverlay();
    void endOverlay();

    void blitToScreen(int windowWidth, int windowHeight);
    // Reads final LDR RGBA8 target, returns rows top-down.
    void captureRGBA8(std::vector<uint8_t>& pixels);
    float readCenterDepthMeters() const;

    int width() const { return m_width; }
    int height() const { return m_height; }
    float aspect() const { return m_height > 0 ? (float)m_width / (float)m_height : 1.0f; }
    GLuint finalTexture() const { return m_finalColor; }
    GLuint hdrTexture() const { return m_hdrBColor; }
    const std::array<SpotLight, 2>& lights() const { return m_lights; }
    const Camera& camera() const { return m_camera; }
    const RenderParams* params() const { return m_params; }

private:
    bool createTargets(int width, int height);
    void destroyTargets();
    void updateLights(const FrameInput& frame, const RenderParams& params);
    void shadowPass(const Scene& scene, const RenderParams& params);
    void opaquePass(const Scene& scene, const RenderParams& params);
    void bindSurfaceCommon(const Scene& scene, const RenderParams& params);
    void drawItem(const DrawItem& item, const Scene& scene, const RenderParams& params);
    void copyHdrToB(int width, int height);

    int m_width = 0, m_height = 0;

    // HDR scene targets: A = opaque, B = after fog composite + marine snow.
    GLuint m_hdrAColor = 0, m_hdrBColor = 0, m_sceneDepth = 0;
    Framebuffer m_hdrAFbo, m_hdrBFbo;
    GLuint m_finalColor = 0;
    Framebuffer m_finalFbo;

    // Shadow maps.
    std::array<GLuint, 2> m_shadowDepth{0, 0};
    std::array<Framebuffer, 2> m_shadowFbo;

    Shader m_shadowShader;
    Shader m_surfaceShader;
    Shader m_copyShader;
    Shader m_tonemapFallback;
    GLuint m_whiteTexture = 0;
    GLuint m_flatNormalTexture = 0;

    FullscreenTriangle m_fullscreen;
    Atmosphere m_atmosphere;
    PostChain m_post;

    std::array<SpotLight, 2> m_lights;
    Camera m_camera;
    const RenderParams* m_params = nullptr;

    std::string m_shaderErrors;
};
