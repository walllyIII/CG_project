#pragma once
#include "scene/mesh_data.hpp"
#include <cmath>
#include <algorithm>

namespace hull {
// Procedural bow section of RMS Titanic, deck houses included:
//   * 14 station sections lofted from stem to break (s = 0 .. 140 m, +Z aft)
//   * raked stem, forecastle deck (0-45 m), well deck (45-60 m, -3 m),
//     bridge/superstructure blocks aft of 60 m
// World axes: metres, Y up, bow faces -Z (north). Stem head top at ~(0, 12, -6),
// forefoot buried to y ~ -18 at z ~ 0. Railing gap on the starboard (+X) side.
MeshData buildBow();

// ---------------------------------------------------------------------------
// Analytic description of the bow surface.  Shared by the railing and anchor
// builders so they sit exactly on the hull.  s = distance aft of the stem-head
// plane, world z = kZ0 + s.  Starboard half is described; port is mirrored.
// ---------------------------------------------------------------------------
namespace shape {
constexpr float kZ0 = -6.0f;             // world z of the stem head plane
constexpr float kLength = 140.0f;        // stem head -> break (aft end of the piece)
constexpr float kMaxHalfBeam = 14.1f;    // 28.2 m max beam
constexpr float kSectionTopRef = 12.2f;  // common top reference for the section profile
constexpr float kStemHeadY = 12.0f;
constexpr float kForefootY = -18.0f;
constexpr float kForefootZ = 6.0f;       // world z of the forefoot

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float smoothstep(float a, float b, float x) {
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Plan shape of the bow: half breadth at the top reference height.
inline float btopRef(float s) { return kMaxHalfBeam * (1.0f - std::exp(-s / 38.0f)); }

// Forecastle: bulwark top edge (stem head ~11.9 m, slight sheer rise aft) and deck.
inline float fcTop(float s) { return 11.90f + 0.0060f * s; }
inline float fcDeck(float s) { return fcTop(s) - 1.65f; }

// Well deck / aft hull: top edge of the side plating, and the well deck floor.
inline float wellTop(float s) {
    float t = smoothstep(45.0f, 60.0f, s);
    return 8.75f + 0.06f * t + 0.0020f * std::max(0.0f, s - 60.0f);
}
inline float wellFloor(float s) { return wellTop(s) - 1.00f; }

// Keel line aft of the forefoot (fully buried under the seabed).
inline float keelY(float s) { return -18.0f + 15.0f * (1.0f - std::exp(-(s - 12.0f) / 16.0f)); }

// Raked stem leading edge, parametric t = 0 (head) .. 1 (forefoot).
// A subtle forward bulge gives the clipper-bow curve; slopes forward going up.
inline float stemY(float t) { return kStemHeadY - 30.0f * t; }
inline float stemZ(float t) { return kZ0 + 12.0f * t - 0.55f * std::sin(3.14159265358979f * t); }

// Height of the stem leading edge at station s (only meaningful for s < 12).
inline float sectionBottom(float s) {
    if (s >= 12.0f) return keelY(s);
    float z = kZ0 + s;
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 30; ++i) {
        float mid = 0.5f * (lo + hi);
        if (stemZ(mid) < z) lo = mid; else hi = mid;
    }
    return stemY(0.5f * (lo + hi));
}

// Section fullness: 0 = fine V bow, 1 = full mid-body.
inline float fullness(float s) { return std::pow(clamp01(s / 110.0f), 0.8f); }

inline void sectionControls(float s, float& c1x, float& c1y, float& c2x, float& c2y) {
    float f = fullness(s);
    c1x = 0.10f + 0.30f * f;
    c1y = 0.30f - 0.05f * f;
    c2x = 0.88f + 0.11f * f;
    c2y = 0.58f - 0.10f * f;
}

// 1-D cubic Bezier with endpoints 0 and 1.
inline float bez1(float t, float p1, float p2) {
    float mt = 1.0f - t;
    return 3.0f * mt * mt * t * p1 + 3.0f * mt * t * t * p2 + t * t * t;
}
inline float invBez1(float v, float p1, float p2) {
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 26; ++i) {
        float mid = 0.5f * (lo + hi);
        if (bez1(mid, p1, p2) < v) lo = mid; else hi = mid;
    }
    return 0.5f * (lo + hi);
}

// Half breadth (starboard, metres) of the hull side at world height y.
inline float halfWidthAt(float s, float y) {
    float yb = sectionBottom(s);
    float v = clamp01((y - yb) / (kSectionTopRef - yb));
    float c1x, c1y, c2x, c2y;
    sectionControls(s, c1x, c1y, c2x, c2y);
    float t = invBez1(v, c1y, c2y);
    return btopRef(s) * bez1(t, c1x, c2x);
}

// Outward surface normal of the starboard shell at (station s, height y).
inline glm::vec3 surfaceNormal(float s, float y) {
    const float e = 0.08f;
    float w0 = halfWidthAt(s, y);
    float wy = halfWidthAt(s, y + e) - halfWidthAt(s, y - e);
    float ws = halfWidthAt(s + e, y) - halfWidthAt(s - e, y);
    glm::vec3 n(2.0f * e, -wy, -ws);
    float len = glm::length(n);
    return len > 1e-6f ? n / len : glm::vec3(1.0f, 0.0f, 0.0f);
}

// Point on the starboard shell.
inline glm::vec3 surfacePoint(float s, float y) {
    return glm::vec3(halfWidthAt(s, y), y, kZ0 + s);
}
} // namespace shape
} // namespace hull
