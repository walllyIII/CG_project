#include "scene/wreckbreak.hpp"
#include "scene/rift.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "scene/break_plant.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// ===========================================================================
// M1-E: the torn break at the aft end of the bow piece.
//
// The intact ship dies at s = kBreakS (world z = +143): the deckhouse, its side
// walls and the boat deck are cut there. The hull shell itself runs two metres
// further aft (to s = kLength, z = +145) and ends in an open ring.
//
// So the break is built as three parts that stack up the full aft face:
//   * below wellTop (~10.8 m): the torn collar over the open shell ring - jagged
//     teeth 0.3-1.9 m long, peeled flaps, and the bare transverse frames of the
//     last 6 m of the hull, silhouetted against a dark inner plug;
//   * the deck levels (C 14 / B 17 / A 19.8 / boat 21): slabs torn out of the
//     deckhouse cut, sagging and staggered, with partial bulkheads and posts
//     visible in the gaps, over a dark kVoid wall that closes the cut;
//   * above the boat deck: torn bulwark / deckhouse-wall stubs and two big
//     peeled wall panels that break the flat top silhouette.
// Broken pipes and cable bundles hang out of the opening; everything is baked
// in world space from the analytic hull in scene/hull.hpp.
// The large plates on the sea bed are built by scene/plates.cpp.
// ===========================================================================
namespace wreckbreak {
namespace {

using namespace hull::shape;

constexpr float kZCut = kZ0 + kBreakS;    // 143 m: deckhouse cut plane
constexpr float kZEnd = kZ0 + kLength;    // 145 m: open end of the hull shell
constexpr float kRad = 0.01745329252f;

float ringTop() { return wellTop(kBreakS); }

// 0 = stable black scale, 1 = fresh orange rust. Torn edges bleed more.
float rustWear(const glm::vec3& p, float base) {
    const float a = geo::fbm2(p.x * 0.55f + 7.0f, p.z * 0.55f - 3.0f, 3);
    const float b = geo::fbm2(p.y * 1.10f + 31.0f, p.z * 0.90f + 11.0f, 2);
    return clamp01(base + 0.62f * (a - 0.42f) + 0.22f * (b - 0.5f));
}

inline float hashf(int i, float salt) { return geo::hash1((float)i * 1.37f + salt); }

// ---------------------------------------------------------------------------
// a parametric quad sheet with per-vertex normals from the grid
// ---------------------------------------------------------------------------
struct Sheet {
    int nu = 0, nv = 0;
    std::vector<glm::vec3> p, n;
    std::vector<float> w;
    std::vector<uint8_t> keep;    // optional per-cell mask (empty = emit all)
    int at(int i, int j) const { return j * (nu + 1) + i; }
};

template <typename PosFn, typename WearFn>
Sheet makeSheet(int nu, int nv, PosFn pos, WearFn wear) {
    Sheet s;
    s.nu = nu;
    s.nv = nv;
    const int stride = nu + 1;
    const size_t count = (size_t)stride * (size_t)(nv + 1);
    s.p.resize(count);
    s.n.assign(count, glm::vec3(0.0f, 1.0f, 0.0f));
    s.w.resize(count);
    for (int j = 0; j <= nv; ++j) {
        for (int i = 0; i <= nu; ++i) {
            const float u = (float)i / (float)nu, v = (float)j / (float)nv;
            const size_t k = (size_t)j * (size_t)stride + (size_t)i;
            s.p[k] = pos(u, v);
            s.w[k] = clamp01(wear(u, v));
        }
    }
    for (int j = 0; j <= nv; ++j) {
        for (int i = 0; i <= nu; ++i) {
            const int im = std::max(i - 1, 0), ip = std::min(i + 1, nu);
            const int jm = std::max(j - 1, 0), jp = std::min(j + 1, nv);
            const glm::vec3 du = s.p[(size_t)j * stride + ip] - s.p[(size_t)j * stride + im];
            const glm::vec3 dv = s.p[(size_t)jp * stride + i] - s.p[(size_t)jm * stride + i];
            const glm::vec3 nn = glm::cross(du, dv);
            const float len = glm::length(nn);
            s.n[(size_t)j * stride + i] = len > 1e-9f ? nn / len : glm::vec3(0.0f, 1.0f, 0.0f);
        }
    }
    return s;
}

inline Vertex vtx(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    return geo::vertex(p, n, uv, clamp01(wear));
}

void emitSheet(MeshData& m, const Sheet& s) {
    const int stride = s.nu + 1;
    for (int j = 0; j < s.nv; ++j) {
        for (int i = 0; i < s.nu; ++i) {
            // keep has one entry per quad, p/n have one per vertex.
            if (!s.keep.empty() && s.keep.at((size_t)j * s.nu + i) == 0) continue;
            const int k0 = j * stride + i, k1 = k0 + 1, k2 = k0 + stride + 1, k3 = k0 + stride;
            const glm::vec2 uv0((float)i / s.nu, (float)j / s.nv);
            const glm::vec2 uv1((float)(i + 1) / s.nu, (float)j / s.nv);
            const glm::vec2 uv2((float)(i + 1) / s.nu, (float)(j + 1) / s.nv);
            const glm::vec2 uv3((float)i / s.nu, (float)(j + 1) / s.nv);
            const Vertex a = vtx(s.p[k0], s.n[k0], uv0, s.w[k0]);
            const Vertex b = vtx(s.p[k1], s.n[k1], uv1, s.w[k1]);
            const Vertex c = vtx(s.p[k2], s.n[k2], uv2, s.w[k2]);
            const Vertex d = vtx(s.p[k3], s.n[k3], uv3, s.w[k3]);
            geo::quadFacing(m, a, b, c, d, s.n[k0] + s.n[k1] + s.n[k2] + s.n[k3]);
        }
    }
}

std::vector<int> boundaryLoop(int nu, int nv) {
    std::vector<int> loop;
    const int stride = nu + 1;
    for (int i = 0; i <= nu; ++i) loop.push_back(i);
    for (int j = 1; j <= nv; ++j) loop.push_back(j * stride + nu);
    for (int i = nu - 1; i >= 0; --i) loop.push_back(nv * stride + i);
    for (int j = nv - 1; j >= 1; --j) loop.push_back(j * stride);
    return loop;
}

// Extruded slab: top surface (kindTop) + bottom + rim, thickness along the normals.
void emitSlab(MeshData& m, const Sheet& top, float thickness, float kindTop) {
    m.kind = kindTop;
    emitSheet(m, top);
    Sheet bot = top;
    for (size_t k = 0; k < top.p.size(); ++k) {
        bot.p[k] = top.p[k] - top.n[k] * thickness;
        bot.n[k] = -top.n[k];
    }
    m.kind = surface_kind::kSteel;
    emitSheet(m, bot);

    glm::vec3 centre(0.0f);
    for (const glm::vec3& p : top.p) centre += p;
    centre /= (float)top.p.size();
    const std::vector<int> loop = boundaryLoop(top.nu, top.nv);
    for (size_t k = 0; k < loop.size(); ++k) {
        const int i0 = loop[k], i1 = loop[(k + 1) % loop.size()];
        const glm::vec3 A = top.p[i0], B = top.p[i1];
        const glm::vec3 nA = top.n[i0], nB = top.n[i1];
        glm::vec3 out = glm::cross(glm::normalize(nA + nB), B - A);
        if (glm::dot(out, 0.5f * (A + B) - centre) < 0.0f) out = -out;
        const float len = glm::length(out);
        if (len < 1e-8f) continue;
        out /= len;
        const glm::vec3 Ab = A - nA * thickness, Bb = B - nB * thickness;
        const float w = 0.5f * (top.w[i0] + top.w[i1]);
        const Vertex va = vtx(A, out, glm::vec2(A.x, A.z), w);
        const Vertex vb = vtx(B, out, glm::vec2(B.x, B.z), w);
        const Vertex vbb = vtx(Bb, out, glm::vec2(Bb.x, Bb.z), w);
        const Vertex vaa = vtx(Ab, out, glm::vec2(Ab.x, Ab.z), w);
        geo::quadFacing(m, va, vb, vbb, vaa, out);
    }
}

// Catmull-Rom resample of a control polyline (pipes, cables).
std::vector<glm::vec3> smoothPath(const std::vector<glm::vec3>& ctrl, int sub) {
    std::vector<glm::vec3> out;
    if (ctrl.size() < 2) return ctrl;
    out.reserve((ctrl.size() - 1) * (size_t)std::max(1, sub) + 1);
    for (size_t k = 0; k + 1 < ctrl.size(); ++k) {
        const glm::vec3 p0 = ctrl[k == 0 ? 0 : k - 1];
        const glm::vec3 p1 = ctrl[k];
        const glm::vec3 p2 = ctrl[k + 1];
        const glm::vec3 p3 = ctrl[std::min(k + 2, ctrl.size() - 1)];
        for (int i = 0; i < sub; ++i) {
            const float t = (float)i / (float)sub;
            const float t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                  (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
        }
    }
    out.push_back(ctrl.back());
    return out;
}

// ===========================================================================
// A. torn collar over the open shell ring + peeled shell plating
// ===========================================================================
void addTornCollar(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float yTop = ringTop();
    const int nv = 42;
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        const float seed = side > 0 ? 3.7f : 19.3f;

        auto shellPoint = [&](float y) {
            const float s = kLength + stemS(y);
            const float x = halfWidthAt(s, y);
            return glm::vec3(sd * x, y, kZ0 + s);
        };
        auto tooth = [&](float v) {
            const float n = geo::fbm2(v * 9.0f + seed, seed * 2.3f, 3);
            const float saw = std::abs(std::sin(v * 16.0f + seed));
            return 0.10f + 1.60f * (0.52f * n + 0.48f * saw);
        };
        auto pos = [&](float u, float v) {
            const float y = -1.3f + (yTop + 0.02f + 1.3f) * v;
            const glm::vec3 b = shellPoint(y);
            const float wob0 = 0.55f * (geo::fbm2(v * 6.0f + seed * 1.1f, 1.7f, 2) - 0.3f);
            const float bulge = 0.05f + 0.09f * geo::fbm2(v * 5.0f + seed, 3.1f, 2);
            const float t = tooth(v);
            glm::vec3 cp[5];
            cp[0] = glm::vec3(b.x + sd * 0.012f, b.y - 0.015f, b.z - 1.75f - wob0);
            cp[1] = glm::vec3(b.x + sd * (0.02f + bulge), b.y + 0.03f, b.z - 0.70f);
            cp[2] = glm::vec3(b.x + sd * (0.04f + bulge), b.y, b.z + 0.04f);
            cp[3] = glm::vec3(b.x + sd * (0.08f + bulge + 0.03f * t), b.y + 0.04f * geo::vnoise2(v * 5.0f, 7.1f), b.z + t);
            cp[4] = glm::vec3(b.x - sd * 0.32f, b.y - 0.10f, b.z + t - 0.62f);
            const float fu = u * 4.0f;
            const int seg = std::min(3, (int)fu);
            const float ft = fu - (float)seg;
            return cp[seg] * (1.0f - ft) + cp[seg + 1] * ft;
        };
        const Sheet s = makeSheet(4, nv, pos, [&](float, float v) {
            const float y = -1.3f + (yTop + 1.32f) * v;
            return rustWear(glm::vec3(sd * 12.0f, y, kZEnd), 0.30f + 0.25f * v);
        });
        emitSheet(m, s);

        // a few extra torn points sticking further aft off the lip
        for (int i = 2; i + 2 < nv; i += 3) {
            const int k0 = s.at(3, i), k1 = s.at(3, i + 1);
            if (hashf(i, seed) < 0.35f) continue;
            const glm::vec3 A = s.p[k0], B = s.p[k1];
            const glm::vec3 T = B + glm::vec3(sd * 0.06f, 0.10f * (hashf(i + 7, seed) - 0.5f),
                                             0.30f + 0.65f * hashf(i + 3, seed));
            const glm::vec3 nA = s.n[k0];
            geo::triFacing(m, vtx(A, nA, glm::vec2(A.x, A.y), 0.6f), vtx(B, nA, glm::vec2(B.x, B.y), 0.6f),
                           vtx(T, nA, glm::vec2(T.x, T.y), 0.8f), nA);
        }
    }
}

// Peeled shell plating: bent strips thrown outboard (or folded back inboard and down).
void addShellFlaps(MeshData& m) {
    struct Flap {
        int side;
        float y0, y1, zHinge, out, aft, drop, curl, seed;
    };
    const Flap flaps[] = {
        {1, 7.2f, 10.2f, 143.6f, 1.55f, 2.20f, 1.10f, 0.85f, 1.1f},
        {1, 2.6f, 5.4f, 144.4f, 1.05f, 1.70f, 0.55f, 0.45f, 2.3f},
        {1, 9.2f, 10.8f, 142.9f, 2.10f, 2.60f, 1.70f, 1.25f, 3.7f},
        {-1, 6.4f, 9.8f, 143.2f, 1.80f, 2.40f, 1.35f, 1.05f, 4.9f},
        {-1, 1.8f, 4.6f, 144.6f, 0.90f, 1.60f, 0.45f, 0.35f, 6.1f},
        {-1, 9.6f, 10.8f, 142.6f, 2.30f, 2.20f, 1.90f, 1.40f, 7.3f},
        {1, 4.8f, 6.8f, 145.1f, -0.75f, 1.10f, 1.10f, 0.30f, 8.5f},   // folded inward
        {-1, 5.2f, 7.6f, 144.9f, -0.90f, 0.95f, 1.30f, 0.35f, 9.7f},  // folded inward/down
        {1, 8.0f, 10.6f, 141.6f, 1.30f, 3.10f, 0.75f, 0.60f, 10.9f},
        {-1, 3.0f, 6.0f, 141.2f, 1.15f, 3.30f, 0.65f, 0.50f, 12.1f},
        {1, 0.2f, 2.4f, 143.8f, 0.80f, 1.90f, 0.30f, 0.30f, 13.3f},
        {-1, 7.4f, 10.0f, 141.9f, 1.95f, 2.90f, 1.50f, 1.10f, 14.5f},
    };
    m.kind = surface_kind::kSteel;
    for (const Flap& f : flaps) {
        const float sd = (float)f.side;
        auto pos = [&](float u, float v) {
            const float y = f.y0 + (f.y1 - f.y0) * v;
            const float s = f.zHinge - kZ0;
            const glm::vec3 base(sd * halfWidthAt(s, y) * 1.005f, y, f.zHinge);
            glm::vec3 nrm = surfaceNormal(s, y);
            if (f.side < 0) nrm.x = -nrm.x;
            const float wrinkle = 0.075f * std::sin(v * 6.2f + u * 3.4f + f.seed) * u;
            return base + nrm * (f.out * u * u - f.curl * u * u * u + wrinkle) +
                   glm::vec3(0.0f, 0.0f, f.aft * u) + glm::vec3(0.0f, -f.drop * u * u, 0.0f) +
                   glm::vec3(0.0f, 0.06f * (v - 0.5f) * u, 0.0f);
        };
        const Sheet s = makeSheet(7, 4, pos, [&](float u, float v) {
            return rustWear(glm::vec3(sd * 12.0f, f.y0 + (f.y1 - f.y0) * v, f.zHinge + f.aft * u), 0.35f + 0.3f * (1.0f - u));
        });
        emitSheet(m, s);
    }
}

// Big plates hanging down into the opening from the torn top edge of the hull.
void addInwardBentPlates(MeshData& m) {
    struct Bent {
        float x, y, z, width, length, in, seed;
    };
    const Bent plates[] = {
        {-5.2f, 10.4f, 144.6f, 4.6f, 4.2f, 2.4f, 1.7f},
        {2.9f, 10.5f, 144.4f, 2.9f, 2.44f, 1.8f, 3.1f},
        {8.4f, 10.2f, 143.8f, 2.8f, 4.6f, 2.9f, 5.3f},
    };
    m.kind = surface_kind::kSteel;
    for (const Bent& b : plates) {
        auto pos = [&](float u, float v) {
            const float t=u*(.71f+.51f*geo::vnoise2(v*7.5f,b.seed));
            return glm::vec3(b.x + (v - .5f)*b.width*(1.f-.31f*t*t) + b.in*.21f*t*t,
                             b.y - b.length * t + 0.30f * t * t,
                             b.z - b.in * t * t + 0.25f * std::sin(v * 5.0f + b.seed) * t);
        };
        const Sheet s = makeSheet(7, 15, pos, [&](float u, float v) {
            return rustWear(glm::vec3(b.x + (v - 0.5f) * b.width, b.y - b.length * u, b.z), 0.4f + 0.3f * u);
        });
        emitSlab(m,s,.045f,surface_kind::kSteel);
    }
}

// Torn plate lips folded back INTO the opening at the rim: they catch the lamp and
// frame the dark interior when you look into the break.
void addRimPeels(MeshData& m) {
    struct Peel {
        int side;
        float y0, y1, z, reach, drop, seed;
    };
    const Peel ps[] = {
        {1, 3.2f, 6.4f, kZEnd - 0.60f, 2.6f, 0.9f, 1.7f},
        {1, 7.0f, 9.6f, kZEnd - 0.20f, 2.2f, 0.5f, 3.9f},
        {-1, 4.6f, 8.2f, kZEnd - 0.40f, 3.0f, 1.1f, 5.1f},
        {-1, 8.6f, 10.5f, kZEnd + 0.10f, 1.8f, 0.3f, 7.3f},
    };
    m.kind = surface_kind::kSteel;
    for (const Peel& p : ps) {
        const float sd = (float)p.side;
        auto pos = [&](float u, float v) {
            const float y = p.y0 + (p.y1 - p.y0) * v;
            const float s = p.z - kZ0;
            const glm::vec3 base(sd * halfWidthAt(s, y) * 0.985f, y, p.z);
            glm::vec3 nrm = surfaceNormal(s, y);
            if (p.side < 0) nrm.x = -nrm.x;
            const float wr = 0.12f * std::sin(v * 5.0f + u * 4.0f + p.seed) * u;
            return base - nrm * (p.reach * u * u) + glm::vec3(0.0f, -p.drop * u * u, 0.35f * u) + nrm * wr;
        };
        const Sheet sh = makeSheet(6, 4, pos, [&](float u, float v) {
            return rustWear(glm::vec3(sd * 13.0f, p.y0 + (p.y1 - p.y0) * v, p.z), 0.34f + 0.3f * (1.0f - u));
        });
        emitSheet(m, sh);
    }
}

// ===========================================================================
// B. the exposed deck stack, bulkheads, posts and the boat-deck stubs
// ===========================================================================
struct DeckPlateSpec {
    float y = 14.0f;
    float x0 = -12.5f, x1 = 12.5f;
    float zFront = 0.0f;
    float length = 3.0f;
    float sagDeg = 2.5f;
    float rollDeg = 0.0f;
    float camber = 0.15f;
    float thickness = 0.20f;
    float jagAmp = 1.30f;
    float wearBase = 0.32f;
    uint32_t seed = 1;
};

void addDeckPlate(MeshData& m, const DeckPlateSpec& sp) {
    const float sag = sp.sagDeg * kRad;
    const float roll = sp.rollDeg * kRad;
    const float maxX = std::max(1.0f, std::max(std::abs(sp.x0), std::abs(sp.x1)));
    auto extra = [&](float v) {
        const float n = geo::fbm2(v * 4.7f + (float)(sp.seed % 17u) * 1.7f, (float)(sp.seed % 13u) * 2.3f, 3);
        const float rip = geo::vnoise2(v*17.1f + sp.seed*1.37f, sp.seed*2.13f);
        const float cut = std::abs(v-(.29f+.4f*hashf(sp.seed,7.9f)));
        return sp.jagAmp * (.28f*n + .82f*rip - .91f*std::exp(-18.f*cut));
    };
    auto platePos = [&](float u, float v) {
        const float x = sp.x0 + (sp.x1 - sp.x0) * v;
        const float q = std::abs(x) / maxX;
        const float ly = sp.camber * (1.0f - q * q);
        const float lz = u * (sp.length + extra(v));
        const float y1 = ly * std::cos(sag) - lz * std::sin(sag);
        const float z1 = ly * std::sin(sag) + lz * std::cos(sag);
        const float x2 = x * std::cos(roll) - y1 * std::sin(roll);
        const float y2 = x * std::sin(roll) + y1 * std::cos(roll);
        const float wob = geo::fbm2(x * 0.55f + 3.0f, z1 * 0.55f, 2) - 0.5f;
        // A short fixed end and a yielding free end. The central fracture
        // runs through successive decks, while each hangs at a different angle.
        float hinge = std::max(0.f,(u-.29f)/.71f);
        const float offset = x - (2.8f*std::sin(.65f*sp.y) - 1.5f);
        const float drop = hinge*hinge*(.16f+2.6f*std::exp(-.044f*offset*offset)) *
                           (.48f+.52f*hashf(sp.seed,4.79f));
        return glm::vec3(x2+.15f*drop, sp.y+y2+.28f*wob*u-drop, sp.zFront+z1-.24f*drop);
    };
    const Sheet top = makeSheet(8, 36, platePos, [&](float u, float v) {
        const glm::vec3 p = platePos(u, v);
        return rustWear(p, sp.wearBase + 0.15f * u);
    });
    emitSlab(m, top, sp.thickness, surface_kind::kDeck);

    // torn skirt hanging off the aft edge, in pieces
    m.kind = surface_kind::kSteel;
    Sheet skirt = makeSheet(3, 36, [&](float u, float v) {
        const glm::vec3 e = platePos(1.0f, v);
        const float tear=hashf(int(v*36.f+.5f),sp.seed*.315f);
        const float split=std::max(0.f,1.f-std::abs(v-.68f)*12.f);
        const float len=.16f+.48f*tear*tear+.63f*split;
        const float t = u;
        return e + glm::vec3(0.0f, -len * t, -0.22f * t * t + 0.10f * std::sin(v * 9.0f + (float)sp.seed) * t);
    }, [&](float u, float v) { return 0.55f + 0.25f * u + 0.2f * hashf((int)(v * 30.0f), (float)sp.seed); });
    // Keep this attached to the deck. A missing cell can otherwise
    // leave a perfectly rectangular fragment suspended below the lip.
    emitSheet(m, skirt);

    // torn side skirts along the outboard edges, so the slab ends read as torn plate
    for (int e = 0; e < 2; ++e) {
        const float v = e == 0 ? 0.005f : 0.995f;
        Sheet side = makeSheet(8, 2, [&](float u, float w) {
            const glm::vec3 q = platePos(u, v);
            const float len = 0.22f + 0.60f * geo::fbm2(u * 7.0f + (float)sp.seed, 3.1f, 2);
            return q + glm::vec3(0.0f, -len * w, -0.16f * w * w + 0.08f * std::sin(u * 11.0f + (float)sp.seed) * w);
        }, [&](float u, float w) { return 0.50f + 0.25f * w + 0.2f * hashf((int)(u * 24.0f), (float)sp.seed); });
        side.keep.assign((size_t)side.nu * (size_t)side.nv, 1);
        for (int j = 0; j < side.nv; ++j)
            for (int i = 0; i < side.nu; ++i)
                if (hashf(i + j * 7, (float)sp.seed * 3.1f) < 0.25f) side.keep[(size_t)j * side.nu + i] = 0;
        emitSheet(m, side);
    }
    // two transverse deck beams under the plate, visible in the gap below
    for (int b = 0; b < 2; ++b) {
        const float u = 0.35f + 0.35f * (float)b;
        std::vector<glm::vec3> line;
        for (int i=0;i<=20;++i) {
            glm::vec3 p=platePos(u,.02f+.96f*i/20.f);
            line.emplace_back(p.x,p.y-sp.thickness-.11f,p.z);
        }
        geo::loft(m,line,std::vector<glm::vec2>(line.size(),{.095f,.135f}),
                  {0,0,1},6,.51f,true,true,6.f);
    }
}

void addDeckStack(MeshData& m) {
    const float sCut = kBreakS;
    const float superW = superHalf(sCut);        // C/B tier
    const float aW = aDeckHalf(sCut);            // A deck
    const float boatW = boatDeckHalf(sCut);      // boat deck

    DeckPlateSpec plates[12];
    int n = 0;
    // boat deck, torn into two pieces: the peeled-up section between them is addPeeledDeckFlap()
    plates[n++] = DeckPlateSpec{kBoatDeckY, -boatW + 0.05f, -0.7f, kZCut + 0.04f, 4.2f, 1.4f, -1.3f, 0.20f, 0.26f, 1.75f, 0.24f, 11u};
    plates[n++] = DeckPlateSpec{kBoatDeckY + 0.02f, 2.5f, boatW - 0.05f, kZCut + 0.12f, 3.0f, 2.4f, 1.5f, 0.20f, 0.24f, 1.45f, 0.28f, 12u};
    // A deck, also torn in two with a gap
    plates[n++] = DeckPlateSpec{kPromenadeDeckY, -aW + 0.05f, -2.1f, kZCut + 0.05f, 3.0f, 3.2f, 1.4f, 0.22f, 0.21f, 1.35f, 0.34f, 21u};
    plates[n++] = DeckPlateSpec{kPromenadeDeckY - 0.06f, 1.2f, aW - 0.05f, kZCut + 0.16f, 4.9f, 5.6f, 2.3f, 0.22f, 0.21f, 1.15f, 0.40f, 22u};
    // B deck
    plates[n++] = DeckPlateSpec{kBDeckY, -superW + 0.15f, superW - 0.15f, kZCut + 0.05f, 5.7f, 2.3f, -1.6f, 0.12f, 0.21f, 1.50f, 0.30f, 31u};
    // C deck
    plates[n++] = DeckPlateSpec{kCDeckY, -superW + 0.20f, superW - 0.20f, kZCut + 0.08f, 1.9f, 3.9f, 1.8f, 0.10f, 0.22f, 1.30f, 0.36f, 41u};
    // collapsed fragments piled between the real decks (the layer cake)
    plates[n++] = DeckPlateSpec{15.35f, -9.2f, 2.6f, kZCut + 0.34f, 2.2f, 6.6f, 3.4f, 0.0f, 0.17f, 1.05f, 0.42f, 51u};
    plates[n++] = DeckPlateSpec{16.55f, -11.6f, -4.2f, kZCut + 0.42f, 0.8f, 9.2f, 5.2f, 0.0f, 0.16f, 0.85f, 0.46f, 52u};
    plates[n++] = DeckPlateSpec{kBDeckY - 0.16f, -6.9f, 1.5f, kZCut + 0.55f, 2.4f, 14.0f, 3.6f, 0.0f, 0.18f, 1.05f, 0.55f, 72u};
    plates[n++] = DeckPlateSpec{18.45f, -3.2f, 9.8f, kZCut + 0.26f, 1.7f, 8.0f, -4.4f, 0.0f, 0.17f, 0.95f, 0.46f, 61u};
    plates[n++] = DeckPlateSpec{18.95f, 4.4f, 11.9f, kZCut + 0.48f, 2.6f, 8.6f, -3.2f, 0.0f, 0.15f, 0.70f, 0.50f, 62u};
    plates[n++] = DeckPlateSpec{20.35f, -8.6f, 4.4f, kZCut + 0.18f, 2.2f, 4.7f, 2.7f, 0.0f, 0.16f, 1.00f, 0.44f, 71u};
    for (int i = 0; i < n; ++i) addDeckPlate(m, plates[i]);
}

// Deck sections that have collapsed diagonally between the deck levels.
void addFallenPlates(MeshData& m) {
    struct Fall {
        float x0, x1, yTop, yDrop, zTop, zAft, seed;
    };
    const Fall fs[] = {
        {-9.2f, -2.6f, 16.70f, 2.10f, kZCut + 0.50f, 1.30f, 1.9f},
        {2.8f, 9.4f, 20.40f, 1.90f, kZCut + 0.40f, 1.60f, 4.7f},
        {-6.4f, 1.2f, 19.75f, 2.60f, kZCut + 1.20f, 2.10f, 7.3f},
    };
    m.kind = surface_kind::kDeck;
    for (const Fall& f : fs) {
        auto pos = [&](float u, float v) {
            const float x = f.x0 + (f.x1 - f.x0) * v;
            const float bow = 0.20f * std::sin(v * 4.0f + f.seed) * u;
            return glm::vec3(x, f.yTop - f.yDrop * u + bow, f.zTop + f.zAft * u + 0.10f * std::sin(v * 6.0f) * u);
        };
        const Sheet s = makeSheet(5, 7, pos, [&](float u, float v) {
            return rustWear(glm::vec3(f.x0 + (f.x1 - f.x0) * v, f.yTop - f.yDrop * u, f.zTop + f.zAft * u), 0.35f);
        });
        emitSheet(m, s);
    }
}

// The cut face of the deckhouse at kBreakS: one steel bulkhead per deck gap, torn open,
// with vertical T-bar ribs standing proud of it. The dark kVoid plug sits just behind,
// so the slots between the protruding deck slabs read as unlit interiors.
void addCutFace(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float ys[5] = {ringTop() - 0.25f, kCDeckY, kBDeckY, kPromenadeDeckY, kBoatDeckY};
    // match the tier insets of scene/superstructure.cpp so the cut stays inside the walls
    const float widths[4] = {superHalf(kBreakS) - 0.04f, superHalf(kBreakS) - 0.19f,
                             aDeckHalf(kBreakS) - 0.04f, boatDeckHalf(kBreakS) - 0.04f};
    for (int g = 0; g < 4; ++g) {
        const float y0 = ys[g] + 0.06f, y1 = ys[g + 1] - 0.06f;
        const float w = widths[g];
        const float z = kZCut + 0.10f + 0.05f * (float)g;
        // three torn shards per gap instead of a continuous bulkhead wall: the
        // dark plug shows through the ragged slot between them
        for (int shard = 0; shard < 3; ++shard) {
            const float hs = hashf(shard + g * 7, 1.0f);
            float uLo = -1.0f, uHi = 1.0f;
            if (shard == 0) { uLo = -1.0f + 0.04f * hs; uHi = -0.28f + 0.16f * hs; }
            else if (shard == 1) { uLo = -0.24f + 0.16f * hs; uHi = 0.56f + 0.16f * hs; }
            else { uLo = 0.66f + 0.14f * hs; uHi = 1.0f - 0.04f * hs; }
            const float seed = (float)(g * 7 + shard * 13);
            const float zz = z + 0.10f * (hs - 0.5f);
            auto pos = [&](float u, float v) {
                const float xLo = uLo * w + 0.75f * (geo::fbm2(v * 2.6f + seed, seed, 2) - 0.5f);
                const float xHi = uHi * w + 0.75f * (geo::fbm2(v * 2.2f + seed + 9.0f, seed, 2) - 0.5f);
                const float x = xLo + (xHi - xLo) * u;
                const float top = y1 - 0.42f * geo::fbm2(u * 4.1f + seed, 1.7f, 2);
                const float bot = y0 + 0.34f * geo::fbm2(u * 4.6f + seed + 4.0f, 2.3f, 2);
                const float dz = 0.14f * (geo::fbm2(u * 3.0f + seed, v * 3.1f, 2) - 0.5f);
                const float fold=std::abs(u-.48f)*(.75f+3.42f*hs)*(1.f-v*v);
                const float crease=std::abs(std::sin(u*9.6f+seed+.39f*v));
                return glm::vec3(x+.28f*fold,bot+(top-bot)*v-.76f*fold+.21f*crease,
                                 zz+fold+.36f*crease+dz);
            };
            Sheet s = makeSheet(19, 8, pos, [&](float u, float v) {
                return rustWear(glm::vec3(uLo * w + (uHi - uLo) * w * u, y0 + (y1 - y0) * v, z), 0.28f + 0.30f * v);
            });
            s.keep.assign((size_t)s.nu * (size_t)s.nv, 1);
            for (int j = 0; j < s.nv; ++j)
                for (int i = 0; i < s.nu; ++i) {
                    const float u = ((float)i + 0.5f) / s.nu, v = ((float)j + 0.5f) / s.nv;
                    const float n = geo::fbm2(u * 2.7f + seed, v * 2.9f + seed * 1.3f, 3);
                    const float rip = std::abs(u-.39f-.19f*v-.124f*std::sin(seed+v*3.2f));
                    if (n<.27f || (rip<.16f*(1.f-v)+.041f && v<.82f))
                        s.keep[(size_t)j * s.nu + i] = 0;
                }
            emitSheet(m, s);
        }
    }
    // vertical T-bar ribs at the cut, standing 0.25 m proud of the bulkhead plating
    const float ribX[7] = {-11.6f, -7.8f, -3.7f, 0.3f, 4.1f, 8.0f, 11.7f};
    const float yMid = 0.5f * (ringTop() + kBoatDeckY);
    const float hh = kBoatDeckY - ringTop() + 0.15f;
    for (int r = 0; r < 7; ++r) {
        const geo::Frame f;
        geo::box(m, f, glm::vec3(ribX[r], yMid, kZCut + 0.32f + 0.03f * (float)(r % 3)),
                 glm::vec3(0.070f, hh * 0.5f, 0.035f), 0.50f);
        geo::box(m, f, glm::vec3(ribX[r], yMid, kZCut + 0.19f),
                 glm::vec3(0.028f, hh * 0.5f, 0.13f), 0.55f);
    }
    // two more partial bulkheads further in, so the dark gaps have layered depth
    struct B {
        float z, x0, x1, y0, y1, seed, tilt;
    };
    const B bs[] = {
        {kZCut + 1.65f, 0.8f, 11.2f, 17.2f, 19.6f, 5.3f, -0.28f},
        {kZCut + 2.30f, -10.8f, -1.2f, 14.2f, 16.8f, 8.7f, 0.22f},
    };
    for (const B& b : bs) {
        auto pos = [&](float u, float v) {
            const float x = b.x0 + (b.x1 - b.x0) * u;
            const float top = b.y1 - 0.62f * (geo::fbm2(u * 5.0f + b.seed, b.seed * 1.3f, 2) - 0.15f);
            const float y = b.y0 + (top - b.y0) * v;
            return glm::vec3(x, y, b.z + b.tilt * (v - 0.5f) + 0.10f * std::sin(u * 4.0f + b.seed));
        };
        Sheet s = makeSheet(11, 6, pos, [&](float u, float v) {
            return rustWear(glm::vec3(b.x0 + (b.x1 - b.x0) * u, b.y0 + (b.y1 - b.y0) * v, b.z), 0.35f + 0.2f * v);
        });
        s.keep.assign((size_t)s.nu * (size_t)s.nv, 1);
        for (int j = 0; j < s.nv; ++j) {
            for (int i = 0; i < s.nu; ++i) {
                const float u = ((float)i + 0.5f) / s.nu, v = ((float)j + 0.5f) / s.nv;
                if (hashf(i + j * 11, b.seed) < 0.16f) s.keep[(size_t)j * s.nu + i] = 0;
            }
        }
        emitSheet(m, s);
    }
}

// Deck pillars standing in the gaps between the exposed decks.
void addPosts(MeshData& m) {
    m.kind = surface_kind::kSteel;
    struct Post {
        float x, z, y0, y1, lean, seed;
    };
    const Post posts[] = {
        {-9.2f, kZCut + 0.9f, 14.2f, 16.9f, 0.20f, 1.0f}, {-4.6f, kZCut + 0.8f, 14.2f, 19.7f, -0.14f, 2.0f},
        {0.4f, kZCut + 1.1f, 14.2f, 19.6f, 0.10f, 3.0f},  {5.1f, kZCut + 0.7f, 14.2f, 16.8f, 0.26f, 4.0f},
        {9.6f, kZCut + 1.0f, 14.2f, 20.9f, -0.22f, 5.0f}, {-1.8f, kZCut + 1.6f, 17.2f, 20.9f, 0.18f, 6.0f},
        {-7.4f, kZCut + 1.8f, 17.2f, 19.7f, -0.12f, 7.0f}, {7.7f, kZCut + 1.9f, 17.2f, 20.8f, 0.15f, 8.0f},
    };
    for (const Post& p : posts) {
        const glm::vec3 a(p.x, p.y0, p.z);
        const glm::vec3 b(p.x + p.lean, p.y1, p.z - 0.12f * p.lean);
        const glm::vec3 mid = 0.5f * (a + b) + glm::vec3(p.lean * 0.8f, 0.0f, 0.0f);
        geo::tube(m, {a, mid, b}, 0.085f, 6, 0.45f + 0.2f * hashf((int)p.seed, 3.0f), true);
        // bracket plate at the foot
        geo::box(m, geo::Frame{}, a + glm::vec3(0.0f, 0.10f, 0.0f), glm::vec3(0.03f, 0.10f, 0.18f), 0.5f);
    }
}

// Torn bulwark / deckhouse wall stubs above the boat deck + a couple of bent rails.
void addBoatDeckStubs(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float xw = boatDeckHalf(kBreakS) - 0.12f;
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        const float seed = side > 0 ? 2.9f : 8.3f;
        // side bulwark stub: jagged top 0.3-1.4 m above the boat deck, torn both ways
        auto pos = [&](float u, float v) {
            const float z = kZCut - 2.6f + 4.4f * u;
            const float h = 0.25f + 1.15f * (0.25f + 0.75f * geo::fbm2(u * 3.7f + seed, seed, 3));
            return glm::vec3(sd * (xw + 0.05f * std::sin(u * 7.0f + seed)), kBoatDeckY + h * v, z);
        };
        const Sheet s = makeSheet(11, 3, pos, [&](float u, float) { return rustWear(glm::vec3(sd * 12.0f, kBoatDeckY + 1.0f, kZCut - 2.6f + 4.4f * u), 0.32f + 0.25f * u); });
        emitSheet(m, s);
        // a bent railing bar running along the top of the stub
        std::vector<glm::vec3> rail;
        for (int i = 0; i <= 7; ++i) {
            const float u = (float)i / 7.0f;
            const glm::vec3 top = pos(u, 1.0f);
            rail.push_back(top + glm::vec3(0.0f, 0.12f + 0.30f * std::sin(u * 3.1f + seed), 0.10f * (u - 0.5f)));
        }
        geo::tube(m, rail, 0.026f, 5, 0.55f, false);
    }
    // broken cross-piece along the boat-deck aft edge + a taller torn wall fragment
    auto stub = [&](float x0, float x1, float y0, float hMax, float z, float seed, float lean) {
        auto pos = [&](float u, float v) {
            const float x = x0 + (x1 - x0) * u;
            const float h = 0.30f + hMax * (0.20f + 0.80f * geo::fbm2(u * 4.3f + seed, seed * 1.7f, 3));
            return glm::vec3(x + lean * v, y0 + h * v, z + 0.16f * std::sin(u * 6.0f + seed));
        };
        Sheet s = makeSheet(9, 4, pos, [&](float u, float v) { return rustWear(glm::vec3(x0 + (x1 - x0) * u, y0 + hMax * v, z), 0.30f + 0.3f * v); });
        s.keep.assign((size_t)s.nu * (size_t)s.nv, 1);
        for (int j = 0; j < s.nv; ++j)
            for (int i = 0; i < s.nu; ++i)
                if (hashf(i + j * 13, seed) < 0.12f) s.keep[(size_t)j * s.nu + i] = 0;
        emitSheet(m, s);
    };
    stub(-11.6f, -4.8f, kBoatDeckY, 0.85f, kZCut + 0.55f, 4.1f, 0.0f);
    stub(3.6f, 11.4f, kBoatDeckY, 0.75f, kZCut + 0.35f, 6.7f, 0.0f);
    stub(-1.4f, 7.8f, kBoatDeckY, 3.05f, kZCut + 0.60f, 9.5f, 0.55f);    // the tall fragment
    stub(-10.9f, -4.6f, kBoatDeckY, 1.85f, kZCut + 0.95f, 12.3f, -0.35f);
}

// Two big peeled wall panels thrown outboard at the break - the silhouette signature.
void addPeeledWallPanels(MeshData& m) {
    struct Panel {
        int side;
        float y0, y1, zHinge, out, aft, drop, curl, seed;
    };
    const Panel panels[] = {
        {1, 12.4f, 17.6f, kZCut - 1.1f, 3.1f, 2.60f, 1.10f, 1.30f, 2.2f},
        {-1, 15.2f, 20.4f, kZCut - 1.5f, 3.5f, 2.10f, 0.90f, 1.55f, 7.8f},
        {1, 19.9f, 21.1f, kZCut - 0.8f, 1.9f, 3.10f, 0.55f, 0.70f, 12.4f},
    };
    m.kind = surface_kind::kSteel;
    for (const Panel& p : panels) {
        const float sd = (float)p.side;
        const float xw = superHalf(kBreakS) + 0.05f;
        auto pos = [&](float u, float v) {
            const float y = p.y0 + (p.y1 - p.y0) * v;
            const glm::vec3 base(sd * xw, y, p.zHinge);
            const float wrinkle = 0.10f * std::sin(v * 5.3f + u * 4.1f + p.seed) * u;
            return base + glm::vec3(sd * (p.out * u * u - p.curl * u * u * u + wrinkle), -p.drop * u * u,
                                    p.aft * u + 0.10f * (v - 0.5f) * u);
        };
        const Sheet s = makeSheet(7, 5, pos, [&](float u, float v) {
            return rustWear(glm::vec3(sd * (12.0f + p.out * u), p.y0 + (p.y1 - p.y0) * v, p.zHinge + p.aft * u), 0.30f + 0.30f * (1.0f - u));
        });
        emitSheet(m, s);
    }
}

// Big torn plates thrown up off the boat-deck edge: they break the flat top
// silhouette and are the first thing you see coming at the break from aft.
void addThrownPlates(MeshData& m) {
    struct Throw {
        float x0, x1, y, zHinge, len, tilt0, tilt1, seed;
    };
    const Throw ts[] = {
        {-6.6f, 2.6f, kBoatDeckY + 0.15f, kZCut + 0.55f, 5.8f, 0.55f, 0.98f, 3.3f},
        {3.4f, 10.8f, kBoatDeckY + 0.10f, kZCut + 1.20f, 3.9f, 0.32f, 0.60f, 8.6f},
    };
    m.kind = surface_kind::kDeck;
    for (const Throw& t : ts) {
        auto pos = [&](float u, float v) {
            const float th = t.tilt0 + (t.tilt1 - t.tilt0) * u;
            const float travel = t.len * u;
            const float x = t.x0 + (t.x1 - t.x0) * v;
            const float bend = 0.55f * std::sin(v * 3.5f + t.seed) * u;
            return glm::vec3(x + 0.18f * bend, t.y + travel * std::sin(th),
                             t.zHinge + travel * std::cos(th) + bend - 0.45f * u * u);
        };
        const Sheet s = makeSheet(7, 6, pos, [&](float u, float v) {
            return rustWear(glm::vec3(t.x0 + (t.x1 - t.x0) * v, t.y + t.len * u, t.zHinge), 0.25f + 0.3f * u);
        });
        emitSheet(m, s);
    }
}

// A big section of deck peeled up and rolled back like the lid of a can - the
// strongest shape in the top silhouette when you look down on the break.
void addPeeledDeckFlap(MeshData& m) {
    struct Peel {
        float x0, x1, y, zHinge, length, curl, seed;
    };
    const Peel peels[] = {
        {3.2f, 10.2f, kBoatDeckY + 0.03f, kZCut + 0.02f, 3.1f, 1.24f, 2.7f},
        {-9.4f, -2.2f, kPromenadeDeckY + 0.03f, kZCut + 0.30f, 2.2f, 1.06f, 5.9f},
    };
    for (const Peel& p : peels) {
        auto pos = [&](float u, float v) {
            const float th = p.curl * std::pow(u, 1.35f);
            const float travel = p.length * u * (1.0f + 0.24f * std::sin(v * 6.0f + p.seed) * u);
            const float x = p.x0 + (p.x1 - p.x0) * v;
            const float ripple = 0.18f * std::sin(v * 7.0f + p.seed) * u + 0.09f * std::sin(v * 17.0f + p.seed) * u;
            return glm::vec3(x, p.y + travel * std::sin(th) + ripple, p.zHinge + travel * (1.0f - std::cos(th)));
        };
        const Sheet s = makeSheet(9, 6, pos, [&](float u, float v) {
            const glm::vec3 q = pos(u, v);
            return rustWear(q, 0.22f + 0.22f * u + 0.1f * hashf((int)(v * 20.0f), p.seed));
        });
        m.kind = surface_kind::kDeck;
        emitSheet(m, s);
    }
}

// Torn teeth of the sheer strake / bulwark top at the very edge of the opening.
void addCollarTopTeeth(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float yTop = ringTop();
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        for (int i = 0; i < 6; ++i) {
            const float s = 145.6f + 0.9f * hashf(i, (float)side * 3.0f);
            const float y0 = yTop - 0.05f - 0.55f * hashf(i + 5, (float)side * 7.0f);
            const float xo = halfWidthAt(kLength, y0);
            auto pos = [&](float u, float v) {
                const glm::vec3 base(sd * (xo + 0.02f * u), y0 + (yTop - y0) * v, kZ0 + s);
                const float aft = 0.55f + 1.35f * hashf(i * 3 + (int)(v * 5.0f), (float)side * 11.0f);
                return base + glm::vec3(sd * 0.35f * u, 0.12f * u * (1.0f - v), aft * u);
            };
            const Sheet sh = makeSheet(3, 3, pos, [&](float u, float) {
                return 0.45f + 0.30f * u + 0.15f * hashf(i, (float)side * 5.0f);
            });
            emitSheet(m, sh);
        }
    }
}

// Collapsed internal decks inside the hull cavity: they catch the lamp and keep the
// opening from reading as a flat black hole.
void addInteriorShelves(MeshData& m) {
    struct Shelf {
        float y, x0, x1, z0, z1, tiltDeg, seed;
    };
    const Shelf sh[] = {
        {3.42f, -12.7f, -2.6f, 138.5f, 145.4f, -2.0f, 1.3f},
        {2.91f, -2.62f, 12.8f, 138.6f, 144.4f, -1.5f, 3.7f},
        {9.40f, -8.0f, 6.2f, 137.2f, 140.4f, -6.0f, 8.9f},
    };
    for (const Shelf& s : sh) {
        const float tilt = s.tiltDeg * kRad;
        auto pos = [&](float u, float v) {
            const float x = s.x0 + (s.x1 - s.x0) * v;
            const float z = s.z0 + (s.z1 - s.z0) * u;
            const float y = s.y + std::tan(tilt) * (z - s.z0) -
                            0.22f * geo::fbm2(x * 0.4f + s.seed, z * 0.4f, 2) * u;
            return glm::vec3(x, y, z);
        };
        Sheet top = makeSheet(10, 9, pos, [&](float u, float v) {
            return rustWear(glm::vec3(s.x0 + (s.x1 - s.x0) * v, s.y, s.z0 + (s.z1 - s.z0) * u), 0.30f + 0.2f * u);
        });
        top.keep.assign((size_t)top.nu * (size_t)top.nv, 1);
        for (int j = 0; j < top.nv; ++j)
            for (int i = 0; i < top.nu; ++i) {
                const float n = geo::fbm2((float)i * 0.62f + s.seed, (float)j * 0.81f + s.seed * 1.7f, 2);
                if (n < 0.42f) top.keep[(size_t)j * top.nu + i] = 0;
            }
        emitSlab(m, top, 0.14f, surface_kind::kDeck);
    }
}

// Torn strips of deck curling up/back at the aft edges of the layers.
void addFoldedLips(MeshData& m) {
    struct Lip {
        float x0, x1, y, zHinge, length, curl, seed;
    };
    const Lip lips[] = {
        {2.4f, 8.8f, kBDeckY, 144.9f, 1.3f, 1.35f, 2.2f},
        {-9.6f, -3.4f, kCDeckY, 145.1f, 1.1f, 1.25f, 5.6f},
        {-4.2f, 3.2f, kBoatDeckY, 146.1f, 2.0f, 1.55f, 7.1f},
        {6.4f, 11.0f, kPromenadeDeckY, 145.4f, 1.5f, 1.15f, 9.4f},
    };
    m.kind = surface_kind::kSteel;
    for (const Lip& l : lips) {
        auto pos = [&](float u, float v) {
            const float th = l.curl * u * u;
            const float x = l.x0 + (l.x1 - l.x0) * v;
            const float travel = l.length * u * (1.0f + 0.18f * std::sin(v * 7.0f + l.seed));
            return glm::vec3(x, l.y + travel * std::sin(th), l.zHinge + travel * (1.0f - std::cos(th)));
        };
        const Sheet s = makeSheet(6, 5, pos, [&](float u, float) { return 0.45f + 0.3f * u; });
        emitSheet(m, s);
    }
}

// Torn deck sections hanging down off the deck edges.
void addHangingDeckFlaps(MeshData& m) {
    struct Hang {
        float x0, x1, y, z, drop, aft, seed;
    };
    const Hang hs[] = {
        {-6.2f, -0.4f, kBDeckY, 144.4f, 2.6f, 0.55f, 1.9f},
        {3.0f, 9.4f, kPromenadeDeckY, 144.8f, 2.1f, 0.40f, 6.3f},
        {-11.6f, -6.8f, kBoatDeckY, 145.2f, 1.5f, 0.30f, 8.1f},
    };
    m.kind = surface_kind::kSteel;
    for (const Hang& h : hs) {
        auto pos = [&](float u, float v) {
            const float x = h.x0 + (h.x1 - h.x0) * v;
            const float bow = 0.25f * std::sin(v * 5.0f + h.seed) * u;
            return glm::vec3(x, h.y - h.drop * u + bow * 0.3f, h.z + h.aft * u + bow + 0.10f * u * u);
        };
        const Sheet s = makeSheet(5, 6, pos, [&](float u, float) {
            return rustWear(glm::vec3(h.x0, h.y - h.drop * u, h.z + h.aft * u), 0.35f);
        });
        emitSheet(m, s);
    }
}

// ===========================================================================
// C. transverse frames (T-bars at 0.61 m pitch) and longitudinal stringers
// ===========================================================================
void addFrames(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float yTop = ringTop() - 0.25f;
    const int nv = 24;
    for (int f = 0; f < 14; ++f) {
        // the first two frames stand out past the torn plating, bare ribs in the water
        const bool exposed = f < 2;
        const float z = exposed ? kZEnd + 1.55f - 0.65f * (float)f : kZEnd - 0.15f - 0.61f * (float)(f - 2);
        const float yBottom = exposed ? 2.2f + 1.4f * (float)f : 0.15f;
        const float s = z - kZ0;
        float breakFrac = 1.0f;
        float depth = 0.30f;
        float flangeHalf = 0.075f;
        if (exposed) {
            breakFrac = f == 0 ? 0.60f : 0.80f;
            depth = 0.44f;
            flangeHalf = 0.11f;
        } else if (f % 4 == 2) {
            breakFrac = 0.56f;
        } else if (f % 5 == 4) {
            breakFrac = 0.78f;
        }
        const float bend = (f % 3 == 0 ? 0.42f : 0.0f) * (hashf(f, 2.0f) - 0.3f);
        for (int side = -1; side <= 1; side += 2) {
            const float sd = (float)side;
            auto framePoint = [&](float u, float v, bool flange) {
                const float y = yBottom + (yTop - yBottom) * breakFrac * v;
                const float xo = halfWidthAt(s, y);
                glm::vec3 nrm = surfaceNormal(s, y);
                if (side < 0) nrm.x = -nrm.x;
                const glm::vec3 outer = glm::vec3(sd * xo, y, z + bend * (v * v)) - nrm * 0.05f;
                const glm::vec3 inner = outer - nrm * depth;
                if (!flange) return outer + (inner - outer) * u;
                return inner + glm::vec3(0.0f, 0.0f, (u - 0.5f) * flangeHalf * 2.0f);
            };
            const Sheet web = makeSheet(1, nv, [&](float u, float v) { return framePoint(u, v, false); },
                                        [&](float u, float v) { return rustWear(glm::vec3(sd * 13.5f, yTop * v, z), 0.30f + 0.35f * (1.0f - u)); });
            emitSheet(m, web);
            const Sheet flange = makeSheet(1, nv, [&](float u, float v) { return framePoint(u, v, true); },
                                           [&](float, float v) { return rustWear(glm::vec3(sd * 13.2f, yTop * v, z), 0.42f); });
            emitSheet(m, flange);
        }
    }
}

void addStringers(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float levels[3] = {3.0f, 5.6f, 8.2f};
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        for (int l = 0; l < 3; ++l) {
            const float y = levels[l];
            auto pos = [&](float u, float v) {
                const float z = kZEnd - 6.2f + 6.0f * u;
                const float s = z - kZ0;
                const float xo = halfWidthAt(s, y);
                glm::vec3 nrm = surfaceNormal(s, y);
                if (side < 0) nrm.x = -nrm.x;
                const glm::vec3 shellPt(sd * xo, y, z);
                return shellPt - nrm * (0.05f + 0.24f * v);
            };
            const Sheet s = makeSheet(6, 1, pos, [&](float u, float) { return rustWear(glm::vec3(sd * 13.0f, y, kZEnd - 6.0f + 6.0f * u), 0.40f); });
            emitSheet(m, s);
        }
    }
    // The original full-width beams have sheared off at the sides of the boilers.
    for (int side : {-1, 1}) {
        for (int i = 0; i < 2; ++i) {
            const float y = 4.2f + 3.4f * i;
            const float z = kZEnd - .72f - 1.05f*i;
            const float half = halfWidthAt(z - kZ0,y) - .30f;
            const float reach = 2.8f + 1.5f*hashf(side + 11*i,7.1f);
            std::vector<glm::vec3> path;
            for (int j=0; j<=6; ++j) {
                const float t=j/6.f;
                path.emplace_back(side*(half-reach*t), y-1.4f*t*t, z+1.8f*t*t);
            }
            geo::loft(m,path,std::vector<glm::vec2>(path.size(),{.048f,.21f}),{0,0,1},6,.52f,true,true,7.f);
            for (auto& p:path) p.y-=.19f;
            geo::loft(m,path,std::vector<glm::vec2>(path.size(),{.17f,.035f}),{0,0,1},6,.34f,true,true,7.f);
        }
    }
}

// ===========================================================================
// D. broken pipes and cable bundles
// ===========================================================================
void addPipes(MeshData& m) {
    m.kind = surface_kind::kSteel;
    struct Pipe {
        std::vector<glm::vec3> ctrl;
        float radius;
    };
    const Pipe pipes[] = {
        {{{-6.0f, 9.8f, 140.4f}, {-6.3f, 9.4f, 143.2f}, {-6.8f, 8.6f, 145.4f}, {-7.2f, 7.2f, 146.4f}, {-7.5f, 5.6f, 146.8f}}, 0.16f},
        {{{4.5f, 10.2f, 141.0f}, {4.8f, 9.8f, 144.0f}, {5.4f, 9.0f, 146.2f}, {6.3f, 8.4f, 146.2f}, {6.7f, 8.1f, 146.4f}}, 0.13f},
        {{{10.5f, 8.0f, 143.0f}, {11.4f, 7.6f, 145.0f}, {12.2f, 6.8f, 146.3f}, {12.8f, 5.6f, 146.8f}}, 0.11f},
        {{{-10.8f, 7.2f, 142.8f}, {-11.6f, 6.8f, 144.8f}, {-12.4f, 5.8f, 146.1f}, {-13.0f, 4.8f, 146.4f}}, 0.12f},
        {{{8.6f, 3.2f, 142.2f}, {9.0f, 2.8f, 144.4f}, {9.4f, 2.4f, 146.0f}, {10.0f, 1.9f, 146.6f}}, 0.22f},
        {{{-3.5f, 1.0f, 142.6f}, {-4.2f, 0.8f, 144.4f}, {-4.6f, 0.55f, 146.0f}, {-3.9f, 0.42f, 147.4f}}, 0.18f},
        {{{2.2f, 10.6f, 144.1f}, {2.4f, 10.2f, 145.4f}, {2.6f, 9.4f, 145.8f}, {2.8f, 8.2f, 146.0f}}, 0.09f},
        {{{-2.6f, 10.5f, 143.8f}, {-2.4f, 9.6f, 145.2f}, {-2.0f, 8.4f, 145.9f}, {-1.7f, 7.0f, 146.1f}}, 0.10f},
    };
    for (const Pipe& p : pipes) {
        const std::vector<glm::vec3> path = smoothPath(p.ctrl, 4);
        m.kind=surface_kind::kRail;
        geo::tube(m, path, p.radius, 10, 0.55f + 0.2f * hashf((int)(p.radius * 100.0f), 1.0f), false);
        // Open flanges on the larger pipes
        if (p.radius > 0.14f) {
            const glm::vec3 end = path.back();
            const glm::vec3 prev = path[path.size() - 2];
            glm::vec3 tan = glm::normalize(end - prev);
            geo::Frame rf;
            rf.o = end - tan * 0.02f;
            rf.z = tan;
            rf.x = glm::normalize(glm::cross(tan, glm::vec3(0.0f, 1.0f, 0.0f)));
            rf.y = glm::cross(rf.z, rf.x);
            geo::ring(m, rf, p.radius*1.23f, p.radius*1.23f, .055f, 16, 5, .6f);
            m.kind=surface_kind::kVoid;
            geo::cylinder(m,end-.12f*tan,end-.118f*tan,p.radius,p.radius,12,.24f);
        }
    }
}

void addCables(MeshData& m) {
    m.kind = surface_kind::kSteel;
    struct Bundle {
        std::vector<glm::vec3> ctrl;
        int strands;
    };
    const Bundle bundles[] = {
        {{{-2.0f, 13.6f, 143.4f}, {-2.2f, 10.5f, 145.0f}, {-2.6f, 6.5f, 146.2f}, {-2.4f, 2.5f, 147.2f}, {-2.0f, 0.8f, 148.4f}, {-1.6f, 0.55f, 150.0f}}, 3},
        {{{5.0f, 16.8f, 143.2f}, {5.4f, 13.0f, 144.4f}, {5.8f, 9.0f, 145.6f}, {6.2f, 4.5f, 146.6f}, {6.0f, 1.4f, 147.6f}, {5.6f, 0.60f, 149.6f}}, 3},
        {{{-7.5f, 20.6f, 143.0f}, {-7.8f, 17.5f, 143.8f}, {-8.2f, 13.0f, 144.6f}, {-8.8f, 8.0f, 145.4f}, {-9.2f, 3.0f, 146.2f}, {-9.0f, 1.0f, 147.4f}}, 2},
    };
    for (const Bundle& b : bundles) {
        const std::vector<glm::vec3> path = smoothPath(b.ctrl, 5);
        for (int k = 0; k < b.strands; ++k) {
            const float off = 0.055f * (float)(k - (b.strands - 1) / 2);
            std::vector<glm::vec3> p2 = path;
            for (glm::vec3& p : p2) {
                p.x += off;
                p.y += 0.02f * std::sin(p.z * 1.7f + (float)k);
            }
            geo::tube(m, p2, 0.024f + 0.006f * (float)k, 5, 0.5f + 0.3f * hashf(k, 4.0f), true);
        }
    }
    // cables still hanging from the torn boat-deck edge
    const glm::vec3 hangs[2][4] = {
        {{-11.7f, 20.9f, 143.4f}, {-12.1f, 19.4f, 144.5f}, {-12.3f, 18.0f, 145.1f}, {-12.4f, 16.6f, 145.3f}},
        {{11.4f, 20.9f, 143.2f}, {11.8f, 19.8f, 144.2f}, {12.0f, 18.6f, 144.9f}, {12.1f, 17.4f, 145.1f}},
    };
    for (int i = 0; i < 2; ++i) {
        const std::vector<glm::vec3> path = smoothPath({hangs[i][0], hangs[i][1], hangs[i][2], hangs[i][3]}, 4);
        geo::tube(m, path, 0.028f, 5, 0.6f, true);
    }
}

// ===========================================================================
// F. dark backing: the cut is closed, the hull opening reads as an unlit cavern
// ===========================================================================
void addDarkBacking(MeshData& m) {
    m.kind = surface_kind::kVoid;
    // 1. hull cross-section plug, 6.5 m inside the opening, behind the frames
    {
        const float zPlug = kZEnd - 6.6f;
        const float s = zPlug - kZ0;
        const int nu = 22, nv = 18;
        Sheet s2 = makeSheet(nu, nv, [&](float u, float v) {
            const float y = -1.6f + (ringTop() + 0.10f + 1.6f) * v;
            const float half = std::max(0.4f, halfWidthAt(s, y) * 0.985f);
            const float x = (-1.0f + 2.0f * u) * half;
            return glm::vec3(x, y, zPlug);
        }, [](float, float) { return 0.0f; });
        for (glm::vec3& n : s2.n) n = glm::vec3(0.0f, 0.0f, 1.0f);
        emitSheet(m, s2);
    }
    // 2. the deckhouse cut wall: closes the full face from the hull top to the
    //    boat deck, behind the torn deck stack
    {
        auto widthAt = [](float y) {
            if (y < kPromenadeDeckY) return superHalf(kBreakS) - 0.05f;
            if (y < kBoatDeckY) return aDeckHalf(kBreakS) + 0.10f;
            return boatDeckHalf(kBreakS) - 0.05f;
        };
        const float zPlug = kZCut - 0.03f;
        const int nu = 22, nv = 15;
        Sheet s2 = makeSheet(nu, nv, [&](float u, float v) {
            const float y = ringTop() - 0.45f + (kBoatDeckY - (ringTop() - 0.45f)) * v;
            const float half = widthAt(y);
            return glm::vec3((-1.0f + 2.0f * u) * half, y, zPlug);
        }, [](float, float) { return 0.0f; });
        for (glm::vec3& n : s2.n) n = glm::vec3(0.0f, 0.0f, 1.0f);
        emitSheet(m, s2);
    }
    // 3. a dark ceiling over the hull opening: you never look up into the daylight
    //    through the gap between the torn shell and the deck stack
    {
        const int nu = 16, nv = 6;
        Sheet s2 = makeSheet(nu, nv, [&](float u, float v) {
            const float x = (-1.0f + 2.0f * u) * (halfWidthAt(kBreakS, ringTop()) - 0.35f);
            const float z = kZCut - 1.2f + (kZEnd + 0.4f - (kZCut - 1.2f)) * v;
            return glm::vec3(x, ringTop() - 0.22f, z);
        }, [](float, float) { return 0.0f; });
        for (glm::vec3& n : s2.n) n = glm::vec3(0.0f, -1.0f, 0.0f);
        emitSheet(m, s2);
    }
}

}  // namespace

MeshData build(MeshData* detail) {
    MeshData m;
    m.vertices.reserve(220000);
    m.indices.reserve(660000);

    addTornCollar(m);
    addCollarTopTeeth(m);
    addShellFlaps(m);
    addInwardBentPlates(m);
    addRimPeels(m);
    addDeckStack(m);
    addFallenPlates(m);
    addFoldedLips(m);
    addHangingDeckFlaps(m);
    addCutFace(m);
    addPosts(m);
    addBoatDeckStubs(m);
    addPeeledWallPanels(m);
    addPeeledDeckFlap(m);
    addThrownPlates(m);
    addFrames(m);
    addStringers(m);
    addInteriorShelves(m);
    addPipes(m);
    addCables(m);
    break_plant::append(m,detail);
    addDarkBacking(m);

    rift::settle(m);
    logger::info("wreckbreak: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace wreckbreak
