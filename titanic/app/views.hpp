#pragma once
#include "engine/math.hpp"

// One of the four fixed demo camera poses (also used for --capture --view N).
struct ViewPose {
    glm::vec3 position{0.0f};
    float yawDeg = 180.0f;
    float pitchDeg = 0.0f;
    float lightSeparation = 0.45f;
    const char* name = "";
};

ViewPose fixedView(int index);

// Scripted camera path for --record: u in [0,1] over --seconds, timeSeconds wall time.
ViewPose recordPathPose(float u, float timeSeconds);
