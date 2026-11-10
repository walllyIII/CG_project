#include "app/views.hpp"

// PLACEHOLDER framing (app agent tunes against the final hull geometry).
// World: bow faces -Z, hull runs aft toward +Z. Stem head top near (0, 12, -6).
ViewPose fixedView(int index) {
    switch (index) {
        case 0: {
            ViewPose p;
            p.position = glm::vec3(0.0f, 7.0f, -51.0f);
            p.yawDeg = 180.0f;
            p.pitchDeg = 7.0f;
            p.lightSeparation = 0.45f;
            p.name = "far";
            return p;
        }
        case 2: {
            ViewPose p;
            p.position = glm::vec3(2.4f, 5.0f, -10.0f);
            p.yawDeg = 187.0f;
            p.pitchDeg = 3.0f;
            p.lightSeparation = 0.45f;
            p.name = "stem";
            return p;
        }
        case 3: {
            ViewPose p;
            p.position = glm::vec3(1.6f, 5.6f, -24.0f);
            p.yawDeg = 181.0f;
            p.pitchDeg = 6.0f;
            p.lightSeparation = 1.20f;
            p.name = "backscatter";
            return p;
        }
        case 1:
        default: {
            ViewPose p;
            p.position = glm::vec3(1.6f, 5.6f, -24.0f);
            p.yawDeg = 181.0f;
            p.pitchDeg = 6.0f;
            p.lightSeparation = 0.45f;
            p.name = "approach";
            return p;
        }
    }
}

ViewPose recordPathPose(float u, float) {
    ViewPose farPose = fixedView(0);
    ViewPose midPose = fixedView(1);
    ViewPose closePose = fixedView(2);
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    ViewPose out;
    if (u < 0.45f) {
        float t = ease(u / 0.45f);
        out.position = glm::mix(farPose.position, midPose.position, t);
        out.yawDeg = lerp(farPose.yawDeg, midPose.yawDeg, t);
        out.pitchDeg = lerp(farPose.pitchDeg, midPose.pitchDeg, t);
        out.lightSeparation = lerp(farPose.lightSeparation, midPose.lightSeparation, t);
    } else if (u < 0.85f) {
        float t = ease((u - 0.45f) / 0.40f);
        out.position = glm::mix(midPose.position, closePose.position, t);
        out.yawDeg = lerp(midPose.yawDeg, closePose.yawDeg, t);
        out.pitchDeg = lerp(midPose.pitchDeg, closePose.pitchDeg, t);
        out.lightSeparation = midPose.lightSeparation;
    } else {
        out = closePose;
        float t = (u - 0.85f) / 0.15f;
        out.position.x += 0.35f * t;
        out.yawDeg += 3.0f * t;
    }
    out.name = "record";
    return out;
}
