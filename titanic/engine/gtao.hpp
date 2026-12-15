#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"

// Half-resolution GTAO (ground-truth-ish ambient occlusion) reconstructed from the scene
// depth buffer only - no G-buffer needed. World-space normals come from the derivatives
// of the reconstructed position; the horizon search runs in 8 rotated slices with
// per-pixel / per-frame jitter, and the full-resolution apply pass does a depth-aware
// bilateral upsample and multiplies the HDR scene (use it before the fog composite so
// the AO is part of the lit image).
//
// Usage (renderer):
//   init/resize/shutdown/reloadShaders like the other passes
//   after opaquePass():
//       m_gtao.render(m_sceneDepth, m_invViewProj, m_camera.position, m_camera.forward(),
//                     m_camera.right(), m_camera.fovY, m_width, m_height, m_frameIndex);
//       sceneForFog = m_gtao.outputTexture();   // apply() already wrote scene * AO there
//       m_gtao.apply(m_sceneColor, m_sceneDepth, m_width, m_height, params.aoStrength);
//   m_atmosphere.composite(..., sceneForFog, ...)
class Gtao {
public:
    bool init(int width, int height);
    void resize(int width, int height);
    void shutdown();
    void reloadShaders();
    bool ready() const { return m_ready; }

    // Half-res AO from the full-res scene depth. invViewProj must match the depth buffer
    // (i.e. the jittered matrix used for the opaque pass).
    void render(GLuint depthTexture, const glm::mat4& invViewProj, const glm::vec3& cameraPos,
                const glm::vec3& cameraForward, const glm::vec3& cameraRight, float fovY,
                int width, int height, int frameIndex, float radius = 0.75f,
                float intensity = 1.0f);

    // dst = scene * mix(1, ao, strength), depth-aware bilateral upsample from half res.
    void apply(GLuint sceneTexture, GLuint depthTexture, int width, int height, float strength);

    GLuint aoTexture() const { return m_ao; }
    GLuint outputTexture() const { return m_output; }

private:
    void createTargets(int width, int height);
    void destroyTargets();

    int m_width = 0, m_height = 0;
    int m_halfWidth = 0, m_halfHeight = 0;
    GLuint m_ao = 0;
    Framebuffer m_aoFbo;
    GLuint m_output = 0;
    Framebuffer m_outputFbo;

    Shader m_aoShader;
    Shader m_applyShader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;
};