#pragma once
#include "engine/math.hpp"

// A camera preset (number keys in the interactive build, --capture --view N).
struct ViewPose {
    glm::vec3 position{0.0f};
    float yawDeg = 180.0f;
    float pitchDeg = 0.0f;
    float lightSeparation = 0.16f;   // lateral lamp offset from the lens (m)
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

// Four interior inspection shots, sharing their numbers with fixed views.
// These are cuts between rooms, separate from the continuous recovery route.
constexpr int kCabinFirst = 21;
constexpr int kCabinLast = 24;
constexpr int kCabinSeconds = 6;
constexpr bool isCabinShot(int shot) { return shot>=kCabinFirst && shot<=kCabinLast; }
constexpr int nextTourShot(int shot) {
    return isCabinShot(shot) ? (shot==kCabinLast?kCabinFirst:shot+1) : shot%kSurveyShots+1;
}
ViewPose cabinTourPose(int shot, float u);
