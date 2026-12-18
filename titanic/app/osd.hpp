#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include "engine/shader.hpp"

#include <vector>
#include <array>
#include <string>

// Everything the on-screen display needs.
struct OsdData {
    float depthMeters = 3798.6f;
    float headingDeg = 181.0f;
    float altitudeMeters = 4.5f;
    float pitchDeg = 0.0f;
    float rangeMeters = 0.0f;          // to the surface under the frame centre, 0 = open water
    bool lampsOn = true;
    int lampPercent = 100;      // dimmer setting
    bool argusOn = true;
    double secondsOfDayUtc = 0.0;
    bool depthHold = false;
    float speedMetersPerSecond = 0.0f;
    float gear = 1.0f;
    bool reticle = true;
    const char* hint = nullptr;        // optional bottom-left line (e.g. "F2 CONTROLS")
    int screenWidth = 2560;
    int screenHeight = 1440;

    // --- ADS helmet HUD (v2 7.3) ---
    bool adsHud = false;            // first-person HUD is on (ROV survey overlay otherwise)
    bool walking = false;           // WALK / SWIM annunciator
    float oxygen = 1.0f;            // 0..1 remaining life support
    float battery = 1.0f;           // 0..1
    bool diveEnded=false;
    float reserve=-1.f;
    bool lowOxygen = false;         // < 8 min: red strobe
    bool lowBattery = false;        // < 20%: amber warning + lamps dim/yellow
    const char* taskLine = nullptr; // one short objective line
    float taskProgress = 0.0f;      // 0..1 (artifacts recovered / total)
    float scanProgress = 0.0f;      // Q sonar pulse age 0..1 (0 = idle)
    float breathePhase = 0.0f;      // 0..1, drives the visor fog pulse
    bool guidedDemo=false;
    int caseSteps=0;
    bool caseActive=false, logVisible=false, combination=false, rejected=false;
    std::string inputDigits;
    const char* tapeHint=nullptr;
    std::array<std::string,5> evidence;
    const char* action=nullptr;
    const char* news=nullptr;
    float exposureProgress=-1.f;
    const char* waypoint=nullptr;
    glm::vec2 projected{0}; // unjittered screen coordinates, down positive
    float headingError=0.f;
    float range=0, rise=0;
    bool pointing=false;
    bool freecam = false;           // F8 development camera
};

// Documentary ROV video overlay: the character generator of a survey recording.
// White bitmap text (stb_easy_font) with a hard drop shadow, drawn straight into the
// final LDR target so it is part of screenshots and recordings. No chrome.
// Must be called between Renderer::beginOverlay() / endOverlay().
class Osd {
public:
    bool init();
    void shutdown();
    void render(const OsdData& data);

private:
    // 8 floats per vertex: x, y (pixels, top-left origin) | r, g, b, a | u, v
    void emitVertex(float x, float y, const glm::vec4& color);
    void emitQuad(float x0, float y0, float x1, float y1, const glm::vec4& color);
    void emitLine(float x0, float y0, float x1, float y1, float thickness, const glm::vec4& color);
    void emitText(float x, float y, const char* text, const glm::vec4& color, int fontScale);
    void buildLayout(const OsdData& data);
    void buildAdsHud(const OsdData& data, int fontScale, int linePitch);

    Shader m_shader;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;
    std::vector<float> m_vertices;
    std::vector<unsigned char> m_stbScratch;
    std::vector<char> m_textScratch;
};
