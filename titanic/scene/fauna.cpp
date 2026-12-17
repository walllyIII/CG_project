#include "scene/fauna.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/noise.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fauna {
namespace {

using namespace hull::shape;

constexpr float kTwoPi = geo::kTwoPi;
constexpr uint32_t kSeed = 0x0FA0A5u;
constexpr int kFishA = 40;          // shoal 1: over the well deck, in view from preset 6
constexpr int kFishB = 12;          // shoal 2: off the starboard shell, in view from preset 13
constexpr int kFishCount = kFishA + kFishB;
constexpr int kShrimpClusters = 20;
constexpr int kLilyCount = 16;
constexpr int kCrabCount = 5;
constexpr int kCucumberCount = 6;
constexpr int kWormClumps = 8;
constexpr int kLionfishCount = 2;
constexpr int kTangleCount = 3;
constexpr int kTrisBudgetLog = 0;   // silence unused warnings on some compilers

// ---- meshes ---------------------------------------------------------------
Mesh g_fishMesh, g_shrimpMesh, g_lilyMesh, g_crabMesh, g_cucumberMesh, g_wormMesh, g_lionMesh, g_sharkMesh,
    g_squidMesh, g_tangleMesh[kTangleCount];
std::vector<DrawItem> g_items;
bool g_ready = false;

// ---- item index bases -----------------------------------------------------
int g_iFish = 0, g_iShrimp = 0, g_iLily = 0, g_iCrab = 0, g_iCucumber = 0, g_iWorm = 0, g_iLion = 0,
    g_iShark = 0, g_iSquid = 0, g_iTangle = 0;

// ---- fish simulation ------------------------------------------------------
struct Fish {
    glm::vec3 p{0.0f};
    glm::vec3 v{0.0f, 0.0f, 0.1f};
    float scale = 0.3f;
    float phase = 0.0f;
};
std::vector<Fish> g_fish;
glm::vec3 g_homeA{4.0f, 15.0f, 30.0f};
glm::vec3 g_homeB{10.5f, 8.8f, 7.0f};

// ---- swaying / drifting life ---------------------------------------------
std::vector<glm::vec3> g_lilyBase;
std::vector<float> g_lilyPhase;
std::vector<glm::vec3> g_lionBase;
std::vector<float> g_lionPhase;

// ---- shark ----------------------------------------------------------------
struct SharkState {
    float avoid = 0.0f;      // 0 = on its path, 1 = veering away from the lamp beam
    bool visible = true;
};
SharkState g_shark;

// ---- squid cameo ----------------------------------------------------------
bool g_squidUsed = false;
bool g_squidVisible = false;
float g_squidTimer = 0.0f;
glm::vec3 g_squidPos{0.0f};

// ---- entanglement ---------------------------------------------------------
struct Tangle {
    glm::vec3 centre{0.0f};
    float radius = 2.0f;
    float height = 2.4f;
};
Tangle g_tangles[kTangleCount];
bool g_caught = false;
int g_activeTangle = -1;
float g_progress = 0.0f;
float g_cooldown = 0.0f;

// ---- helpers --------------------------------------------------------------
glm::mat4 hiddenMatrix() { return glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -100000.0f, 0.0f)); }

glm::mat4 basisMatrix(const glm::vec3& forward, const glm::vec3& position, float scale) {
    const float len = glm::length(forward);
    const glm::vec3 f = len > 1e-5f ? forward / len : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 upHint(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(f, upHint)) > 0.98f) upHint = glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 r = glm::normalize(glm::cross(upHint, f));
    const glm::vec3 u = glm::cross(f, r);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(r * scale, 0.0f);
    m[1] = glm::vec4(u * scale, 0.0f);
    m[2] = glm::vec4(f * scale, 0.0f);
    m[3] = glm::vec4(position, 1.0f);
    return m;
}

glm::vec3 hullPoint(float s, float y, float side) {
    return glm::vec3(side * halfWidthAt(s, y), y, kZ0 + s);
}

glm::vec3 hullNormal(float s, float y, float side) {
    const float d = 0.20f;
    const glm::vec3 ds = hullPoint(s + d, y, side) - hullPoint(s - d, y, side);
    const glm::vec3 dy = hullPoint(s, y + d, side) - hullPoint(s, y - d, side);
    glm::vec3 n = glm::normalize(glm::cross(ds, dy));
    if (n.x * side < 0.0f) n = -n;
    return n;
}

// Frame whose +Y is the surface normal, +X along the hull run: sessile things sit on it.
glm::mat4 surfaceMatrix(const glm::vec3& p, const glm::vec3& normal, float scale) {
    glm::vec3 y = glm::normalize(normal);
    glm::vec3 x = glm::vec3(0.0f, 0.0f, 1.0f) - y * y.z;
    if (glm::dot(x, x) < 1e-6f) x = glm::vec3(1.0f, 0.0f, 0.0f) - y * y.x;
    x = glm::normalize(x);
    const glm::vec3 z = glm::cross(x, y);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x * scale, 0.0f);
    m[1] = glm::vec4(y * scale, 0.0f);
    m[2] = glm::vec4(z * scale, 0.0f);
    m[3] = glm::vec4(p, 1.0f);
    return m;
}


// ---- mesh builders --------------------------------------------------------
MeshData makeFishMesh() {
    MeshData m;
    m.kind = surface_kind::kBio;
    const float zs[6] = {0.52f, 0.34f, 0.10f, -0.14f, -0.36f, -0.52f};
    const float ws[6] = {0.016f, 0.070f, 0.090f, 0.072f, 0.038f, 0.010f};
    const float hs[6] = {0.040f, 0.130f, 0.155f, 0.125f, 0.062f, 0.016f};
    std::vector<glm::vec3> path;
    std::vector<glm::vec2> half;
    for (int i = 0; i < 6; ++i) {
        path.push_back(glm::vec3(0.0f, 0.0f, zs[i]));
        half.push_back(glm::vec2(ws[i], hs[i]));
    }
    geo::loft(m, path, half, glm::vec3(1.0f, 0.0f, 0.0f), 14, 0.24f, true, true, 2.0f);
    auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        glm::vec3 n = glm::cross(b - a, c - a);
        const float len = glm::length(n);
        n = len > 1e-8f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
        geo::triFacing(m, geo::vertex(a, n, glm::vec2(0.0f), 0.15f), geo::vertex(b, n, glm::vec2(1.0f, 0.0f), 0.15f),
                       geo::vertex(c, n, glm::vec2(0.0f, 1.0f), 0.15f), n);
    };
    // forked tail
    m.kind = surface_kind::kBio;
    tri({0.0f, 0.0f, -0.46f}, {0.0f, 0.19f, -0.62f}, {0.0f, 0.05f, -0.50f});
    tri({0.0f, 0.0f, -0.46f}, {0.0f, -0.05f, -0.50f}, {0.0f, -0.16f, -0.58f});
    // dorsal + anal
    tri({0.0f, 0.085f, 0.10f}, {0.0f, 0.045f, -0.14f}, {0.0f, 0.20f, -0.06f});
    tri({0.0f, -0.075f, 0.02f}, {0.0f, -0.045f, -0.12f}, {0.0f, -0.15f, -0.05f});
    // pectorals
    tri({0.05f, 0.0f, 0.10f}, {0.19f, -0.03f, -0.02f}, {0.06f, -0.04f, 0.0f});
    tri({-0.05f, 0.0f, 0.10f}, {-0.19f, -0.03f, -0.02f}, {-0.06f, -0.04f, 0.0f});
    for(float sign:{-1.f,1.f}) {
        const glm::vec3 eye(.065f*sign,.039f,.346f);
        geo::blob(m,eye,{.014f,.026f,.029f},.04f,524,5,7,.94f);
        geo::blob(m,eye+glm::vec3(.011f*sign,.006f,.006f),{.005f,.014f,.016f},.04f,129,4,6,1.f);
    }
    return m;
}

// A cluster of blind shrimp sitting on a rusticle curtain (local +Y = surface normal).
MeshData makeShrimpMesh(uint32_t seed) {
    MeshData m;
    m.kind = surface_kind::kSediment;   // pale, blind
    geo::Rng rng(seed);
    for (int i = 0; i < 10; ++i) {
        const float a = rng.range(0.0f, kTwoPi), rr = rng.range(0.0f, 0.09f);
        const glm::vec3 base(std::cos(a) * rr, 0.004f, std::sin(a) * rr);
        glm::vec3 dir(rng.signedUnit() * 0.55f, 1.0f, rng.signedUnit() * 0.55f);
        dir = glm::normalize(dir);
        const glm::vec3 p1 = base + dir * 0.030f;
        const glm::vec3 p2 = p1 + glm::normalize(dir + glm::vec3(rng.signedUnit() * 0.4f, 0.3f, rng.signedUnit() * 0.4f)) * 0.026f;
        geo::tube(m, {base, p1, p2}, {0.0040f, 0.0046f, 0.0018f}, 4, 0.05f, false, false);
        // two long antennae
        geo::tube(m, {p2, p2 + glm::vec3(rng.signedUnit() * 0.02f, 0.035f, rng.signedUnit() * 0.02f)}, 0.0012f, 3,
                  0.05f, false);
    }
    return m;
}

MeshData makeLilyMesh() {
    MeshData m;
    m.kind = surface_kind::kSediment;   // pale crinoid
    const std::vector<glm::vec3> stalk = {{0.0f, 0.0f, 0.0f}, {0.015f, 0.16f, 0.01f}, {0.03f, 0.30f, 0.0f},
                                          {0.05f, 0.40f, 0.02f}};
    geo::tube(m, stalk, {0.022f, 0.014f, 0.010f, 0.008f}, 5, 0.05f, true, false);
    const glm::vec3 top = stalk.back();
    for (int i = 0; i < 7; ++i) {
        const float a = kTwoPi * (float)i / 7.0f + 0.4f;
        const glm::vec3 d(std::cos(a), 0.55f, std::sin(a));
        geo::tube(m, {top, top + d * 0.07f + glm::vec3(0.0f, 0.03f, 0.0f),
                      top + d * 0.14f + glm::vec3(0.0f, 0.06f, 0.0f)},
                  {0.007f, 0.005f, 0.002f}, 4, 0.04f, false, false);
    }
    return m;
}

MeshData makeCrabMesh() {
    MeshData m;
    m.kind = surface_kind::kRock;
    geo::blob(m, glm::vec3(0.0f, 0.05f, 0.0f), glm::vec3(0.13f, 0.05f, 0.10f), 0.35f, 0xCAABu, 4, 7, 0.32f);
    for (int side = -1; side <= 1; side += 2) {
        for (int leg = 0; leg < 4; ++leg) {
            const glm::vec3 root((float)side * 0.10f, 0.05f, 0.06f - 0.05f * (float)leg);
            const glm::vec3 mid = root + glm::vec3((float)side * 0.10f, 0.01f, -0.03f + 0.02f * (float)leg);
            const glm::vec3 tip = mid + glm::vec3((float)side * 0.09f, -0.035f, -0.01f);
            geo::tube(m, {root, mid, tip}, {0.012f, 0.008f, 0.003f}, 4, 0.3f, false, false);
        }
        const glm::vec3 c0((float)side * 0.08f, 0.06f, 0.10f);
        const glm::vec3 c1 = c0 + glm::vec3((float)side * 0.09f, 0.02f, 0.06f);
        geo::tube(m, {c0, c1}, {0.018f, 0.012f}, 4, 0.3f, true, false);
        geo::blob(m, c1, glm::vec3(0.030f, 0.020f, 0.045f), 0.30f, 0xCAABu + (uint32_t)side, 3, 5, 0.3f);
    }
    return m;
}

MeshData makeCucumberMesh(uint32_t seed) {
    MeshData m;
    m.kind = surface_kind::kSediment;
    geo::blob(m, glm::vec3(0.0f, 0.055f, 0.0f), glm::vec3(0.19f, 0.065f, 0.11f), 0.30f, seed, 4, 8, 0.25f);
    return m;
}

MeshData makeWormClumpMesh(uint32_t seed) {
    MeshData m;
    m.kind = surface_kind::kSediment;
    geo::Rng rng(seed);
    for (int i = 0; i < 8; ++i) {
        const float a = rng.range(0.0f, kTwoPi), rr = rng.range(0.0f, 0.10f);
        const glm::vec3 base(std::cos(a) * rr, 0.0f, std::sin(a) * rr);
        const float h = rng.range(0.20f, 0.45f);
        const glm::vec3 tip = base + glm::vec3(rng.signedUnit() * 0.06f, h, rng.signedUnit() * 0.06f);
        const glm::vec3 mid = 0.5f * (base + tip) + glm::vec3(rng.signedUnit() * 0.03f, 0.0f, rng.signedUnit() * 0.03f);
        geo::tube(m, {base, mid, tip}, {0.018f, 0.013f, 0.006f}, 4, 0.05f, false, false);
    }
    return m;
}

MeshData makeLionfishMesh() {
    MeshData m;
    m.kind = surface_kind::kSediment;   // snow-white, almost translucent
    const float zs[5] = {0.42f, 0.24f, 0.0f, -0.26f, -0.44f};
    const float ws[5] = {0.020f, 0.075f, 0.095f, 0.055f, 0.020f};
    const float hs[5] = {0.030f, 0.075f, 0.085f, 0.055f, 0.015f};
    std::vector<glm::vec3> path;
    std::vector<glm::vec2> half;
    for (int i = 0; i < 5; ++i) {
        path.push_back(glm::vec3(0.0f, 0.0f, zs[i]));
        half.push_back(glm::vec2(ws[i], hs[i]));
    }
    geo::loft(m, path, half, glm::vec3(1.0f, 0.0f, 0.0f), 6, 0.1f, true, true, 2.0f);
    auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        glm::vec3 n = glm::cross(b - a, c - a);
        const float len = glm::length(n);
        n = len > 1e-8f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
        geo::triFacing(m, geo::vertex(a, n, glm::vec2(0.0f), 0.1f), geo::vertex(b, n, glm::vec2(1.0f, 0.0f), 0.1f),
                       geo::vertex(c, n, glm::vec2(0.0f, 1.0f), 0.1f), n);
    };
    // fan of long venomous spines (the lionfish silhouette)
    for (int i = -2; i <= 2; ++i) {
        const float x = (float)i * 0.10f;
        tri({x * 0.4f, 0.07f, 0.10f}, {x, 0.06f, -0.10f}, {x * 1.2f, 0.30f, -0.32f});
        tri({x * 0.4f, -0.07f, 0.10f}, {x, -0.06f, -0.10f}, {x * 1.2f, -0.26f, -0.30f});
    }
    tri({0.0f, 0.0f, -0.40f}, {0.0f, 0.16f, -0.55f}, {0.0f, -0.14f, -0.52f});
    return m;
}


MeshData makeSharkMesh() {
    MeshData m;
    m.kind = surface_kind::kRock;   // sixgill: dark brown-grey, eel-like
    const float zs[9] = {2.10f, 1.60f, 1.00f, 0.30f, -0.50f, -1.10f, -1.60f, -1.90f, -2.10f};
    const float ws[9] = {0.03f, 0.18f, 0.30f, 0.34f, 0.28f, 0.20f, 0.12f, 0.06f, 0.02f};
    const float hs[9] = {0.05f, 0.20f, 0.30f, 0.32f, 0.26f, 0.18f, 0.11f, 0.06f, 0.02f};
    std::vector<glm::vec3> path;
    std::vector<glm::vec2> half;
    for (int i = 0; i < 9; ++i) {
        path.push_back(glm::vec3(0.0f, 0.0f, zs[i]));
        half.push_back(glm::vec2(ws[i], hs[i]));
    }
    geo::loft(m, path, half, glm::vec3(1.0f, 0.0f, 0.0f), 8, 0.18f, true, true, 2.0f);
    auto tri = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        glm::vec3 n = glm::cross(b - a, c - a);
        const float len = glm::length(n);
        n = len > 1e-8f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
        geo::triFacing(m, geo::vertex(a, n, glm::vec2(0.0f), 0.18f), geo::vertex(b, n, glm::vec2(1.0f, 0.0f), 0.18f),
                       geo::vertex(c, n, glm::vec2(0.0f, 1.0f), 0.18f), n);
    };
    // dorsal fin (swept back)
    tri({0.0f, 0.28f, 0.35f}, {0.0f, 0.30f, -0.25f}, {0.0f, 0.72f, -0.06f});
    // pectoral fins
    tri({0.30f, 0.04f, 0.90f}, {0.98f, -0.10f, 0.42f}, {0.34f, -0.06f, 0.62f});
    tri({-0.30f, 0.04f, 0.90f}, {-0.98f, -0.10f, 0.42f}, {-0.34f, -0.06f, 0.62f});
    // pelvic + anal fins
    tri({0.18f, -0.10f, -0.90f}, {0.40f, -0.22f, -1.25f}, {0.14f, -0.06f, -1.10f});
    tri({-0.18f, -0.10f, -0.90f}, {-0.40f, -0.22f, -1.25f}, {-0.14f, -0.06f, -1.10f});
    tri({0.0f, -0.20f, -1.30f}, {0.0f, -0.36f, -1.72f}, {0.0f, -0.14f, -1.58f});
    // caudal fin (crescent)
    tri({0.0f, 0.04f, -2.02f}, {0.0f, 0.56f, -2.38f}, {0.0f, 0.16f, -2.20f});
    tri({0.0f, 0.02f, -2.02f}, {0.0f, -0.30f, -2.26f}, {0.0f, 0.0f, -2.16f});
    // eyes
    geo::blob(m, glm::vec3(0.14f, 0.10f, 1.72f), glm::vec3(0.035f), 0.2f, 0x5A4Bu, 3, 5, 0.3f);
    geo::blob(m, glm::vec3(-0.14f, 0.10f, 1.72f), glm::vec3(0.035f), 0.2f, 0x5A4Bu, 3, 5, 0.3f);
    return m;
}

MeshData makeSquidTentacleMesh() {
    MeshData m;
    m.kind = surface_kind::kRock;   // pale reddish, seen only in silhouette
    std::vector<glm::vec3> path = {{0.0f, 0.0f, 0.0f},   {0.05f, 0.35f, 0.02f},  {0.02f, 0.75f, 0.10f},
                                   {-0.08f, 1.15f, 0.05f}, {-0.10f, 1.50f, -0.15f}, {0.05f, 1.85f, -0.10f},
                                   {0.25f, 2.05f, 0.0f}, {0.42f, 2.15f, 0.10f}};
    std::vector<float> radius = {0.13f, 0.115f, 0.10f, 0.085f, 0.070f, 0.055f, 0.040f, 0.020f};
    geo::tube(m, path, radius, 6, 0.30f, true, false);
    for (int i = 1; i < 6; ++i) {
        const glm::vec3 p = path[(size_t)i];
        const glm::vec3 dir = glm::normalize(path[(size_t)i + 1] - path[(size_t)i]);
        const glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)));
        geo::blob(m, p + side * radius[(size_t)i] * 0.9f, glm::vec3(radius[(size_t)i] * 0.45f), 0.35f,
                  0x5C1Du + (uint32_t)i, 3, 5, 0.35f);
    }
    return m;
}

// A hazard tangle: cables and net wire heaped high enough to catch a walker.
MeshData makeTangleMesh(uint32_t seed) {
    MeshData m;
    m.kind = surface_kind::kSteel;
    geo::Rng rng(seed);
    for (int c = 0; c < 6; ++c) {
        const float a0 = rng.range(0.0f, kTwoPi);
        const float a1 = a0 + rng.range(1.2f, 3.4f);
        const glm::vec3 p0(std::cos(a0) * rng.range(0.6f, 2.2f), 0.02f, std::sin(a0) * rng.range(0.6f, 2.2f));
        const glm::vec3 p1(std::cos(a1) * rng.range(0.6f, 2.2f), 0.02f, std::sin(a1) * rng.range(0.6f, 2.2f));
        std::vector<glm::vec3> path;
        std::vector<float> rad;
        const int n = 7;
        const float peak = rng.range(0.55f, 1.75f);
        for (int i = 0; i <= n; ++i) {
            const float t = (float)i / (float)n;
            glm::vec3 p = glm::mix(p0, p1, t);
            p.y += peak * std::sin(3.14159265f * t) * (0.75f + 0.35f * rng.next());
            p.x += rng.signedUnit() * 0.12f;
            p.z += rng.signedUnit() * 0.12f;
            path.push_back(p);
            rad.push_back(rng.range(0.030f, 0.055f));
        }
        geo::tube(m, path, rad, 5, 0.62f, false, false);
    }
    // net wire: a loose grid draped over the heap
    for (int i = 0; i < 4; ++i) {
        const float x = -1.4f + 0.9f * (float)i;
        std::vector<glm::vec3> path;
        for (int k = 0; k < 4; ++k) {
            const float z = -1.4f + 0.95f * (float)k;
            path.push_back(glm::vec3(x + rng.signedUnit() * 0.12f,
                                     0.15f + 0.55f * std::abs(std::sin((float)k * 1.3f + (float)i)),
                                     z));
        }
        geo::tube(m, path, 0.018f, 4, 0.65f, false);
    }
    for (int k = 0; k < 3; ++k) {
        const float z = -1.2f + 1.0f * (float)k;
        std::vector<glm::vec3> path;
        for (int i = 0; i < 4; ++i) {
            const float x = -1.4f + 0.9f * (float)i;
            path.push_back(glm::vec3(x, 0.12f + 0.50f * std::abs(std::cos((float)i * 1.1f + (float)k)), z));
        }
        geo::tube(m, path, 0.018f, 4, 0.65f, false);
    }
    // two vertical cables hanging into the tangle
    for (int i = 0; i < 2; ++i) {
        const float a = rng.range(0.0f, kTwoPi);
        const glm::vec3 top(std::cos(a) * 0.5f, 2.5f, std::sin(a) * 0.5f);
        const glm::vec3 bottom(std::cos(a) * 0.9f, 0.15f, std::sin(a) * 0.9f);
        geo::tube(m, {top, 0.5f * (top + bottom) + glm::vec3(0.0f, -0.15f, 0.0f), bottom}, 0.028f, 4, 0.62f, false);
    }
    return m;
}


void pushItem(const Mesh* mesh, const glm::mat4& model, int material, bool castShadow) {
    DrawItem item;
    item.mesh = mesh;
    item.model = model;
    item.material = material;
    item.castShadow = castShadow;
    g_items.push_back(item);
}

size_t meshTriangles(const MeshData& md) { return md.indices.size() / 3; }

}  // namespace

// ===========================================================================
void build() {
    destroy();
    geo::Rng rng(kSeed);

    MeshData fishData = makeFishMesh();
    MeshData shrimpData = makeShrimpMesh(kSeed + 1u);
    MeshData lilyData = makeLilyMesh();
    MeshData crabData = makeCrabMesh();
    MeshData cucumberData = makeCucumberMesh(kSeed + 2u);
    MeshData wormData = makeWormClumpMesh(kSeed + 3u);
    MeshData lionData = makeLionfishMesh();
    MeshData sharkData = makeSharkMesh();
    MeshData squidData = makeSquidTentacleMesh();

    g_fishMesh.upload(fishData.vertices, fishData.indices);
    g_shrimpMesh.upload(shrimpData.vertices, shrimpData.indices);
    g_lilyMesh.upload(lilyData.vertices, lilyData.indices);
    g_crabMesh.upload(crabData.vertices, crabData.indices);
    g_cucumberMesh.upload(cucumberData.vertices, cucumberData.indices);
    g_wormMesh.upload(wormData.vertices, wormData.indices);
    g_lionMesh.upload(lionData.vertices, lionData.indices);
    g_sharkMesh.upload(sharkData.vertices, sharkData.indices);
    g_squidMesh.upload(squidData.vertices, squidData.indices);

    g_items.reserve(160);

    // ---- shoals ------------------------------------------------------------
    g_iFish = (int)g_items.size();
    g_fish.clear();
    g_fish.resize((size_t)kFishCount);
    for (int i = 0; i < kFishCount; ++i) {
        const glm::vec3 home = i < kFishA ? g_homeA : g_homeB;
        Fish& f = g_fish[(size_t)i];
        f.p = home + glm::vec3(rng.signedUnit() * 3.5f, rng.signedUnit() * 1.2f, rng.signedUnit() * 3.5f);
        f.v = glm::vec3(rng.signedUnit() * 0.4f, rng.signedUnit() * 0.1f, rng.signedUnit() * 0.4f) +
              glm::vec3(0.25f, 0.0f, 0.0f);
        f.scale = rng.range(0.26f, 0.62f);
        f.phase = rng.range(0.0f, kTwoPi);
        pushItem(&g_fishMesh, basisMatrix(f.v, f.p, f.scale), material_id::kCorrosion, false);
    }

    // ---- blind shrimp on the rusticle curtains -----------------------------
    g_iShrimp = (int)g_items.size();
    for (int c = 0; c < kShrimpClusters; ++c) {
        const float side = (c % 2 == 0) ? 1.0f : -1.0f;
        const float s = rng.range(3.0f, 44.0f);
        const float y = fcTop(s) - rng.range(0.12f, 0.95f);
        const glm::vec3 n = hullNormal(s, y, side);
        const glm::vec3 p = hullPoint(s, y, side) + n * 0.015f;
        pushItem(&g_shrimpMesh, surfaceMatrix(p, n, .66f + 0.17f * (float)(c % 3)), material_id::kSediment, false);
    }

    // ---- sea lilies: near the bow and out in the debris field --------------
    g_iLily = (int)g_items.size();
    g_lilyBase.clear();
    g_lilyPhase.clear();
    for (int i = 0; i < kLilyCount; ++i) {
        float x = rng.range(-38.0f, 38.0f);
        const float z = i < 8 ? rng.range(-26.0f, 40.0f) : rng.range(150.0f, 320.0f);
        if (z < 140.0f && std::abs(x) < 16.0f) x = (x < 0.0f ? -1.0f : 1.0f) * rng.range(17.0f, 30.0f);
        const float y = noise::seabedHeight(x, z) - 0.02f;
        const glm::vec3 p(x, y, z);
        const float scale = rng.range(1.15f, 1.95f);
        glm::mat4 model = glm::translate(glm::mat4(1.0f), p);
        model = glm::scale(model, glm::vec3(scale));
        pushItem(&g_lilyMesh, model, material_id::kSediment, false);
        g_lilyBase.push_back(p);
        g_lilyPhase.push_back(rng.range(0.0f, kTwoPi));
    }

    // ---- crabs, sea cucumbers, tube worms ----------------------------------
    g_iCrab = (int)g_items.size();
    for (int i = 0; i < kCrabCount; ++i) {
        float x = rng.range(-34.0f, 34.0f);
        const float z = rng.range(-30.0f, 60.0f);
        if (std::abs(x) < 17.0f) x = (x < 0.0f ? -1.0f : 1.0f) * rng.range(18.0f, 32.0f);
        const float y = noise::seabedHeight(x, z) - 0.02f;
        glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
        model = glm::rotate(model, rng.range(0.0f, kTwoPi), glm::vec3(0.0f, 1.0f, 0.0f));
        model = glm::scale(model, glm::vec3(rng.range(0.85f, 1.3f)));
        pushItem(&g_crabMesh, model, material_id::kCorrosion, false);
    }
    g_iCucumber = (int)g_items.size();
    for (int i = 0; i < kCucumberCount; ++i) {
        float x = rng.range(-40.0f, 40.0f);
        const float z = i < 3 ? rng.range(-25.0f, 50.0f) : rng.range(150.0f, 300.0f);
        if (z < 140.0f && std::abs(x) < 17.0f) x = (x < 0.0f ? -1.0f : 1.0f) * rng.range(18.0f, 32.0f);
        const float y = noise::seabedHeight(x, z) - 0.01f;
        glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
        model = glm::rotate(model, rng.range(0.0f, kTwoPi), glm::vec3(0.0f, 1.0f, 0.0f));
        pushItem(&g_cucumberMesh, model, material_id::kSediment, false);
    }
    g_iWorm = (int)g_items.size();
    for (int i = 0; i < kWormClumps; ++i) {
        if (i < 5) {
            const float side = (i % 2 == 0) ? 1.0f : -1.0f;
            const float s = rng.range(4.0f, 42.0f);
            const float y = fcTop(s) - rng.range(0.08f, 0.55f);
            const glm::vec3 n = hullNormal(s, y, side);
            pushItem(&g_wormMesh, surfaceMatrix(hullPoint(s, y, side) + n * 0.02f, n, rng.range(0.8f, 1.3f)),
                     material_id::kSediment, false);
        } else {
            float x = rng.range(-30.0f, 30.0f);
            if (std::abs(x) < 17.0f) x = (x < 0.0f ? -1.0f : 1.0f) * rng.range(18.0f, 28.0f);
            const float z = rng.range(-20.0f, 40.0f);
            const float y = noise::seabedHeight(x, z) - 0.02f;
            pushItem(&g_wormMesh, glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)), material_id::kSediment,
                     false);
        }
    }

    // ---- two pale lionfish drifting near the well deck ---------------------
    g_iLion = (int)g_items.size();
    g_lionBase.clear();
    g_lionPhase.clear();
    {
        const glm::vec3 bases[2] = {glm::vec3(6.0f, 13.8f, 34.0f), glm::vec3(-3.0f, 12.6f, 44.0f)};
        for (int i = 0; i < kLionfishCount; ++i) {
            g_lionBase.push_back(bases[i]);
            g_lionPhase.push_back(rng.range(0.0f, kTwoPi));
            pushItem(&g_lionMesh, basisMatrix(glm::vec3(1.0f, 0.0f, 0.0f), bases[i], 0.55f),
                     material_id::kSediment, false);
        }
    }

    // ---- sixgill shark + squid cameo --------------------------------------
    g_iShark = (int)g_items.size();
    pushItem(&g_sharkMesh, hiddenMatrix(), material_id::kCorrosion, false);
    g_iSquid = (int)g_items.size();
    pushItem(&g_squidMesh, hiddenMatrix(), material_id::kCorrosion, false);

    // ---- cable tangles (hazards) ------------------------------------------
    g_iTangle = (int)g_items.size();
    const glm::vec2 tangleXZ[kTangleCount] = {glm::vec2(-14.0f, 186.0f), glm::vec2(22.0f, 262.0f),
                                              glm::vec2(-20.0f, 348.0f)};
    size_t tangleTris = 0;
    for (int i = 0; i < kTangleCount; ++i) {
        MeshData tangle = makeTangleMesh(kSeed + 100u + (uint32_t)i * 7u);
        tangleTris += meshTriangles(tangle);
        g_tangleMesh[i].upload(tangle.vertices, tangle.indices);
        const float x = tangleXZ[i].x, z = tangleXZ[i].y;
        const float y = noise::seabedHeight(x, z) - 0.05f;
        glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z));
        model = glm::rotate(model, rng.range(0.0f, kTwoPi), glm::vec3(0.0f, 1.0f, 0.0f));
        pushItem(&g_tangleMesh[i], model, material_id::kCorrosion, false);
        g_tangles[i].centre = glm::vec3(x, y, z);
        g_tangles[i].radius = 2.2f;
        g_tangles[i].height = 2.4f;
    }

    g_caught = false;
    g_activeTangle = -1;
    g_progress = 0.0f;
    g_cooldown = 0.0f;
    g_shark = SharkState{};
    g_squidUsed = false;
    g_squidVisible = false;
    g_squidTimer = 0.0f;
    g_ready = true;

    const size_t dynamicTris = meshTriangles(fishData) * (size_t)kFishCount +
                               meshTriangles(shrimpData) * (size_t)kShrimpClusters +
                               meshTriangles(lilyData) * (size_t)kLilyCount +
                               meshTriangles(crabData) * (size_t)kCrabCount +
                               meshTriangles(cucumberData) * (size_t)kCucumberCount +
                               meshTriangles(wormData) * (size_t)kWormClumps +
                               meshTriangles(lionData) * (size_t)kLionfishCount + meshTriangles(sharkData) +
                               meshTriangles(squidData) + tangleTris;
    logger::info("fauna: %d items, %zu dynamic tris (fish %d, shrimp %d, lilies %d, crabs %d, worms %d)",
                 (int)g_items.size(), dynamicTris, kFishCount, kShrimpClusters, kLilyCount, kCrabCount, kWormClumps);
}

void destroy() {
    g_fishMesh.destroy();
    g_shrimpMesh.destroy();
    g_lilyMesh.destroy();
    g_crabMesh.destroy();
    g_cucumberMesh.destroy();
    g_wormMesh.destroy();
    g_lionMesh.destroy();
    g_sharkMesh.destroy();
    g_squidMesh.destroy();
    for (int i = 0; i < kTangleCount; ++i) g_tangleMesh[i].destroy();
    g_items.clear();
    g_fish.clear();
    g_lilyBase.clear();
    g_lilyPhase.clear();
    g_lionBase.clear();
    g_lionPhase.clear();
    g_ready = false;
}

const std::vector<DrawItem>& items() { return g_items; }
bool ready() { return g_ready; }

// ===========================================================================
void update(float dt, float time, const glm::vec3& cameraPosition, const glm::vec3& cameraForward) {
    if (!g_ready) return;
    const float step = std::min(std::max(dt, 0.0f), 0.05f);

    // ---- boid shoals: cohesion + alignment + separation, drawn to the lamp ----
    for (int i = 0; i < kFishCount; ++i) {
        Fish& f = g_fish[(size_t)i];
        glm::vec3 cohesion(0.0f);
        glm::vec3 alignment(0.0f);
        glm::vec3 separation(0.0f);
        int neighbours = 0;
        for (int j = 0; j < kFishCount; ++j) {
            if (j == i) continue;
            const glm::vec3 d = g_fish[(size_t)j].p - f.p;
            const float d2 = glm::dot(d, d);
            if (d2 < 16.0f) {
                cohesion += g_fish[(size_t)j].p;
                alignment += g_fish[(size_t)j].v;
                ++neighbours;
                if (d2 < 1.44f) separation -= d / (d2 + 0.06f);
            }
        }
        glm::vec3 accel(0.0f);
        if (neighbours > 0) {
            accel += (cohesion / (float)neighbours - f.p) * 0.30f;
            accel += (alignment / (float)neighbours - f.v) * 0.85f;
        }
        accel += separation * 2.4f;
        const glm::vec3 home = i < kFishA ? g_homeA : g_homeB;
        const glm::vec3 toHome = home - f.p;
        const float homeDist = glm::length(toHome);
        if (homeDist > 6.5f && homeDist > 1e-4f) accel += (toHome / homeDist) * (homeDist - 6.5f) * 0.28f;
        // the ADS lamp attracts them, the visor itself pushes them away
        const glm::vec3 toLamp = cameraPosition - f.p;
        const float lampDist = glm::length(toLamp);
        if (lampDist > 0.1f) {
            const glm::vec3 dir = toLamp / lampDist;
            const float attract = glm::clamp((lampDist - 2.4f) / 7.0f, 0.0f, 1.0f);
            accel += dir * (attract * 0.55f);
            if (lampDist < 2.4f) accel -= dir * (2.4f - lampDist) * 3.0f;
            // swim around the pilot rather than through the suit
            const glm::vec3 side = glm::normalize(glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f, 0.0f, 0.0f));
            accel += side * (glm::clamp(1.0f - lampDist / 5.0f, 0.0f, 1.0f) * 0.30f);
        }
        const float ph = f.phase;
        accel += glm::vec3(std::sin(time * 0.9f + ph * 7.1f), 0.5f * std::sin(time * 0.7f + ph * 3.3f),
                           std::cos(time * 0.8f + ph * 5.7f)) * 0.30f;
        const float floorY = noise::seabedHeight(f.p.x, f.p.z) + 0.5f;
        if (f.p.y < floorY) accel.y += (floorY - f.p.y) * 6.0f;
        if (f.p.y > 26.0f) accel.y -= (f.p.y - 26.0f) * 0.6f;
        // keep the shoal out of the ship: push up when a fish is inside the shell's plan
        if (f.p.z > -7.0f && f.p.z < 143.0f && f.p.y < 13.0f) {
            const float s = std::min(std::max(f.p.z + 6.0f, 0.4f), 140.0f);
            const float halfWidth = halfWidthAt(s, std::max(f.p.y, 1.2f)) + 0.8f;
            if (std::abs(f.p.x) < halfWidth) accel.y += 3.2f;
        }
        f.v += accel * step;
        const float speed = glm::length(f.v);
        if (speed > 1e-5f) {
            const float wanted = glm::clamp(speed, 0.25f, 1.7f);
            f.v *= wanted / speed;
        }
        f.p += f.v * step;
        g_items[(size_t)(g_iFish + i)].model = basisMatrix(f.v, f.p, f.scale);
    }

    // ---- sixgill shark: circles the bow, veers away from the helmet beams ----
    {
        const float cycle = 155.0f;
        const float phase = std::fmod(std::max(time, 0.0f), cycle);
        g_shark.visible = phase < 48.0f;
        if (g_shark.visible) {
            const float period = 78.0f;
            const float ang = kTwoPi * (time / period);
            const glm::vec3 centre(0.0f, 15.0f, 0.0f);
            const float rx = 26.0f, rz = 22.0f;
            glm::vec3 p = centre + glm::vec3(rx * std::cos(ang), 0.85f * std::sin(ang * 2.1f), rz * std::sin(ang));
            const glm::vec3 tangent =
                glm::normalize(glm::vec3(-rx * std::sin(ang), 0.0f, rz * std::cos(ang)));
            const glm::vec3 toShark = p - cameraPosition;
            const float dist = glm::length(toShark);
            float exposure = 0.0f;
            if (dist > 1.0f) {
                exposure = glm::clamp((glm::dot(toShark / dist, cameraForward) - 0.86f) / 0.12f, 0.0f, 1.0f);
            }
            g_shark.avoid += (exposure - g_shark.avoid) * glm::min(1.0f, step * 1.8f);
            const glm::vec3 lateral = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), tangent));
            p += lateral * (g_shark.avoid * 7.5f);
            p.y -= g_shark.avoid * 1.3f;
            const glm::vec3 heading = glm::normalize(tangent + lateral * (g_shark.avoid * 0.9f));
            g_items[(size_t)g_iShark].model = basisMatrix(heading, p, 1.0f);
        } else {
            g_items[(size_t)g_iShark].model = hiddenMatrix();
        }
    }

    // ---- giant-squid cameo: once, in the debris-field dark -------------------
    if (!g_squidUsed && time > 40.0f && cameraPosition.z > 200.0f) {
        const glm::vec3 right =
            glm::normalize(glm::cross(cameraForward, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(1e-4f, 0.0f, 0.0f));
        glm::vec3 spot = cameraPosition + cameraForward * 30.0f + right * 7.0f;
        spot.y = noise::seabedHeight(spot.x, spot.z);
        g_squidPos = spot;
        g_squidVisible = true;
        g_squidUsed = true;
        g_squidTimer = 9.0f;
    }
    if (g_squidVisible) {
        g_squidTimer -= step;
        if (g_squidTimer <= 0.0f) {
            g_squidVisible = false;
            g_items[(size_t)g_iSquid].model = hiddenMatrix();
        } else {
            const float curl = std::sin(time * 1.4f) * 0.6f;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), g_squidPos);
            model = glm::rotate(model, curl, glm::vec3(0.25f, 0.0f, 0.97f));
            g_items[(size_t)g_iSquid].model = model;
        }
    }

    // ---- sessile life sways; lionfish drift ---------------------------------
    for (int i = 0; i < kLilyCount; ++i) {
        const float ph = g_lilyPhase[(size_t)i];
        glm::mat4 model = glm::translate(glm::mat4(1.0f), g_lilyBase[(size_t)i]);
        model = glm::rotate(model, 0.10f * std::sin(time * 0.45f + ph), glm::vec3(0.0f, 0.0f, 1.0f));
        model = glm::rotate(model, 0.07f * std::sin(time * 0.33f + ph * 1.7f), glm::vec3(1.0f, 0.0f, 0.0f));
        g_items[(size_t)(g_iLily + i)].model = model;
    }
    for (int i = 0; i < kLionfishCount; ++i) {
        const float ph = g_lionPhase[(size_t)i];
        const glm::vec3 base = g_lionBase[(size_t)i];
        const glm::vec3 p = base + glm::vec3(std::sin(time * 0.08f + ph) * 2.5f, 0.25f * std::sin(time * 0.23f + ph),
                                             std::cos(time * 0.06f + ph) * 2.0f);
        const glm::vec3 vel(std::cos(time * 0.08f + ph) * 0.20f, 0.06f * std::cos(time * 0.23f + ph),
                            -std::sin(time * 0.06f + ph) * 0.12f);
        g_items[(size_t)(g_iLion + i)].model = basisMatrix(vel, p, 0.55f);
    }

    // ---- entanglements ------------------------------------------------------
    if (g_cooldown > 0.0f) g_cooldown = std::max(0.0f, g_cooldown - step);
}

// ===========================================================================
bool updateEntanglement(const glm::vec3& playerPos) {
    if (!g_ready) return false;
    if (g_caught) return true;
    if (g_cooldown > 0.0f) return false;
    for (int i = 0; i < kTangleCount; ++i) {
        const glm::vec3 d = playerPos - g_tangles[i].centre;
        const float horizontal = std::sqrt(d.x * d.x + d.z * d.z);
        if (horizontal < g_tangles[i].radius && d.y > -1.0f && d.y < g_tangles[i].height) {
            g_caught = true;
            g_activeTangle = i;
            g_progress = 0.0f;
            return true;
        }
    }
    return false;
}

float struggle(float dt, bool pulling) {
    if (!g_caught) return 1.0f;
    if (pulling) {
        g_progress = std::min(1.0f, g_progress + std::max(dt, 0.0f) / 1.8f);
        if (g_progress >= 1.0f) {
            g_caught = false;
            g_activeTangle = -1;
            g_cooldown = 4.0f;
        }
    }
    return g_progress;
}

bool caught() { return g_caught; }
float struggleProgress() { return g_progress; }

glm::vec3 tanglePoint() {
    if (g_activeTangle < 0 || g_activeTangle >= kTangleCount) return glm::vec3(0.0f);
    return g_tangles[g_activeTangle].centre + glm::vec3(0.0f, 1.0f, 0.0f);
}

void resetEntanglement() {
    g_caught = false;
    g_activeTangle = -1;
    g_progress = 0.0f;
    g_cooldown = 0.0f;
}

}  // namespace fauna
