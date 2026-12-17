#include "scene/forecastle.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-B forecastle deck detail. Everything is baked in world space on the analytic
// forecastle (hull::shape::deckYAt) so the gear sits exactly on the deck plan:
//   * two cowl vents (0.6 m dia, elbow + open bell mouth, ~2.2 m tall): one standing,
//     one toppled and crushed
//   * two mushroom vents
//   * a cargo winch drum pair on a plinth (drums, flanges, steam drive, slack wire)
//   * three deck ladders (rails + rungs): two lying flat, one leaning into No.1 hatch
//   * the heap of No.1 hatch-cover wreckage beside the open hatch trunk
//   * two boat skids (curved cradles) with cross timbers
// scene/fittings.cpp already builds the windlass, bower cables, bitts, wildcats,
// capstans, breakwater and the No.1 hatch coaming/trunk, so none of that is repeated.
namespace forecastle {
namespace {

using namespace hull::shape;

// ---------------------------------------------------------------------------
// placement helpers
// ---------------------------------------------------------------------------
glm::vec3 onDeck(float s, float x, float lift = 0.0f) { return glm::vec3(x, deckYAt(s, x) + lift, kZ0 + s); }

geo::Frame upright(const glm::vec3& o, float yaw = 0.0f) {
    geo::Frame f;
    f.o = o;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

// Frame with +Y = up leaned `lean` radians aft and `leanSide` radians to starboard.
geo::Frame leaned(const glm::vec3& o, float yaw, float lean, float leanSide = 0.0f) {
    geo::Frame f = upright(o, yaw);
    const float c = std::cos(lean), s = std::sin(lean);
    glm::vec3 y = f.y * c + f.z * s;
    glm::vec3 z = f.z * c - f.y * s;
    f.y = glm::normalize(y);
    f.z = glm::normalize(z);
    if (leanSide != 0.0f) {
        const float c2 = std::cos(leanSide), s2 = std::sin(leanSide);
        const glm::vec3 y2 = f.y * c2 + f.x * s2;
        const glm::vec3 x2 = f.x * c2 - f.y * s2;
        f.y = glm::normalize(y2);
        f.x = glm::normalize(x2);
        f.z = glm::normalize(glm::cross(f.x, f.y));
    }
    return f;
}

// Frame whose +Z is an arbitrary axis (rings, discs, caps).
geo::Frame axisFrame(const glm::vec3& centre, const glm::vec3& axis, const glm::vec3& xHint) {
    geo::Frame f;
    f.o = centre;
    f.z = glm::normalize(axis);
    glm::vec3 x = xHint - f.z * glm::dot(xHint, f.z);
    if (glm::dot(x, x) < 1e-8f) {
        x = std::abs(f.z.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
        x -= f.z * glm::dot(x, f.z);
    }
    f.x = glm::normalize(x);
    f.y = glm::cross(f.z, f.x);
    return f;
}


// Free-form flat plate with thickness: a,b,c,d around the front face, front normal
// = cross(b-a, c-a). Used for torn / fallen plating.
void addPlate(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
              float thickness, float wear) {
    glm::vec3 n = glm::cross(b - a, c - a);
    const float len = glm::length(n);
    if (len < 1e-8f) return;
    n /= len;
    const glm::vec3 t = n * (0.5f * thickness);
    const glm::vec2 uv(0.0f);
    geo::quadFacing(m, geo::vertex(a + t, n, uv, wear), geo::vertex(b + t, n, uv, wear),
                    geo::vertex(c + t, n, uv, wear), geo::vertex(d + t, n, uv, wear), n);
    geo::quadFacing(m, geo::vertex(d - t, -n, uv, wear), geo::vertex(c - t, -n, uv, wear),
                    geo::vertex(b - t, -n, uv, wear), geo::vertex(a - t, -n, uv, wear), -n);
    const glm::vec3 corner[4] = {a, b, c, d};
    const glm::vec3 centre = 0.25f * (a + b + c + d);
    for (int i = 0; i < 4; ++i) {
        const glm::vec3& p0 = corner[i];
        const glm::vec3& p1 = corner[(i + 1) % 4];
        glm::vec3 sideN = glm::cross(p1 - p0, n);
        const float fl = glm::length(sideN);
        if (fl < 1e-8f) continue;
        sideN /= fl;
        if (glm::dot(sideN, p0 - centre) < 0.0f) sideN = -sideN;
        geo::quadFacing(m, geo::vertex(p0 + t, n, uv, wear), geo::vertex(p1 + t, n, uv, wear),
                        geo::vertex(p1 - t, -n, uv, wear), geo::vertex(p0 - t, -n, uv, wear), sideN);
    }
}

// Jagged teeth along a line: torn plate edges with almost no triangles.
void addTeeth(MeshData& m, const glm::vec3& from, const glm::vec3& to, const glm::vec3& facing, int count,
              float height, uint32_t seed) {
    geo::Rng rng(seed);
    for (int i = 0; i < count; ++i) {
        const float t0 = (float)i / (float)count;
        const float t1 = (float)(i + 1) / (float)count;
        const float h = height * rng.range(0.4f, 1.3f);
        const glm::vec3 p0 = glm::mix(from, to, t0);
        const glm::vec3 p1 = glm::mix(from, to, t1);
        const glm::vec3 up = glm::normalize(glm::cross(facing, p1 - p0));
        const glm::vec3 tip = 0.5f * (p0 + p1) + up * h;
        geo::triFacing(m, geo::vertex(p0, facing, glm::vec2(0.0f), 0.7f),
                       geo::vertex(p1, facing, glm::vec2(1.0f), 0.7f),
                       geo::vertex(tip, facing, glm::vec2(0.5f, 1.0f), 0.7f), facing);
    }
}

// ---------------------------------------------------------------------------
// cowl vents: 0.6 m trunk, elbow, flared open mouth
// ---------------------------------------------------------------------------
void cowlBase(MeshData& m, const geo::Frame& f, float wear) {
    geo::lathe(m, f, {{0.62f, 0.0f}, {0.62f, 0.06f}, {0.52f, 0.12f}, {0.41f, 0.18f}, {0.33f, 0.26f}}, 14, wear,
               false);
}

void addCowlVentStanding(MeshData& m, float s, float x, float yaw) {
    m.kind = surface_kind::kSteel;
    geo::Frame f = upright(onDeck(s, x, -0.10f), yaw);
    cowlBase(m, f, 0.55f);

    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int steps = 6;
    for (int i = 0; i <= steps; ++i) {
        const float t = (float)i / (float)steps;
        path.push_back(f.point(glm::vec3(0.05f * std::sin(t * 2.0f), 0.24f + 1.78f * t, 0.10f * t * t)));
        radius.push_back(0.30f - 0.012f * t);
    }
    geo::tube(m, path, radius, 24, 0.55f, false, false);

    // elbow continues aft; the mouth flares open (lathe without a top cap)
    const glm::vec3 mouthBase = path.back();
    const glm::vec3 mouthDir = glm::normalize(f.dir(glm::vec3(0.0f, 0.52f, 0.86f)));
    geo::Frame mf = geo::frameFromY(mouthBase, mouthDir, glm::vec3(1.0f, 0.0f, 0.0f));
    geo::lathe(m, mf,
               {{0.30f, 0.0f}, {0.32f, 0.06f}, {0.38f, 0.20f}, {0.48f, 0.33f}, {0.55f, 0.41f}, {0.57f, 0.44f}},
               14, 0.55f, false);
    geo::Frame rim = axisFrame(mf.point(glm::vec3(0.0f, 0.44f, 0.0f)), mouthDir, glm::vec3(1.0f, 0.0f, 0.0f));
    geo::ring(m, rim, 0.57f, 0.57f, 0.035f, 16, 5, 0.5f);

    // dark throat, so the bell mouth never reads as a solid plug
    m.kind = surface_kind::kVoid;
    {
        std::vector<glm::vec2> disc;
        for (int i = 0; i < 14; ++i) {
            const float a = geo::kTwoPi * (float)i / 14.0f;
            disc.push_back(glm::vec2(std::cos(a) * 0.33f, std::sin(a) * 0.33f));
        }
        geo::prism(m, axisFrame(mf.point(glm::vec3(0.0f, 0.16f, 0.0f)), mouthDir, glm::vec3(1.0f, 0.0f, 0.0f)),
                   disc, 0.010f, 0.0f);
    }
    m.kind = surface_kind::kSteel;
}

void addCowlVentToppled(MeshData& m, float s, float x, float yaw) {
    m.kind = surface_kind::kSteel;
    geo::Frame f = upright(onDeck(s, x, -0.10f), yaw);
    cowlBase(m, f, 0.62f);

    // the trunk broke at the first joint: climbs ~0.7 m then falls aft onto the plates
    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int steps = 8;
    for (int i = 0; i <= steps; ++i) {
        const float t = (float)i / (float)steps;
        const float rise = 0.75f * std::sin(std::min(1.0f, t * 1.8f) * 1.5707963f) * (1.0f - 0.72f * t);
        path.push_back(f.point(glm::vec3(0.10f * t * t, 0.22f + rise, 0.05f + 2.86f * t)));
        radius.push_back(0.30f - 0.020f * t);
    }
    path.insert(path.begin(),f.point({0,.109f,-.014f}));
    radius.insert(radius.begin(),.319f);
    geo::tube(m, path, radius, 22, 0.62f, false, false);
    geo::lathe(m,f,{{.36f,.195f},{.378f,.233f},{.347f,.263f},{.28f,.257f}},24,.78f,false);
    for(int j=0;j<14;++j) {
        const float a=geo::kTwoPi*j/14.f;
        glm::vec3 p=f.point({.343f*std::cos(a),.232f,.343f*std::sin(a)});
        geo::cylinder(m,p,p+f.y*.039f,.021f,.02f,6,.62f);
    }

    // crushed mouth: flattened loft lying on the deck
    const glm::vec3 heel = path.back();
    std::vector<glm::vec3> tail = {heel, heel + f.dir(glm::vec3(0.03f, -0.20f, 0.72f))};
    std::vector<glm::vec2> half = {glm::vec2(0.28f, 0.28f), glm::vec2(0.46f, 0.10f)};
    geo::loft(m, tail, half, glm::vec3(0.0f, 1.0f, 0.0f), 10, 0.62f, false, true, 2.0f);
}

void addMushroomVent(MeshData& m, float s, float x) {
    m.kind = surface_kind::kSteel;
    geo::Frame f = upright(onDeck(s, x, -0.05f));
    geo::lathe(m, f,
               {{0.44f, 0.0f},  {0.44f, 0.07f}, {0.24f, 0.13f}, {0.18f, 0.50f}, {0.22f, 0.62f},
                {0.47f, 0.70f}, {0.49f, 0.78f}, {0.40f, 0.83f}, {0.20f, 0.87f}, {0.0f, 0.88f}},
               16, 0.48f, true);
}


// ---------------------------------------------------------------------------
// cargo winch drum pair (forecastle mooring / cargo winch)
// ---------------------------------------------------------------------------
void addWinchDrumPair(MeshData& m, float s, float x, float yaw) {
    m.kind = surface_kind::kSteel;
    geo::Frame f = upright(onDeck(s, x, -0.06f), yaw);
    geo::box(m, f, glm::vec3(0.0f, 0.14f, 0.0f), glm::vec3(1.45f, 0.14f, 0.85f), 0.45f);

    for (int drum = 0; drum < 2; ++drum) {
        const float z = drum == 0 ? -0.45f : 0.45f;
        geo::cylinder(m, f.point(glm::vec3(-0.78f, 0.66f, z)), f.point(glm::vec3(0.78f, 0.66f, z)), 0.30f, 0.30f,
                      14, 0.5f);
        for (int side = -1; side <= 1; side += 2) {
            geo::cylinder(m, f.point(glm::vec3(side * 0.62f - 0.035f, 0.66f, z)),
                          f.point(glm::vec3(side * 0.62f + 0.035f, 0.66f, z)), 0.40f, 0.40f, 14, 0.45f);
        }
        // partly wound wire: fatter band in the middle of each drum
        geo::cylinder(m, f.point(glm::vec3(-0.34f, 0.66f, z)), f.point(glm::vec3(0.34f, 0.66f, z)), 0.335f, 0.335f,
                      14, 0.66f);
    }
    // bearing pedestals and the steam drive block with a flywheel
    for (int side = -1; side <= 1; side += 2) {
        geo::box(m, f, glm::vec3(side * 0.94f, 0.52f, 0.0f), glm::vec3(0.12f, 0.30f, 0.86f), 0.45f);
        geo::box(m, f, glm::vec3(side * 0.94f, 0.90f, 0.0f), glm::vec3(0.16f, 0.10f, 0.30f), 0.45f);
    }
    geo::box(m, f, glm::vec3(-1.34f, 0.44f, 0.0f), glm::vec3(0.30f, 0.36f, 0.56f), 0.5f);
    geo::cylinder(m, f.point(glm::vec3(-1.34f, 0.74f, 0.0f)), f.point(glm::vec3(-1.34f, 1.32f, 0.0f)), 0.20f, 0.20f,
                  12, 0.5f);
    {
        geo::Frame wf = f;
        wf.o = f.point(glm::vec3(-0.24f, 1.06f, 0.0f));
        geo::ring(m, wf, 0.44f, 0.44f, 0.05f, 18, 5, 0.5f);
        for (int k = 0; k < 4; ++k) {
            const float a = geo::kTwoPi * (float)k / 4.0f;
            geo::cylinder(m, wf.o, wf.point(glm::vec3(std::cos(a) * 0.42f, std::sin(a) * 0.42f, 0.0f)), 0.03f, 0.03f,
                          5, 0.5f, false);
        }
    }
    // slack wire running aft over the deck
    std::vector<glm::vec3> wire = {f.point(glm::vec3(0.2f, 0.88f, 0.45f)), f.point(glm::vec3(1.15f, 1.30f, 0.45f)),
                                   f.point(glm::vec3(2.20f, 0.80f, 0.40f)), f.point(glm::vec3(3.10f, 0.14f, 0.32f))};
    geo::tube(m, wire, 0.022f, 5, 0.7f, false);
}

// ---------------------------------------------------------------------------
// deck ladders (rails + rungs)
// ---------------------------------------------------------------------------
void addLadder(MeshData& m, const geo::Frame& f, float length, float width, float wear) {
    m.kind = surface_kind::kSteel;
    for (int side = -1; side <= 1; side += 2) {
        geo::box(m, f, glm::vec3(side * 0.5f * width, 0.5f * length, 0.0f),
                 glm::vec3(0.035f, 0.5f * length, 0.022f), wear);
    }
    const int rungs = std::max(3, (int)(length / 0.32f));
    for (int i = 0; i <= rungs; ++i) {
        const float y = 0.10f + (length - 0.20f) * (float)i / (float)rungs;
        geo::cylinder(m, f.point(glm::vec3(-0.5f * width, y, 0.0f)), f.point(glm::vec3(0.5f * width, y, 0.0f)),
                      0.018f, 0.018f, 6, wear, false);
    }
}

// ---------------------------------------------------------------------------
// heap of No.1 hatch-cover wreckage
// ---------------------------------------------------------------------------
void addWreckageHeap(MeshData& m, float s0, float x0, uint32_t seed) {
    geo::Rng rng(seed);
    for (int i = 0; i < 13; ++i) {
        const float w = rng.range(1.1f, 2.5f), d = rng.range(0.55f, 1.15f);
        const float ss = s0 + rng.range(-0.6f, 1.4f);
        const float xx = x0 + rng.range(-1.0f, 1.0f);
        const float yaw = rng.range(-0.7f, 0.7f);
        const float lean = rng.range(-0.40f, 0.12f);
        const float lift = rng.range(0.02f, 0.42f);
        geo::Frame f = leaned(onDeck(ss, xx, lift), yaw, lean, rng.range(-0.20f, 0.20f));
        m.kind = (i % 3 == 0) ? surface_kind::kDeck : surface_kind::kSteel;
        geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.5f * w, 0.035f, 0.5f * d),
                 0.55f + 0.25f * rng.next());
    }
    // two torn hatch-cover beams sticking out of the pile
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < 4; ++i) {
        geo::Frame f =
            leaned(onDeck(s0 + rng.range(0.0f, 1.2f), x0 + rng.range(-0.8f, 0.9f), rng.range(0.22f, 0.70f)),
                   rng.range(-1.1f, 1.1f), rng.range(-0.55f, -0.08f));
        geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(rng.range(1.0f, 1.9f), 0.055f, 0.06f), 0.6f);
    }
    // one bent hatch-cover frame (an L of plate strips) propped up in the pile
    {
        geo::Frame f = leaned(onDeck(s0 + 0.5f, x0 - 0.3f, 0.30f), 0.7f, -0.55f);
        geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(1.35f, 0.045f, 0.10f), 0.6f);
        geo::Frame g = f;
        g.o = f.point(glm::vec3(1.30f, 0.45f, 0.0f));
        g.y = glm::normalize(f.y * 0.55f + f.z * 0.85f);
        g.z = glm::normalize(glm::cross(g.x, g.y));
        geo::box(m, g, glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(0.045f, 0.45f, 0.10f), 0.6f);
    }
    // bent cover plates leaning against the heap
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < 5; ++i) {
        const float ss = s0 + rng.range(-0.8f, 0.4f);
        const float xx = x0 + rng.range(-1.3f, 0.3f);
        const float h = rng.range(0.6f, 1.1f);
        const float w = rng.range(0.6f, 1.3f);
        const glm::vec3 base = onDeck(ss, xx, 0.02f);
        const glm::vec3 p0 = base + glm::vec3(-0.5f * w, 0.0f, -0.04f);
        const glm::vec3 p1 = base + glm::vec3(0.5f * w, 0.0f, -0.04f);
        addPlate(m, p0, p1, p1 + glm::vec3(0.05f, h, 0.06f), p0 + glm::vec3(0.05f, h, 0.06f), 0.03f, 0.6f);
        addTeeth(m, p0 + glm::vec3(0.05f, h, 0.06f), p1 + glm::vec3(0.05f, h, 0.06f), glm::vec3(0.0f, 0.0f, 1.0f), 3,
                 0.14f, seed + (uint32_t)i);
    }
}

// ---------------------------------------------------------------------------
// boat skids: curved cradles with end chocks
// ---------------------------------------------------------------------------
void addBoatSkid(MeshData& m, float sMid, float x) {
    m.kind = surface_kind::kSteel;
    std::vector<glm::vec3> path;
    std::vector<glm::vec2> half;
    const int n = 7;
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)n;
        const float s = sMid + (t - 0.5f) * 4.5f;
        const float lift = 0.30f * (1.0f - 4.0f * (t - 0.5f) * (t - 0.5f));
        path.push_back(onDeck(s, x, lift + 0.06f));
        half.push_back(glm::vec2(0.22f, 0.16f));
    }
    geo::loft(m, path, half, glm::vec3(1.0f, 0.0f, 0.0f), 8, 0.5f, true, true, 3.0f);
    for (int end = -1; end <= 1; end += 2) {
        geo::Frame b = upright(onDeck(sMid + end * 2.05f, x, 0.10f));
        geo::box(m, b, glm::vec3(0.0f, 0.10f, 0.0f), glm::vec3(0.36f, 0.12f, 0.32f), 0.55f);
    }
}


}  // namespace

// ===========================================================================
MeshData build() {
    MeshData m;
    m.vertices.reserve(30000);
    m.indices.reserve(45000);

    // ---- vents ------------------------------------------------------------
    addCowlVentStanding(m, 17.4f, 5.4f, -0.25f);
    addCowlVentToppled(m, 16.9f, 3.0f, 0.22f);
    addMushroomVent(m, 13.2f, -3.6f);
    addMushroomVent(m, 19.9f, 5.2f);

    // ---- cargo winch drum pair, port side of the mooring deck ---------------
    addWinchDrumPair(m, 17.0f, -3.8f, 0.06f);

    // ---- three deck ladders ------------------------------------------------
    {
        // 1: lying athwartships just forward of the No.1 hatch
        geo::Frame flat;
        flat.o = onDeck(28.3f, 0.4f, 0.05f);
        flat.x = glm::vec3(0.0f, 0.0f, 1.0f);
        flat.y = glm::vec3(1.0f, 0.0f, 0.0f);
        flat.z = glm::cross(flat.x, flat.y);
        addLadder(m, flat, 3.1f, 0.52f, 0.6f);

        // 2: leaning into the open No.1 hatch trunk from the port side
        const glm::vec3 base = onDeck(30.4f, -4.3f, 0.02f);
        const glm::vec3 top = onDeck(30.9f, -2.72f, 0.80f);
        geo::Frame lean;
        lean.o = base;
        lean.y = glm::normalize(top - base);
        lean.x = glm::normalize(glm::cross(lean.y, glm::vec3(0.0f, 1.0f, 0.0f)));
        lean.z = glm::cross(lean.x, lean.y);
        addLadder(m, lean, 2.6f, 0.50f, 0.6f);

        // 3: lying fore-and-aft on the starboard side
        geo::Frame flat2;
        flat2.o = onDeck(26.5f, 4.6f, 0.04f);
        flat2.x = glm::vec3(1.0f, 0.0f, 0.0f);
        flat2.y = glm::vec3(0.0f, 0.0f, 1.0f);
        flat2.z = glm::cross(flat2.x, flat2.y);
        addLadder(m, flat2, 2.8f, 0.50f, 0.6f);
    }

    // ---- No.1 hatch-cover wreckage beside the open trunk -------------------
    addWreckageHeap(m, 31.6f, 5.2f, 0xBEEF01u);

    // ---- boat skids (a pair) with cross timbers ----------------------------
    addBoatSkid(m, 28.0f, 6.0f);
    addBoatSkid(m, 28.0f, 7.6f);
    for (int i = -1; i <= 1; i += 2) {
        geo::Frame c = upright(onDeck(28.0f + i * 1.9f, 6.8f, 0.42f));
        geo::box(m, c, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.82f, 0.055f, 0.12f), 0.55f);
    }

    logger::info("forecastle: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace forecastle
