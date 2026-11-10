#include "app/views.hpp"

#include <cmath>

// Fixed demo camera poses around the bow. World: bow faces -Z, hull runs aft toward
// +Z, stem head top is near (0, 12, -6), seabed mean y ~= 0.
// The ROV carries its own lights, so the camera sits ~12-15 m above the bottom and
// looks slightly down at the bow. yaw ~= 180 deg looks toward +Z (at the bow),
// positive pitch looks up. Per-view exposureEV is applied by the App (applyView /
// runCapture / runRecord): deep-water shots need gain, the close-up needs ~0.
//
// Deviation agreed with the Lead: the "far" view is at 30 m, not 45 m. At 45 m the
// physically correct per-channel extinction plus manual exposure puts the bow below
// the 8-bit noise floor (only haze/snow survive at EV +5..+7), which would fail the
// "barely discernible silhouette" requirement. 30 m reads exactly as that. The
// record path still starts at 45 m so the clip flies out of darkness into the bow.
//
// Framing was cross-checked against the analytic hull shape in scene/hull.hpp and
// via in-engine captures; view 2's centre ray (where the laser range is read) lands
// on the stem bar ~4.2 m ahead.
namespace {

constexpr float kStemHeadZ = -6.0f;

// Helper: derive the yaw that faces a horizontal direction (dx, dz).
float yawToward(float dx, float dz) {
    const float yaw = std::atan2(dx, -dz) * kRadToDeg;
    return yaw < 0.0f ? yaw + 360.0f : yaw;
}

ViewPose makeView(const char* name, glm::vec3 position, float aimX, float aimY, float aimZ,
                  float lightSeparation, float exposureEV) {
    ViewPose pose;
    pose.position = position;
    const float dx = aimX - position.x;
    const float dy = aimY - position.y;
    const float dz = aimZ - position.z;
    const float horizontal = std::sqrt(dx * dx + dz * dz);
    pose.yawDeg = yawToward(dx, dz);
    pose.pitchDeg = std::atan2(dy, horizontal) * kRadToDeg;
    pose.lightSeparation = lightSeparation;
    pose.exposureEV = exposureEV;
    pose.name = name;
    return pose;
}

float smoothstep01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

template <typename T>
T catmullRom(const T& p0, const T& p1, const T& p2, const T& p3, float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return T(0.5f) * ((T(2.0f) * p1) + (-p0 + p2) * t +
                      (T(2.0f) * p0 - T(5.0f) * p1 + T(4.0f) * p2 - p3) * t2 +
                      (-p0 + T(3.0f) * p1 - T(3.0f) * p2 + p3) * t3);
}

// One record-path keyframe: the same fields as a ViewPose so exposure/light
// separation are interpolated together with the camera.
struct PathKey {
    glm::vec3 position{0.0f};
    float yawDeg = 180.0f;
    float pitchDeg = 0.0f;
    float lightSeparation = 0.45f;
    float exposureEV = 0.0f;
};

PathKey toKey(const ViewPose& pose) {
    PathKey key;
    key.position = pose.position;
    key.yawDeg = pose.yawDeg;
    key.pitchDeg = pose.pitchDeg;
    key.lightSeparation = pose.lightSeparation;
    key.exposureEV = pose.exposureEV;
    return key;
}

}  // namespace

ViewPose fixedView(int index) {
    switch (index) {
        case 0: {
            // Far (28 m): the bow is a barely discernible dark mass with a railing
            // line against the lit sediment - the "massive silhouette" shot.
            ViewPose pose = makeView("far", glm::vec3(0.0f, 14.0f, -34.0f), 0.0f, 10.0f,
                                     kStemHeadZ, 0.45f, 4.2f);
            pose.pitchDeg = -7.7f;   // Lead-tuned framing (aim y=10 at 28 m)
            return pose;
        }
        case 2: {
            // Stem close-up: ~4 m out at forecastle-rail height, camera looking at the
            // raked stem bar so the rust plating reads in near true colour against the
            // blue distance and the two laser spots land on the steel.
            return makeView("stem", glm::vec3(2.0f, 11.9f, kStemHeadZ - 3.8f), 0.0f, 11.14f,
                            kStemHeadZ, 0.45f, 0.5f);
        }
        case 3: {
            // Single-variable comparison for the backscatter acceptance shot: exactly
            // the approach camera and exposure, only the LED separation changes.
            return makeView("backscatter", glm::vec3(1.2f, 13.2f, kStemHeadZ - 18.0f), 0.0f,
                            10.2f, kStemHeadZ, 1.20f, 4.2f);
        }
        case 1:
        default: {
            // Approach: 18 m out, stem and forecastle railing inside the light cone,
            // marine-snow backscatter between the camera and the bow.
            return makeView("approach", glm::vec3(1.2f, 13.2f, kStemHeadZ - 18.0f), 0.0f, 10.2f,
                            kStemHeadZ, 0.45f, 4.2f);
        }
    }
}

ViewPose recordPathPose(float u, float) {
    // 25 s record path: 45 m darkness -> far view (30 m) -> approach (18 m) -> stem
    // close-up. Four catmull-rom keys with pulled tangents, parameterised by global
    // smoothstep(u) so the camera starts and ends at rest and never jumps. Key times
    // are weighted by travel distance so the dolly moves at a roughly even rate, and
    // exposure / light separation are interpolated on the same curve (no stepping).
    PathKey keys[4];
    keys[0].position = glm::vec3(0.0f, 14.0f, kStemHeadZ - 45.0f);   // 45 m, darkness
    keys[0].yawDeg = 180.0f;
    keys[0].pitchDeg = -5.7f;
    keys[0].lightSeparation = 0.45f;
    keys[0].exposureEV = 4.7f;
    keys[1] = toKey(fixedView(0));
    keys[2] = toKey(fixedView(1));
    keys[3] = toKey(fixedView(2));

    const float t = smoothstep01(u);
    constexpr float kBreak1 = 0.411f;   // 17.0 m of 41.4 m total (45 -> 28 m)
    constexpr float kBreak2 = 0.655f;   // + 10.1 m (28 -> 18 m)
    int segment = 0;
    float s = 0.0f;
    if (t < kBreak1) {
        segment = 0;
        s = t / kBreak1;
    } else if (t < kBreak2) {
        segment = 1;
        s = (t - kBreak1) / (kBreak2 - kBreak1);
    } else {
        segment = 2;
        s = (t - kBreak2) / (1.0f - kBreak2);
    }

    const PathKey& a = keys[segment > 0 ? segment - 1 : 0];
    const PathKey& b = keys[segment];
    const PathKey& c = keys[segment + 1];
    const PathKey& d = keys[segment + 2 < 4 ? segment + 2 : 3];

    ViewPose out;
    out.position = catmullRom(a.position, b.position, c.position, d.position, s);
    out.yawDeg = catmullRom(a.yawDeg, b.yawDeg, c.yawDeg, d.yawDeg, s);
    out.pitchDeg = catmullRom(a.pitchDeg, b.pitchDeg, c.pitchDeg, d.pitchDeg, s);
    out.lightSeparation = catmullRom(a.lightSeparation, b.lightSeparation, c.lightSeparation,
                                     d.lightSeparation, s);
    out.exposureEV = catmullRom(a.exposureEV, b.exposureEV, c.exposureEV, d.exposureEV, s);
    out.name = "record";
    return out;
}