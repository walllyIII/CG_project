#pragma once
#include "engine/math.hpp"

// One of the four fixed demo camera poses (also used for --capture --view N).
struct ViewPose {
    glm::vec3 position{0.0f};
    float yawDeg = 180.0f;
    float pitchDeg = 0.0f;
    float lightSeparation = 0.45f;
    // Optional per-view exposure compensation in EV (0 = teaser calibration).
    // The App may apply this to RenderParams::exposureEV when a view is selected;
    // far views need more gain than the lit close-ups.
    float exposureEV = 0.0f;
    const char* name = "";
};

ViewPose fixedView(int index);

// Scripted camera path for --record: u in [0,1] over --seconds, timeSeconds wall time.
ViewPose recordPathPose(float u, float timeSeconds);
