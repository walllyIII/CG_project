#pragma once
#include "scene/mesh_data.hpp"
#include "scene/rift.hpp"
#include "scene/deck_remains.hpp"
#include <cmath>
#include <algorithm>

namespace hull {
// Procedural bow section of RMS Titanic (the forward 140 m of the wreck):
//   * forecastle (0-45 m aft of the stem), well deck (45-60 m), deck houses aft
//   * a plumb, slightly raked stem and - the thing that makes a liner's bow read as
//     a liner's bow - FLARE: the forecastle deck is far fuller than the waterline
//     below it, so the shell twists from a knife edge at the mud line to a broad,
//     overhanging deck edge.
// World axes: metres, Y up, bow faces -Z. Stem head at (0, 12, -6); the hull is
// buried to roughly y = 5 at the stem, so about 7 m of plating shows above the mud.
MeshData buildBow();

// ---------------------------------------------------------------------------
// Analytic description of the bow surface, shared by every builder (railings,
// anchors, rusticles, deck fittings) and by the collision code so they all sit on
// exactly the same hull. s = distance aft of the stem-head plane (world z = kZ0 + s).
// The starboard half is described; port is its mirror image.
// ---------------------------------------------------------------------------
namespace shape {
constexpr float kZ0 = -6.0f;             // world z of the stem head plane
constexpr float kLength = 151.0f;        // stem head -> aft end of the piece (world z = +145)

// ---------------------------------------------------------------------------
// Deck layer table (v2 spec, section 4/5). The bow section is built from these
// levels: every builder (superstructure, deck gear, break, railings, collision)
// reads them from here so the whole wreck stays consistent.
// ---------------------------------------------------------------------------
constexpr float kForecastleEndS = 34.0f;   // forecastle deck  s 0..34   (z -6..+28)
constexpr float kSuperstructureS0 = 61.0f; // superstructure   s 61..151 (z +55..+145)
constexpr float kBreakS = 149.0f;          // torn break starts here (z +143)
constexpr float kWellDrop = 2.40f;         // well deck sits this far below the forecastle deck
constexpr float kWellBulwark = 1.05f;      // solid bulwark around the well deck
constexpr float kCDeckY = 14.00f;          // C deck line (superstructure, lowest tier)
constexpr float kBDeckY = 17.00f;          // B deck line (balcony windows)
constexpr float kPromenadeDeckY = 19.80f;  // A deck / enclosed promenade floor
constexpr float kBoatDeckY = 21.00f;       // boat deck (v2 spec ~ +21 m)
constexpr float kPromenadeBandLo = 17.55f; // A-deck window band, bottom / top
constexpr float kPromenadeBandHi = 19.45f;
constexpr float kBoatBulwark = 1.20f;      // boat-deck bulwark height (railing stands on it)
constexpr float kFunnelS[3] = {76.0f, 101.0f, 126.0f};   // funnel openings (world z 70/95/120)
constexpr float kFunnelHalfX = 3.70f;      // ellipse 7.4 x 4.9 m
constexpr float kFunnelHalfZ = 2.45f;
constexpr float kDavitS[6] = {66.0f, 78.0f, 90.0f, 102.0f, 114.0f, 126.0f};   // 6 Welin davit pairs kept
constexpr float kMaxHalfBeam = 14.1f;    // 28.2 m (92 ft 6 in) beam
constexpr float kDeckRefY = 12.2f;       // height at which the "deck" plan curve applies
constexpr float kWaterlineY = 1.0f;      // design waterline (buried deep in the mud)
constexpr float kStemHeadY = 12.0f;
// Titanic's stem is a straight, almost plumb bar: it rakes only ~2.6 m over the
// 30 m from the stem head down to the forefoot (~5 degrees).
constexpr float kStemRake = 2.6f;
constexpr float kStemHeight = 30.0f;
constexpr float kShellBottomY = -2.5f;   // the shell mesh stops here (always below the mud)
constexpr float kDeckCamber = 0.22f;

// Shell plating layout shared by the hull shader (seams, rivets, portholes) and the
// rusticle generator, so geometry and shading always line up.
constexpr float kStrakeHeight = 1.83f;   // 6 ft strakes, counted down from the sheer line
constexpr float kPlateLength = 9.14f;    // 30 ft plates
constexpr int kPortholeRows = 3;
constexpr float kPortholeRowDrop[kPortholeRows] = {2.75f, 5.45f, 8.15f};  // below the sheer
constexpr float kPortholeRowStart[kPortholeRows] = {15.0f, 9.0f, 21.0f};  // first porthole (s)
constexpr float kPortholeRowEnd[kPortholeRows] = {43.0f, 138.0f, 138.0f};
constexpr float kPortholePitch = 2.44f;  // along the ship
constexpr float kPortholeRadius = 0.23f;

// Hawse pipes of the two bower anchors: station and drop below the sheer line.
constexpr float kHawseS = 8.6f;
constexpr float kHawseDrop = 2.35f;

// No. 1 cargo hatch on the forecastle. Its cover was blown off when the bow struck
// the bottom, so it is an open trunk into the hull (the deck mesh has a hole here).
constexpr float kHatchS0 = 29.0f;
constexpr float kHatchS1 = 33.4f;
constexpr float kHatchHalf = 2.3f;
// Port forecastle rail: the section between these stations fell to the sea bed
// (first seen missing by the 2024 expedition).
constexpr float kRailGapS0 = 5.18f;
constexpr float kRailGapS1 = 9.74f;
constexpr int kDeckRows = 21;            // deck grid rows; rows 6..14 span the hatch width
constexpr int kDeckInnerRow0 = 6;
constexpr int kDeckInnerRow1 = 14;

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float smoothstep(float a, float b, float x) {
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Station of the stem bar's leading edge at height y (0 at the stem head).
inline float stemS(float y) { return kStemRake * clamp01((kStemHeadY - y) / kStemHeight); }
// Stem leading edge, parametric t = 0 (head) .. 1 (forefoot).
inline float stemY(float t) { return kStemHeadY - kStemHeight * t; }
inline float stemZ(float t) { return kZ0 + kStemRake * t; }

// Plan curves, as a function of the distance aft of the stem at that height.
// Deck level: a full, rounded-gothic outline (entrance half angle ~30 degrees).
inline float deckHalf(float t) { return t <= 0.0f ? 0.0f : kMaxHalfBeam * (1.0f - std::exp(-t / 24.0f)); }
// Waterline: a fine, slightly hollow entrance (half angle ~10 degrees), full by ~90 m.
inline float waterHalf(float t) {
    return t <= 0.0f ? 0.0f : kMaxHalfBeam * std::pow(1.0f - std::exp(-t / 34.0f), 1.6f);
}

// Sheer line = top edge of the side plating along the forecastle (stem head ~11.9 m,
// slight rise aft). The forecastle of the Olympic class had NO solid bulwark: the deck
// runs out to a low gunwale bar and the open railing stands on it.
inline float fcTop(float s) { return 11.95f - 0.0140f * s; }
inline float fcDeck(float s) { return fcTop(s) - 0.22f; }

// Well deck / aft hull: the deck floor sits 2.4 m below the forecastle deck at the
// break, and the side plating rises a real 1.05 m bulwark around it.
inline float wellFloor(float s) {
    return fcDeck(kForecastleEndS) - kWellDrop + 0.0025f * std::max(0.0f, s - kForecastleEndS);
}
inline float wellTop(float s) { return wellFloor(s) + kWellBulwark; }

// Top edge of the side plating at a station: forecastle gunwale forward, well-deck
// bulwark aft. This is what the shell mesh ends on.
inline float shellTop(float s) { return s < kForecastleEndS ? fcTop(s) : wellTop(s); }

// Keel line (fully buried; only used to close the section below the waterline).
inline float keelY(float s) {
    return -18.0f + 15.0f * (1.0f - std::exp(-std::max(0.0f, s - kStemRake) / 16.0f));
}

// Half breadth (starboard, metres) of the hull side at station s and world height y.
inline float halfWidthAt(float s, float y) {
    const float t = s - stemS(y);
    if (t <= 0.0f) return 0.0f;
    const float bw = waterHalf(t);
    if (y >= kWaterlineY) {
        const float v = clamp01((y - kWaterlineY) / (kDeckRefY - kWaterlineY));
        const float flare = v * (0.45f + 0.55f * v);      // concave sections: most flare near the deck
        return bw + (deckHalf(t) - bw) * flare;
    }
    // Below the waterline: V sections at the bow, U sections amidships.
    const float ky = keelY(s);
    const float u = clamp01((y - ky) / std::max(0.5f, kWaterlineY - ky));
    const float full = std::pow(clamp01(s / 110.0f), 0.8f);
    const float inv = 1.0f - u;
    return bw * lerpf(u, 1.0f - inv * inv * inv, full);
}

// Superstructure plan widths (starboard half, metres). The tiers step inboard as they
// rise, the boat deck overhangs the A-deck wall slightly so its edge catches the light.
inline float wellDeckHalf(float s) { return std::max(2.0f, halfWidthAt(s, wellTop(s))); }
inline float superHalf(float s) { return std::max(2.0f, wellDeckHalf(s) - 1.15f); }
inline float aDeckHalf(float s) { return std::max(2.0f, superHalf(s) - 0.55f); }
inline float boatDeckHalf(float s) { return std::max(2.0f, aDeckHalf(s) + 0.15f); }

// Point on the starboard shell.
inline glm::vec3 surfacePoint(float s, float y) { return glm::vec3(halfWidthAt(s, y), y, kZ0 + s); }

// Outward surface normal of the starboard shell at (station s, height y).
inline glm::vec3 surfaceNormal(float s, float y) {
    const float e = 0.08f;
    const float wy = halfWidthAt(s, y + e) - halfWidthAt(s, y - e);
    const float ws = halfWidthAt(s + e, y) - halfWidthAt(s - e, y);
    const glm::vec3 n(2.0f * e, -wy, -ws);
    const float len = glm::length(n);
    return len > 1e-6f ? n / len : glm::vec3(1.0f, 0.0f, 0.0f);
}

// Forecastle deck: half breadth of the planked area and the deck surface height
// (cambered) at station s, athwartship position x.
inline float gunwaleThick(float s, float y) { return std::min(0.16f, 0.35f * halfWidthAt(s, y)); }
inline float deckEdgeHalf(float s) {
    const float y = fcDeck(s);
    return std::max(0.01f, halfWidthAt(s, y) - gunwaleThick(s, y));
}
inline float deckYAt(float s, float x) {
    const float u = clamp01(std::abs(x) / deckEdgeHalf(s));
    return fcDeck(s) + kDeckCamber * (1.0f - u * u);
}

// Height of the highest solid surface (deck, bulwark, deck house) at station s and
// athwartship position x. Used for collision and to keep Argus clear of the wreck.
inline float solidTop(float s, float x) {
    const float ax = std::abs(x);
    if (s < kForecastleEndS) return fcTop(s) + 0.10f;       // forecastle deck
    const float side = wellDeckHalf(s);
    if (s < kSuperstructureS0) return ax > side - 0.5f ? wellTop(s) + 0.10f : wellFloor(s) + 0.25f;  // well deck
    if (ax>superHalf(s)) return wellTop(s)+.10f;
    const float z=s+kZ0;
    if (ax>superHalf(s)-.15f) return rift::height(kCDeckY,x,z);
    if (ax>boatDeckHalf(s)) return rift::height(kBDeckY,x,z);
    const float u=ax/boatDeckHalf(s);
    const float roof=kBoatDeckY+kDeckCamber*(1.f-u*u);
    return std::max(rift::height(roof,x,z),deck_remains::top(x,z));
}

// Is the world-space point inside the wreck (inflated by `margin` metres)?
inline bool insideSolid(const glm::vec3& p, float margin) {
    const float s = p.z - kZ0;
    if (s < -margin || s > kLength + margin) return false;
    const float sc = std::max(0.02f, std::min(kLength, s));
    // Dilation includes the shoulder of the upper tiers, not just the keel.
    const float probe=std::copysign(std::max(0.f,std::abs(p.x)-margin),p.x);
    const float y=solidTop(sc,p.x);
    const float top=margin>0.f?std::max(y,solidTop(sc,probe)):y;
    if (p.y > top + margin) return false;
    return std::abs(p.x) < halfWidthAt(sc, std::min(p.y, top)) + margin;
}
} // namespace shape
} // namespace hull
