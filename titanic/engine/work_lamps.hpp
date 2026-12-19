#pragma once

#include "engine/math.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace work_lamps {
// Minimal rotation taking straight down onto the unit aim vector. Keep
// the hot side of the bar on the same physical arm through a vertical
// pass. World-up cross aim would swap the key and fill at the pole.
// An upside-down cut (outside the working hemisphere) needs its own seed.
inline glm::vec3 floodAxis(glm::vec3 d) {
    if(d.y>.9999f) return glm::normalize(glm::cross(glm::vec3(0,0,1),d));
    return glm::normalize(glm::vec3(-1,0,0)+(d+glm::vec3(0,-1,0))*(d.x/(1.f-d.y)));
}

// The same depth readback drives the range display and the folding arms.
// Return metres along the lens axis. Zero means the ray reached open water.
inline float metres(float depth,float nearZ,float farZ) {
    if (!std::isfinite(depth) || depth>=.9999995f || depth<0.f) return 0.f;
    return 2.f*nearZ*farZ / (farZ+nearZ-(depth*2.f-1.f)*(farZ-nearZ));
}

using DepthPatch = std::array<float,9>;
inline float median(DepthPatch samples,float nearZ,float farZ) {
    for (auto& d:samples) if (!std::isfinite(d)) d=1.f;
    std::nth_element(samples.begin(),samples.begin()+4,samples.end());
    return metres(samples[4],nearZ,farZ);
}

// A narrow wire or a speck of debris crossing the reticle must not cause
// a sudden change of lighting. Fold faster than we extend, and stop moving
// once we are close to the target, so a stationary light can reuse its map.
inline float target(float range) {
    if (!(range>0.f)) return 0.f;
    float t=std::clamp((range-.45f)/1.41f,0.f,1.f);
    return 1.f-t*t*(3.f-2.f*t);
}

inline float follow(float fold,float range,float dt) {
    const float wanted=target(range);
    const float response=(wanted>fold)?.115f:.29f;
    const float next=fold+(wanted-fold)*(1.f-std::exp(-std::max(dt,0.f)/response));
    return std::abs(wanted-next)<.0005f ? wanted : next;
}

inline float extend(float arm,float fold) {
    // Manual inboard position is an upper bound even in macro mode.
    return arm-std::max(0.f,arm-.145f)*fold;
}
}  // namespace work_lamps
