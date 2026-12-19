#include "scene/superstructure.hpp"
#include "scene/rift.hpp"
#include "scene/case_layout.hpp"
#include "scene/promenade.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "scene/deckhouse_layout.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-D: the layered forward superstructure of the bow piece, baked in world space.
//
// The forward end of the wreck reads as a liner only if the eye can count horizontal
// decks: the low well-deck bulwark, the C-deck wall with its portholes, B deck punched
// with square windows, the long A-deck enclosed promenade (glass long gone, so the
// steel mullion grid is all that is left of it), the boat-deck coaming and finally the
// boat deck itself with the three funnel openings torn through it.
//
// Every tier is a little narrower than the one below (hull::shape::superHalf /
// aDeckHalf / boatDeckHalf), so each deck line catches a rim of light, and every wall
// is a real plate with real holes in it: window recesses are cut through the plate and
// backed by recessed lining or a dark void, with separate frames and sills.
//
// Layout notes (station s = world z - kZ0; the forward bulkhead is s = 61, z = +55):
//   forward bulkhead   s = 61, well-deck floor -> boat deck, stepped with the tiers
//   C deck wall        wellTop(s) .. 14.0     porthole rows (round recesses, raised rims)
//   B deck wall        14 .. 17               square balcony-suite windows, steel frames
//   A deck promenade   17 .. 19.8             big glass band at 2.2 m pitch, recesses+mullions
//   boat-deck coaming  19.8 .. 21.0           solid bulwark plate at the deck edge
//   boat deck          21.0 + camber          three elliptical funnel holes (7.4 x 4.9 m)
//
// The boat-deck fittings (davits, railing, telemotor, funnel skirts and torn rim
// plates) live in scene/boatdeck.cpp; this file keeps only the plate and the dark shaft
// backing the other builder's skirt reads against.  The boat-deck camber is the one
// published in hull::shape (kDeckCamber) so both builders seat on the same surface.
namespace superstructure {
namespace {

using namespace hull::shape;

// ===========================================================================
// layout
// ===========================================================================
constexpr float kTwoPi = 6.28318530718f;
constexpr float kS0 = kSuperstructureS0;   // forward bulkhead station (61)
constexpr float kS1 = kBreakS;             // torn break (149)
constexpr float kFrontZ = kZ0 + kS0;       // world z of the forward bulkhead (+55)
constexpr float kBInset = 0.15f;           // B-deck wall inset behind the C-deck wall
constexpr float kCamber = kDeckCamber;     // boat-deck crown, shared with boatdeck.cpp
constexpr float kStep = 1.7f;              // max station spacing on a plain wall band

// A-deck promenade band: the rhythm that makes the wreck read as a liner.
constexpr float kAW = 0.775f;              // half width of one window (1.55 m opening)
constexpr float kAY0 = 17.62f, kAY1 = 19.34f;
constexpr float kATopY = kPromenadeDeckY;   // 19.8: top of the promenade wall
constexpr float kAPitch = 2.2f;
// B-deck square windows
constexpr float kBW = 0.625f;              // half width (1.25 m opening)
constexpr float kBY0 = 15.25f, kBY1 = 16.65f;
constexpr float kBPitch = 2.4f;
// C-deck portholes: square hole in the plate, round rim + recess in front of it
constexpr float kPR = 0.20f;               // visible opening radius
constexpr float kPHole = 0.215f;           // square hole half side cut into the plate
constexpr float kPPitch = 2.2f;
constexpr float kPRowY[2] = {11.90f, 13.10f};

// deckhouse and bridge-stub footprints
using namespace house;
constexpr float kWheelHalf = 5.4f;

// ===========================================================================
// plan widths of the tiers (starboard half breadth; port is the mirror image)
// ===========================================================================
inline float cHalf(float s) { return std::max(2.0f, superHalf(s)); }
inline float bHalf(float s) { return std::max(2.0f, superHalf(s) - kBInset); }
inline float aHalf(float s) { return std::max(2.0f, aDeckHalf(s)); }
inline float dHalf(float s) { return std::max(2.0f, boatDeckHalf(s)); }
// inner face of the well-deck bulwark (the hull shell top, less its cap strip)
inline float bulwarkInner(float s) { return std::max(2.0f, halfWidthAt(s, wellTop(s)) - 0.16f); }
// boat deck surface: the camber published to scene/boatdeck.cpp
inline float deckY(float s, float x) {
    const float hw = std::max(0.5f, boatDeckHalf(s));
    const float u = std::min(1.0f, std::abs(x) / hw);
    return kBoatDeckY + kCamber * (1.0f - u * u);
}
// lower tier springs from the bulwark cap, sunk 3 cm into the hull so no seam shows
inline float lowerBase(float s) { return wellTop(s) - 0.03f; }
inline float ledgeBase(float s) { return wellTop(s); }

float wearAt(float a, float b) {
    const float n = geo::fbm2(a * 0.27f + 3.1f, b * 0.31f + 7.7f, 3);
    const float m = geo::fbm2(a * 1.31f + 21.0f, b * 0.93f + 4.0f, 2);
    return clamp01(0.08f + 0.55f * n + 0.10f * m);
}

// heights of the broken structure on the boat deck (used before their definitions)
float houseHalf(float s) { return kHouseHalf; }
float wheelHalf(float s) { return kWheelHalf; }
float houseSideBot(float s) { return deckY(s, kHouseHalf) - 0.02f; }
float houseSideTop(float s) { return deckY(s, kHouseHalf) + sideHeight(s); }
float houseWinBot(float s) { return deckY(s, kHouseHalf) + kWinBottom; }
float houseWinTop(float s) { return deckY(s, kHouseHalf) + kWinTop; }
float houseFrontBot(float x) { return deckY(kHouseS0, x) - 0.02f; }
float houseFrontTop(float x) { return deckY(kHouseS0, x) + 2.35f + 0.40f * geo::vnoise2(x * 1.4f, 2.3f); }
float houseRearBot(float x) { return deckY(kHouseS1, x) - 0.02f; }
float houseRearTop(float x) { return deckY(kHouseS1, x) + 1.95f + 0.45f * geo::vnoise2(x * 1.7f + 5.0f, 8.0f); }
float wheelFrontBot(float x) { return deckY(kS0 + 1.9f, x) - 0.05f; }
float wheelFrontTop(float x) { return deckY(kS0 + 1.9f, x) + 1.55f + 0.65f * geo::vnoise2(x * 1.8f + 4.0f, 2.7f); }
float wheelWinBot(float x) { return deckY(kS0 + 1.9f, x) + 0.52f; }
float wheelWinTop(float x) { return deckY(kS0 + 1.9f, x) + 1.42f; }
float wheelSideBot(float s) { return deckY(s, kWheelHalf) - 0.05f; }
float wheelSideTop(float s) { return deckY(s, kWheelHalf) + 1.20f + 0.70f * geo::vnoise2(s * 1.4f, 8.3f); }

// ===========================================================================
// wall planes: side wall (x = side * half(s), y up) or the transverse forward face
// ===========================================================================
struct Height {
    float (*fn)(float) = nullptr;
    float v = 0.0f;
    float at(float t) const { return fn ? fn(t) : v; }
};

struct Wall {
    float (*half)(float) = nullptr;   // side walls: positive half breadth
    float side = 1.0f;                // +1 starboard, -1 port
    bool front = false;               // transverse plate at zPlane, t == world x
    float zPlane = 0.0f;

    glm::vec3 pos(float t, float y) const {
        if (front) return glm::vec3(t, y, zPlane);
        return glm::vec3(side * half(t), y, kZ0 + t);
    }
    glm::vec3 outward(float t) const {
        if (front) return glm::vec3(0.0f, 0.0f, -1.0f);
        const float e = 0.06f;
        const float d = (half(t + e) - half(t - e)) / (2.0f * e);
        return glm::normalize(glm::vec3(side, 0.0f, -d));
    }
    glm::vec3 tangent(float t) const {
        if (front) return glm::vec3(1.0f, 0.0f, 0.0f);
        return glm::normalize(pos(t + 0.06f, 0.0f) - pos(t - 0.06f, 0.0f));
    }
};

Wall sideWall(float (*halfFn)(float), float side) {
    Wall w;
    w.half = halfFn;
    w.side = side;
    return w;
}
Wall frontWall(float z) {
    Wall w;
    w.front = true;
    w.zPlane = z;
    return w;
}

// ===========================================================================
// wall emission helpers
// ===========================================================================
void quadV(MeshData& m, const Wall& w, float t0, float t1, float b0, float b1, float u0, float u1) {
    const float tm = 0.5f * (t0 + t1);
    const glm::vec3 n = w.outward(tm);
    const float wear = wearAt(tm, 0.5f * (b0 + u0));
    geo::quadFacing(m, geo::vertex(w.pos(t0, b0), n, glm::vec2(t0, b0), wear),
                    geo::vertex(w.pos(t1, b1), n, glm::vec2(t1, b1), wear),
                    geo::vertex(w.pos(t1, u1), n, glm::vec2(t1, u1), wear),
                    geo::vertex(w.pos(t0, u0), n, glm::vec2(t0, u0), wear), n);
}

void band(MeshData& m, const Wall& w, const std::vector<float>& cols, const Height& bot, const Height& top) {
    for (size_t i = 0; i + 1 < cols.size(); ++i) {
        const float t0 = cols[i], t1 = cols[i + 1];
        quadV(m, w, t0, t1, bot.at(t0), bot.at(t1), top.at(t0), top.at(t1));
    }
}

// sorted, de-duplicated station list including the exact cut positions and enough
// extra columns that the plan curve of the wall stays smooth.
std::vector<float> columnsBetween(float t0, float t1, const std::vector<float>& cuts, float step) {
    std::vector<float> v;
    v.push_back(t0);
    for (float c : cuts) {
        if (c > t0 + 0.02f && c < t1 - 0.02f) v.push_back(c);
    }
    v.push_back(t1);
    std::sort(v.begin(), v.end());
    std::vector<float> u;
    for (float c : v) {
        if (u.empty() || c - u.back() > 0.03f) u.push_back(c);
    }
    if (u.size() < 2) return {t0, t1};
    u.front() = t0;
    u.back() = t1;
    std::vector<float> out;
    out.reserve(u.size() * 3);
    for (size_t i = 0; i < u.size(); ++i) {
        if (i > 0) {
            const float a = u[i - 1], b = u[i];
            const int n = std::max(1, (int)std::ceil((b - a) / step));
            for (int k = 1; k < n; ++k) out.push_back(a + (b - a) * (float)k / (float)n);
        }
        out.push_back(u[i]);
    }
    return out;
}

// A box given by one corner and three edge vectors (any orientation, any handedness).
void boxEdges(MeshData& m, const glm::vec3& o, const glm::vec3& ex, const glm::vec3& ey, const glm::vec3& ez,
              float wear) {
    const glm::vec3 nx = glm::normalize(ex), ny = glm::normalize(ey), nz = glm::normalize(ez);
    auto v = [&](int i, int j, int k, const glm::vec3& n) {
        return geo::vertex(o + ex * (float)i + ey * (float)j + ez * (float)k, n,
                           glm::vec2((float)i + (float)k, (float)j), wear);
    };
    geo::quadFacing(m, v(1, 0, 0, nx), v(1, 1, 0, nx), v(1, 1, 1, nx), v(1, 0, 1, nx), nx);
    geo::quadFacing(m, v(0, 0, 0, -nx), v(0, 0, 1, -nx), v(0, 1, 1, -nx), v(0, 1, 0, -nx), -nx);
    geo::quadFacing(m, v(0, 1, 0, ny), v(1, 1, 0, ny), v(1, 1, 1, ny), v(0, 1, 1, ny), ny);
    geo::quadFacing(m, v(0, 0, 0, -ny), v(0, 0, 1, -ny), v(1, 0, 1, -ny), v(1, 0, 0, -ny), -ny);
    geo::quadFacing(m, v(0, 0, 1, nz), v(1, 0, 1, nz), v(1, 1, 1, nz), v(0, 1, 1, nz), nz);
    geo::quadFacing(m, v(0, 0, 0, -nz), v(0, 1, 0, -nz), v(1, 1, 0, -nz), v(1, 0, 0, -nz), -nz);
}

// A recessed opening cut through a wall plate: jambs, sill, soffit and a near-black
// backing plate; optionally a steel frame standing proud of the wall and mullions.
void opening(MeshData& m, const Wall& w, float tA, float tB, float yA, float yB, float depth, bool frame,
             bool mullions, float barW, float proud, MeshData* crust=nullptr) {
    const float tm = 0.5f * (tA + tB);
    const glm::vec3 n = w.outward(tm);
    const glm::vec3 tg = w.tangent(tm);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 p00 = w.pos(tA, yA), p10 = w.pos(tB, yA);
    const glm::vec3 p11 = w.pos(tB, yB), p01 = w.pos(tA, yB);
    const bool sideWindow=frame && !w.front && (w.half==aHalf || w.half==bHalf);
    const promenade::Bay bay{p00,p10-p00,n,yB-yA,tm,mullions};
    if(sideWindow) depth=promenade::recession(bay);
    const glm::vec3 q00 = p00 - n * depth, q10 = p10 - n * depth;
    const glm::vec3 q11 = p11 - n * depth, q01 = p01 - n * depth;
    const float wear = wearAt(tm, 0.5f * (yA + yB));

    // jambs face into the opening, sill up, soffit down
    geo::quadFacing(m, geo::vertex(p00, tg, glm::vec2(0.0f, 0.0f), wear),
                    geo::vertex(p01, tg, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(q01, tg, glm::vec2(1.0f, 1.0f), wear),
                    geo::vertex(q00, tg, glm::vec2(0.0f, 1.0f), wear), tg);
    geo::quadFacing(m, geo::vertex(p10, -tg, glm::vec2(0.0f, 0.0f), wear),
                    geo::vertex(q10, -tg, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(q11, -tg, glm::vec2(1.0f, 1.0f), wear),
                    geo::vertex(p11, -tg, glm::vec2(0.0f, 1.0f), wear), -tg);
    geo::quadFacing(m, geo::vertex(p00, up, glm::vec2(0.0f, 0.0f), wear),
                    geo::vertex(q00, up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(q10, up, glm::vec2(1.0f, 1.0f), wear),
                    geo::vertex(p10, up, glm::vec2(0.0f, 1.0f), wear), up);
    geo::quadFacing(m, geo::vertex(p01, -up, glm::vec2(0.0f, 0.0f), wear),
                    geo::vertex(p11, -up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(q11, -up, glm::vec2(1.0f, 1.0f), wear),
                    geo::vertex(q01, -up, glm::vec2(0.0f, 1.0f), wear), -up);
    const bool lining=sideWindow && depth>.2f;
    m.kind = lining ? surface_kind::kLining : surface_kind::kVoid;
    geo::quadFacing(m, geo::vertex(q00, n, glm::vec2(0.0f, 0.0f), 0.0f),
                    geo::vertex(q10, n, glm::vec2(1.0f, 0.0f), 0.0f),
                    geo::vertex(q11, n, glm::vec2(1.0f, 1.0f), 0.0f),
                    geo::vertex(q01, n, glm::vec2(0.0f, 1.0f), 0.0f), n);
    m.kind = surface_kind::kSteel;

    if (!frame) return;
    if (sideWindow) {
        promenade::frame(m,bay,depth);
        promenade::corrosion(crust,bay);
        return;
    }
    const glm::vec3 ez = n * proud;
    // top and bottom bars stand proud above/below the opening, side bars beside it
    boxEdges(m, w.pos(tA, yB), w.pos(tB, yB) - w.pos(tA, yB), glm::vec3(0.0f, barW, 0.0f), ez, wear);
    boxEdges(m, w.pos(tA, yA - barW), w.pos(tB, yA - barW) - w.pos(tA, yA - barW), glm::vec3(0.0f, barW, 0.0f), ez, wear);
    boxEdges(m, w.pos(tA - barW, yA), w.pos(tA, yA) - w.pos(tA - barW, yA), glm::vec3(0.0f, yB - yA, 0.0f), ez, wear);
    boxEdges(m, w.pos(tB, yA), w.pos(tB + barW, yA) - w.pos(tB, yA), glm::vec3(0.0f, yB - yA, 0.0f), ez, wear);
    if (mullions) {
        const float mw = 0.05f;
        boxEdges(m, w.pos(tm - mw, yA), w.pos(tm + mw, yA) - w.pos(tm - mw, yA), glm::vec3(0.0f, yB - yA, 0.0f), ez, wear);
        const float tr = yA + 0.55f * (yB - yA);
        boxEdges(m, w.pos(tA, tr), w.pos(tB, tr) - w.pos(tA, tr), glm::vec3(0.0f, mw, 0.0f), ez, wear);
    }
}

// A round porthole: square hole in the plate covered by a proud washer rim, a short
// cylindrical recess and a near-black backing disc.
void porthole(MeshData& m, const Wall& w, float t, float yc, float wear) {
    const int seg = 12;
    const glm::vec3 n = w.outward(t);
    const glm::vec3 tg = w.tangent(t);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 c = w.pos(t, yc);
    const float proud = 0.025f, rout = 0.32f, depth = 0.15f;
    auto P = [&](float a, float radius, float off) {
        return c + tg * (std::cos(a) * radius) + up * (std::sin(a) * radius) + n * off;
    };
    // washer rim
    for (int i = 0; i < seg; ++i) {
        const float a0 = kTwoPi * (float)i / (float)seg;
        const float a1 = kTwoPi * (float)(i + 1) / (float)seg;
        geo::quadFacing(m, geo::vertex(P(a0, kPR, proud), n, glm::vec2(0.0f, 0.0f), wear),
                        geo::vertex(P(a1, kPR, proud), n, glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(P(a1, rout, proud), n, glm::vec2(1.0f, 1.0f), wear),
                        geo::vertex(P(a0, rout, proud), n, glm::vec2(0.0f, 1.0f), wear), n);
    }
    // recess barrel, facing the axis
    for (int i = 0; i < seg; ++i) {
        const float a0 = kTwoPi * (float)i / (float)seg;
        const float a1 = kTwoPi * (float)(i + 1) / (float)seg;
        const float am = 0.5f * (a0 + a1);
        const glm::vec3 in = -(std::cos(am) * tg + std::sin(am) * up);
        geo::quadFacing(m, geo::vertex(P(a0, kPR, proud), in, glm::vec2(0.0f, 0.0f), wear),
                        geo::vertex(P(a0, kPR, -depth), in, glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(P(a1, kPR, -depth), in, glm::vec2(1.0f, 1.0f), wear),
                        geo::vertex(P(a1, kPR, proud), in, glm::vec2(0.0f, 1.0f), wear), in);
    }
    m.kind = surface_kind::kVoid;
    const glm::vec3 back = c - n * depth;
    for (int i = 0; i < seg; ++i) {
        const float a0 = kTwoPi * (float)i / (float)seg;
        const float a1 = kTwoPi * (float)(i + 1) / (float)seg;
        geo::triFacing(m, geo::vertex(back, n, glm::vec2(0.5f, 0.5f), 0.0f),
                       geo::vertex(P(a0, kPR, -depth), n, glm::vec2(0.0f, 0.0f), 0.0f),
                       geo::vertex(P(a1, kPR, -depth), n, glm::vec2(1.0f, 0.0f), 0.0f), n);
    }
    m.kind = surface_kind::kSteel;
}

// Piers of one porthole row (the wall bands above/below the row are emitted by the
// caller, so the row lines up with the square holes exactly).
void portholeRow(MeshData& m, const Wall& w, float t0, float t1, const std::vector<float>& centers, float yc) {
    float prev = t0;
    for (float c : centers) {
        const float a = c - kPHole;
        if (a > prev + 0.03f)
            band(m, w, columnsBetween(prev, a, {}, kStep), Height{nullptr, yc - kPHole},
                 Height{nullptr, yc + kPHole});
        prev = c + kPHole;
    }
    if (prev < t1 - 0.03f)
        band(m, w, columnsBetween(prev, t1, {}, kStep), Height{nullptr, yc - kPHole},
             Height{nullptr, yc + kPHole});
    for (float c : centers) porthole(m, w, c, yc, wearAt(c, yc));
}

void portholeTier(MeshData& m, const Wall& w, float t0, float t1, const Height& bot, const Height& top,
                  const std::vector<float>& row1, const std::vector<float>& row2) {
    std::vector<float> cuts;
    for (float c : row1) {
        cuts.push_back(c - kPHole);
        cuts.push_back(c + kPHole);
    }
    const std::vector<float> cols = columnsBetween(t0, t1, cuts, kStep);
    band(m, w, cols, bot, Height{nullptr, kPRowY[0] - kPHole});
    band(m, w, cols, Height{nullptr, kPRowY[0] + kPHole}, Height{nullptr, kPRowY[1] - kPHole});
    band(m, w, cols, Height{nullptr, kPRowY[1] + kPHole}, top);
    portholeRow(m, w, t0, t1, row1, kPRowY[0]);
    portholeRow(m, w, t0, t1, row2, kPRowY[1]);
}

// A tier of rectangular openings: solid bands above/below, piers between the windows
// and a recess + frame for every opening.
void windowTier(MeshData& m, const Wall& w, float t0, float t1, const Height& bot, const Height& top,
                const std::vector<float>& centers, float halfW, const Height& winBot, const Height& winTop,
                float depth, bool mullions, MeshData* crust=nullptr) {
    std::vector<float> cuts;
    for (float c : centers) {
        cuts.push_back(c - halfW);
        cuts.push_back(c + halfW);
    }
    // Subdivide the long edges above and below the window rows so
    // that all three belt courses follow the dented side plating.
    const float pitch=!w.front && (w.half==aHalf || w.half==bHalf) ? .38f : kStep;
    const std::vector<float> cols = columnsBetween(t0, t1, cuts, pitch);
    band(m, w, cols, bot, winBot);
    band(m, w, cols, winTop, top);
    float prev = t0;
    for (float c : centers) {
        const float a = c - halfW;
        if (a > prev + 0.03f) band(m, w, columnsBetween(prev, a, {}, kStep), winBot, winTop);
        prev = c + halfW;
    }
    if (prev < t1 - 0.03f) band(m, w, columnsBetween(prev, t1, {}, kStep), winBot, winTop);
    for (float c : centers) {
        opening(m, w, c - halfW, c + halfW, winBot.at(c), winTop.at(c), depth, true, mullions, 0.07f, 0.03f, crust);
    }
}

// A protruding belt course (cornice) along a wall: a shallow shadow line where a deck
// used to meet the plating. Three faces (out, up, down) so it reads from every side.
void beltCourse(MeshData& m, const Wall& w, float t0, float t1, float y, float out, float height) {
    const std::vector<float> cols = columnsBetween(t0, t1, {}, w.front?2.4f:.35f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    for (size_t i = 0; i + 1 < cols.size(); ++i) {
        const float a = cols[i], b = cols[i + 1];
        const glm::vec3 na = w.outward(a), nb = w.outward(b);
        const glm::vec3 no = glm::normalize(na + nb);
        const float wv = wearAt(0.5f * (a + b), y);
        const glm::vec3 pa0 = w.pos(a, y) + na * out, pa1 = w.pos(a, y + height) + na * out;
        const glm::vec3 pb0 = w.pos(b, y) + nb * out, pb1 = w.pos(b, y + height) + nb * out;
        geo::quadFacing(m, geo::vertex(pa0, na, glm::vec2(a, y), wv), geo::vertex(pb0, nb, glm::vec2(b, y), wv),
                        geo::vertex(pb1, nb, glm::vec2(b, y + height), wv),
                        geo::vertex(pa1, na, glm::vec2(a, y + height), wv), no);
        const glm::vec3 ta = w.pos(a, y + height), tb = w.pos(b, y + height);
        geo::quadFacing(m, geo::vertex(ta, up, glm::vec2(a, 0.0f), wv), geo::vertex(tb, up, glm::vec2(b, 0.0f), wv),
                        geo::vertex(pb1, up, glm::vec2(b, 1.0f), wv),
                        geo::vertex(pa1, up, glm::vec2(a, 1.0f), wv), up);
        const glm::vec3 ba = w.pos(a, y), bb = w.pos(b, y);
        geo::quadFacing(m, geo::vertex(ba, down, glm::vec2(a, 0.0f), wv),
                        geo::vertex(pa0, down, glm::vec2(a, 1.0f), wv),
                        geo::vertex(pb0, down, glm::vec2(b, 1.0f), wv),
                        geo::vertex(bb, down, glm::vec2(b, 0.0f), wv), down);
    }
}

// A horizontal ledge (the step between two tiers), facing up.
void ledge(MeshData& m, float side, float (*xin)(float), float (*xout)(float), float y,
           const std::vector<float>& cols) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (size_t i = 0; i + 1 < cols.size(); ++i) {
        const float s0 = cols[i], s1 = cols[i + 1];
        const float wv = wearAt(0.5f * (s0 + s1), y);
        geo::quadFacing(m, geo::vertex(glm::vec3(side * xin(s0), y, kZ0 + s0), up, glm::vec2(s0, xin(s0)), wv),
                        geo::vertex(glm::vec3(side * xin(s1), y, kZ0 + s1), up, glm::vec2(s1, xin(s1)), wv),
                        geo::vertex(glm::vec3(side * xout(s1), y, kZ0 + s1), up, glm::vec2(s1, xout(s1)), wv),
                        geo::vertex(glm::vec3(side * xout(s0), y, kZ0 + s0), up, glm::vec2(s0, xout(s0)), wv), up);
    }
}

// ===========================================================================
// side walls: C / B / A tiers, ledges and the boat-deck coaming
// ===========================================================================
void buildSideWalls(MeshData& m,MeshData* crust) {
    std::vector<float> aCenters, bCenters, pRow1, pRow2;
    for (float c = kS0 + 1.6f; c <= kS1 - 1.5f; c += kAPitch) aCenters.push_back(c);
    for (float c = kS0 + 1.5f; c <= kS1 - 1.5f; c += kBPitch) bCenters.push_back(c);
    for (float c = kS0 + 2.2f; c <= kS1 - 1.2f; c += kPPitch) pRow1.push_back(c);
    for (float c = kS0 + 2.2f + 1.1f; c <= kS1 - 1.2f; c += kPPitch) pRow2.push_back(c);

    const std::vector<float> ledgeCols = columnsBetween(kS0, kS1, {}, .35f);

    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;

        const size_t start=m.vertices.size();
        // ---- C deck: two rows of portholes in a tall plate --------------------
        {
            const Wall w = sideWall(cHalf, side);
            portholeTier(m, w, kS0, kS1, Height{&lowerBase, 0.0f}, Height{nullptr, kCDeckY}, pRow1, pRow2);
        }
        // ---- B deck: square balcony-suite windows -----------------------------
        {
            const Wall w = sideWall(bHalf, side);
            // Split the starboard wall, leaving two missing windows and
            // the sheared pier between them. The room owns the ragged lip.
            const float split=manifest::centerZ-kZ0;
            auto tier=[&](float lo,float hi) {
                std::vector<float> windows;
                for(float c:bCenters)
                    if(c-kBW>lo && c+kBW<hi) windows.push_back(c);
                windowTier(m,w,lo,hi,Height{nullptr,kCDeckY},Height{nullptr,kBDeckY},
                           windows,kBW,Height{nullptr,kBY0},Height{nullptr,kBY1},.18f,false,crust);
            };
            if (side>0) {
                tier(kS0,split-manifest::cutHalf);
                tier(split+manifest::cutHalf,kS1);
            } else tier(kS0,kS1);
            // vertical framing at every other pier
            for (size_t i = 1; i + 1 < bCenters.size(); i += 2) {
                const float s = 0.5f * (bCenters[i] + bCenters[i + 1]);
                if(side>0 && std::abs(s-split)<manifest::cutHalf+.09f) continue;
                boxEdges(m, w.pos(s - 0.07f, kCDeckY + 0.04f), glm::vec3(0.0f, 0.0f, 0.14f),
                         glm::vec3(0.0f, kBDeckY - kCDeckY - 0.08f, 0.0f),
                         glm::vec3(side * 0.055f, 0.0f, 0.0f), wearAt(s, 15.5f));
            }
        }
        // ---- A deck: the long enclosed promenade ------------------------------
        {
            const Wall w = sideWall(aHalf, side);
            const auto gap=rift::opening(side);
            auto span=[&](float lo,float hi) {
                std::vector<float> centres;
                for(float c:aCenters)
                    if(c-kAW>lo && c+kAW<hi) centres.push_back(c);
                windowTier(m,w,lo,hi,Height{nullptr,kBDeckY},Height{nullptr,kATopY},centres,kAW,
                           Height{nullptr,kAY0},Height{nullptr,kAY1},.25f,true,crust);
            };
            span(kS0,gap.first);
            span(gap.last,kS1);
            rift::gallery(m,gap,crust);
            // slim pilasters on every pier of the promenade band
            for (size_t i = 0; i + 1 < aCenters.size(); ++i) {
                const float s = 0.5f * (aCenters[i] + aCenters[i + 1]);
                if(s>gap.first-.01f && s<gap.last+.01f)continue;
                boxEdges(m, w.pos(s - 0.06f, kBDeckY + 0.03f), glm::vec3(0.0f, 0.0f, 0.12f),
                         glm::vec3(0.0f, kATopY - kBDeckY - 0.06f, 0.0f),
                         glm::vec3(side * 0.06f, 0.0f, 0.0f), wearAt(s, 18.5f));
            }
        }
        // ---- boat-deck coaming: solid bulwark plate at the deck edge ----------
        {
            const Wall w = sideWall(dHalf, side);
            const auto gap=rift::opening(side);
            for(auto span:{columnsBetween(kS0,gap.first,{},.35f),columnsBetween(gap.last,kS1,{},.35f)})
                band(m,w,span,Height{nullptr,kATopY},Height{nullptr,kBoatDeckY});
        }
        // ---- belt courses: the horizontal shadow lines that make the stack read
        beltCourse(m, sideWall(cHalf, side), kS0, kS1, kCDeckY - 0.17f, 0.12f, 0.15f);
        beltCourse(m, sideWall(bHalf, side), kS0, kS1, kBDeckY - 0.17f, 0.12f, 0.15f);
        const auto gap=rift::opening(side);
        beltCourse(m, sideWall(aHalf, side), kS0, gap.first, kATopY - 0.17f, 0.12f, 0.15f);
        beltCourse(m, sideWall(aHalf, side), gap.last, kS1, kATopY - 0.17f, 0.12f, 0.15f);
        // ---- ledges between the tiers ----------------------------------------
        ledge(m, side, bHalf, cHalf, kCDeckY, ledgeCols);          // C->B step
        ledge(m, side, aHalf, bHalf, kBDeckY, ledgeCols);          // B->A step
        ledge(m, side, aHalf, dHalf, kATopY, columnsBetween(kS0,gap.first,{},.46f));
        ledge(m, side, aHalf, dHalf, kATopY, columnsBetween(gap.last,kS1,{},.46f));
        promenade::damage(m,start,side);
    }
}

// The shoulder ledge sits on wellTop(s), so it follows that curve instead of a level.
void buildShoulderLedges(MeshData& m) {
    const std::vector<float> cols = columnsBetween(kS0, kS1, {}, 2.2f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;
        for (size_t i = 0; i + 1 < cols.size(); ++i) {
            const float s0 = cols[i], s1 = cols[i + 1];
            const float y0 = ledgeBase(s0), y1 = ledgeBase(s1);
            const float wv = clamp01(0.20f + 0.8f * wearAt(0.5f * (s0 + s1), y0));
            geo::quadFacing(
                m, geo::vertex(glm::vec3(side * cHalf(s0), y0, kZ0 + s0), up, glm::vec2(s0, 0.0f), wv),
                geo::vertex(glm::vec3(side * cHalf(s1), y1, kZ0 + s1), up, glm::vec2(s1, 0.0f), wv),
                geo::vertex(glm::vec3(side * bulwarkInner(s1), y1, kZ0 + s1), up, glm::vec2(s1, 1.0f), wv),
                geo::vertex(glm::vec3(side * bulwarkInner(s0), y0, kZ0 + s0), up, glm::vec2(s0, 1.0f), wv), up);
        }
    }
}

// ===========================================================================
// forward bulkhead at s = 61: the face that rises behind the well deck
// ===========================================================================
void buildFrontBulkhead(MeshData& m) {
    const Wall w = frontWall(kFrontZ);
    const float halfBase = bulwarkInner(kS0) + 0.02f;
    const float halfC = cHalf(kS0);
    const float yBase = wellFloor(kS0) - 0.55f;
    const float yBulk = wellTop(kS0) + 0.02f;

    // ---- under the shoulder ledge: the well deck's aft bulkhead with two dark
    //      doorways into the tween deck (their sills sit on the well-deck floor) ----
    {
        const float doorA[2] = {-6.4f, 4.6f};
        const float doorB[2] = {-4.6f, 6.4f};
        band(m, w, columnsBetween(-halfBase, doorA[0], {}, 1.5f), Height{nullptr, yBase}, Height{nullptr, yBulk});
        band(m, w, columnsBetween(doorA[1], doorB[0], {}, 1.5f), Height{nullptr, yBase}, Height{nullptr, yBulk});
        band(m, w, columnsBetween(doorB[1], halfBase, {}, 1.5f), Height{nullptr, yBase}, Height{nullptr, yBulk});
        for (int d = 0; d < 2; ++d) {
            band(m, w, columnsBetween(doorA[d], doorB[d], {}, 1.2f), Height{nullptr, yBulk - 0.05f},
                 Height{nullptr, yBulk + 0.02f});
            opening(m, w, doorA[d], doorB[d], yBase + 0.02f, yBulk - 0.06f, 0.45f, false, false, 0.0f, 0.0f);
        }
    }
    // ---- C deck face: a short porthole row over the well deck ------------------
    {
        std::vector<float> centers;
        for (int i = -3; i <= 3; ++i) centers.push_back((float)i * 2.5f);
        const float yc = 12.55f;
        const std::vector<float> cols = columnsBetween(-halfC, halfC, {}, kStep);
        band(m, w, cols, Height{nullptr, yBulk}, Height{nullptr, yc - kPHole});
        band(m, w, cols, Height{nullptr, yc + kPHole}, Height{nullptr, kCDeckY});
        portholeRow(m, w, -halfC, halfC, centers, yc);
    }
    // ---- B deck face: square windows -----------------------------------------
    {
        std::vector<float> centers;
        for (int i = -4; i <= 4; ++i) centers.push_back((float)i * 2.4f);
        windowTier(m, w, -bHalf(kS0), bHalf(kS0), Height{nullptr, kCDeckY}, Height{nullptr, kBDeckY}, centers,
                   kBW, Height{nullptr, kBY0}, Height{nullptr, kBY1}, 0.18f, false);
    }
    // ---- A deck face: the promenade band runs across the front too -------------
    {
        std::vector<float> centers;
        for (int i = -4; i <= 4; ++i) centers.push_back((float)i * 2.2f);
        windowTier(m, w, -aHalf(kS0), aHalf(kS0), Height{nullptr, kBDeckY}, Height{nullptr, kATopY}, centers,
                   kAW, Height{nullptr, kAY0}, Height{nullptr, kAY1}, 0.25f, true);
    }
    // ---- boat-deck coaming across the front -----------------------------------
    {
        const std::vector<float> cols = columnsBetween(-dHalf(kS0), dHalf(kS0), {}, 1.8f);
        band(m, w, cols, Height{nullptr, kATopY}, Height{nullptr, kBoatDeckY});
    }
    // ---- belt courses across the front (deck-level shadow lines) ---------------
    {
        const Wall wf = frontWall(kFrontZ);
        beltCourse(m, wf, -cHalf(kS0) + 0.15f, cHalf(kS0) - 0.15f, kCDeckY - 0.17f, 0.12f, 0.15f);
        beltCourse(m, wf, -bHalf(kS0) + 0.15f, bHalf(kS0) - 0.15f, kBDeckY - 0.17f, 0.12f, 0.15f);
        beltCourse(m, wf, -aHalf(kS0) + 0.15f, aHalf(kS0) - 0.15f, kATopY - 0.15f, 0.12f, 0.13f);
    }
    // ---- vertical pilasters between the front windows -------------------------
    for (float x : {-7.7f, -3.3f, 3.3f, 7.7f}) {
        if (std::abs(x) > halfC - 0.2f) continue;
        boxEdges(m, glm::vec3(x - 0.10f, yBulk + 0.05f, kFrontZ), glm::vec3(0.20f, 0.0f, 0.0f),
                 glm::vec3(0.0f, kBoatDeckY - yBulk - 0.10f, 0.0f), glm::vec3(0.0f, 0.0f, -0.10f),
                 wearAt(x, 16.0f));
    }

    // ---- bridge-wing platforms and the ruined wheelhouse stub -----------------
    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;
        const float xin = side * kWheelHalf, xout = side * 11.9f;
        const float zf = kZ0 + kS0;
        // platform slab
        boxEdges(m, glm::vec3(xin, 21.02f, zf + 1.15f), glm::vec3(xout - xin, 0.0f, 0.0f),
                 glm::vec3(0.0f, 0.26f, 0.0f), glm::vec3(0.0f, 0.0f, 2.35f), 0.35f);
        // low parapet on the outer edge and across the front of the wing
        boxEdges(m, glm::vec3(xout - side * 0.06f, 21.28f, zf + 1.20f), glm::vec3(0.0f, 0.38f, 0.0f),
                 glm::vec3(0.0f, 0.0f, 2.2f), glm::vec3(side * 0.06f, 0.0f, 0.0f), 0.5f);
        boxEdges(m, glm::vec3(side * 6.6f, 21.28f, zf + 1.18f), glm::vec3(xout - side * 6.6f, 0.0f, 0.0f),
                 glm::vec3(0.0f, 0.30f, 0.0f), glm::vec3(0.0f, 0.0f, 0.06f), 0.55f);
        // brackets under the overhanging wing
        geo::cylinder(m, glm::vec3(xout - side * 0.25f, 20.95f, zf + 2.3f),
                      glm::vec3(side * dHalf(kS0 + 1.0f) - side * 0.05f, 19.85f, zf + 2.3f), 0.075f, 0.06f,
                      6, 0.5f);
    }
    // wheelhouse front fragment (jagged, broken in the middle by a doorway; the two
    // bridge windows survive on either side of it - the one bit of the wheelhouse that
    // still reads above the boat deck)
    {
        const Wall wn = frontWall(kZ0 + kS0 + 1.9f);
        windowTier(m, wn, -kWheelHalf, -0.8f, Height{&wheelFrontBot, 0.0f}, Height{&wheelFrontTop, 0.0f},
                   {-3.35f}, 0.55f, Height{&wheelWinBot, 0.0f}, Height{&wheelWinTop, 0.0f}, 0.16f, false);
        windowTier(m, wn, 0.8f, kWheelHalf, Height{&wheelFrontBot, 0.0f}, Height{&wheelFrontTop, 0.0f},
                   {3.35f}, 0.55f, Height{&wheelWinBot, 0.0f}, Height{&wheelWinTop, 0.0f}, 0.16f, false);
        opening(m, wn, -0.8f, 0.8f, deckY(kS0 + 1.9f, 0.0f) + 0.03f, deckY(kS0 + 1.9f, 0.0f) + 1.55f, 0.5f,
                false, false, 0.0f, 0.0f);
        // wheelhouse side stubs, broken in their middle
        for (int si = 0; si < 2; ++si) {
            const float side = si == 0 ? 1.0f : -1.0f;
            const Wall ws = sideWall(wheelHalf, side);
            band(m, ws, columnsBetween(kS0 + 1.9f, kS0 + 5.2f, {}, 1.0f), Height{&wheelSideBot, 0.0f},
                 Height{&wheelSideTop, 0.0f});
            band(m, ws, columnsBetween(kS0 + 6.4f, kS0 + 8.6f, {}, 1.0f), Height{&wheelSideBot, 0.0f},
                 Height{&wheelSideTop, 0.0f});
            // bent frames still standing where the side wall tore away
            for (int k = 0; k < 3; ++k) {
                const float s = kS0 + 2.6f + 2.1f * (float)k;
                const glm::vec3 foot(side * (kWheelHalf + 0.02f), deckY(s, kWheelHalf) + 0.1f, kZ0 + s);
                std::vector<glm::vec3> path = {foot, foot + glm::vec3(side * 0.10f, 1.1f, 0.05f),
                                               foot + glm::vec3(side * 0.35f, 1.9f + 0.3f * (float)k, 0.2f)};
                geo::tube(m, path, 0.055f, 5, 0.55f);
            }
        }
    }
}

// ===========================================================================
// boat deck: cambered plate with three funnel holes cut at the exact ellipses,
// plus a near-black shaft backing under each (the skirts are boatdeck.cpp's)
// ===========================================================================
bool inFunnelRect(float s, float x) {
    if (std::abs(x) > 5.2f) return false;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(s - kFunnelS[i]) <= 3.8f) return true;
    }
    return false;
}

void funnelBacking(MeshData& m, float fs) {
    const int seg = 20;
    const float hx = 2.7f, hz = 1.9f;
    const glm::vec3 c(0.0f, 19.0f, kZ0 + fs);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    m.kind = surface_kind::kVoid;
    for (int i = 0; i < seg; ++i) {
        const float a0 = kTwoPi * (float)i / (float)seg;
        const float a1 = kTwoPi * (float)(i + 1) / (float)seg;
        geo::triFacing(m, geo::vertex(c, up, glm::vec2(0.5f, 0.5f), 0.0f),
                       geo::vertex(c + glm::vec3(std::cos(a0) * hx, 0.0f, std::sin(a0) * hz), up,
                                   glm::vec2(0.0f, 0.0f), 0.0f),
                       geo::vertex(c + glm::vec3(std::cos(a1) * hx, 0.0f, std::sin(a1) * hz), up,
                                   glm::vec2(1.0f, 0.0f), 0.0f), up);
    }
    m.kind = surface_kind::kSteel;
}

void deckQuad(MeshData& m, float s0, float s1, float x00, float x01, float x10, float x11) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 a(x00, deckY(s0, x00), kZ0 + s0);
    const glm::vec3 b(x01, deckY(s1, x01), kZ0 + s1);
    const glm::vec3 c(x11, deckY(s1, x11), kZ0 + s1);
    const glm::vec3 d(x10, deckY(s0, x10), kZ0 + s0);
    const float wv = wearAt(0.5f * (s0 + s1), 0.5f * (x00 + x11));
    geo::quadFacing(m, geo::vertex(a, up, glm::vec2(a.x, a.z), wv), geo::vertex(b, up, glm::vec2(b.x, b.z), wv),
                    geo::vertex(c, up, glm::vec2(c.x, c.z), wv), geo::vertex(d, up, glm::vec2(d.x, d.z), wv),
                    up);
}

// The flush annulus that turns the rectangular grid hole into the exact funnel ellipse.
void funnelAnnulus(MeshData& m, float fs) {
    const int seg = 40;
    const float hx = kFunnelHalfX, hz = kFunnelHalfZ;   // 3.7 x 2.45 ellipse
    const float rx = 5.2f, rz = 3.8f;                   // grid-hole half sizes
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto rectPt = [&](float a) {
        const float c = std::cos(a), s = std::sin(a);
        const float tx = std::abs(c) > 1e-4f ? rx / std::abs(c) : 1e9f;
        const float tz = std::abs(s) > 1e-4f ? rz / std::abs(s) : 1e9f;
        const float t = std::min(tx, tz);
        return glm::vec2(c * t, s * t);
    };
    for (int i = 0; i < seg; ++i) {
        const float a0 = kTwoPi * (float)i / (float)seg;
        const float a1 = kTwoPi * (float)(i + 1) / (float)seg;
        const glm::vec2 r0 = rectPt(a0), r1 = rectPt(a1);
        const glm::vec2 e0(hx * std::cos(a0), hz * std::sin(a0));
        const glm::vec2 e1(hx * std::cos(a1), hz * std::sin(a1));
        const glm::vec3 p0(r0.x, deckY(fs + r0.y, r0.x), kZ0 + fs + r0.y);
        const glm::vec3 p1(r1.x, deckY(fs + r1.y, r1.x), kZ0 + fs + r1.y);
        const glm::vec3 q0(e0.x, deckY(fs + e0.y, e0.x), kZ0 + fs + e0.y);
        const glm::vec3 q1(e1.x, deckY(fs + e1.y, e1.x), kZ0 + fs + e1.y);
        const float wv = wearAt(fs, q0.x);
        geo::quadFacing(m, geo::vertex(p0, up, glm::vec2(p0.x, p0.z), wv),
                        geo::vertex(q0, up, glm::vec2(q0.x, q0.z), wv),
                        geo::vertex(q1, up, glm::vec2(q1.x, q1.z), wv),
                        geo::vertex(p1, up, glm::vec2(p1.x, p1.z), wv), up);
    }
}

// Grand-staircase skylight breach (scene/interior_stairs.cpp owns the drum and the
// dome ribs). The hole has to be cut here because the boat-deck plate is baked here.
constexpr float kDomeS0 = 85.2f;      // = world z 79.2
constexpr float kDomeS1 = 94.8f;      // = world z 88.8
constexpr float kDomeHalfX = 4.2f;

// Deck plating peeled up and torn inwards around the skylight breach.
void domeDeckTears(MeshData& m) {
    struct Flap {
        float s, x0, x1, lift, out;
        int edge;      // 0 = fore edge, 1 = aft edge, 2 = side
    };
    const Flap flaps[] = {
        {kDomeS0 + 0.25f, -3.9f, -2.0f, 0.55f, 0.65f, 0},
        {kDomeS0 - 0.20f, 0.6f, 2.9f, 0.40f, 0.55f, 0},
        {kDomeS1 - 0.30f, -3.2f, -0.6f, 0.60f, 0.70f, 1},
        {kDomeS1 + 0.15f, 1.4f, 3.6f, 0.35f, 0.50f, 1},
        {-1.0f, 0.0f, 0.0f, 0.00f, 0.00f, 2},   // placeholder slot, unused (keeps size stable)
    };
    for (const Flap& f : flaps) {
        if (f.edge == 2) continue;
        const float dir = f.edge == 0 ? -1.0f : 1.0f;
        const float y0 = deckY(f.s, 0.5f * (f.x0 + f.x1));
        const glm::vec3 o(f.x0, y0, kZ0 + f.s);
        boxEdges(m, o, glm::vec3(f.x1 - f.x0, 0.0f, 0.0f), glm::vec3(0.0f, 0.05f, 0.0f),
                 glm::vec3(0.0f, f.lift, dir * f.out), 0.55f);
    }
    // two plates bent up on the port/starboard sides
    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;
        const float s0 = side > 0.0f ? 86.6f : 90.2f;
        const float x = side * kDomeHalfX;
        const glm::vec3 o(x, deckY(s0, x), kZ0 + s0);
        boxEdges(m, o, glm::vec3(0.0f, 0.0f, 2.6f), glm::vec3(0.0f, 0.05f, 0.0f),
                 glm::vec3(side * 0.60f, 0.42f, 0.0f), 0.60f);
    }
}

void buildBoatDeck(MeshData& m,MeshData* crust) {
    // station rows: regular pitch plus the exact funnel-hole / skylight boundaries
    std::vector<float> cuts;
    for (int i = 0; i < 3; ++i) {
        cuts.push_back(kFunnelS[i] - 3.8f);
        cuts.push_back(kFunnelS[i] + 3.8f);
    }
    cuts.push_back(kDomeS0);
    cuts.push_back(kDomeS1);
    for(auto gap:{rift::starboard,rift::port}) {
        cuts.push_back(gap.first);
        cuts.push_back(gap.last);
        for(float s=gap.first+.22f;s<gap.last-.08f;s+=.22f)cuts.push_back(s);
    }
    const std::vector<float> rows = columnsBetween(kS0, kS1, cuts, .45f);

    // central strip (fixed x columns, including the funnel-hole / skylight boundaries)
    const std::vector<float> cx = {-5.6f, -5.2f, -4.2f, -3.8f, -3.0f, -2.0f, -1.0f, 0.0f,
                                   1.0f,  2.0f,  3.0f,  3.8f,  4.2f,  5.2f,  5.6f};
    for (size_t j = 0; j + 1 < rows.size(); ++j) {
        const float s0 = rows[j], s1 = rows[j + 1];
        const float sm = 0.5f * (s0 + s1);
        for (size_t i = 0; i + 1 < cx.size(); ++i) {
            const float xm = 0.5f * (cx[i] + cx[i + 1]);
            if (inFunnelRect(sm, xm)) continue;
            // grand-staircase skylight: leave a real hole for the dome light
            if (std::abs(xm) < kDomeHalfX && sm > kDomeS0 && sm < kDomeS1) continue;
            deckQuad(m, s0, s1, cx[i], cx[i], cx[i + 1], cx[i + 1]);
        }
    }
    // outboard strips: follow the boat-deck edge exactly
    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;
        rift::cutEdge(m,rows,side,crust);
        constexpr int divisions=8;
        for (size_t j = 0; j + 1 < rows.size(); ++j) {
            const float s0 = rows[j], s1 = rows[j + 1];
            for(int i=0;i<divisions;++i) {
                auto xAt=[&](float s,int col) { return side*(5.6f+(col/float(divisions))*(rift::edgeWidth(side,s)-5.6f)); };
                const float x00=xAt(s0,i), x01=xAt(s1,i);
                const float x10=xAt(s0,i+1), x11=xAt(s1,i+1);
                deckQuad(m, s0, s1, x00, x01, x10, x11);
            }
        }
    }
    // funnel holes: flush annulus back to the exact ellipse + dark shaft backing.
    // Funnel #2 (kFunnelS[1]) is the boiler-room entrance (scene/interior_boiler.cpp):
    // its throat stays open down to y ~ 19, so no kVoid backing there.
    for (int i = 0; i < 3; ++i) {
        m.kind = surface_kind::kDeck;
        funnelAnnulus(m, kFunnelS[i]);
        if (i == 1) continue;
        m.kind = surface_kind::kDeck;
        funnelBacking(m, kFunnelS[i]);
    }
    // torn plating around the grand-staircase skylight
    m.kind = surface_kind::kSteel;
    domeDeckTears(m);
}

// ===========================================================================
// dark transverse bulkhead just inside the break.  scene/wreckbreak.cpp builds the
// torn cross-section at s = kBreakS; this plate only guarantees that no line of sight
// from aft can get into the hollow shell if the tear is not closed yet.
// ===========================================================================
void buildAftCap(MeshData& m) {
    const float z = kZ0 + kS1 - 0.7f;
    auto plate = [&](float half, float y0, float y1) {
        boxEdges(m, glm::vec3(-half, y0, z), glm::vec3(2.0f * half, 0.0f, 0.0f),
                 glm::vec3(0.0f, y1 - y0, 0.0f), glm::vec3(0.0f, 0.0f, -0.12f), 0.3f);
    };
    plate(cHalf(kS1), wellTop(kS1) - 0.1f, kCDeckY);
    plate(bHalf(kS1), kCDeckY, kBDeckY);
    plate(aHalf(kS1), kBDeckY, kATopY);
}

// ===========================================================================
// collapsed officers' / Marconi-room deckhouse
// ===========================================================================
void buildDeckhouse(MeshData& m) {
    // The interior (floor, bulkheads, furnishings) is built by scene/interior_marconi.cpp;
    // this shell only has to carry the outside of the collapsed officers' / Marconi house.
    // side walls with a few window recesses
    for (int si = 0; si < 2; ++si) {
        const float side = si == 0 ? 1.0f : -1.0f;
        const Wall w = sideWall(houseHalf, side);
        std::vector<float> centers;
        for (float offset : kWindows) centers.push_back(kHouseS0 + offset);
        windowTier(m, w, kHouseS0, kHouseS1, Height{&houseSideBot, 0.0f}, Height{&houseSideTop, 0.0f}, centers,
                   kWinHalf, Height{&houseWinBot, 0.0f}, Height{&houseWinTop, 0.0f}, 0.10f, false);
    }
    // front wall with the doorway
    {
        const Wall w = frontWall(kZ0 + kHouseS0);
        band(m, w, columnsBetween(-kHouseHalf, -1.7f, {}, 1.1f), Height{&houseFrontBot, 0.0f},
             Height{&houseFrontTop, 0.0f});
        band(m, w, columnsBetween(-0.3f, kHouseHalf, {}, 1.1f), Height{&houseFrontBot, 0.0f},
             Height{&houseFrontTop, 0.0f});
        band(m, w, columnsBetween(-1.7f, -0.3f, {}, 0.8f), Height{nullptr, deckY(kHouseS0, 0.0f) + 2.00f},
             Height{&houseFrontTop, 0.0f});
        opening(m, w, -1.7f, -0.3f, deckY(kHouseS0, 0.0f) + 0.04f, deckY(kHouseS0, 0.0f) + 2.00f, 0.35f,
                false, false, 0.0f, 0.0f);
    }
    // rear wall: collapsed to a jagged stub
    {
        const Wall w = frontWall(kZ0 + kHouseS1);
        band(m, w, columnsBetween(-kHouseHalf, kHouseHalf, {}, 1.1f), Height{&houseRearBot, 0.0f},
             Height{&houseRearTop, 0.0f});
    }
    // Torn roof: buckled plates arranged around the collapsed skylight of the Marconi
    // room below (scene/interior_marconi.cpp builds the room's ceiling ring and owns
    // the portal). The clear roof opening above that portal is x -2.0..+2.0,
    // world z 128.9..132.75; every plate is >= 0.14 m above the room ceiling (23.10).
    {
        // forward section, buckled into two overlapping panels
        boxEdges(m, glm::vec3(-4.30f, 23.60f, 125.35f), glm::vec3(4.20f, 0.22f, 0.10f),
                 glm::vec3(0.0f, 0.07f, 0.10f), glm::vec3(0.08f, 0.12f, 3.45f), 0.45f);
        boxEdges(m, glm::vec3(4.30f, 23.45f, 125.40f), glm::vec3(-4.30f, -0.20f, -0.05f),
                 glm::vec3(0.0f, 0.07f, 0.00f), glm::vec3(-0.05f, 0.10f, 3.40f), 0.50f);
        // after section
        boxEdges(m, glm::vec3(-4.30f, 23.50f, 132.80f), glm::vec3(4.25f, 0.18f, 0.12f),
                 glm::vec3(0.0f, 0.07f, 0.05f), glm::vec3(0.06f, 0.10f, 2.75f), 0.48f);
        boxEdges(m, glm::vec3(4.30f, 23.40f, 132.85f), glm::vec3(-4.20f, -0.16f, 0.08f),
                 glm::vec3(0.0f, 0.07f, 0.00f), glm::vec3(-0.06f, 0.10f, 2.70f), 0.52f);
        // side strips left hanging over the skylight shoulders
        boxEdges(m, glm::vec3(-4.30f, 23.55f, 128.95f), glm::vec3(2.30f, 0.24f, 0.10f),
                 glm::vec3(0.0f, 0.07f, 0.06f), glm::vec3(0.05f, 0.12f, 3.75f), 0.55f);
        boxEdges(m, glm::vec3(4.30f, 23.50f, 128.95f), glm::vec3(-2.30f, -0.22f, 0.08f),
                 glm::vec3(0.0f, 0.07f, 0.04f), glm::vec3(-0.05f, 0.10f, 3.75f), 0.55f);
        // one plate torn up and folded back at the after edge of the skylight
        boxEdges(m, glm::vec3(-1.60f, 23.05f, 133.10f), glm::vec3(1.65f, 1.55f, 0.65f),
                 glm::vec3(0.06f, 0.0f, 0.0f), glm::vec3(0.20f, 0.0f, 1.55f), 0.62f);
        // a piece of roof that has slid off and lies across the wall
        boxEdges(m, glm::vec3(-4.70f, 23.35f, 130.40f), glm::vec3(2.00f, -0.35f, 1.40f),
                 glm::vec3(0.0f, 0.06f, 0.0f), glm::vec3(0.90f, 0.10f, 0.30f), 0.55f);
        // bent roof beams still bridging the skylight corners
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 a(-4.3f, 23.42f, 129.0f + 3.2f * (float)k);
            const glm::vec3 c(-1.35f, 23.12f, 129.0f + 2.6f * (float)k);
            geo::tube(m, {a, glm::mix(a, c, 0.5f) + glm::vec3(0.0f, -0.10f, 0.06f), c}, 0.075f, 5, 0.6f);
        }
    }
}

// ===========================================================================
// maintenance ladders between the decks (side walls carry a few of them)
// ===========================================================================
void ladder(MeshData& m, float side, float s, float y0, float y1, float xFace) {
    const float x = side * (xFace + 0.14f);
    const float halfZ = 0.22f;
    // stringers, standing off the wall in the y-z plane
    for (int k = -1; k <= 1; k += 2) {
        std::vector<glm::vec3> path = {glm::vec3(x, y0, kZ0 + s + (float)k * halfZ),
                                       glm::vec3(x + side * 0.02f, y1, kZ0 + s + (float)k * halfZ)};
        geo::tube(m, path, 0.028f, 5, 0.45f);
    }
    // rungs
    const int rungs = std::max(3, (int)std::round((y1 - y0) / 0.30f));
    for (int i = 1; i < rungs; ++i) {
        const float y = y0 + (y1 - y0) * (float)i / (float)rungs;
        geo::tube(m, {glm::vec3(x, y, kZ0 + s - halfZ), glm::vec3(x, y, kZ0 + s + halfZ)}, 0.019f, 4, 0.5f);
    }
}

void buildLadders(MeshData& m) {
    ladder(m, 1.0f, 64.2f, ledgeBase(64.2f) + 0.05f, kCDeckY - 0.15f, cHalf(64.2f));
    ladder(m, 1.0f, 67.2f, kCDeckY + 0.05f, kBDeckY - 0.15f, bHalf(67.2f));
    ladder(m, -1.0f, 112.0f, kCDeckY + 0.05f, kBDeckY - 0.15f, bHalf(112.0f));
    ladder(m, -1.0f, 114.8f, ledgeBase(114.8f) + 0.05f, kCDeckY - 0.15f, cHalf(114.8f));
}

}  // namespace

// ===========================================================================
MeshData build(MeshData* crust) {
    MeshData m;
    m.vertices.reserve(240000);
    m.indices.reserve(360000);
    m.kind = surface_kind::kSteel;

    buildSideWalls(m,crust);
    buildShoulderLedges(m);
    buildFrontBulkhead(m);
    m.kind = surface_kind::kDeck;
    buildBoatDeck(m,crust);
    m.kind = surface_kind::kSteel;
    buildDeckhouse(m);
    buildLadders(m);
    buildAftCap(m);

    rift::settle(m);
    logger::info("superstructure: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace superstructure
