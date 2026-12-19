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

// The cut end of the bow, a continuous orbit from outside the debris.
constexpr int kFractureShot = 8;
constexpr int kFractureSeconds = 12;
ViewPose fractureTourPose(float u);

// ROV stand-off survey. The camera follows a closed arc at a measured
// slant range from the stem head. The light vehicle stays over the wreck.
constexpr int kStandOffShot = 27;
constexpr int kStandOffSeconds = 20;
inline constexpr glm::vec3 kStandOffLamp{10.f,23.f,-4.f};
inline constexpr glm::vec3 kStandOffAim{5.f,9.f,5.f};
ViewPose standOffPose(float u);

// The starboard survey travels from the collapsed windows into B-64.
constexpr int kPromenadeShot = 10;
constexpr int kPromenadeSeconds = 24;
ViewPose promenadeTourPose(float u);

// This number still selects the fixed boat deck for a single capture.
constexpr int kRiftShot = 11;
constexpr int kRiftSeconds = 36;
ViewPose riftTourPose(float u);

// Follow the torn side forward to the breach, finishing on the recovery dish.
constexpr int kRelicShot = 28;
constexpr int kRelicSeconds = 36;
ViewPose relicTourPose(float u);

// Descend past the folded bridge into the hold through No. 3.
constexpr int kKeelShot = 29;
constexpr int kKeelSeconds = 44;
ViewPose keelTourPose(float u);
constexpr bool rovOnly(int shot) { return shot==kStandOffShot || shot==kRelicShot || shot==kKeelShot; }

// Five interior inspection shots, sharing their numbers with fixed views.
// These are cuts between rooms, separate from the continuous recovery route.
constexpr int kCabinFirst = 21;
constexpr int kCabinLast = 25;
constexpr int kCabinSeconds = 6;
constexpr bool isCabinShot(int shot) { return shot>=kCabinFirst && shot<=kCabinLast; }
constexpr int nextTourShot(int shot) {
    if (shot==kFractureShot || rovOnly(shot) || shot==kPromenadeShot || shot==kRiftShot) return shot;
    return isCabinShot(shot) ? (shot==kCabinLast?kCabinFirst:shot+1) : shot%kSurveyShots+1;
}
ViewPose cabinTourPose(int shot, float u);

// Interactive tours, the benchmark and the recorder all follow the same rail.
int tourSeconds(int shot);
ViewPose tourPose(int shot, float u);
