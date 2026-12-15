#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include "engine/shader.hpp"
#include "engine/framebuffer.hpp"
#include "engine/fullscreen.hpp"

// Screen-space reflections (W6). Two passes:
//   0. half resolution: reconstruct world position from the scene depth, read the world
//      normal + roughness from the opaque-pass G-buffer, ray-march the reflected view ray
//      through the depth buffer and colour the hit from the resolved HDR scene;
//   1. full resolution: depth-aware bilateral upsample of the reflections and add them to
//      the scene (the probe GI already supplies the ambient on a miss, so misses add
//      nothing - exactly the "fallback to probes" behaviour without a second lookup).
//
// Wetness mask: roughness < ssrMaxRoughness, downward-facing surfaces excluded (sediment
// underside), Fresnel-weighted so grazing angles reflect most - wet steel, porthole glass
// and brass read as wet without making dry rock mirror-like.
class Ssr {
public:
    bool init(int width, int height);
    void resize(int width, int height);
    void shutdown();
    void reloadShaders();
    bool ready() const { return m_ready; }

    // gbuffer: RGBA16F, rgb = world normal * 0.5 + 0.5, a = roughness (opaque-pass MRT).
    // viewProj/invViewProj: the jittered matrices that produced sceneDepth/sceneColor.
    void render(GLuint sceneColor, GLuint sceneDepth, GLuint gbuffer, const glm::mat4& invViewProj,
                const glm::mat4& viewProj, const glm::vec3& cameraPos, const glm::vec3& cameraForward,
                int width, int height, int frameIndex, float maxRoughness = 0.35f,
                float strength = 0.8f);

    GLuint outputTexture() const { return m_output; }
    // Half-res reflection buffer (rgb premultiplied by weight, alpha = weight). Debug only.
    GLuint reflectionTexture() const { return m_reflection; }

private:
    void createTargets(int width, int height);
    void destroyTargets();

    int m_width = 0, m_height = 0;
    int m_halfWidth = 0, m_halfHeight = 0;
    GLuint m_reflection = 0;             // half-res: rgb = reflected colour * weight, a = weight
    Framebuffer m_reflectionFbo;
    GLuint m_output = 0;                 // full-res: scene + reflections
    Framebuffer m_outputFbo;

    Shader m_shader;
    FullscreenTriangle m_fullscreen;
    bool m_ready = false;
};