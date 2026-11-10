#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include "engine/shader.hpp"

#include <vector>

// Everything the on-screen display needs. Plain documentary ROV overlay:
// white mono text with drop shadow + the red 10 cm laser scale dots.
struct OsdData {
    float depthMeters = 3798.6f;
    float headingDeg = 181.0f;
    float altitudeMeters = 4.5f;
    float pitchDeg = 0.0f;
    float rollDeg = 0.0f;
    int lightsOn = 2;
    float lightPercent = 85.0f;
    int thrustPercent = 0;
    float secondsOfDayUtc = 4.0f * 3600.0f + 17.0f * 60.0f + 33.0f;
    bool depthHold = false;
    bool headingHold = false;
    float speedMetersPerSecond = 0.0f;
    // Laser scale bars: 10 cm separation projected on the surface at screen centre.
    bool laserOn = true;
    float laserDistanceMeters = 4.0f;
    glm::vec3 cameraPosition{0.0f};
    glm::vec3 cameraForward{0.0f, 0.0f, 1.0f};
    glm::vec3 cameraRight{1.0f, 0.0f, 0.0f};
    // Screen size the OSD is drawn at (pixels).
    int screenWidth = 2560;
    int screenHeight = 1440;
    float timeSeconds = 0.0f;
};

// Documentary ROV overlay renderer.
//   * stb_easy_font monospace text (vendored bitmap font), flat-colour quads with a
//     1-2 px scaled black drop shadow; no textures for text, no UI chrome.
//   * Two saturated red laser dots sitting 10 cm apart in world space on the surface
//     ahead (sized/separated through the 55 deg camera projection), drawn with a small
//     additive-style halo.
// All geometry is CPU-built per frame into one interleaved VBO (pixels, top-left
// origin) and drawn with shaders/osd.vert + osd.frag in two draws: text, then lasers.
// Must be called between Renderer::beginOverlay() / endOverlay().
class Osd {
public:
    bool init();
    void shutdown();
    void render(const OsdData& data);

private:
    // 8 floats per vertex: x, y (pixels) | r, g, b, a | u, v
    void emitVertex(float x, float y, const glm::vec4& color, float u, float v);
    void emitQuad(float x0, float y0, float x1, float y1, const glm::vec4& color);
    void emitText(float x, float y, const char* text, const glm::vec4& color, int fontScale);
    void emitLaserDots(const OsdData& data, int fontScale);
    void buildLayout(const OsdData& data);
    void submit(const OsdData& data);
    bool createGlowTexture();

    Shader m_shader;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    GLuint m_glowTexture = 0;

    std::vector<float> m_vertices;          // interleaved vertices being built
    std::vector<unsigned char> m_stbScratch; // stb_easy_font quad output
    std::vector<char> m_textScratch;         // mutable copy of the string for stb
    size_t m_textVertexFloats = 0;           // split point between text and laser draws
};
