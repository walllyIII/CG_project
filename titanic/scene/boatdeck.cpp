#include "scene/boatdeck.hpp"
#include "scene/rift.hpp"
#include "scene/deck_remains.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// Boat-deck details of the forward superstructure (v2 section 5.3-D/E).
//
// The boat-deck plate and the three holes in it are built by scene/superstructure.cpp.
// This builder only adds what sits on and around it:
//   * funnel openings: the torn, rolled-up edge plates sitting exactly on the
//     kFunnelHalfX x kFunnelHalfZ ellipse, an inward-facing skirt tube 1.7 m down into
//     the casing and loose peeled plates; heavy wear so rusticles have something to
//     hang from.
//   * six Welin davit pairs on both sides of the boat-deck edge. Their arched arms are
//     the things that break the top silhouette from 48 m: some stand stowed, some are
//     swung out over the side, two are only empty sockets and one pair is bent over.
//   * the isolated telemotor pedestal and its wheel (the most photographed object on
//     the wreck) near s = 140.5, and the empty compass platform a few metres aft (the W4
//     pickable binnacle stands on it).
//   * the open railing along the boat-deck edge between the davits: posts every 1.5 m,
//     two courses of bar, with collapsed / missing runs and sagging torn ends.
namespace boatdeck {
namespace {

using namespace hull::shape;

constexpr float kDeckY = kBoatDeckY;          // 21.0 m
constexpr float kCam = kDeckCamber;           // deck camber (same convention as the plate)
constexpr float kRailHeight = 1.06f;

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------
inline float deckSurfaceY(float s, float x) {
    const float h = std::max(0.5f, boatDeckHalf(s));
    const float u = clamp01(std::fabs(x) / h);
    return kDeckY + kCam * (1.0f - u * u);
}

inline float wearSteel(float s, float h) {
    return clamp01(0.20f + 0.52f * geo::fbm2(s * 0.13f, h * 0.5f, 3));
}
inline float wearTorn(float s, float h) {
    return clamp01(0.55f + 0.45f * geo::fbm2(s * 0.42f + 5.0f, h * 0.9f, 2));
}
inline Vertex vtx(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    return geo::vertex(p, n, uv, wear);
}
// Frame with +Y up, +Z aft (so +X is starboard): used for everything standing on deck.
inline geo::Frame deckFrame(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

// ===========================================================================
// funnel openings: torn rims, skirt tube, peeled plates
// ===========================================================================
void funnelOpening(MeshData& m, float sF, uint32_t seed) {
    geo::Rng rng(seed);
    const float zc = kZ0 + sF;
    const float a = kFunnelHalfX;
    const float b = kFunnelHalfZ;
    const int n = 40;
    const int rings = 6;
    const float skirtDepth = 1.70f;
    const auto deckAt = [&](float x) { return deckSurfaceY(sF, x); };

    // --- skirt: inward-facing tube from the ellipse down into the casing --------------
    std::vector<glm::vec3> ring[(size_t)rings + 1];
    for (int k = 0; k <= rings; ++k) {
        const float fk = (float)k / (float)rings;
        const float scale = 1.0f - 0.035f * fk;
        ring[k].resize((size_t)n + 1);
        for (int i = 0; i <= n; ++i) {
            const float ang = geo::kTwoPi * (float)i / (float)n;
            const float cx = std::cos(ang), sz = std::sin(ang);
            const float dent = (geo::hash2((float)i * 1.7f + sF, (float)k * 3.1f) - 0.5f) * 0.09f * fk;
            ring[k][(size_t)i] = glm::vec3(a * scale * cx + dent, deckAt(a * cx) - 0.03f - skirtDepth * fk,
                                           zc + b * scale * sz);
        }
    }
    for (int k = 0; k < rings; ++k) {
        for (int i = 0; i < n; ++i) {
            const glm::vec3 p0 = ring[k][(size_t)i], p1 = ring[k][(size_t)i + 1];
            const glm::vec3 p2 = ring[k + 1][(size_t)i + 1], p3 = ring[k + 1][(size_t)i];
            const glm::vec3 mid = 0.25f * (p0 + p1 + p2 + p3);
            const glm::vec3 radial = glm::normalize(glm::vec3(mid.x, 0.0f, mid.z - zc));
            const glm::vec3 facing = -radial;
            const float w = wearTorn(sF, (float)k);
            geo::quadFacing(m, vtx(p0, facing, glm::vec2((float)i, (float)k), w),
                            vtx(p1, facing, glm::vec2((float)i + 1.0f, (float)k), w),
                            vtx(p2, facing, glm::vec2((float)i + 1.0f, (float)k + 1.0f), w),
                            vtx(p3, facing, glm::vec2((float)i, (float)k + 1.0f), w), facing);
        }
    }

    // Dark bottom of the visible shaft (the shared kVoid backing sits deeper). Funnel #2 is
    // the boiler-room entrance: its casing throat (interior_boiler) continues below this
    // skirt, so leave it open - only the other two funnels get the dark lid.
    if (sF != kFunnelS[1]) {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 c(0.0f, ring[rings][0].y, zc);
        m.kind = surface_kind::kVoid;
        for (int i = 0; i < n; ++i) {
            const glm::vec3 p0 = ring[rings][(size_t)i], p1 = ring[rings][(size_t)i + 1];
            geo::triFacing(m, vtx(c, up, glm::vec2(0.5f, 0.5f), 0.0f),
                           vtx(p0, up, glm::vec2(0.0f, 0.0f), 0.0f),
                           vtx(p1, up, glm::vec2(1.0f, 0.0f), 0.0f), up);
        }
        m.kind = surface_kind::kSteel;
    }

    // --- torn / rolled edge plates sitting on the ellipse -----------------------------
    const float ext = 0.32f;      // how far the torn plates stick out over the deck
    for (int i = 0; i < n; ++i) {
        if (geo::hash2((float)i * 3.7f, sF) < 0.22f) continue;          // torn away completely
        const float a0 = geo::kTwoPi * (float)i / (float)n;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)n;
        const float a2 = geo::kTwoPi * (float)(i + 2) / (float)n;
        const float h0 = 0.02f + 0.26f * geo::hash2((float)i * 5.1f + 1.0f, sF);
        const float h1 = 0.02f + 0.26f * geo::hash2((float)i * 5.1f + 2.0f, sF);
        const glm::vec3 p0(a * std::cos(a0), deckAt(a * std::cos(a0)) - 0.04f, zc + b * std::sin(a0));
        const glm::vec3 p1(a * std::cos(a1), deckAt(a * std::cos(a1)) - 0.04f, zc + b * std::sin(a1));
        // the rolled outer lip: further out, lifted at a random angle (some peel right over)
        const float lift0 = 1.0f * geo::hash2((float)i * 7.3f, sF + 4.0f);
        const float lift1 = 1.0f * geo::hash2((float)i * 7.3f + 3.0f, sF + 4.0f);
        const glm::vec3 q0((a + ext) * std::cos(a0), deckAt(a * std::cos(a0)) + 0.02f + h0 * lift0,
                           zc + (b + ext) * std::sin(a0));
        const glm::vec3 q1((a + ext) * std::cos(a1), deckAt(a * std::cos(a1)) + 0.02f + h1 * lift1,
                           zc + (b + ext) * std::sin(a1));
        const glm::vec3 mid = 0.25f * (p0 + p1 + q0 + q1);
        const glm::vec3 radial = glm::normalize(glm::vec3(mid.x, 0.0f, mid.z - zc));
        const glm::vec3 facing = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + radial * 0.8f);
        const float w = wearTorn(sF + (float)i * 0.07f, mid.y);
        geo::quadFacing(m, vtx(p0, facing, glm::vec2(0.0f, 0.0f), w), vtx(p1, facing, glm::vec2(1.0f, 0.0f), w),
                        vtx(q1, facing, glm::vec2(1.0f, 1.0f), w), vtx(q0, facing, glm::vec2(0.0f, 1.0f), w),
                        facing);
        (void)a2;
    }

    // --- big peeled plates: bent out of the rim and hanging over the hole --------------
    const int flaps = 7;
    for (int f = 0; f < flaps; ++f) {
        const float ang = geo::kTwoPi * ((float)f + rng.range(0.15f, 0.85f)) / (float)flaps;
        const float halfSpan = rng.range(0.10f, 0.26f);
        const float len = rng.range(0.7f, 1.7f);
        const float up = rng.range(0.05f, 0.75f);
        const float inward = rng.range(-0.35f, 0.15f);      // negative = hangs out over the hole
        const float a0 = ang - halfSpan, a1 = ang + halfSpan;
        const glm::vec3 A(a * std::cos(a0), deckAt(a * std::cos(a0)) + 0.02f, zc + b * std::sin(a0));
        const glm::vec3 B(a * std::cos(a1), deckAt(a * std::cos(a1)) + 0.02f, zc + b * std::sin(a1));
        const glm::vec3 radial = glm::normalize(glm::vec3(std::cos(ang), 0.0f, std::sin(ang)));
        const glm::vec3 mid = 0.5f * (A + B);
        const glm::vec3 hinge = mid + radial * (0.18f + inward) + glm::vec3(0.0f, up * 0.55f, 0.0f);
        const glm::vec3 tipA = glm::mix(A, mid, 0.25f) + radial * (0.75f * len) + glm::vec3(0.0f, up, 0.0f);
        const glm::vec3 tipB = glm::mix(B, mid, 0.25f) + radial * (0.75f * len) + glm::vec3(0.0f, up, 0.0f);
        const glm::vec3 facing = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + radial * 1.2f);
        const float w = wearTorn(sF + (float)f, A.y);
        geo::quadFacing(m, vtx(A, facing, glm::vec2(0.0f, 0.0f), w), vtx(B, facing, glm::vec2(1.0f, 0.0f), w),
                        vtx(hinge, facing, glm::vec2(1.0f, 0.4f), w), vtx(glm::mix(A, mid, 0.3f) - radial * 0.1f + glm::vec3(0.0f, up * 0.5f, 0.0f), facing, glm::vec2(0.0f, 0.4f), w), facing);
        const glm::vec3 hA = glm::mix(A, mid, 0.25f) - radial * 0.02f;
        const glm::vec3 hB = glm::mix(B, mid, 0.25f) - radial * 0.02f;
        geo::quadFacing(m, vtx(hA, facing, glm::vec2(0.0f, 0.4f), w), vtx(hB, facing, glm::vec2(1.0f, 0.4f), w),
                        vtx(tipB, facing, glm::vec2(1.0f, 1.0f), w), vtx(tipA, facing, glm::vec2(0.0f, 1.0f), w),
                        facing);
    }

    // --- a little torn plating lying on the deck around the casing ---------------------
    for (int f = 0; f < 4; ++f) {
        const float ang = rng.range(0.0f, geo::kTwoPi);
        const float dist = rng.range(4.6f, 6.4f);
        const float s = sF + std::sin(ang) * dist * 0.7f;
        const float x = std::cos(ang) * dist;
        const glm::vec3 c(x, deckSurfaceY(s, x) + 0.06f, kZ0 + s);
        const float yaw = rng.range(0.0f, geo::kTwoPi);
        const float half = rng.range(0.25f, 0.55f);
        const glm::vec3 ux(std::cos(yaw), 0.0f, std::sin(yaw));
        const glm::vec3 uz(-std::sin(yaw), 0.0f, std::cos(yaw));
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const float tilt = rng.range(0.02f, 0.22f);
        const float w = wearTorn(s, c.y);
        geo::quadFacing(m, vtx(c - ux * half - uz * half * 0.7f, up, glm::vec2(0.0f, 0.0f), w),
                        vtx(c + ux * half - uz * half * 0.7f, up, glm::vec2(1.0f, 0.0f), w),
                        vtx(c + ux * half * 0.8f + uz * half * 0.7f + up * tilt, up, glm::vec2(1.0f, 1.0f), w),
                        vtx(c - ux * half * 0.5f + uz * half * 0.7f, up, glm::vec2(0.0f, 1.0f), w), up);
    }
}

void funnelOpenings(MeshData& m) {
    for (int i = 0; i < 3; ++i) funnelOpening(m, kFunnelS[i], 110u + (uint32_t)i * 37u);
}

// ===========================================================================
// Welin davits
// ===========================================================================
enum DavitMode { kStowed = 0, kSwung = 1, kEmpty = 2, kBent = 3 };

void welinDavit(MeshData& m, float s, float sign, int mode, uint32_t seed) {
    geo::Rng rng(seed);
    const float halfW = boatDeckHalf(s);
    // Keep the base on the surviving deck even at the severed port rail.
    float torn = 0.f;
    for(int j=-3; j<=3; ++j)
        torn = std::max(torn, rift::edgeInset(sign, s + j * .20f));
    const float x = sign * (halfW - (torn>0.f ? torn+.71f : .42f));
    const float y = deckSurfaceY(s, x);
    geo::Frame f;
    f.o = glm::vec3(x, y - 0.03f, kZ0 + s);
    f.x = glm::vec3((float)sign, 0.0f, 0.0f);     // outboard
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);            // up
    f.z = glm::vec3(0.0f, 0.0f, 1.0f);            // aft
    const float w = wearSteel(s, y);

    // bed plate + pedestal
    geo::box(m, f, glm::vec3(0.0f, 0.04f, 0.0f), glm::vec3(0.52f, 0.055f, 0.52f), w);
    const std::vector<glm::vec2> pedestal = {
        {0.38f, 0.07f}, {0.38f, 0.16f}, {0.29f, 0.26f}, {0.24f, 0.60f},
        {0.22f, 0.86f}, {0.27f, 0.94f}, {0.24f, 1.00f}, {0.0f, 1.02f}};
    geo::lathe(m, f, pedestal, 10, w, true);

    if (mode == kEmpty) {
        // empty socket: the arm has been unshipped, only the socket mouth is left
        m.kind = surface_kind::kSteel;
        geo::Frame lip;
        lip.o=f.point({0,1.04f,0});
        lip.x={1,0,0};lip.y={0,0,-1};lip.z={0,1,0};
        geo::ring(m,lip,.17f,.17f,.045f,10,4,.7f);
        m.kind = surface_kind::kVoid;
        geo::cylinder(m, f.point(glm::vec3(0.0f, 1.00f, 0.0f)), f.point(glm::vec3(0.0f, 1.04f, 0.0f)),
                      0.145f, 0.145f, 10, 0.0f);
        m.kind = surface_kind::kSteel;
        return;
    }

    // arm shape: 0 = stowed upright, 1 = swung out, 3 = bent over
    const bool swung = (mode == kSwung) || (mode == kBent);
    const float reach = (mode == kSwung) ? 2.35f : (mode == kBent ? 1.85f : 0.95f);
    const float rise = (mode == kSwung) ? 2.90f : (mode == kBent ? 2.05f : 3.30f);
    const glm::vec3 armLocal[5] = {
        glm::vec3(0.0f, 0.95f, 0.0f),
        glm::vec3(0.07f * reach, 1.65f, 0.0f),
        glm::vec3(0.24f * reach, 2.40f, 0.0f),
        glm::vec3(0.56f * reach, rise * 0.92f, 0.0f),
        glm::vec3(reach, rise, 0.0f)};
    const float armRadius[5] = {0.125f, 0.115f, 0.100f, 0.088f, 0.072f};

    glm::vec3 tips[2];
    for (int k = -1; k <= 1; k += 2) {
        const float zo = 0.34f * (float)k;
        std::vector<glm::vec3> path;
        std::vector<float> radius;
        for (int i = 0; i < 5; ++i) {
            glm::vec3 p = armLocal[i];
            p.z = zo;
            if (mode == kBent && i >= 2) {
                // the arm buckled: the outer section has folded down and outboard
                p.y -= (float)(i - 1) * 0.42f;
                p.x += 0.35f * (float)(i - 1);
            }
            path.push_back(f.point(p));
            radius.push_back(armRadius[i]);
        }
        tips[k>0]=path.back();
        geo::tube(m, path, radius, 7, w, true, true);
    }
    // Use the deformed ends for the crossbar and centre of the sheave.
    const glm::vec3 tipA=tips[0],tipB=tips[1];
    geo::cylinder(m, tipA, tipB, 0.055f, 0.055f, 6, w);
    const glm::vec3 blockCentre = 0.5f * (tipA + tipB) - glm::vec3(0.0f, 0.22f, 0.0f);
    geo::box(m, geo::Frame{}, blockCentre, glm::vec3(0.10f, 0.16f, 0.20f), w);
    if (swung) {
        // the falls hang free: a short length of cable and the hook block
        const float len = rng.range(0.8f, 2.2f);
        const glm::vec3 cableTop = blockCentre - glm::vec3(0.0f, 0.12f, 0.0f);
        const glm::vec3 cableBottom = cableTop - glm::vec3(0.0f, len, 0.0f) + f.x * 0.05f;
        geo::cylinder(m, cableTop, cableBottom, 0.018f, 0.018f, 5, 0.6f);
        geo::blob(m, cableBottom, glm::vec3(0.12f, 0.17f, 0.09f), 0.22f, seed + 7u, 4, 6, 0.8f);
    }
}

void welinDavits(MeshData& m) {
    // 6 stations, 2 sides. States chosen so the silhouette has arms in every pose.
    static const int kState[6][2] = {
        {kSwung, kStowed}, {kStowed, kSwung}, {kSwung, kStowed},
        {kStowed, kSwung}, {kBent, kStowed}, {kEmpty, kEmpty}};
    // the brief asks for 2 empty sockets and one bent pair; station 4/5 carry those.
    for (int i = 0; i < 6; ++i) {
        for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
            const float sign = sideIndex == 0 ? 1.0f : -1.0f;
            const float s = kDavitS[i] + (sign > 0.0f ? 0.0f : 0.35f);   // slight stagger
            welinDavit(m, s, sign, kState[i][sideIndex],
                       211u + (uint32_t)(i * 2 + sideIndex) * 53u);
        }
    }
}

// ===========================================================================
// boat-deck railing
// ===========================================================================
bool davitNear(float s) {
    for (int i = 0; i < 6; ++i) {
        if (std::fabs(s - kDavitS[i]) < 1.35f) return true;
    }
    return false;
}

// The rail stands just inboard of the boat-deck edge coaming (superstructure.cpp builds
// the 1.2 m solid coaming plate at exactly +/-boatDeckHalf), so it is offset inboard.
constexpr float kRailInset = 0.15f;

bool railPresent(float s, float side) {
    if (s < 64.0f || s > 148.0f) return false;   // bridge-wing stub sits at 61.2..63.5
    if (davitNear(s)) return false;
    const auto gap=rift::opening(side);
    if(s>gap.first && s<gap.last)return false;
    if (side > 0.0f) {
        if (s > 83.0f && s < 92.0f) return false;    // collapsed run, starboard
        if (s > 132.5f && s < 137.0f) return false;  // missing run, starboard
    } else {
        if (s > 105.0f && s < 111.0f) return false;  // collapsed run, port
    }
    return true;
}

void boatDeckRailing(MeshData& m) {
    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        // --- posts every 1.5 m where the rail is present -------------------------
        for (float s = 64.2f; s <= 148.0f; s += 1.5f) {
            if (!railPresent(s, side)) continue;
            const float xRail = side * (boatDeckHalf(s) - kRailInset);
            const glm::vec3 foot(xRail, deckSurfaceY(s, xRail), kZ0 + s);
            const float leanX = (geo::hash2(s * 0.71f, side) - 0.5f) * 0.10f;
            const float leanZ = (geo::hash2(s * 0.53f + 3.0f, side) - 0.5f) * 0.10f;
            const glm::vec3 top = foot + glm::vec3(leanX, kRailHeight, leanZ);
            geo::tube(m, {foot - glm::vec3(0.0f, 0.05f, 0.0f), glm::mix(foot, top, 0.5f), top}, 0.030f, 6,
                      wearSteel(s, kDeckY), true);
            geo::cylinder(m, foot - glm::vec3(0.0f, 0.03f, 0.0f), foot + glm::vec3(0.0f, 0.06f, 0.0f),
                          0.058f, 0.045f, 6, 0.5f, true);
        }
        // --- continuous runs of the two courses of bar ---------------------------
        struct Run { float a, b; };
        std::vector<Run> runs;
        bool open = false;
        float start = 0.0f;
        for (float s = 64.0f; s <= 148.01f; s += 0.5f) {
            const bool on = railPresent(s, side);
            if (on && !open) { open = true; start = s; }
            if (!on && open) { open = false; runs.push_back({start, s - 0.5f}); }
        }
        if (open) runs.push_back({start, 148.0f});

        const float courseHeight[2] = {0.46f, 1.00f};
        const float courseRadius[2] = {0.021f, 0.026f};
        for (const Run& run : runs) {
            if (run.b - run.a < 0.4f) continue;
            for (int c = 0; c < 2; ++c) {
                std::vector<glm::vec3> path;
                const int steps = std::max(2, (int)std::round((run.b - run.a) / 0.75f));
                for (int i = 0; i <= steps; ++i) {
                    const float s = run.a + (run.b - run.a) * (float)i / (float)steps;
                    const float sag = std::sin(3.14159265f * (float)i / (float)steps) * 0.012f;
                    const float xr = side * (boatDeckHalf(s) - kRailInset);
                    path.push_back(glm::vec3(xr, deckSurfaceY(s, xr) + courseHeight[c] - sag, kZ0 + s));
                }
                geo::tube(m, path, courseRadius[c], 6, wearSteel(run.a, kDeckY), true);
            }
            // torn ends: both courses bent away and down at a break
            for (int end = 0; end < 2; ++end) {
                const float s = end == 0 ? run.a : run.b;
                const float dir = end == 0 ? -1.0f : 1.0f;
                if ((dir < 0.0f && s <= 62.0f) || (dir > 0.0f && s >= 147.9f)) continue;
                for (int c = 0; c < 2; ++c) {
                    const float xr0 = side * (boatDeckHalf(s) - kRailInset);
                    const glm::vec3 p0(xr0, deckSurfaceY(s, xr0) + courseHeight[c], kZ0 + s);
                    std::vector<glm::vec3> path = {p0};
                    const float len = 0.35f + 0.45f * geo::hash2(s, (float)c + side);
                    for (int k = 1; k <= 4; ++k) {
                        const float t = (float)k / 4.0f;
                        path.push_back(p0 + glm::vec3(side * 0.28f * t * t, -0.55f * len * t * t, dir * len * t));
                    }
                    geo::tube(m, path, courseRadius[c] * 0.9f, 5, 0.75f, true);
                }
            }
        }
    }
}

// ===========================================================================
// telemotor pedestal + wheel (the isolated bridge relic)
// ===========================================================================
void telemotor(MeshData& m) {
    // s ~ 140.5 as specified, but outboard of the collapsed deckhouse (s 131.2..141.6,
    // |x| < 4.3) that superstructure.cpp builds, so the pedestal stands isolated in the open.
    const float s = 140.5f;
    const float x = 5.6f;
    const float y = deckSurfaceY(s, x);
    geo::Frame f = deckFrame(glm::vec3(x, y - 0.06f, kZ0 + s), 0.10f);
    const float w = wearSteel(s, y);
    // base flange + column
    const std::vector<glm::vec2> column = {
        {0.46f, 0.0f}, {0.46f, 0.10f}, {0.34f, 0.18f}, {0.30f, 0.30f},
        {0.25f, 0.62f}, {0.22f, 0.94f}, {0.28f, 1.02f}, {0.24f, 1.10f}, {0.0f, 1.12f}};
    geo::lathe(m, f, column, 12, w, true);
    // wheel: a rim, a hub and eight spokes; the wheel plane faces fore-aft
    geo::Frame wf = f;
    wf.o = f.point(glm::vec3(0.0f, 1.52f, 0.0f));
    geo::ring(m, wf, 0.56f, 0.56f, 0.045f, 16, 5, 0.75f);
    geo::cylinder(m, wf.point(glm::vec3(0.0f, 0.0f, -0.13f)), wf.point(glm::vec3(0.0f, 0.0f, 0.13f)),
                  0.13f, 0.11f, 8, 0.7f, true);
    for (int i = 0; i < 8; ++i) {
        const float ang = geo::kTwoPi * (float)i / 8.0f + 0.12f;
        const glm::vec3 dir(std::cos(ang), std::sin(ang), 0.0f);
        geo::cylinder(m, wf.point(dir * 0.12f), wf.point(dir * 0.53f), 0.030f, 0.024f, 5, 0.7f, true);
    }
    // the two telemotor pipes that run down from the pedestal into the deck
    for (int k = -1; k <= 1; k += 2) {
        const glm::vec3 a = f.point(glm::vec3(0.10f * (float)k, 0.22f, 0.26f));
        const glm::vec3 b = f.point(glm::vec3(0.16f * (float)k, 0.02f, 0.52f));
        geo::cylinder(m, a, b, 0.035f, 0.035f, 6, 0.65f, true);
    }
}

// ===========================================================================
// compass-platform stub
// ===========================================================================
void compassPlatform(MeshData& m) {
    const float s = 144.0f;
    const float x = -3.6f;
    const float y = deckSurfaceY(s, x);
    const glm::vec3 base(x, y - 0.06f, kZ0 + s);
    geo::Frame f = deckFrame(base, -0.22f);
    const float w = wearSteel(s, y);
    const std::vector<glm::vec2> pedestal = {
        {0.55f, 0.0f}, {0.55f, 0.12f}, {0.40f, 0.24f}, {0.32f, 0.95f}, {0.26f, 1.18f}, {0.0f, 1.20f}};
    geo::lathe(m, f, pedestal, 12, w, true);
    // platform plate (an octagon, tilted, two segments torn away)
    const int n = 8;
    const float radius = 0.98f;
    const float topY = y - 0.06f + 1.34f;
    glm::vec3 ringPt[n];
    for (int i = 0; i < n; ++i) {
        const float ang = geo::kTwoPi * (float)i / (float)n + 0.10f;
        const float r = radius * (1.0f + 0.05f * (geo::hash2((float)i * 2.3f, s) - 0.5f));
        ringPt[i] = glm::vec3(base.x + std::cos(ang) * r, topY + 0.10f * std::sin(ang) - 0.04f * (float)(i % 2),
                              base.z + std::sin(ang) * r);
    }
    const glm::vec3 centre(base.x, topY - 0.02f, base.z);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < n; ++i) {
        if (i == 5 || i == 6) continue;                     // the torn-away side
        const int j = (i + 1) % n;
        // top face
        geo::triFacing(m, vtx(centre, up, glm::vec2(0.0f), w), vtx(ringPt[i], up, glm::vec2(1.0f, 0.0f), w),
                       vtx(ringPt[j], up, glm::vec2(1.0f, 1.0f), w), up);
        // underside + rim
        const glm::vec3 inward = glm::normalize(glm::vec3(0.0f, 0.0f, 0.0f) + (ringPt[i] + ringPt[j]) * 0.5f - centre);
        const glm::vec3 outward = glm::normalize(glm::vec3(inward.x, 0.0f, inward.z));
        geo::quadFacing(m, vtx(ringPt[i] - up * 0.10f, -up, glm::vec2(0.0f, 0.0f), w),
                        vtx(ringPt[j] - up * 0.10f, -up, glm::vec2(1.0f, 0.0f), w),
                        vtx(ringPt[j], -up, glm::vec2(1.0f, 1.0f), w),
                        vtx(ringPt[i], -up, glm::vec2(0.0f, 1.0f), w), -up);
        geo::quadFacing(m, vtx(ringPt[i], outward, glm::vec2(0.0f, 0.0f), w),
                        vtx(ringPt[j], outward, glm::vec2(1.0f, 0.0f), w),
                        vtx(ringPt[j] - up * 0.10f, outward, glm::vec2(1.0f, 1.0f), w),
                        vtx(ringPt[i] - up * 0.10f, outward, glm::vec2(0.0f, 1.0f), w), outward);
    }
    // support struts
    for (int i = 0; i < 3; ++i) {
        const float ang = geo::kTwoPi * (float)i / 3.0f + 0.4f;
        const glm::vec3 top(base.x + std::cos(ang) * 0.72f, topY - 0.16f, base.z + std::sin(ang) * 0.72f);
        const glm::vec3 foot(base.x + std::cos(ang) * 0.22f, base.y + 0.55f, base.z + std::sin(ang) * 0.22f);
        geo::cylinder(m, foot, top, 0.045f, 0.035f, 5, 0.7f, true);
    }
    // The bent binnacle stub that used to sit on top was dropped: the W4 pickable
    // compass binnacle (scene/artifacts.cpp) now stands on this platform.
}

}  // namespace

// ===========================================================================
MeshData build() {
    MeshData m;
    m.vertices.reserve(40000);
    m.indices.reserve(80000);
    m.kind = surface_kind::kSteel;

    funnelOpenings(m);
    welinDavits(m);
    boatDeckRailing(m);
    telemotor(m);
    compassPlatform(m);

    deck_remains::append(m);
    rift::settle(m);
    logger::info("boatdeck: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace boatdeck
