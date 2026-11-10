#pragma once
#include "engine/math.hpp"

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

class Osd {
public:
    bool init();
    void shutdown();
    // Must be called between Renderer::beginOverlay() / endOverlay().
    void render(const OsdData& data);
};
