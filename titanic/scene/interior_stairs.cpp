#include "scene/interior_stairs.hpp"
#include "scene/geo.hpp"
#include "scene/landing.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// ===========================================================================
// W3 interior area 2: the first-class Grand Staircase well.
//
// A sealed 18.6 x 14 m hall inside the forward superstructure (world z 74..92.6,
// |x| <= 7) stacked from D deck (y = 11.0) up to the A-deck ceiling (y = 19.8):
//   * four deck slabs (A 19.8 / B 17.0 / C 14.0 / D 11.0) with the open stair well
//     (|x| <= 3.6, z 79.6..88.4) cut through B and C;
//   * the collapsed grand staircase: one broken flight per deck interval with bent
//     stringers, a hanging flight fragment and steps spilling into the well;
//   * the oak balustrade around the well - wood long gone, only a dark silhouette
//     of posts and handrail is left;
//   * a torn steel drum below the boat-deck skylight breach (cut in
//     scene/superstructure.cpp) and the collapsed glass-dome ribs above it: the
//     only light path into the room, and the room's visual memory point;
//   * the transverse beam and hanger the ship's bell used to hang from (s ~ 95).  The
//     bell body itself is a W4 pickup and lives in the artifacts module; its world
//     position is exported by interior_stairs::keyItemPosition();
//   * silt drifts, fallen deck plates, beams, cables and a collapsed chandelier.
//
// Everything is baked in world space; surfaces face into the room and every door is a
// dark-backed recess, so the mesh is closed except for the skylight portal.
// ===========================================================================
namespace interior_stairs {
namespace {

using namespace hull::shape;

// ---------------------------------------------------------------------------
// layout
// ---------------------------------------------------------------------------
constexpr float kA = kPromenadeDeckY;    // 19.80 A-deck ceiling / top of the room
constexpr float kBl = kBDeckY;           // 17.00 B deck
constexpr float kCl = kCDeckY;           // 14.00 C deck
constexpr float kDl = 11.00f;            // 11.00 D deck (room floor)
constexpr float kSlabT = 0.22f;          // deck slab thickness
constexpr float kX = 7.0f;               // interior half width (bulkheads at +-7)
constexpr float kZFore = kZ0 + 80.0f;    // 74.0 forward bulkhead (inner face)
// 92.6 aft bulkhead: pulled in from z = 94.0 so the boiler-room volume (scene/
// interior_boiler.cpp: ceiling from y = 18.98, z >= 92.7) stays clear of this hall.
constexpr float kZAft = kZ0 + 98.6f;
constexpr float kWellX = 3.6f;           // stair-well hole in the B / C slabs
constexpr float kWellZ0 = 79.6f;
constexpr float kWellZ1 = 88.4f;
constexpr float kBreachX = 4.2f;         // skylight breach (A slab + boat deck)
constexpr float kBreachZ0 = 79.2f;
constexpr float kBreachZ1 = 88.8f;
constexpr float kZCentre = 0.5f * (kBreachZ0 + kBreachZ1);
constexpr float kPi = 3.14159265359f;

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------
inline float wearAt(float x, float y, float z) {
    const float n = geo::fbm2(x * 0.29f + z * 0.23f + 4.0f, y * 0.33f + 9.0f, 3);
    const float m = geo::fbm2(x * 1.10f + 11.0f, z * 0.90f + 2.0f, 2);
    return clamp01(0.08f + 0.52f * n + 0.10f * m);
}
inline glm::vec3 V(float x, float y, float z) { return glm::vec3(x, y, z); }

void flatQuad(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
              const glm::vec3& d, const glm::vec3& n, float wear) {
    geo::quadFacing(m, geo::vertex(a, n, glm::vec2(a.x + a.z, a.y), wear),
                    geo::vertex(b, n, glm::vec2(b.x + b.z, b.y), wear),
                    geo::vertex(c, n, glm::vec2(c.x + c.z, c.y), wear),
                    geo::vertex(d, n, glm::vec2(d.x + d.z, d.y), wear), n);
}

void boxAB(MeshData& m, const glm::vec3& lo, const glm::vec3& hi, float wear) {
    const glm::vec3 nx(1.0f, 0.0f, 0.0f), ny(0.0f, 1.0f, 0.0f), nz(0.0f, 0.0f, 1.0f);
    flatQuad(m, V(hi.x, lo.y, lo.z), V(hi.x, lo.y, hi.z), V(hi.x, hi.y, hi.z), V(hi.x, hi.y, lo.z), nx, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, hi.y, lo.z), V(lo.x, hi.y, hi.z), V(lo.x, lo.y, hi.z), -nx, wear);
    flatQuad(m, V(lo.x, hi.y, lo.z), V(hi.x, hi.y, lo.z), V(hi.x, hi.y, hi.z), V(lo.x, hi.y, hi.z), ny, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, lo.y, hi.z), V(hi.x, lo.y, hi.z), V(hi.x, lo.y, lo.z), -ny, wear);
    flatQuad(m, V(lo.x, lo.y, hi.z), V(hi.x, lo.y, hi.z), V(hi.x, hi.y, hi.z), V(lo.x, hi.y, hi.z), nz, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, hi.y, lo.z), V(hi.x, hi.y, lo.z), V(hi.x, lo.y, lo.z), -nz, wear);
}

// Box from one corner and three edge vectors (any orientation).
void boxEdges(MeshData& m, const glm::vec3& o, const glm::vec3& ex, const glm::vec3& ey,
              const glm::vec3& ez, float wear) {
    // The torn plates use oblique axes. A face normal is perpendicular
    // to its two edges, even if the third edge is skewed.
    auto normal=[](glm::vec3 a,glm::vec3 b,glm::vec3 outward) {
        glm::vec3 n=glm::normalize(glm::cross(a,b));
        return glm::dot(n,outward)<0.f ? -n : n;
    };
    const glm::vec3 nx=normal(ey,ez,ex),ny=normal(ez,ex,ey),nz=normal(ex,ey,ez);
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

std::vector<float> axisGrid(float a, float b, float step, const std::vector<float>& extra) {
    std::vector<float> v = {a, b};
    for (float e : extra) {
        if (e > a + 1e-3f && e < b - 1e-3f) v.push_back(e);
    }
    std::sort(v.begin(), v.end());
    std::vector<float> out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) {
            const float p = v[i - 1], q = v[i];
            const int n = std::max(1, (int)std::ceil((q - p) / step));
            for (int k = 1; k < n; ++k) out.push_back(p + (q - p) * (float)k / (float)n);
        }
        out.push_back(v[i]);
    }
    return out;
}

// Slight sag / silt build-up of a horizontal surface.
inline float sagY(float x, float z) {
    return 0.035f * (geo::fbm2(x * 0.33f + 6.0f, z * 0.27f + 3.0f, 2) - 0.5f);
}

// ---------------------------------------------------------------------------
// deck slab with an optional rectangular stair-well hole
// ---------------------------------------------------------------------------
struct Hole {
    bool on = false;
    float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
};

void deckSlab(MeshData& m, float x0, float x1, float z0, float z1, float yTop, const Hole& hole,
              float step) {
    const std::vector<float> ex = hole.on ? std::vector<float>{hole.x0, hole.x1} : std::vector<float>{};
    const std::vector<float> ez = hole.on ? std::vector<float>{hole.z0, hole.z1} : std::vector<float>{};
    const std::vector<float> xs = axisGrid(x0, x1, step, ex);
    const std::vector<float> zs = axisGrid(z0, z1, step, ez);
    auto inside = [&](float x, float z) {
        return hole.on && x > hole.x0 && x < hole.x1 && z > hole.z0 && z < hole.z1;
    };
    // top (silt-covered deck) and bottom (steel ceiling of the deck below)
    for (int side = 0; side < 2; ++side) {
        m.kind = side == 0 ? surface_kind::kDeck : surface_kind::kSteel;
        const glm::vec3 n = side == 0 ? V(0.0f, 1.0f, 0.0f) : V(0.0f, -1.0f, 0.0f);
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            for (size_t i = 0; i + 1 < xs.size(); ++i) {
                if (inside(0.5f * (xs[i] + xs[i + 1]), 0.5f * (zs[j] + zs[j + 1]))) continue;
                glm::vec3 p[4];
                for (int k = 0; k < 4; ++k) {
                    const float x = (k == 0 || k == 3) ? xs[i] : xs[i + 1];
                    const float z = (k < 2) ? zs[j] : zs[j + 1];
                    const float y = yTop + sagY(x, z) - (side == 1 ? kSlabT : 0.0f);
                    p[k] = V(x, y, z);
                }
                flatQuad(m, p[0], p[1], p[2], p[3], n, wearAt(p[0].x, yTop, p[0].z));
            }
        }
    }
    // rims: outer boundary and (if any) the stair-well hole, so the slab is watertight
    m.kind = surface_kind::kSteel;
    auto rimStrip = [&](float xa, float za, float xb, float zb, const glm::vec3& n,
                        const std::vector<float>& ts, bool alongX) {
        for (size_t i = 0; i + 1 < ts.size(); ++i) {
            glm::vec3 p[4];
            for (int k = 0; k < 4; ++k) {
                const float t = (k == 0 || k == 3) ? ts[i] : ts[i + 1];
                const float x = alongX ? t : xa;
                const float z = alongX ? za : t;
                const float y = yTop + sagY(x, z) - (k >= 2 ? kSlabT : 0.0f);
                p[k] = V(x, y, z);
            }
            (void)xb;
            (void)zb;
            flatQuad(m, p[0], p[1], p[2], p[3], n, wearAt(0.5f * (p[0].x + p[2].x), yTop, 0.5f * (p[0].z + p[2].z)));
        }
    };
    rimStrip(x0, z0, x1, z1, V(-1.0f, 0.0f, 0.0f), zs, false);   // x = x0 face
    rimStrip(x1, z0, x1, z1, V(1.0f, 0.0f, 0.0f), zs, false);    // x = x1 face
    rimStrip(x0, z0, x1, z0, V(0.0f, 0.0f, -1.0f), xs, true);    // z = z0 face
    rimStrip(x0, z1, x1, z1, V(0.0f, 0.0f, 1.0f), xs, true);     // z = z1 face
    if (hole.on) {
        rimStrip(hole.x0, hole.z0, hole.x1, hole.z1, V(1.0f, 0.0f, 0.0f),
                 axisGrid(hole.z0, hole.z1, step, {}), false);
        rimStrip(hole.x1, hole.z0, hole.x1, hole.z1, V(-1.0f, 0.0f, 0.0f),
                 axisGrid(hole.z0, hole.z1, step, {}), false);
        rimStrip(hole.x0, hole.z0, hole.x1, hole.z0, V(0.0f, 0.0f, 1.0f),
                 axisGrid(hole.x0, hole.x1, step, {}), true);
        rimStrip(hole.x0, hole.z1, hole.x1, hole.z1, V(0.0f, 0.0f, -1.0f),
                 axisGrid(hole.x0, hole.x1, step, {}), true);
    }
}

// ---------------------------------------------------------------------------
// bulkheads with dark, closed door recesses
// ---------------------------------------------------------------------------
struct DoorRec {
    float t0 = 0.0f, t1 = 0.0f, y0 = 0.0f, y1 = 0.0f;
};

struct WallSpec {
    int axis = 0;             // 0: plane x = fixed (t == world z); 1: plane z = fixed (t == world x)
    float fixed = 0.0f;
    float t0 = 0.0f, t1 = 0.0f;
    float y0 = kDl, y1 = kA;
    glm::vec3 n{0.0f, 0.0f, 1.0f};   // inward normal

    glm::vec3 pos(float t, float y) const {
        return axis == 0 ? glm::vec3(fixed, y, t) : glm::vec3(t, y, fixed);
    }
};

void doorRecess(MeshData& m, const WallSpec& w, const DoorRec& d, float depth) {
    const glm::vec3 tg = w.axis == 0 ? V(0.0f, 0.0f, 1.0f) : V(1.0f, 0.0f, 0.0f);
    const glm::vec3 in = -w.n;
    const float wear = wearAt(0.5f * (d.t0 + d.t1), 0.5f * (d.y0 + d.y1), w.fixed);
    const glm::vec3 p00 = w.pos(d.t0, d.y0), p10 = w.pos(d.t1, d.y0);
    const glm::vec3 p11 = w.pos(d.t1, d.y1), p01 = w.pos(d.t0, d.y1);
    const glm::vec3 q00 = p00 + in * depth, q10 = p10 + in * depth;
    const glm::vec3 q11 = p11 + in * depth, q01 = p01 + in * depth;
    m.kind = surface_kind::kSteel;
    flatQuad(m, p00, p01, q01, q00, tg, wear);          // jamb at t0, faces into the opening
    flatQuad(m, p10, q10, q11, p11, -tg, wear);         // jamb at t1
    flatQuad(m, p01, p11, q11, q01, V(0.0f, -1.0f, 0.0f), wear);   // soffit
    flatQuad(m, p00, q00, q10, p10, V(0.0f, 1.0f, 0.0f), wear);    // sill (closes under the door)
    m.kind = surface_kind::kVoid;
    flatQuad(m, q00, q10, q11, q01, w.n, 0.0f);         // near-black back
    m.kind = surface_kind::kSteel;
    // steel frame standing proud of the wall
    const glm::vec3 ez = w.n * 0.05f;
    boxEdges(m, w.pos(d.t0 - 0.07f, d.y0), tg * 0.14f, V(0.0f, d.y1 - d.y0 + 0.14f, 0.0f), ez, wear);
    boxEdges(m, w.pos(d.t1 - 0.07f, d.y0), tg * 0.14f, V(0.0f, d.y1 - d.y0 + 0.14f, 0.0f), ez, wear);
    boxEdges(m, w.pos(d.t0 - 0.07f, d.y1 - 0.06f), tg * (d.t1 - d.t0 + 0.14f), V(0.0f, 0.12f, 0.0f), ez, wear);
}

void buildWall(MeshData& m, const WallSpec& w, const std::vector<DoorRec>& doors) {
    // y bands split at every door top/bottom
    std::vector<float> ys = {w.y0, w.y1};
    for (const DoorRec& d : doors) {
        if (d.y0 > w.y0 + 1e-3f && d.y0 < w.y1 - 1e-3f) ys.push_back(d.y0);
        if (d.y1 > w.y0 + 1e-3f && d.y1 < w.y1 - 1e-3f) ys.push_back(d.y1);
    }
    std::sort(ys.begin(), ys.end());
    std::vector<float> yb;
    for (float y : ys) {
        if (yb.empty() || y - yb.back() > 1e-3f) yb.push_back(y);
    }
    for (size_t b = 0; b + 1 < yb.size(); ++b) {
        const float ya = yb[b], ye = yb[b + 1];
        std::vector<glm::vec2> cuts;
        for (const DoorRec& d : doors) {
            if (d.y0 <= ya + 1e-3f && d.y1 >= ye - 1e-3f) cuts.push_back(glm::vec2(d.t0, d.t1));
        }
        std::sort(cuts.begin(), cuts.end(), [](const glm::vec2& a, const glm::vec2& c) { return a.x < c.x; });
        // wall segments between the openings
        std::vector<float> ts;
        float cur = w.t0;
        for (const glm::vec2& c : cuts) {
            if (c.x > cur + 1e-3f) {
                const std::vector<float> seg = axisGrid(cur, c.x, 1.25f, {});
                for (float t : seg) ts.push_back(t);
                ts.push_back(cur);   // keep the loop below simple
                cur = std::max(cur, c.y);
            } else {
                cur = std::max(cur, c.y);
            }
        }
        (void)ts;
        auto emitRun = [&](float a, float c) {
            if (c - a < 1e-3f) return;
            const std::vector<float> seg = axisGrid(a, c, 1.25f, {});
            for (size_t i = 0; i + 1 < seg.size(); ++i) {
                const float t0 = seg[i], t1 = seg[i + 1];
                flatQuad(m, w.pos(t0, ya), w.pos(t1, ya), w.pos(t1, ye), w.pos(t0, ye), w.n,
                         wearAt(0.5f * (t0 + t1), 0.5f * (ya + ye), w.fixed));
            }
        };
        cur = w.t0;
        for (const glm::vec2& c : cuts) {
            emitRun(cur, c.x);
            cur = std::max(cur, c.y);
        }
        emitRun(cur, w.t1);
    }
    for (const DoorRec& d : doors) doorRecess(m, w, d, 0.55f);
}

// vertical pilaster standing proud of a wall
void pilaster(MeshData& m, const WallSpec& w, float t, float y0, float y1, float halfW) {
    const glm::vec3 tg = w.axis == 0 ? V(0.0f, 0.0f, 1.0f) : V(1.0f, 0.0f, 0.0f);
    boxEdges(m, w.pos(t - halfW, y0), tg * (2.0f * halfW), V(0.0f, y1 - y0, 0.0f), w.n * 0.10f,
             wearAt(t, y0, w.fixed));
}

// horizontal belt / skirting at a deck level, interrupted by door openings
void wallBelt(MeshData& m, const WallSpec& w, float y, float h, const std::vector<DoorRec>& doors) {
    std::vector<glm::vec2> cuts;
    for (const DoorRec& d : doors) {
        if (d.y0 <= y + 1e-3f && d.y1 >= y + h - 1e-3f) cuts.push_back(glm::vec2(d.t0 - 0.06f, d.t1 + 0.06f));
    }
    std::sort(cuts.begin(), cuts.end(), [](const glm::vec2& a, const glm::vec2& c) { return a.x < c.x; });
    const glm::vec3 tg = w.axis == 0 ? V(0.0f, 0.0f, 1.0f) : V(1.0f, 0.0f, 0.0f);
    auto emitRun = [&](float a, float b) {
        if (b - a < 1e-3f) return;
        const float wear = wearAt(0.5f * (a + b), y, w.fixed);
        const glm::vec3 p0 = w.pos(a, y) + w.n * 0.06f;
        const glm::vec3 p1 = w.pos(b, y) + w.n * 0.06f;
        const glm::vec3 p2 = w.pos(b, y + h) + w.n * 0.06f;
        const glm::vec3 p3 = w.pos(a, y + h) + w.n * 0.06f;
        flatQuad(m, p0, p1, p2, p3, w.n, wear);
        flatQuad(m, p3, p2, w.pos(b, y + h), w.pos(a, y + h), V(0.0f, 1.0f, 0.0f), wear);
        flatQuad(m, p0, w.pos(a, y), w.pos(b, y), p1, V(0.0f, -1.0f, 0.0f), wear);
        (void)tg;
    };
    float cur = w.t0;
    for (const glm::vec2& c : cuts) {
        emitRun(cur, c.x);
        cur = std::max(cur, c.y);
    }
    emitRun(cur, w.t1);
}

// ---------------------------------------------------------------------------
// boat deck surface (must match scene/superstructure.cpp for the skylight rim)
// ---------------------------------------------------------------------------
inline float boatDeckY(float s, float x) {
    const float hw = std::max(0.5f, boatDeckHalf(s));
    const float u = std::min(1.0f, std::abs(x) / hw);
    return kBoatDeckY + kDeckCamber * (1.0f - u * u);
}

// ---------------------------------------------------------------------------
// skylight drum: the short shaft from the A-deck ceiling up to the boat-deck hole
// ---------------------------------------------------------------------------
void skylightDrum(MeshData& m) {
    // inner faces of the shaft, slightly irregular so it reads torn
    const float yLo = kA - 0.32f;
    const float yHi = kBoatDeckY + 0.30f;   // pokes a little above the deck plate
    const int seg = 6;
    m.kind = surface_kind::kSteel;
    // four sides facing into the opening
    for (int side = 0; side < 2; ++side) {
        const float fixed = (side % 2 == 0) ? -kBreachX : kBreachX;
        const glm::vec3 n = (side % 2 == 0) ? V(1.0f, 0.0f, 0.0f) : V(-1.0f, 0.0f, 0.0f);
        for (int i = 0; i < seg; ++i) {
            const float a = kBreachZ0 + (kBreachZ1 - kBreachZ0) * (float)i / (float)seg;
            const float b = kBreachZ0 + (kBreachZ1 - kBreachZ0) * (float)(i + 1) / (float)seg;
            const float yo0 = yHi + 0.10f * (geo::hash1((float)i + 3.0f * (float)side) - 0.5f);
            const float yo1 = yHi + 0.10f * (geo::hash1((float)(i + 1) + 3.0f * (float)side) - 0.5f);
            flatQuad(m, V(fixed, yLo, a), V(fixed, yLo, b), V(fixed, yo1, b), V(fixed, yo0, a), n,
                     wearAt(fixed, yHi, 0.5f * (a + b)));
        }
    }
    for (int side = 0; side < 2; ++side) {
        const float fixed = side == 0 ? kBreachZ0 : kBreachZ1;
        const glm::vec3 n = side == 0 ? V(0.0f, 0.0f, 1.0f) : V(0.0f, 0.0f, -1.0f);
        for (int i = 0; i < seg; ++i) {
            const float a = -kBreachX + 2.0f * kBreachX * (float)i / (float)seg;
            const float b = -kBreachX + 2.0f * kBreachX * (float)(i + 1) / (float)seg;
            const float yo0 = yHi + 0.10f * (geo::hash1((float)i + 17.0f + 3.0f * (float)side) - 0.5f);
            const float yo1 = yHi + 0.10f * (geo::hash1((float)(i + 1) + 17.0f + 3.0f * (float)side) - 0.5f);
            flatQuad(m, V(a, yLo, fixed), V(a, yo0, fixed), V(b, yo1, fixed), V(b, yLo, fixed), n,
                     wearAt(0.5f * (a + b), yHi, fixed));
        }
    }
    // torn rim around the boat-deck hole: covers the cut edge of the deck plate
    std::vector<glm::vec3> path;
    const int rimSeg = 40;
    for (int i = 0; i <= rimSeg; ++i) {
        const float a = 6.2831853f * (float)i / (float)rimSeg;
        const float c = std::cos(a), sn = std::sin(a);
        const float tx = std::abs(c) > 1e-4f ? kBreachX / std::abs(c) : 1e9f;
        const float tz = std::abs(sn) > 1e-4f ? (0.5f * (kBreachZ1 - kBreachZ0)) / std::abs(sn) : 1e9f;
        const float t = std::min(tx, tz);
        const float x = c * t, dz = sn * t;
        const float y = boatDeckY(kZCentre + dz - kZ0, x) + 0.03f;
        path.push_back(V(x, y, kZCentre + dz));
    }
    geo::tube(m, path, 0.11f, 6, 0.55f, false);
    // support brackets under the deck around the skylight
    for (int i = 0; i < 8; ++i) {
        const float a = 6.2831853f * ((float)i + 0.5f) / 8.0f;
        const float x = kBreachX * 1.18f * std::cos(a);
        const float z = kZCentre + 0.5f * (kBreachZ1 - kBreachZ0) * 1.18f * std::sin(a);
        if (std::abs(x) > kX - 0.4f || z < kZFore + 0.3f || z > kZAft - 0.3f) continue;
        boxEdges(m, V(x, yLo, z), V(0.12f, 0.0f, 0.0f), V(0.0f, 0.12f, 0.0f), V(0.0f, 0.0f, 0.30f), 0.6f);
    }
}

// ---------------------------------------------------------------------------
// collapsed glass-dome steel ribs above the boat-deck skylight
// ---------------------------------------------------------------------------
glm::vec2 breachRim(float a) {
    const float c = std::cos(a), sn = std::sin(a);
    const float tx = std::abs(c) > 1e-4f ? kBreachX / std::abs(c) : 1e9f;
    const float tz = std::abs(sn) > 1e-4f ? (0.5f * (kBreachZ1 - kBreachZ0)) / std::abs(sn) : 1e9f;
    const float t = std::min(tx, tz);
    return glm::vec2(c * t, kZCentre + sn * t);
}


// The iron fretwork under the torn skylight survives in sections. The
// same vertical axis and lip as the actual shaft keep it out of the hole.
void skylightTrim(MeshData& m) {
    geo::Rng rng(13034u);
    const auto up=V(0,1,0);
    const float bottom=kA-.30f;
    for(int side=0;side<4;++side) {
        const bool longWall=side<2;
        const float sign=(side&1)?1.f:-1.f;
        const float half=longWall ? (kBreachZ1-kBreachZ0)*.5f : kBreachX;
        const auto tangent=longWall?V(0,0,1):V(1,0,0);
        const auto inward=longWall?V(-sign,0,0):V(0,0,-sign);
        const auto p=V(0,bottom,kZCentre)-inward*(longWall?kBreachX:(kBreachZ1-kBreachZ0)*.5f);
        auto at=[&](float u,float h,float z){return p+tangent*u+up*h+inward*z;};
        m.kind=surface_kind::kShackle;
        for(float h:{.04f,.165f,.84f,1.42f}) {
            auto a=at(-half,h,.061f);
            auto b=at(half,h,.061f);
            geo::cylinder(m,a,b,h<.075f?.066f:.032f,h<.075f?.066f:.032f,8,.54f);
        }
        const int count=longWall ? 15 : 13;
        const float span=2.f*half/count;
        for(int i=0;i<count;++i) {
            const float u=-half+i*span;
            const auto start=at(u,.154f,.07f);
            m.kind=surface_kind::kAnchor;
            boxEdges(m,start-.034f*tangent-.068f*inward,tangent*.068f,up*1.27f,inward*.136f,.47f);
            for(float h:{.25f,.72f,1.23f}) {
                auto a=at(u,h,.113f);
                geo::cylinder(m,a,a+inward*.049f,.027f,.025f,7,.53f);
            }
            // Thin arches, with unmatched ends where a strip broke away.
            if (rng.next()>.19f) {
                m.kind=surface_kind::kShackle;
                std::vector<glm::vec3> curve;
                int stop=rng.next()<.18f ? 6:12;
                for(int j=0;j<=stop;++j) {
                    float t=geo::kTwoPi*.5f*j/12.f;
                    float sag=stop==6 ? .01f*j*j : 0.f;
                    curve.push_back(at(u+span*(.5f-.47f*std::cos(t)),.29f+.45f*std::sin(t)-sag,.112f+.31f*sag));
                }
                geo::tube(m,curve,.019f,5,.42f);
            }
            if(rng.next()>.62f) continue;
            m.kind=surface_kind::kRusticle;
            float uStart=u+span*rng.range(.05f,.56f);
            const float mean=rng.range(.07f,.37f);
            for(int j=0;j<6;++j) {
                auto root=at(uStart+.038f*j,.052f,.081f);
                float h=mean*rng.range(.38f,1.56f);
                float r=.012f+h*.052f;
                geo::tube(m,{root,root-up*(.38f*h)+.017f*inward,
                              root-up*(.8f*h)+.009f*inward,root-up*h+tangent*(rng.signedUnit()*.027f)},
                              {r*1.44f,r,r*.63f,.002f},5,.54f,false,true,true);
            }
        }
    }
}

void dome(MeshData& m) {
    const int ribs = 16;
    const float apexY = kBoatDeckY + 1.95f;
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < ribs; ++i) {
        const float a = 6.2831853f * (float)i / (float)ribs + 0.09f;
        const glm::vec2 r = breachRim(a);
        const float y0 = boatDeckY(r.y - kZ0, r.x) + 0.04f;
        const float broken = geo::hash1((float)i * 3.7f);
        std::vector<glm::vec3> path;
        std::vector<float> radius;
        const int steps = broken < 0.32f ? 3 : 6;
        for (int k = 0; k <= steps; ++k) {
            const float t = (float)k / (float)steps;
            const float f = broken < 0.32f ? t * 0.52f : t;
            const float horiz = 1.0f - 0.93f * f;
            const float x = r.x * horiz;
            const float z = kZCentre + (r.y - kZCentre) * horiz;
            const float y = y0 + (apexY - y0) * std::sin(f * 1.35f);
            path.push_back(V(x, y, z));
            radius.push_back((i % 2 == 0 ? 0.135f : 0.085f) - 0.05f * f);
        }
        if (broken < 0.32f) {
            // bent, hanging tip
            const glm::vec3 last = path.back();
            path.push_back(last + V(0.0f, 0.12f, -0.25f));
            path.push_back(last + V(0.10f, -0.28f, -0.55f));
            radius.push_back(0.045f);
            radius.push_back(0.030f);
        }
        geo::tube(m, path, radius, 5, 0.55f, false, true);
    }
    // apex ring, torn into two arcs
    for (int run = 0; run < 2; ++run) {
        std::vector<glm::vec3> ring;
        const float base = run == 0 ? 0.2f : 3.1f;
        const float span = run == 0 ? 2.6f : 1.9f;
        for (int k = 0; k <= 8; ++k) {
            const float a = base + span * (float)k / 8.0f;
            const float y = apexY + 0.06f - 0.10f * std::sin((float)k * 0.7f);
            ring.push_back(V(std::cos(a) * 0.62f, y, kZCentre + std::sin(a) * 0.72f));
        }
        geo::tube(m, ring, 0.075f, 5, 0.6f);
    }
    // a few cross braces of the glass grid, some bent/hanging
    for (int i = 0; i < 7; ++i) {
        const float a0 = 6.2831853f * (float)i / 7.0f + 0.3f;
        const float a1 = a0 + 0.75f;
        const glm::vec2 r0 = breachRim(a0), r1 = breachRim(a1);
        auto at = [&](const glm::vec2& r, float f) {
            const float horiz = 1.0f - 0.93f * f;
            const float y = boatDeckY(r.y - kZ0, r.x) + (apexY - kBoatDeckY) * std::sin(f * 1.35f);
            return V(r.x * horiz, y + 0.08f * f, kZCentre + (r.y - kZCentre) * horiz);
        };
        const bool hang = geo::hash1((float)i * 9.1f) < 0.45f;
        std::vector<glm::vec3> path;
        if (hang) {
            path = {at(r0, 0.35f), at(r0, 0.5f) + V(0.0f, 0.1f, 0.0f), at(r0, 0.62f) + V(0.0f, -0.35f, -0.2f)};
        } else {
            path = {at(r0, 0.22f), at(r0, 0.55f), at(r1, 0.55f), at(r1, 0.22f)};
        }
        geo::tube(m, path, 0.035f, 4, 0.5f);
    }
    // a rib that tore loose and hangs down inside the well (the postcard shot)
    for (int k = 0; k < 2; ++k) {
        const float a = k == 0 ? 0.7f : 3.9f;
        const glm::vec2 r = breachRim(a);
        const float y0 = boatDeckY(r.y - kZ0, r.x);
        std::vector<glm::vec3> path = {V(r.x, y0 - 0.05f, r.y)};
        path.push_back(V(r.x * 0.72f, y0 - 0.75f, kZCentre + (r.y - kZCentre) * 0.72f));
        path.push_back(V(r.x * 0.40f, y0 - 1.55f, kZCentre + (r.y - kZCentre) * 0.40f));
        path.push_back(V(r.x * 0.16f, y0 - 2.30f, kZCentre + (r.y - kZCentre) * 0.16f + 0.35f));
        std::vector<float> radius = {0.095f, 0.085f, 0.070f, 0.045f};
        geo::tube(m, path, radius, 5, 0.55f, false, true);
        // a shard of frame still bolted to the tip
        boxEdges(m, path.back(), V(0.5f, 0.10f, 0.1f), V(0.0f, 0.05f, 0.0f), V(0.1f, 0.0f, 0.35f), 0.6f);
    }
}

// ---------------------------------------------------------------------------
// broken grand-staircase flights
// ---------------------------------------------------------------------------
void stairFlight(MeshData& m, float yTop, float yBot, float xTop, float xBot, float z0, float z1,
                 int intact, bool hangFragment, uint32_t seed) {
    const int steps = 16;
    const float run = (xBot - xTop) / (float)steps;
    const float rise = (yTop - yBot) / (float)steps;
    m.kind = surface_kind::kTimber;
    if(yTop>kBl) {
        boxAB(m,V(-4.35f,yTop-.186f,z0-.09f),V(xTop+.13f,yTop,z1+.13f),.56f);
    }
    for (int i = 0; i < intact; ++i) {
        const float xa = xTop + run * (float)i;
        const float xb = xa + run;
        const float yt = yTop - rise * (float)(i + 1);
        const float lo = std::min(xa, xb) - 0.01f, hi = std::max(xa, xb) + 0.01f;
        boxAB(m, V(lo, yt - 0.075f, z0), V(hi, yt, z1), wearAt(0.5f * (xa + xb), yt, z0));
        // riser plate, so a flight seen from below reads as a staircase and not a ladder
        boxAB(m, V(xb - 0.04f, yt - rise, z0 + 0.04f), V(xb + 0.04f, yt - 0.06f, z1 - 0.04f),
              wearAt(xb, yt - rise, z0));
    }
    m.kind = surface_kind::kShackle;
    // two stringers along the flight, ending (and drooping) wherever the steps stop
    for (int k = -1; k <= 1; k += 2) {
        const float z = 0.5f * (z0 + z1) + (float)k * (0.5f * (z1 - z0) - 0.12f);
        const float xEnd = xTop + run * (float)intact;
        std::vector<glm::vec3> path = {V(xTop, yTop - 0.10f, z), V(xEnd, yTop - rise * (float)intact - 0.10f, z)};
        std::vector<float> radius = {0.11f, 0.10f};
        if (intact < steps) {
            const glm::vec3 e = path.back();
            const float dir = run > 0.0f ? 1.0f : -1.0f;
            path.push_back(e + V(dir * 0.55f, -0.45f, 0.0f));
            path.push_back(e + V(dir * 0.95f, -1.15f, 0.05f * (float)k));
            radius.push_back(0.085f);
            radius.push_back(0.070f);
        }
        geo::tube(m, path, radius, 5, 0.55f, false, true);
    }
    // handrail remnant on the open side of the intact part
    if (intact >= 4 && yTop<=kBl+.1f) {
        const float z = z0 < kZCentre ? z0 + 0.10f : z1 - 0.10f;
        std::vector<glm::vec3> rail;
        for (int i = 0; i <= std::min(intact, 12); i += 2) {
            const float x = xTop + run * (float)i;
            const float y = yTop - rise * (float)i + 0.95f;
            rail.push_back(V(x, y, z));
        }
        m.kind = surface_kind::kTimber;
        geo::tube(m, rail, 0.051f, 8, 0.4f);
        m.kind = surface_kind::kSteel;
        for (int i = 0; i <= std::min(intact, 12); i += 4) {
            const float x = xTop + run * (float)i;
            const float y = yTop - rise * (float)i;
            geo::tube(m, {V(x, y, z), V(x, y + 0.93f, z)}, 0.028f, 4, 0.4f, false);
        }
    }
    // detached fragment of the flight hanging from the broken end
    if (hangFragment) {
        m.kind = surface_kind::kTimber;
        const float xEnd = xTop + run * (float)intact;
        const float yEnd = yTop - rise * (float)intact;
        const float dir = run > 0.0f ? 1.0f : -1.0f;
        for (int i = 0; i < 4; ++i) {
            const float drop = 0.30f + 0.45f * (float)i;
            const float tilt = 0.30f + 0.07f * (float)i;
            const glm::vec3 o = V(xEnd + dir * (0.25f + 0.4f * (float)i), yEnd - drop, 0.5f * (z0 + z1) - 0.8f);
            boxEdges(m, o, V(dir * 0.46f, -tilt, 0.0f), V(0.0f, 0.07f, 0.0f), V(0.0f, 0.0f, 1.6f), 0.55f);
        }
    }
    if (yTop>kBl+.1f)
        landing::rails(m, V(xTop,yTop,z0+.1f),run,rise,intact,seed);
    else if(hangFragment) {
        float d=run>0.f?1.f:-1.f;
        m.kind=surface_kind::kShackle;
        for(float z:{z0+.29f,z1-.29f}) {
            const auto p=V(xTop+run*intact,yTop-rise*intact,z);
            geo::tube(m,{p,p+V(.33f*d,-.32f,0),p+V(1.1f*d,-1.19f,0),
                         p+V(1.78f*d,-1.93f,.03f)},.042f,5,.58f);
        }
    }
}

// ---------------------------------------------------------------------------
// oak balustrade around the stair well: only the dark silhouette is left
// ---------------------------------------------------------------------------
void balustradeRun(MeshData& m, const glm::vec3& a, const glm::vec3& b, float floorY, uint32_t seed) {
    const glm::vec3 d = b - a;
    const float len = glm::length(glm::vec2(d.x, d.z));
    if (len < 0.3f) return;
    const glm::vec3 dir = d / len;
    const int count = std::max(2, (int)std::round(len / 0.85f));
    const float h = 1.06f;
    m.kind=surface_kind::kShackle;
    // posts (corroded iron) - some missing
    std::vector<float> present;
    for (int i = 0; i <= count; ++i) {
        const float u = (float)i / (float)count;
        const float r = geo::hash1((float)i * 2.3f + (float)seed);
        if (i > 0 && i < count && r < 0.22f) continue;
        const glm::vec3 p = a + dir * (len * u);
        geo::tube(m, {V(p.x, floorY, p.z), V(p.x, floorY + h, p.z)}, 0.030f, 4, 0.45f, false);
        present.push_back(u);
    }
    if (present.size() < 2) return;
    // dark handrail / mid rail silhouette in segments (some bent / hanging)
    for (size_t s = 0; s + 1 < present.size(); ++s) {
        const float u0 = present[s], u1 = present[s + 1];
        if (geo::hash1((float)s * 5.1f + (float)seed * 1.7f) < 0.28f) continue;
        const glm::vec3 p0 = a + dir * (len * u0), p1 = a + dir * (len * u1);
        const float sag = 0.05f * (geo::hash1((float)s + (float)seed) - 0.3f);
        // Fragments of curved wrought iron still attached below the rail.
        m.kind=surface_kind::kShackle;
        float span=glm::length(p1-p0);
        if(span<1.3f) {
            for(int k=0;k<3;++k) {
                if(geo::hash1(k*9.89f+float(s)+seed)<.23f) continue;
                const auto root=p0+dir*((k+.5f)*span/3.f)+V(0,floorY,0);
                geo::tube(m,{root,root+V(0,.37f,0)+.016f*dir,root+V(0,.58f,0)},.015f,5,.5f);
                for(float hand:{-1.f,1.f}) {
                    std::vector<glm::vec3> curl;
                    for(int j=0;j<=11;++j) {
                        float a=j*.39f;
                        float off=(.097f-.002f*j)*std::sin(a);
                        curl.push_back(root+dir*(hand*off)+V(0,.735f-.172f*std::cos(a),0));
                    }
                    geo::tube(m,curl,.011f,5,.48f);
                }
            }
        }
        m.kind = surface_kind::kTimber;
        geo::tube(m, {V(p0.x, floorY + h + sag, p0.z), V(0.5f * (p0.x + p1.x), floorY + h + sag * 1.5f, 0.5f * (p0.z + p1.z)),
                      V(p1.x, floorY + h + sag, p1.z)},
                  0.055f, 4, 0.2f, false);
        geo::tube(m, {V(p0.x, floorY + 0.56f, p0.z), V(p1.x, floorY + 0.56f, p1.z)}, 0.032f, 4, 0.2f, false);
        m.kind = surface_kind::kSteel;
    }
}

// ---------------------------------------------------------------------------
// the ship's bell on its beam
// ---------------------------------------------------------------------------
const glm::vec3 kBellPos(1.0f, 18.05f, 89.1f);

void bell(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // transverse deck beam (torn out of the port wall, still seated in starboard)
    boxEdges(m, V(-6.9f, 18.55f, 89.1f), V(13.6f, 0.0f, 0.0f), V(0.0f, 0.24f, 0.0f), V(0.0f, 0.0f, 0.17f), 0.45f);
    boxEdges(m, V(-6.9f, 18.79f, 88.98f), V(13.6f, 0.0f, 0.0f), V(0.0f, 0.05f, 0.0f), V(0.0f, 0.0f, 0.29f), 0.5f);
    // hanger and crown
    geo::tube(m, {V(kBellPos.x, 18.62f, kBellPos.z), V(kBellPos.x, 18.32f, kBellPos.z)}, 0.035f, 5, 0.5f);
    // The pickable bell body is NOT part of the room mesh: the W4 artifacts module owns
    // it (same world position as interior_stairs::keyItemPosition(), hung from this
    // hanger). Only the beam and the hanger stub live here.
    geo::Frame mountF = geo::frameFromY(V(kBellPos.x, 18.30f, kBellPos.z), V(0.0f, 1.0f, 0.0f), V(1.0f, 0.0f, 0.0f));
    geo::ring(m, mountF, 0.12f, 0.12f, 0.030f, 10, 4, 0.5f);
}

// ---------------------------------------------------------------------------
// collapsed chandelier hanging into the well
// ---------------------------------------------------------------------------
void chandelier(MeshData& m) {
    // The frame hangs to one side of the opening so a submersible can
    // descend through the centre. The links terminate at the hub.
    const auto top=V(.56f,kBoatDeckY+1.96f,kZCentre+.30f);
    const auto hub=V(.91f,17.97f,kZCentre+1.21f);
    const auto up=V(0,1,0);
    auto point=[&](float t) {
        return glm::mix(top,hub,t)+V(.16f,0,.07f)*std::sin(t*3.141593f);
    };
    m.kind=surface_kind::kShackle;
    geo::cylinder(m,top+.085f*up,top-.074f*up,.086f,.068f,10,.53f);
    for(int k=0;k<44;++k) {
        auto a=point(k/44.f),b=point((k+1)/44.f);
        geo::chainLink(m,.5f*(a+b),b-a,k%2 ? V(1,0,0) : V(0,0,1),
                       glm::length(b-a)+.044f,.090f,.013f,.52f);
    }
    geo::cylinder(m,hub+.045f*up,hub-1.15f*up,.041f,.025f,10,.67f);
    for(float h:{0.f,.36f,.69f,1.12f}) {
        glm::vec3 p=hub-up*h;
        geo::cylinder(m,p+up*.058f,p-up*.048f,.09f,.064f,12,.48f);
    }
    auto centre=hub-up*.63f;
    auto lower=centre+V(.018f,-.32f,-.05f);
    auto frame=[&](glm::vec3 o,glm::vec3 n) {
        auto q=geo::frameFromY(o,glm::normalize(n),V(1,0,0));
        std::swap(q.y,q.z); q.z=-q.z;
        return q;
    };
    auto large=frame(centre,V(.24f,1,.17f)),small=frame(lower,V(.20f,1,.22f));
    m.kind=surface_kind::kBronze;
    geo::ring(m,large,.76f,.79f,.027f,40,7,.63f);
    geo::ring(m,small,.441f,.486f,.020f,32,6,.59f);
    geo::lathe(m,geo::frameFromY(hub-up*1.32f,up,V(1,0,0)),
               {{.008f,.0f},{.061f,.065f},{.089f,.105f},{.036f,.171f},{.125f,.208f},
                {.143f,.232f},{.11f,.257f},{.081f,.305f}},16,.49f);
    auto rim=large;
    rim.o+=up*.058f;
    geo::ring(m,rim,.751f,.78f,.014f,40,6,.42f);
    for(int i=0;i<18;++i) {
        const float t=geo::kTwoPi*i/18.f;
        if(i==5 || i==13 || i==14) continue;
        const float h=.08f+.08f*geo::hash1(i+1.5f);
        std::vector<glm::vec3> curve;
        for(int j=0;j<=9;++j) {
            float u=j/9.f;
            float a=t+u*geo::kTwoPi/18.f;
            auto v=large.point(V(.76f*std::cos(a),.79f*std::sin(a),0))-up*(h*std::sin(3.141593f*u));
            curve.push_back(v);
            if(j==4 && i%3!=1) {
                landing::pendant(m,v,.027f+.149f*geo::hash1(i*1.22f));
            }
        }
        m.kind=surface_kind::kShackle;
        geo::tube(m,curve,.009f,5,.53f);
    }
    geo::Rng rng(427u);
    for(int i=0;i<12;++i) {
        float t=geo::kTwoPi*i/12.f;
        auto a=large.point(V(.76f*std::cos(t),.79f*std::sin(t),0));
        auto b=small.point(V(.441f*std::cos(t),.486f*std::sin(t),0));
        auto out=glm::normalize(a-centre);
        m.kind=surface_kind::kBronze;
        if(i%3==0) {
            geo::tube(m,{hub,hub+out*.25f-up*.23f,a},.018f,6,.64f);
            geo::tube(m,{centre,a,b,lower},.018f,6,.53f);
        } else geo::tube(m,{a,b},.009f,5,.76f);
        if(i==2 || i==5 || i==6 || i==10) continue;
        // Collapsed lamp holders and short strings of encrusted pendants.
        auto end=a+out*.124f+up*(.083f+rng.signedUnit()*.094f);
        m.kind=surface_kind::kSteel;
        geo::tube(m,{a,a+out*.091f-up*.024f,end},.018f,6,.44f);
        m.kind=surface_kind::kBronze;
        geo::cylinder(m,end,end+up*.074f,.046f,.059f,9,.58f);
        geo::cylinder(m,end+up*.074f,end+up*.098f,.061f,.036f,9,.52f);
        m.kind=surface_kind::kShackle;
        for(auto p:{a,b}) {
            float length=rng.range(.083f,.34f);
            geo::tube(m,{p,p-up*length},.007f,4,.64f);
            for(float h=.038f;h<length;h+=.047f)
                geo::blob(m,p-h*up,{.019f,.025f,.019f},.16f,rng.nextU32(),4,5,.5f);
        }
    }
}

// ---------------------------------------------------------------------------
// debris, silt and torn plates
// ---------------------------------------------------------------------------
void glassShard(MeshData& m, const glm::vec3& c, float size, float yaw, float pitch, float wear) {
    const glm::vec3 a = V(std::cos(yaw), 0.0f, std::sin(yaw));
    const glm::vec3 b = glm::normalize(glm::cross(V(0.0f, 1.0f, 0.0f), a) * std::cos(pitch) + V(0.0f, std::sin(pitch), 0.0f));
    const glm::vec3 p0 = c + a * size;
    const glm::vec3 p1 = c - a * size * 0.6f + b * size * 0.7f;
    const glm::vec3 p2 = c - a * size * 0.8f - b * size * 0.5f;
    const glm::vec3 p3 = c + a * size * 0.2f - b * size * 0.9f;
    const glm::vec3 n = glm::normalize(glm::cross(p1 - p0, p2 - p0));
    geo::quadFacing(m, geo::vertex(p0, n, glm::vec2(0.0f), wear), geo::vertex(p1, n, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(p2, n, glm::vec2(1.0f, 1.0f), wear), geo::vertex(p3, n, glm::vec2(0.0f, 1.0f), wear), n);
}

void debris(MeshData& m) {
    geo::Rng rng(90210u);
    // deck plates that sagged / fell into the well
    struct Plate { float x, y, z, sx, sz, yaw, tilt; };
    // plates lie on the floors where silt caught them; two still hang off the well edge
    const Plate plates[] = {
        {-2.2f, 10.99f, 83.0f, 2.2f, 1.7f, 0.4f, 0.05f},  {1.8f, 10.98f, 85.5f, 1.9f, 1.5f, -0.7f, -0.04f},
        {4.9f, 10.97f, 79.6f, 1.6f, 1.3f, 2.3f, 0.03f},   {-4.6f, 13.99f, 86.2f, 2.0f, 1.6f, 0.2f, 0.03f},
        {3.2f, 13.98f, 80.8f, 1.8f, 1.4f, 1.2f, -0.04f},  {-3.0f, 16.99f, 87.8f, 1.7f, 1.3f, -0.4f, 0.03f},
        {5.9f, 16.98f, 79.2f, 1.8f, 1.4f, 1.6f, 0.04f},   {-3.75f, 16.98f, 84.8f, 1.3f, 1.1f, 0.6f, 0.05f},
    };
    m.kind = surface_kind::kDeck;
    for (const Plate& p : plates) {
        const glm::vec3 o = V(p.x - 0.5f * p.sx * std::cos(p.yaw), p.y, p.z - 0.5f * p.sx * std::sin(p.yaw));
        const glm::vec3 ex(std::cos(p.yaw) * p.sx, 0.0f, std::sin(p.yaw) * p.sx);
        const glm::vec3 ez = V(-std::sin(p.yaw) * p.sz, 0.0f, std::cos(p.yaw) * p.sz);
        boxEdges(m, o, ex, V(0.0f,.047f,0.0f), ez+V(0,p.tilt*p.sz,0),.45f);
    }
    m.kind = surface_kind::kSteel;
    // fallen beams and bent stringers through the well
    const glm::vec3 beams[][2] = {
        {V(-3.86f, 13.93f, 80.5f), V(3.1f, 11.06f, 87.0f)},
        {V(2.8f, 16.93f, 79.42f), V(-3.88f, 14.03f, 84.8f)},
        {V(-6.98f, 15.4f, 90.0f), V(-1.0f, 14.04f, 92.16f)},
        {V(4.5f, 11.08f, 78.5f), V(-1.8f, 11.08f, 82.5f)},
    };
    for (const auto& b : beams) {
        std::vector<glm::vec3> path = {b[0], glm::mix(b[0], b[1], 0.5f) + V(0.0f, -0.18f, 0.0f), b[1]};
        geo::tube(m, path, 0.10f, 5, 0.5f);
    }
    // hanging cables from the ceiling
    for (int i = 0; i < 6; ++i) {
        const float x = rng.range(-5.5f, 5.5f);
        float z = rng.range(kZFore + 1.5f, kZAft - 1.5f);
        if (std::abs(x) < kBreachX + 0.4f && z > kBreachZ0 - 0.5f && z < kBreachZ1 + 0.5f) {
            z = std::min(kZAft - 0.8f, kBreachZ1 + 0.9f + 0.4f * (float)i);   // off the open skylight
        }
        const float len = rng.range(1.3f, 3.6f);
        std::vector<glm::vec3> path;
        for (int k = 0; k <= 4; ++k) {
            const float t = (float)k / 4.0f;
            path.push_back(V(x + 0.20f * std::sin(t * 4.0f + (float)i), kA - 0.18f - len * t, z + 0.15f * t));
        }
        geo::tube(m, path, 0.022f, 3, 0.5f);
    }
    // dark wrecked wood / panelling leaning against the walls
    m.kind = surface_kind::kTimber;
    boxEdges(m, V(-6.9f, 10.976f, 76.0f), V(0.0f, 3.6f, 0.0f), V(0.0f, 0.0f, 1.5f), V(0.55f, 0.0f, 0.0f), 0.1f);
    boxEdges(m, V(6.9f, 14.07f, 84.0f), V(0.0f, -3.13f, 0.0f), V(-0.55f, 0.0f, 0.0f), V(0.0f, 0.0f, 3.2f), 0.1f);
    boxEdges(m, V(-2.0f, 13.97f, 92.0f), V(3.4f, 0.0f, 0.0f), V(0.0f, 0.0f, 1.1f), V(0.0f, 0.42f, 0.0f), 0.1f);
    m.kind = surface_kind::kEnamel;
    // scattered glass shards on the floors and stair
    for (int i = 0; i < 46; ++i) {
        const int level = int(rng.range(0.f, 3.f));
        const float x = rng.range(-6.4f, 6.4f);
        const float z = rng.range(kZFore + 0.6f, kZAft - 0.6f);
        if(level>0 && std::abs(x)<kWellX+.15f && z>kWellZ0-.15f && z<kWellZ1+.15f)continue;
        const float y=(level==0?kDl:(level==1?kCl:kBl))+sagY(x,z)+.007f;
        const float size=rng.range(.064f,.221f), angle=rng.range(0.f,6.28f);
        glassShard(m,V(x,y,z),size,angle,rng.range(-.15f,.15f),.93f);
    }
    m.kind = surface_kind::kSediment;
    // silt drifts: flattened lumps in the corners and against the walls
    const glm::vec3 piles[][2] = {
        {V(-5.6f, kDl + 0.05f, 76.0f), V(1.9f, 0.28f, 1.5f)},  {V(5.9f, kDl + 0.04f, 77.0f), V(1.4f, 0.22f, 1.2f)},
        {V(-5.8f, kDl + 0.05f, 90.9f), V(1.5f, 0.28f, 1.2f)},  {V(6.0f, kDl + 0.04f, 90.4f), V(1.1f, 0.18f, 1.2f)},
        {V(-1.5f, kDl + 0.05f, 79.0f), V(2.0f, 0.20f, 1.0f)},  {V(2.0f, kDl + 0.04f, 86.5f), V(1.8f, 0.22f, 1.1f)},
        {V(-6.2f, kCl + 0.04f, 85.5f), V(1.1f, 0.16f, 1.0f)},  {V(6.2f, kCl + 0.04f, 82.0f), V(1.0f, 0.15f, 1.1f)},
        {V(-6.3f, kBl + 0.04f, 89.8f), V(1.0f, 0.14f, 0.8f)},  {V(6.1f, kBl + 0.04f, 77.5f), V(1.2f, 0.16f, 1.0f)},
    };
    for (int i = 0; i < 10; ++i) {
        geo::blob(m, piles[i][0], piles[i][1], 0.30f, 100u + (uint32_t)i, 5, 8, 0.3f);
    }
    m.kind = surface_kind::kSteel;
    // a dead-lights / rubble heap at the bottom of the well
    geo::blob(m, V(-0.6f, kDl + 0.12f, 84.2f), V(2.8f, 0.45f, 3.0f), 0.55f, 555u, 5, 9, 0.5f);
}

// ---------------------------------------------------------------------------
// a small access doorway cut through the after bulkhead (closed, dark)
// ---------------------------------------------------------------------------
void afterAccess(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // a torn opening in the after bulkhead: only a black slot, no way out
    const glm::vec3 lo(1.6f, kBl + 0.9f, kZAft - 0.001f);
    const glm::vec3 hi(3.4f, kBl + 2.6f, kZAft + 0.55f);
    boxAB(m, V(lo.x, lo.y, kZAft - 0.02f), V(hi.x, hi.y, kZAft + 0.01f), 0.5f);
    m.kind = surface_kind::kVoid;
    flatQuad(m, V(lo.x, lo.y, kZAft - 0.015f), V(hi.x, lo.y, kZAft - 0.015f), V(hi.x, hi.y, kZAft - 0.015f),
             V(lo.x, hi.y, kZAft - 0.015f), V(0.0f, 0.0f, -1.0f), 0.0f);
    m.kind = surface_kind::kSteel;
}

}  // namespace

// ===========================================================================
Room build() {
    Room room;
    room.name = "grand staircase";
    room.roomId = 2;
    MeshData& m = room.mesh;
    m.vertices.reserve(90000);
    m.indices.reserve(280000);
    m.kind = surface_kind::kSteel;

    // ---- deck slabs -------------------------------------------------------
    deckSlab(m, -kX, kX, kZFore, kZAft, kDl, Hole{}, 1.35f);                       // D deck
    deckSlab(m, -kX, kX, kZFore, kZAft, kCl, Hole{true, -kWellX, kWellX, kWellZ0, kWellZ1}, 1.35f);
    deckSlab(m, -kX, kX, kZFore, kZAft, kBl, Hole{true, -kWellX, kWellX, kWellZ0, kWellZ1}, 1.35f);
    deckSlab(m, -kX, kX, kZFore, kZAft, kA, Hole{true, -kBreachX, kBreachX, kBreachZ0, kBreachZ1}, 1.35f);

    // ---- bulkheads -------------------------------------------------------
    std::vector<DoorRec> portDoors, stbdDoors, foreDoors, aftDoors;
    for (int level = 0; level < 3; ++level) {
        const float y0 = level == 0 ? kDl : (level == 1 ? kCl : kBl);
        const DoorRec a{76.6f, 77.9f, y0, y0 + 2.10f};
        const DoorRec b{89.4f, 90.7f, y0, y0 + 2.10f};
        portDoors.push_back(a);
        portDoors.push_back(b);
        stbdDoors.push_back(a);
        stbdDoors.push_back(b);
        foreDoors.push_back(DoorRec{-0.7f, 0.7f, y0, y0 + 2.10f});
        aftDoors.push_back(DoorRec{1.6f, 3.4f, y0, y0 + 2.10f});
    }
    WallSpec portWall;
    portWall.axis = 0;
    portWall.fixed = -kX;
    portWall.t0 = kZFore;
    portWall.t1 = kZAft;
    portWall.n = V(1.0f, 0.0f, 0.0f);
    buildWall(m, portWall, portDoors);
    WallSpec stbdWall = portWall;
    stbdWall.fixed = kX;
    stbdWall.n = V(-1.0f, 0.0f, 0.0f);
    buildWall(m, stbdWall, stbdDoors);
    WallSpec foreWall;
    foreWall.axis = 1;
    foreWall.fixed = kZFore;
    foreWall.t0 = -kX;
    foreWall.t1 = kX;
    foreWall.n = V(0.0f, 0.0f, 1.0f);
    buildWall(m, foreWall, foreDoors);
    WallSpec aftWall = foreWall;
    aftWall.fixed = kZAft;
    aftWall.n = V(0.0f, 0.0f, -1.0f);
    buildWall(m, aftWall, aftDoors);

    // ---- wall dressing: pilasters and deck-level belts -------------------
    m.kind = surface_kind::kSteel;
    for (float t : {75.2f, 81.8f, 86.0f, 92.2f}) {
        pilaster(m, portWall, t, kDl, kA - 0.22f, 0.13f);
        pilaster(m, stbdWall, t, kDl, kA - 0.22f, 0.13f);
    }
    for (float t : {-4.6f, 4.6f}) {
        pilaster(m, foreWall, t, kDl, kA - 0.22f, 0.13f);
        pilaster(m, aftWall, t, kDl, kA - 0.22f, 0.13f);
    }
    wallBelt(m, portWall, kDl + 0.02f, 0.20f, portDoors);
    wallBelt(m, stbdWall, kDl + 0.02f, 0.20f, stbdDoors);
    wallBelt(m, portWall, kCl + 0.02f, 0.16f, portDoors);
    wallBelt(m, stbdWall, kCl + 0.02f, 0.16f, stbdDoors);
    wallBelt(m, portWall, kBl + 0.02f, 0.16f, portDoors);
    wallBelt(m, stbdWall, kBl + 0.02f, 0.16f, stbdDoors);
    wallBelt(m, foreWall, kDl + 0.02f, 0.20f, foreDoors);
    wallBelt(m, aftWall, kDl + 0.02f, 0.20f, aftDoors);

    // ---- ceiling beams under the A-deck slab ----------------------------
    for (float z : {75.4f, 77.6f, 90.2f, 92.3f}) {
        boxEdges(m, V(-kX, kA - kSlabT - 0.30f, z), V(2.0f * kX, 0.0f, 0.0f), V(0.0f, 0.30f, 0.0f),
                 V(0.0f, 0.0f, 0.16f), 0.5f);
    }
    // ... the beams across the skylight were torn out; only wall stubs are left, and
    // two broken ends hang from the skylight edge
    for (float z : {81.2f, 85.6f}) {
        for (int side = -1; side <= 1; side += 2) {
            const float x0 = side < 0 ? -kX : kBreachX;
            const float x1 = side < 0 ? -kBreachX : kX;
            boxEdges(m, V(x0, kA - kSlabT - 0.30f, z), V(x1 - x0, 0.0f, 0.0f), V(0.0f, 0.30f, 0.0f),
                     V(0.0f, 0.0f, 0.16f), 0.55f);
        }
    }
    for (int k = 0; k < 2; ++k) {
        const float z = k == 0 ? 82.4f : 87.1f;
        const float x = k == 0 ? -kBreachX - 0.35f : kBreachX - 0.30f;
        std::vector<glm::vec3> path = {V(x, kA - kSlabT - 0.05f, z),
                                       V(x * 0.55f, kA - kSlabT - 0.65f, z + 0.15f),
                                       V(x * 0.20f, kA - kSlabT - 1.15f, z + 0.35f)};
        geo::tube(m, path, std::vector<float>{0.10f, 0.085f, 0.06f}, 5, 0.55f, false, true);
    }
    for (float z : {75.5f, 77.6f, 89.9f, 92.0f}) {
        boxEdges(m, V(-kX, kBl - kSlabT - 0.26f, z), V(2.0f * kX, 0.0f, 0.0f), V(0.0f, 0.26f, 0.0f),
                 V(0.0f, 0.0f, 0.14f), 0.5f);
    }

    // ---- grand staircase (collapsed) ------------------------------------
    // A -> B : fore flight, runs port -> starboard
    stairFlight(m, kA - 0.05f, kBl, -kBreachX + 0.25f, kWellX - 0.05f, 79.4f, 81.4f, 10, true, 11u);
    // B -> C : after flight, runs starboard -> port
    stairFlight(m, kBl, kCl, kWellX - 0.05f, -kWellX + 0.05f, 86.6f, 88.6f, 3, true, 23u);
    // C -> D : fore flight again
    stairFlight(m, kCl, kDl, -kWellX + 0.05f, kWellX - 0.05f, 79.4f, 81.4f, 5, true, 37u);

    // ---- oak balustrade around the well (dark silhouettes) --------------
    balustradeRun(m, V(kWellX, 0.0f, kWellZ0 + 1.9f), V(kWellX, 0.0f, kWellZ1 - 1.0f), kBl, 5u);
    balustradeRun(m, V(-kWellX, 0.0f, kWellZ0 + 1.0f), V(-kWellX, 0.0f, kWellZ1 - 1.9f), kBl, 7u);
    balustradeRun(m, V(-kWellX, 0.0f, kWellZ0), V(kWellX - 1.0f, 0.0f, kWellZ0), kBl, 9u);
    // A fallen section of the aft balustrade leaves the bell within
    // reach. Keep both broken ends past the manipulator's sweep.
    balustradeRun(m,V(-kWellX+.6f,0,kWellZ1),V(-.24f,0,kWellZ1),kBl,11u);
    balustradeRun(m,V(1.92f,0,kWellZ1),V(kWellX,0,kWellZ1),kBl,17u);
    geo::tube(m,{V(-.24f,kBl+1.06f,kWellZ1),V(.03f,kBl+.92f,kWellZ1-.12f),
                 V(.15f,kBl+.45f,kWellZ1-.22f)},.033f,8,.68f);
    balustradeRun(m, V(-kWellX, 0.0f, kWellZ0 + 0.9f), V(-kWellX, 0.0f, kWellZ1 - 1.9f), kCl, 13u);
    balustradeRun(m, V(kWellX, 0.0f, kWellZ0 + 1.9f), V(kWellX, 0.0f, kWellZ1 - 0.9f), kCl, 15u);
    balustradeRun(m, V(-kWellX + 0.8f, 0.0f, kWellZ0), V(kWellX, 0.0f, kWellZ0), kCl, 17u);
    balustradeRun(m, V(-kWellX, 0.0f, kWellZ1), V(kWellX - 1.6f, 0.0f, kWellZ1), kCl, 19u);

    // ---- skylight drum, dome and glass ----------------------------------
    skylightDrum(m);
    skylightTrim(m);
    landing::fascia(m,V(.68f,20.255f,kBreachZ0+.267f));
    dome(m);

    // ---- the bell, the chandelier, the debris ---------------------------
    bell(m);
    chandelier(m);
    debris(m);

    // ---- portal metadata -------------------------------------------------
    // The skylight hole in the boat-deck plate (the only way in), wound CCW seen from
    // above so the quad's normal points up out of the ship.
    const float sFore = kZFore - kZ0;
    const float sAft = kZAft - kZ0;
    (void)sFore;
    (void)sAft;
    auto portalY = [](float x, float z) { return boatDeckY(z - kZ0, x); };
    room.portal[0] = glm::vec4(V(-kBreachX, portalY(-kBreachX, kBreachZ0), kBreachZ0), 1.0f);
    room.portal[1] = glm::vec4(V(-kBreachX, portalY(-kBreachX, kBreachZ1), kBreachZ1), 1.0f);
    room.portal[2] = glm::vec4(V(kBreachX, portalY(kBreachX, kBreachZ1), kBreachZ1), 1.0f);
    room.portal[3] = glm::vec4(V(kBreachX, portalY(kBreachX, kBreachZ0), kBreachZ0), 1.0f);
    // the same opening where it pierces the A-deck ceiling (secondary portal)
    room.boundsMin = V(-kX - 0.4f, kDl - 0.4f, kZFore - 0.4f);
    room.boundsMax = V(kX + 0.4f, kBoatDeckY + 2.2f, kZAft + 0.4f);

    logger::info("interior_stairs: %zu verts, %zu tris, %zu portals", m.vertices.size(), m.triangles(),
                 (size_t)1);
    return room;
}

glm::vec3 keyItemPosition() { return kBellPos; }

}  // namespace interior_stairs
