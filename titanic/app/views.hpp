#pragma once
#include "engine/math.hpp"

// A camera preset (number keys in the interactive build, --capture --view N).
struct ViewPose {
    glm::vec3 position{0.0f};
    float yawDeg = 180.0f;
    float pitchDeg = 0.0f;
    float lightSeparation = 0.85f;   // lateral lamp offset from the lens (m)
    const char* name = "";
};

ViewPose fixedView(int index);

// Scripted camera path for --record: u in [0,1] over the clip.
ViewPose recordPathPose(float u);

// Three independent inspection shots, parameterised over [0,1].
// Interactive playback and lossless frame export follow the same paths.
constexpr int kSurveyShots = 3;
constexpr int kSurveySeconds = 8;
ViewPose bowTourPose(int shot, float u);
