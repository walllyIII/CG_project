#include "scene/interior_cargo.hpp"
#include "scene/case_layout.hpp"
#include "scene/geo.hpp"
#include "scene/coachwork.hpp"
#include "scene/hull.hpp"
#include "scene/well_layout.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace interior_cargo {
namespace {

using namespace hull::shape;

constexpr float kZ0w = kZ0;
constexpr float kS0 = 40.0f;
constexpr float kS1 = 60.0f;
constexpr float kFloorY = -2.20f;
constexpr float kXWall = 5.50f;
constexpr float kHatchS = well::cargo[0].center;
constexpr float kHoleS1 = well::cargo[0].lintel();
constexpr float kDeg = 0.01745329252f;
constexpr float kSiltTop = kFloorY + 0.11f;

float ceilY(float s,float x) {return well::deck(s,x)-.10f;}
float wallTopY(float s) { return ceilY(s, kXWall); }
float wallHalf(float s, float y) {
    return std::max(2.35f, std::min(kXWall, halfWidthAt(s, y) - 0.20f));
}
float floorHalf(float s) { return wallHalf(s, kFloorY); }
glm::vec3 wallPoint(float s, float y, float side) {
    return glm::vec3(side * wallHalf(s, y), y, kZ0w + s);
}

float rustWear(const glm::vec3& p, float base) {
    const float a = geo::fbm2(p.x * 0.55f + 11.0f, p.z * 0.55f - 5.0f, 3);
    const float b = geo::fbm2(p.y * 0.90f + 3.0f, p.z * 0.75f + 21.0f, 2);
    return clamp01(base + 0.55f * (a - 0.42f) + 0.20f * (b - 0.5f));
}
inline float hashf(int i, float salt) { return geo::hash1((float)i * 1.37f + salt); }
inline Vertex vtx(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    return geo::vertex(p, n, uv, clamp01(wear));
}

struct Sheet {
    int nu = 0, nv = 0;
    std::vector<glm::vec3> p, n;
    std::vector<float> w;
    std::vector<uint8_t> keep;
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
            const size_t k = (size_t)j * (size_t)stride + (size_t)i;
            s.p[k] = pos((float)i / (float)nu, (float)j / (float)nv);
            s.w[k] = clamp01(wear((float)i / (float)nu, (float)j / (float)nv));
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

void emitSheet(MeshData& m, const Sheet& s) {
    const int stride = s.nu + 1;
    for (int j = 0; j < s.nv; ++j) {
        for (int i = 0; i < s.nu; ++i) {
            if (!s.keep.empty() && s.keep[(size_t)j * (size_t)s.nu + (size_t)i] == 0) continue;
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
        geo::quadFacing(m, vtx(A, out, glm::vec2(A.x, A.z), w), vtx(B, out, glm::vec2(B.x, B.z), w),
                        vtx(Bb, out, glm::vec2(Bb.x, Bb.z), w), vtx(Ab, out, glm::vec2(Ab.x, Ab.z), w), out);
    }
}

void addTBar(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<glm::vec3>& inward, float depth,
             float flangeHalf, float wear) {
    const int n = (int)path.size();
    if (n < 2) return;
    m.kind = surface_kind::kSteel;
    const Sheet web = makeSheet(1, n - 1, [&](float u, float v) {
        const int i = (int)std::lround(v * (float)(n - 1));
        return path[(size_t)i] + inward[(size_t)i] * (depth * u);
    }, [&](float u, float v) {
        return wear + 0.15f * hashf((int)(v * 17.0f), 3.0f) + 0.1f * u;
    });
    emitSheet(m, web);
    const Sheet fl = makeSheet(1, n - 1, [&](float u, float v) {
        const int i = (int)std::lround(v * (float)(n - 1));
        const int im = std::max(i - 1, 0), ip = std::min(i + 1, n - 1);
        glm::vec3 tang = path[(size_t)ip] - path[(size_t)im];
        if (glm::dot(tang, tang) < 1e-10f) tang = glm::vec3(0.0f, 1.0f, 0.0f);
        tang = glm::normalize(tang);
        glm::vec3 side = glm::cross(inward[(size_t)i], tang);
        const float len = glm::length(side);
        side = len > 1e-6f ? side / len : glm::vec3(1.0f, 0.0f, 0.0f);
        return path[(size_t)i] + inward[(size_t)i] * depth + side * ((u * 2.0f - 1.0f) * flangeHalf);
    }, [&](float, float v) { return wear + 0.1f; });
    emitSheet(m, fl);
}

geo::Frame upright(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

geo::Frame tiltedFrame(const glm::vec3& origin, float yawDeg, float rollDeg, float pitchDeg) {
    const float y = yawDeg * kDeg, r = rollDeg * kDeg, pt = pitchDeg * kDeg;
    const glm::vec3 ex(std::cos(y), 0.0f, -std::sin(y));
    const glm::vec3 ey(0.0f, 1.0f, 0.0f);
    geo::Frame f;
    f.o = origin;
    f.x = ex * std::cos(r) + ey * std::sin(r);
    f.y = ey * std::cos(r) - ex * std::sin(r);
    f.z = glm::cross(f.x, f.y);
    const glm::vec3 ny = f.y * std::cos(pt) + f.z * std::sin(pt);
    const glm::vec3 nz = f.z * std::cos(pt) - f.y * std::sin(pt);
    f.y = ny;
    f.z = nz;
    return f;
}

// ===========================================================================
// the room shell: floor, walls, bulkheads, ceiling with the hatch hole
// ===========================================================================
// One continuous bank under the hold. Its bed, the sediment around
// the wheels, and the drifts below the ribs share vertices and normals.
float bankY(float s, float x) {
    const float q = std::abs(x) / std::max(0.1f, floorHalf(s));
    const float grain = geo::fbm2(1.54f*s, 1.91f*x, 3);
    const float wave = geo::fbm2(.73f*x+.19f*s, .33f*s-.3f*x, 4);
    const float bank = .23f*q*q*q + .13f*std::exp(-std::min(s-kS0,kS1-s)*1.5f);
    struct Mound { float s, x, a, b, h; };
    static constexpr Mound banks[] = {
        {41.0f,-4.6f,2.8f,1.4f,.16f}, {45.4f,4.4f,3.2f,1.65f,.25f},
        {48.8f, .3f,2.9f,2.1f,.15f}, {52.6f,-4.5f,3.8f,2.0f,.24f},
        {54.3f,.4f,2.6f,2.55f,.24f}, {56.8f,-1.2f,2.3f,1.89f,.16f},
        {58.8f,4.0f,1.67f,2.54f,.15f}, {47.1f,-4.4f,3.4f,2.2f,.18f}
    };
    float dz=0;
    for (const auto& a:banks) {
        const float ds=(s-a.s+.68f*(wave-.5f))/a.a, dx=(x-a.x+.39f*(grain-.5f))/a.b;
        const float w=std::max(0.f,1.f-ds*ds-dx*dx);
        dz+=a.h*w*w*(3.f-2.f*w);
    }
    return kSiltTop+.033f+bank+dz+.112f*(wave-.48f)+.058f*(grain-.5f);
}

void buildFloor(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const Sheet floor = makeSheet(26, 14, [&](float u, float v) {
        const float s = kS0 + (kS1 - kS0) * u;
        const float wf = floorHalf(s);
        const float x = (-1.0f + 2.0f * v) * wf;
        const float q = std::abs(x) / std::max(0.01f, wf);
        const float dish = 0.12f * (1.0f - q * q);
        const float buckle = 0.07f * (geo::fbm2(s * 0.33f + 4.0f, x * 0.33f, 2) - 0.5f) * (1.0f - q * q);
        return glm::vec3(x, kFloorY - dish + buckle, kZ0w + s);
    }, [&](float u, float v) {
        const float s = kS0 + (kS1 - kS0) * u;
        return rustWear(glm::vec3((-1.0f + 2.0f * v) * 5.0f, kFloorY, kZ0w + s), 0.32f + 0.18f * v);
    });
    emitSheet(m, floor);

    m.kind = surface_kind::kDrift;
    const Sheet silt = makeSheet(124, 66, [&](float u, float v) {
        const float s = kS0 + (kS1-kS0)*u;
        const float x = (2.f*v-1.f)*floorHalf(s);
        return glm::vec3(x,bankY(s,x),kZ0w+s);
    }, [](float u, float v) {
        return .23f + .60f*geo::fbm2(u*14.f+.31f*v,v*10.f+1.65f*u,3);
    });
    emitSheet(m, silt);
}

void addWallNiche(MeshData& m, float sd, int iu0, int iu1, int iv0, int iv1, float nu, float nv, float depth) {
    // wall hole rim in world space (the wall is nearly vertical in this height band)
    auto rim = [&](int iu, int iv) {
        const float s = kS0 + (kS1 - kS0) * (float)iu / nu;
        const float y = kFloorY + (wallTopY(s) - kFloorY) * (float)iv / nv;
        return wallPoint(s, y, sd);
    };
    const glm::vec3 out(sd, 0.0f, 0.0f);
    auto quadSide = [&](int ia, int ja, int ib, int jb, const glm::vec3& nrm) {
        const glm::vec3 a = rim(ia, ja), b = rim(ib, jb);
        const glm::vec3 ab = a + out * depth, bb = b + out * depth;
        geo::quadFacing(m, vtx(a, nrm, glm::vec2(0.0f, 0.0f), 0.5f), vtx(b, nrm, glm::vec2(1.0f, 0.0f), 0.5f),
                        vtx(bb, nrm, glm::vec2(1.0f, 1.0f), 0.4f), vtx(ab, nrm, glm::vec2(0.0f, 1.0f), 0.4f), nrm);
    };
    quadSide(iu0, iv0, iu1, iv0, glm::vec3(0.0f, 1.0f, 0.0f));
    quadSide(iu1, iv1, iu0, iv1, glm::vec3(0.0f, -1.0f, 0.0f));
    quadSide(iu0, iv1, iu0, iv0, out * -1.0f);
    quadSide(iu1, iv0, iu1, iv1, out * -1.0f);
    m.kind = surface_kind::kVoid;
    const Sheet back = makeSheet(2, 2, [&](float u, float v) {
        const glm::vec3 a = rim(iu0, iv0), b = rim(iu1, iv0), c = rim(iu1, iv1), d = rim(iu0, iv1);
        const glm::vec3 p = glm::mix(glm::mix(a, b, u), glm::mix(d, c, u), v);
        return p + out * depth;
    }, [](float, float) { return 0.0f; });
    emitSheet(m, back);
    m.kind = surface_kind::kSteel;
    // torn lip all around the opening
    for (int i = iu0; i <= iu1; ++i) {
        if (hashf(i, 3.0f) < 0.4f) continue;
        const glm::vec3 a = rim(i, iv0);
        geo::triFacing(m, vtx(a, -out, glm::vec2(0.0f), 0.7f),
                       vtx(a + glm::vec3(0.0f, -0.25f, 0.12f), -out, glm::vec2(1.0f), 0.7f),
                       vtx(a + glm::vec3(sd * 0.05f, -0.10f, 0.22f), -out, glm::vec2(0.5f, 1.0f), 0.8f), -out);
    }
}

void buildWalls(MeshData& m) {
    m.kind = surface_kind::kSteel;
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        Sheet wall = makeSheet(26, 18, [&](float u, float v) {
            const float s = kS0 + (kS1 - kS0) * u;
            const float y = kFloorY + (wallTopY(s) - kFloorY) * v;
            return wallPoint(s, y, sd);
        }, [&](float u, float v) {
            const float s = kS0 + (kS1 - kS0) * u;
            const float y = kFloorY + 11.0f * v;
            return rustWear(glm::vec3(sd * 5.5f, y, kZ0w + s), 0.30f + 0.20f * v + 0.15f * hashf(side, 2.0f));
        });
        // one torn, dark-backed niche per side wall
        const int iu0 = side > 0 ? 17 : 4, iu1 = iu0 + 3;
        const int iv0 = side > 0 ? 5 : 3, iv1 = iv0 + 2;
        wall.keep.assign((size_t)wall.nu * (size_t)wall.nv, 1);
        for (int j = iv0; j < iv1; ++j)
            for (int i = iu0; i < iu1; ++i)
                wall.keep[(size_t)j * (size_t)wall.nu + (size_t)i] = 0;
        emitSheet(m, wall);
        addWallNiche(m, sd, iu0, iu1, iv0, iv1, (float)wall.nu, (float)wall.nv, 0.85f);
    }
}

void buildBulkhead(MeshData& m, float sEnd, int facing, bool withNiche) {
    const float topGuess = ceilY(sEnd, 0.0f);
    auto pos = [&](float u, float v) {
        float x = (-1.0f + 2.0f * u) * kXWall;
        float y = kFloorY + (topGuess - kFloorY) * v;
        for (int it = 0; it < 2; ++it) {
            x = (-1.0f + 2.0f * u) * wallHalf(sEnd, y);
            y = kFloorY + (ceilY(sEnd, x) - kFloorY) * v;
        }
        return glm::vec3(x, y, kZ0w + sEnd + 0.001f * (float)facing);
    };
    m.kind = surface_kind::kSteel;
    Sheet bh = makeSheet(24, 18, pos, [&](float u, float v) {
        return rustWear(glm::vec3((-1.0f + 2.0f * u) * 5.0f, kFloorY + 11.0f * v, kZ0w + sEnd), 0.32f + 0.2f * v);
    });
    if (withNiche) {
        bh.keep.assign((size_t)bh.nu * (size_t)bh.nv, 1);
        for (int j = 0; j < bh.nv; ++j)
            for (int i = 0; i < bh.nu; ++i) {
                const float u = ((float)i + 0.5f) / bh.nu, v = ((float)j + 0.5f) / bh.nv;
                if (u > 0.26f && u < 0.44f && v > 0.24f && v < 0.42f) bh.keep[(size_t)j * bh.nu + i] = 0;
            }
    }
    emitSheet(m, bh);
    if (!withNiche) return;

    const int i0 = (int)std::lround(0.26f * (float)bh.nu), i1 = (int)std::lround(0.44f * (float)bh.nu);
    const int j0 = (int)std::lround(0.24f * (float)bh.nv), j1 = (int)std::lround(0.42f * (float)bh.nv);
    const float zFront = kZ0w + sEnd;
    const float zBack = zFront - 0.85f;
    auto rim = [&](int i, int j) {
        const glm::vec3 p = pos((float)i / (float)bh.nu, (float)j / (float)bh.nv);
        return glm::vec3(p.x, p.y, zFront);
    };
    const int nU = i1 - i0, nV = j1 - j0;
    if (nU < 1 || nV < 1) return;
    auto rimQuad = [&](int ia, int ja, int ib, int jb, const glm::vec3& out) {
        const glm::vec3 a = rim(ia, ja), b = rim(ib, jb);
        geo::quadFacing(m, vtx(a, out, glm::vec2(0.0f, 0.0f), 0.5f), vtx(b, out, glm::vec2(1.0f, 0.0f), 0.5f),
                        vtx(glm::vec3(b.x, b.y, zBack), out, glm::vec2(1.0f, 1.0f), 0.4f),
                        vtx(glm::vec3(a.x, a.y, zBack), out, glm::vec2(0.0f, 1.0f), 0.4f), out);
    };
    rimQuad(i0, j0, i1, j0, glm::vec3(0.0f, 1.0f, 0.0f));
    rimQuad(i1, j1, i0, j1, glm::vec3(0.0f, -1.0f, 0.0f));
    rimQuad(i0, j1, i0, j0, glm::vec3(1.0f, 0.0f, 0.0f));
    rimQuad(i1, j0, i1, j1, glm::vec3(-1.0f, 0.0f, 0.0f));
    m.kind = surface_kind::kVoid;
    const Sheet back = makeSheet(3, 3, [&](float u, float v) {
        const glm::vec3 a = rim(i0, j0), b = rim(i1, j0), c = rim(i1, j1), d = rim(i0, j1);
        const glm::vec3 p0 = glm::mix(a, b, u), p1 = glm::mix(d, c, u);
        const glm::vec3 p = glm::mix(p0, p1, v);
        return glm::vec3(p.x, p.y, zBack);
    }, [](float, float) { return 0.0f; });
    emitSheet(m, back);
    m.kind = surface_kind::kSteel;
    for (int k = 0; k <= nU; ++k) {
        if (hashf(k, 3.0f) < 0.45f) continue;
        const glm::vec3 a = rim(i0 + k, j0);
        geo::triFacing(m, vtx(a, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec2(0.0f), 0.7f),
                       vtx(a + glm::vec3(0.0f, -0.22f, 0.10f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec2(1.0f), 0.7f),
                       vtx(a + glm::vec3(0.30f * hashf(k, 5.0f) - 0.15f, -0.10f, 0.16f),
                           glm::vec3(0.0f, 0.0f, 1.0f), glm::vec2(0.5f, 1.0f), 0.8f),
                       glm::vec3(0.0f, 0.0f, 1.0f));
    }
}

void buildCeiling(MeshData& m) {
    std::vector<float> ss, xs;
    const int nS = 22, nX = 14;
    for (int j = 0; j <= nS; ++j) ss.push_back(kS0 + (kS1 - kS0) * (float)j / (float)nS);
    for(auto opening:well::cargo) {
        ss.push_back(opening.sill());
        ss.push_back(opening.lintel());
        xs.push_back(-opening.inner());
        xs.push_back(opening.inner());
    }
    std::sort(ss.begin(), ss.end());
    for (int i = 0; i <= nX; ++i) xs.push_back(-kXWall + 2.0f * kXWall * (float)i / (float)nX);
    std::sort(xs.begin(), xs.end());
    ss.erase(std::unique(ss.begin(), ss.end(), [](float a, float b) { return std::abs(a - b) < 1e-4f; }), ss.end());
    xs.erase(std::unique(xs.begin(), xs.end(), [](float a, float b) { return std::abs(a - b) < 1e-4f; }), xs.end());

    const int nu = (int)xs.size() - 1, nv = (int)ss.size() - 1;
    m.kind = surface_kind::kSteel;
    Sheet ceil = makeSheet(nu, nv, [&](float u, float v) {
        const float x = xs[(size_t)std::lround(u * (float)nu)];
        const float s = ss[(size_t)std::lround(v * (float)nv)];
        return glm::vec3(x, ceilY(s, x), kZ0w + s);
    }, [&](float u, float v) {
        const float x = xs[(size_t)std::lround(u * (float)nu)];
        const float s = ss[(size_t)std::lround(v * (float)nv)];
        return rustWear(glm::vec3(x, 9.0f, kZ0w + s), 0.30f + 0.1f * hashf((int)s, 1.0f));
    });
    ceil.keep.assign((size_t)nu * (size_t)nv, 1);
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            const float x0 = xs[(size_t)i], x1 = xs[(size_t)i + 1];
            const float s0 = ss[(size_t)j], s1 = ss[(size_t)j + 1];
            for(auto h:well::cargo) {
                if(s0>=h.sill()-1.e-4f && s1<=h.lintel()+1.e-4f &&
                   x0>=-h.inner()-1.e-4f && x1<=h.inner()+1.e-4f)
                    ceil.keep[(size_t)j*nu+i]=0;
            }
        }
    emitSheet(m, ceil);
}

// ===========================================================================
// structure: frames, stringers, deck beams, hatch girders, pillars
// ===========================================================================
void buildStiffeners(MeshData& m) {
    m.kind = surface_kind::kSteel;
    for (int side = -1; side <= 1; side += 2) {
        const float sd = (float)side;
        for (int f = 0; f <= 16; ++f) {
            const float s = kS0 + 0.55f + 1.2f * (float)f;
            if (s > kS1 - 0.3f) break;
            const int n = 20;
            std::vector<glm::vec3> path, inward;
            for (int i = 0; i <= n; ++i) {
                const float t = (float)i / (float)n;
                const float y = kFloorY + 0.15f + (wallTopY(s) - 0.25f - (kFloorY + 0.15f)) * t;
                path.push_back(wallPoint(s, y, sd));
                inward.push_back(glm::normalize(glm::vec3(-sd, 0.0f, 0.0f) + glm::vec3(0.0f, -0.10f, 0.0f)));
            }
            addTBar(m, path, inward, 0.22f, 0.10f, rustWear(path[10], 0.34f));
        }
        const float levels[5] = {-1.15f, 1.15f, 3.45f, 5.75f, 8.05f};
        for (int l = 0; l < 5; ++l) {
            const int n = 20;
            std::vector<glm::vec3> path, inward;
            for (int i = 0; i <= n; ++i) {
                const float s = kS0 + 0.15f + (kS1 - kS0 - 0.30f) * (float)i / (float)n;
                path.push_back(wallPoint(s, levels[l], sd));
                inward.push_back(glm::vec3(-sd, 0.0f, 0.0f));
            }
            addTBar(m, path, inward, 0.18f, 0.075f, rustWear(path[10], 0.30f));
        }
        for (int h = 0; h < 4; ++h) {
            const float y = -0.2f + 2.4f * (float)h;
            if (y > wallTopY(kS1) - 0.3f) continue;
            std::vector<glm::vec3> path;
            for (int i = 0; i <= 18; ++i) {
                const float s = kS0 + 0.2f + (kS1 - kS0 - 0.4f) * (float)i / 18.0f;
                path.push_back(wallPoint(s, y, sd) + glm::vec3(-sd * 0.035f, 0.0f, 0.0f));
            }
            geo::tube(m, path, 0.030f, 5, 0.45f, false);
        }
        for (int v = 1; v <= 7; ++v) {
            const float s = kS0 + 2.5f * (float)v;
            if (s > kS1 - 0.5f) break;
            std::vector<glm::vec3> path;
            for (int i = 0; i <= 10; ++i) {
                const float y = kFloorY + 0.3f + (wallTopY(s) - 0.5f - kFloorY) * (float)i / 10.0f;
                path.push_back(wallPoint(s, y, sd) + glm::vec3(-sd * 0.03f, 0.0f, 0.0f));
            }
            geo::tube(m, path, 0.026f, 5, 0.5f, false);
        }
    }
    for (int b = 0; b <= 20; ++b) {
        const float s = kS0 + 0.55f + 1.05f * (float)b;
        if (s > kS1 - 0.4f) break;
        auto beamRun = [&](float x0, float x1) {
            const int n = 14;
            std::vector<glm::vec3> path, inward;
            for (int i = 0; i <= n; ++i) {
                const float x = x0 + (x1 - x0) * (float)i / (float)n;
                path.push_back(glm::vec3(x, ceilY(s, x) - 0.02f, kZ0w + s));
                inward.push_back(glm::vec3(0.0f, -1.0f, 0.0f));
            }
            addTBar(m, path, inward, 0.32f, 0.11f, rustWear(path[7], 0.36f));
        };
        float cut=0.f;
        for(auto h:well::cargo)if(s>h.sill() && s<h.lintel())cut=h.halfX;
        if(cut>0.f) {
            beamRun(-kXWall+.1f,-cut);
            beamRun(cut,kXWall-.1f);
        } else beamRun(-kXWall+.1f,kXWall-.1f);
    }
    auto girder = [&](const glm::vec3& a, const glm::vec3& b) {
        std::vector<glm::vec3> path, inward;
        const int n = 10;
        for (int i = 0; i <= n; ++i) {
            const glm::vec3 p = glm::mix(a, b, (float)i / (float)n);
            path.push_back(glm::vec3(p.x, ceilY(p.z - kZ0w, p.x) - 0.01f, p.z));
            inward.push_back(glm::vec3(0.0f, -1.0f, 0.0f));
        }
        addTBar(m, path, inward, 0.55f, 0.10f, 0.42f);
    };
    for(auto h:well::cargo) {
        const float z0=kZ0w+h.sill(),z1=kZ0w+h.lintel(),x=h.inner();
        girder({-x,0,z0},{x,0,z0});
        girder({-x,0,z1},{x,0,z1});
        girder({-x,0,z0},{-x,0,z1});
        girder({x,0,z0},{x,0,z1});
    }

    for (int end = 0; end < 2; ++end) {
        const float s = end == 0 ? kS0 + 0.08f : kS1 - 0.08f;
        for (int k = -4; k <= 4; ++k) {
            const float x = 1.05f * (float)k;
            if (std::abs(x) > kXWall - 0.4f) continue;
            std::vector<glm::vec3> path;
            const int n = 12;
            for (int i = 0; i <= n; ++i) {
                const float y = kFloorY + 0.25f + (ceilY(s, x) - 0.35f - kFloorY) * (float)i / (float)n;
                path.push_back(glm::vec3(x, y, kZ0w + s + (end == 0 ? 0.06f : -0.06f)));
            }
            std::vector<glm::vec3> inward(path.size(), glm::vec3(0.0f, 0.0f, end == 0 ? 1.0f : -1.0f));
            addTBar(m, path, inward, 0.20f, 0.09f, 0.38f);
        }
    }
    const float pillars[5][3] = {{43.2f, -3.4f, 0.0f}, {43.2f, 3.4f, 0.0f}, {53.0f, -3.4f, 0.0f},
                                 {53.0f, 3.4f, 0.0f}, {48.0f, 4.6f, 1.0f}};
    for (const auto& p : pillars) {
        const float s = p[0], x = p[1];
        const bool bent = p[2] > 0.5f;
        const glm::vec3 a(x, kFloorY + 0.05f, kZ0w + s);
        const glm::vec3 b = bent ? glm::vec3(x - 0.35f, ceilY(s, x) - 0.35f, kZ0w + s + 0.55f)
                                 : glm::vec3(x, ceilY(s, x) - 0.35f, kZ0w + s);
        const glm::vec3 mid = bent ? glm::mix(a, b, 0.5f) + glm::vec3(-0.25f, 0.0f, 0.0f) : glm::mix(a, b, 0.5f);
        geo::tube(m, {a, mid, b}, 0.17f, 8, 0.45f, false);
        geo::cylinder(m, a + glm::vec3(0.0f, 0.02f, 0.0f), a + glm::vec3(0.0f, 0.07f, 0.0f), 0.32f, 0.30f, 8, 0.4f);
        geo::cylinder(m, b - glm::vec3(0.0f, 0.05f, 0.0f), b, 0.28f, 0.26f, 8, 0.4f);
    }
}

// ===========================================================================
// hatch fittings: the cargo ladder, fallen hatch boards
// ===========================================================================
void buildHatch(MeshData& m) {
    m.kind = surface_kind::kShackle;
    const float s = kHoleS1 - 0.28f;
    const float yTop = ceilY(s, 0.0f) - 0.05f;
    const float yBot = kFloorY + 0.85f;
    for (int side = -1; side <= 1; side += 2) {
        const float x = 1.95f + 0.24f * (float)side;
        geo::tube(m, {glm::vec3(x, yTop, kZ0w + s), glm::vec3(x, yBot, kZ0w + s)}, 0.030f, 6, 0.55f, true);
    }
    const int rungs = (int)((yTop - yBot) / 0.30f);
    for (int r = 0; r <= rungs; ++r) {
        const float y = yTop - 0.30f * (float)r;
        if (r==6 || r==14) continue;
        float bend=(r==27 || r==13) ? .095f : .008f;
        geo::tube(m,{{1.71f,y,kZ0w+s},{1.91f,y-bend,kZ0w+s+.45f*bend},
                     {2.19f,y,kZ0w+s}},.018f,7,.61f);
        for(float x:{1.71f,2.19f}) {
            geo::cylinder(m,{x,y-.032f,kZ0w+s},{x,y+.032f,kZ0w+s},.041f,.037f,8,.42f);
        }
    }
    geo::box(m, upright(glm::vec3(1.7f, yTop - 0.12f, kZ0w + s)), glm::vec3(0.0f), glm::vec3(0.05f, 0.10f, 0.05f), 0.6f);
    geo::box(m, upright(glm::vec3(2.2f, yTop - 0.12f, kZ0w + s)), glm::vec3(0.0f), glm::vec3(0.05f, 0.10f, 0.05f), 0.6f);

    m.kind=surface_kind::kTimber;
    // Station, x-coordinate and yaw of each displaced hatch cover.
    const glm::vec3 covers[]={{47.06f,-.15f,.55f},{55.01f,.75f,-.55f},{58.77f,-1.45f,1.15f}};
    for (const auto& cover:covers) {
        const float y=bankY(cover.x,cover.y)+.021f;
        const auto f=upright(glm::vec3(cover.y,y,kZ0w+cover.x),cover.z);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(1.35f, 0.045f, 0.42f), 0.55f);
        geo::box(m, f, glm::vec3(0.0f, 0.06f, 0.30f), glm::vec3(1.35f, 0.05f, 0.04f), 0.6f);
        geo::box(m, f, glm::vec3(0.0f, 0.06f, -0.30f), glm::vec3(1.35f, 0.05f, 0.04f), 0.6f);
    }
    {
        geo::Frame f = tiltedFrame(glm::vec3(4.55f, kSiltTop + 0.9f, kZ0w + 46.5f), 18.0f, 0.0f, 0.0f);
        f.y = glm::normalize(glm::vec3(-0.55f, 0.82f, 0.0f));
        f.z = glm::normalize(glm::cross(f.x, f.y));
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(1.05f, 0.045f, 0.42f), 0.5f);
    }
}

// ===========================================================================
// crates
// ===========================================================================
void addCrate(MeshData& m, const glm::vec3& centre, float yawDeg, float rollDeg, float pitchDeg,
              const glm::vec3& half, uint32_t seed, int state) {
    geo::Rng rng(seed);
    const geo::Frame f = tiltedFrame(centre, yawDeg, rollDeg, pitchDeg);
    m.kind = surface_kind::kTimber;
    const float th = 0.030f;
    auto face = [&](int axis, int sgn, int planks) {
        // Horizontal covers run fore and aft, end planks run vertically.
        const float L = (axis==1?half.z:half.y)*2.f;
        const float W = (axis==0?half.z:half.x)*2.f;
        const float halfTh = (axis == 0 ? half.x : (axis == 1 ? half.y : half.z));
        for (int p = 0; p < planks; ++p) {
            const float t = ((float)p + 0.5f) / (float)planks;
            const float w = W / (float)planks - 0.016f;
            glm::vec3 c(0.0f), h(0.0f);
            if (axis == 0) {
                c = glm::vec3((float)sgn * halfTh, 0.0f, -W * 0.5f + W * t);
                h = glm::vec3(th * 0.5f, L * 0.5f - 0.02f, w * 0.5f);
            } else if (axis == 1) {
                c = glm::vec3(-W * 0.5f + W * t, (float)sgn * halfTh, 0.0f);
                h = glm::vec3(w * 0.5f, th * 0.5f, L * 0.5f - 0.02f);
            } else {
                c = glm::vec3(-W * 0.5f + W * t, 0.0f, (float)sgn * halfTh);
                h = glm::vec3(w * 0.5f, L * 0.5f - 0.02f, th * 0.5f);
            }
            geo::box(m, f, c, h, 0.45f + 0.25f * rng.next());
        }
    };
    face(0, 1, 4);
    face(0, -1, 4);
    if (state == 1) {
        for (int p = 0; p < 4; ++p) {
            const float t = ((float)p + 0.5f) / 4.0f;
            geo::box(m, f, glm::vec3(0.0f, half.y - 0.10f, -half.z + 2.0f * half.z * t),
                     glm::vec3(half.x * 0.95f, th * 0.5f, half.z / 4.0f - 0.02f), 0.6f);
        }
    } else {
        face(1, 1, 4);
    }
    face(1, -1, 3);
    if (state == 2) {
        for (int p = 0; p < 3; ++p) {
            const float t = ((float)p + 0.5f) / 3.0f;
            const float x=-half.x+2.f*half.x*t;
            geo::Frame splinter=tiltedFrame(f.point({x,-half.y*.47f,half.z+.055f}),yawDeg,rollDeg,
                                             pitchDeg+rng.range(8.f,26.f));
            geo::box(m,splinter,{},glm::vec3(half.x/3.f-.02f,half.y*.64f,th*.5f),.7f);
        }
    } else {
        face(2, 1, 4);
    }
    face(2, -1, 4);
    m.kind=surface_kind::kShackle;
    for (int cx = -1; cx <= 1; cx += 2)
        for (int cz = -1; cz <= 1; cz += 2) {
            geo::box(m, f, glm::vec3((float)cx * half.x, 0.0f, (float)cz * half.z),
                     glm::vec3(0.045f, half.y * 0.98f, 0.045f), 0.55f);
        }
    for (int st = 0; st < 2; ++st) {
        const float yy = -half.y + 2.0f * half.y * (0.28f + 0.44f * (float)st);
        for(float s:{-1.f,1.f}) {
            geo::box(m,f,{0,yy,s*(half.z+.021f)},{half.x+.027f,.026f,.008f},.62f);
            geo::box(m,f,{s*(half.x+.021f),yy,0},{.008f,.026f,half.z+.027f},.62f);
            for(float t:{-1.f,1.f}) {
                auto a=f.point({t*(half.x-.038f),yy,s*(half.z+.019f)});
                geo::cylinder(m,a,a+s*.022f*f.z,.012f,.009f,5,.41f);
            }
        }
    }
}

void buildCrates(MeshData& m) {
    m.kind = surface_kind::kSteel;
    struct Crate {
        float s, x, yaw, roll, pitch, hx, hy, hz, lift;
        int state;
    };
    const Crate cs[] = {
        {41.6f, -3.9f, 12.0f, 0.0f, 0.0f, 0.62f, 0.46f, 0.55f, 0.0f, 0},
        {41.8f, -2.6f, -6.0f, 0.0f, 0.0f, 0.55f, 0.40f, 0.48f, 0.0f, 0},
        {41.69f, -3.85f, 18.0f, 0.0f, 0.0f, 0.50f, 0.36f, 0.44f, 0.923f, 1},
        {43.4f, -2.2f, -18.0f, 0.0f, 0.0f, 0.45f, 0.34f, 0.40f, 0.0f, 0},
        {44.3f, -3.8f, 38.0f, 3.0f, -2.0f, 0.58f, 0.42f, 0.50f, 0.0f, 2},
        {44.7f, -2.4f, 8.0f, 0.0f, 0.0f, 0.44f, 0.33f, 0.42f, 0.0f, 0},
        {45.2f, 3.5f, -14.0f, 0.0f, 0.0f, 0.55f, 0.42f, 0.50f, 0.0f, 1},
        {45.5f, 2.2f, 6.0f, 0.0f, 0.0f, 0.48f, 0.36f, 0.44f, 0.0f, 0},
        {45.27f, 3.58f, -3.0f, 0.0f, 0.0f, 0.50f, 0.38f, 0.46f, 0.836f, 1},
        {46.3f, 4.2f, -8.0f, 0.0f, 0.0f, 0.40f, 0.30f, 0.36f, 0.0f, 2},
        {55.3f, -4.2f, 20.0f, 0.0f, 0.0f, 0.56f, 0.40f, 0.48f, 0.0f, 0},
        {56.1f, -3.4f, -12.0f, 0.0f, 0.0f, 0.50f, 0.36f, 0.44f, 0.0f, 1},
        {56.6f, -4.4f, 44.0f, 4.0f, -3.0f, 0.46f, 0.34f, 0.40f, 0.0f, 2},
        {55.9f, 4.5f, 32.0f, 0.0f, 0.0f, 0.58f, 0.42f, 0.52f, 0.0f, 0},
        {58.9f, 1.4f, -24.0f, 0.0f, 0.0f, 0.44f, 0.32f, 0.38f, 0.0f, 0},
        {58.94f, 1.45f, -13.0f, 0.0f, 0.0f, 0.42f, 0.30f, 0.38f, 0.638f, 1},
        {50.2f, -2.4f, 40.0f, 8.0f, 4.0f, 0.52f, 0.38f, 0.44f, 0.0f, 2},
    };
    for (const Crate& c : cs) {
        // Base crates settle into the local silt, paired lids share the
        // height of the lower footprint even where the bank undulates.
        float bed=bankY(c.s,c.x);
        if(c.lift>0.f)bed=c.s<44?bankY(41.6f,-3.9f):(c.s<48?bankY(45.2f,3.5f):bankY(58.9f,1.4f));
        const float y=bed-.062f+c.hy+c.lift;
        addCrate(m, glm::vec3(c.x, y, kZ0w + c.s), c.yaw, c.roll, c.pitch, glm::vec3(c.hx, c.hy, c.hz),
                 (uint32_t)(c.s * 37.0f + c.x * 11.0f + 7.0f), c.state);
    }
}

// ===========================================================================
// mail sacks
// ===========================================================================
void buildMail(MeshData& m) {
    // The second layer is tied to the lower row, not a separate scatter.
    // Leave the ladder, the car and the safe's swing arc free.
    struct Pile { float s,x,yaw; unsigned seed; };
    const Pile piles[]={{42.04f,-1.17f,77.f,11u},{46.24f,-3.87f,85.f,23u},
                        {46.31f,-1.71f,-51.f,37u},{54.02f,3.09f,95.f,41u},
                        {56.32f,2.71f,68.f,53u},{57.42f,-1.78f,-91.f,67u}};
    for(const auto& p:piles) {
        geo::Rng rng(p.seed);
        auto root=tiltedFrame({p.x,0,kZ0w+p.s},p.yaw,0,0);
        float y[3]={};
        for(int i=0;i<5;++i) {
            const bool above=i>2;
            const float z=(above?i-3.5f:i-1.f)*.596f;
            const float scale=rng.range(.87f,1.07f);
            auto pos=root.point({rng.range(-.154f,.166f),0,z});
            float yaw=p.yaw+rng.range(-10.f,12.f)+(i%2?180.f:0.f);
            float pitch=rng.range(-6.f,6.f);
            if(above)pos.y=(y[i-3]+y[i-2])*.5f+.269f;
            else pos.y=y[i]=bankY(pos.z-kZ0w,pos.x)+.133f*scale;
            auto pose=tiltedFrame(pos,yaw,rng.range(-6.f,7.f),pitch);
            coachwork::mail(m,pose,scale,rng.range(.74f,.869f),p.seed+i*7u);
        }
    }
    for(int i=0;i<4;++i) {
        float s=49.03f+.793f*i;
        auto pose=tiltedFrame({4.33f,bankY(s,4.33f)+.139f,kZ0w+s},80.f+i*17.f,0,0);
        coachwork::mail(m,pose,.95f,.87f,71u+i);
    }
}

// ===========================================================================
// the Renault car wreck (1900s: chassis rails, wooden artillery wheels, bonnet)
// ===========================================================================
void addWheel(MeshData& m, const geo::Frame& f, const glm::vec3& centre, bool broken, bool flat) {
    m.kind = surface_kind::kSteel;
    const float r = 0.42f;
    geo::Frame wf;
    wf.o = centre;
    if (flat) {
        wf.x = f.x;
        wf.y = f.z;
    } else {
        wf.x = f.y;
        wf.y = f.z;
    }
    wf.z = glm::cross(wf.x, wf.y);
    m.kind=surface_kind::kShackle;
    geo::ring(m, wf, r, r, 0.045f, 30, 7, 0.55f);
    geo::ring(m, wf, r + 0.035f, r + 0.035f, 0.018f, 16, 4, 0.25f);
    m.kind=surface_kind::kTimber;
    const int spokes = 12;
    for (int i = 0; i < spokes; ++i) {
        if (broken && (i==3 || i==4 || i==6 || i==9)) continue;
        const float a = geo::kTwoPi * (float)i / (float)spokes + (broken ? 0.2f : 0.0f);
        const glm::vec3 p0 = wf.o + wf.x * (std::cos(a) * 0.10f) + wf.y * (std::sin(a) * 0.10f);
        const glm::vec3 p1 = wf.o + wf.x * (std::cos(a) * (r - 0.02f)) + wf.y * (std::sin(a) * (r - 0.02f));
        geo::cylinder(m, p0, p1, 0.020f, 0.017f, 4, 0.45f);
    }
    m.kind=surface_kind::kShackle;
    const glm::vec3 hub = wf.o + wf.z * 0.02f;
    geo::cylinder(m, hub - wf.z * 0.09f, hub + wf.z * 0.09f, 0.10f, 0.12f, 8, 0.5f);
    for (int sign:{-1,1}) {
        auto face=hub+wf.z*(.095f*sign);
        geo::cylinder(m,face,face+wf.z*(.04f*sign),.089f,.068f,12,.58f);
        for (int j=0;j<6;++j) {
            float a=geo::kTwoPi*j/6.f;
            auto bolt=face+wf.x*(.081f*std::cos(a))+wf.y*(.081f*std::sin(a));
            geo::cylinder(m,bolt-wf.z*(.01f*sign),bolt+wf.z*(.026f*sign),.013f,.012f,5,.41f);
        }
    }
    if (broken) {
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 8; ++i) {
            const float a = 0.4f + 2.4f * (float)i / 8.0f;
            path.push_back(wf.o + wf.x * (std::cos(a) * r) + wf.y * (std::sin(a) * r));
        }
        geo::tube(m, path, 0.035f, 5, 0.6f, true);
    }
}

void addCar(MeshData& m) {
    const glm::vec3 origin(0.2f, kSiltTop + 0.139f, kZ0w + 54.0f);
    const geo::Frame f = tiltedFrame(origin, 34.0f, 3.5f, 2.5f);
    m.kind = surface_kind::kRail;
    for (int side = -1; side <= 1; side += 2) {
        geo::box(m, f, glm::vec3(0.52f * (float)side, 0.60f, 0.0f), glm::vec3(0.045f, 0.09f, 1.55f), 0.45f);
    }
    for (int i = -1; i <= 1; ++i) {
        geo::box(m, f, glm::vec3(0.0f, 0.60f, 0.95f * (float)i), glm::vec3(0.55f, 0.06f, 0.05f), 0.5f);
    }
    geo::cylinder(m, f.point(glm::vec3(-0.72f, 0.42f, -0.95f)),
                  f.point(glm::vec3(0.72f, 0.42f, -0.95f)), 0.035f, 0.035f, 6, 0.5f);
    geo::cylinder(m, f.point(glm::vec3(-0.72f, 0.42f, 1.00f)),
                  f.point(glm::vec3(0.72f, 0.42f, 1.00f)), 0.040f, 0.040f, 6, 0.5f);
    for (int side = -1; side <= 1; side += 2) {
        for (int ax = -1; ax <= 1; ax += 2) {
            std::vector<glm::vec3> path;
            for (int i = 0; i <= 6; ++i) {
                const float t = (float)i / 6.0f;
                const float z = (ax < 0 ? -0.95f : 1.0f) + (t - 0.5f) * 1.0f;
                const float sag = -0.06f * std::sin(t * 3.14159f);
                path.push_back(f.point(glm::vec3(0.52f * (float)side, 0.50f + sag, z)));
            }
            geo::tube(m, path, 0.028f, 4, 0.5f, false);
        }
    }
    addWheel(m, f, f.point(glm::vec3(-0.70f, 0.42f, -0.95f)), true, false);
    addWheel(m, f, f.point(glm::vec3(0.70f, 0.42f, -0.95f)), false, false);
    addWheel(m, f, f.point(glm::vec3(0.70f, 0.42f, 1.00f)), false, false);
    // The detached fourth wheel lies in the sediment, no longer tilted
    // at the same camber as the three wheels on the car.
    auto dropped=f.point({1.22f,0,.25f});
    dropped.y=bankY(dropped.z-kZ0w,dropped.x)+.015f;
    addWheel(m,tiltedFrame(dropped,14.f,-2.f,3.f),dropped,true,true);

    m.kind=surface_kind::kRail;
    geo::box(m, f, glm::vec3(0.0f, 1.00f, -1.05f), glm::vec3(0.33f, 0.26f, 0.42f), 0.42f);
    geo::box(m, f, glm::vec3(0.0f, 1.24f, -1.05f), glm::vec3(0.26f, 0.05f, 0.44f), 0.36f);
    // Individual vent flutes and latch clips are fitted below.
    geo::box(m, f, glm::vec3(0.0f, 0.95f, -1.50f), glm::vec3(0.34f, 0.34f, 0.05f), 0.4f);
    m.kind=surface_kind::kSteel;
    for (int g = -3; g <= 3; ++g) {
        geo::box(m, f, glm::vec3(0.085f * (float)g, 0.95f, -1.56f), glm::vec3(0.018f, 0.30f, 0.020f), 0.5f);
    }
    // Hood latches, strap hinges, a recessed radiator and cracked lamp
    // housings. These are in the car's local basis so the whole assembly
    // follows the list of the chassis.
    using Vec=glm::vec3;
    auto rod=[&](Vec a,Vec b,float r,float w){
        geo::cylinder(m,f.point(a),f.point(b),r,r*.91f,8,w);
    };
    geo::Frame nose=f;
    nose.o=f.point({0,.95f,-1.59f});
    m.kind=surface_kind::kVoid;
    geo::box(m,nose,Vec(0),{.289f,.268f,.013f},.7f);
    m.kind=surface_kind::kShackle;
    for(int i=-10;i<=10;++i) {
        const float x=.026f*i;
        if(i>=1 && i<=6) {
            float d=.063f*std::sin((i-.3f)*.455f);
            auto fin=[&](float t,float h,float offset) {
                return nose.point({x+t,h,offset-.018f});
            };
            auto start=fin(0,.264f,0),fold=fin(-.013f,.006f,-.001f);
            auto kink=fin(.016f,-.096f,-d);
            const bool torn=i==2||i==3;
            geo::tube(m,{start,fold,kink,fin(.006f,torn?-.134f:-.262f,torn?-d*.81f:0)},
                      .006f,5,.69f);
        } else geo::box(m,nose,{x,0,-.018f},{.005f,.264f,.006f},.64f);
    }
    for(int i=-6;i<=6;++i) {
        float y=i*.04f;
        geo::box(m,nose,{0,y,-.016f},{.267f,.004f,.005f},.34f);
    }
    for (int sg:{-1,1}) {
        const float side=float(sg);
        m.kind=surface_kind::kAnchor;
        geo::box(m,nose,{side*.292f,0,-.021f},{.023f,.288f,.019f},.52f);
        geo::box(m,nose,{0,side*.276f,-.021f},{.293f,.021f,.019f},.57f);
        for(float z:{-1.38f,-.76f}) {
            geo::box(m,f,{side*.345f,1.02f,z},{.012f,.225f,.026f},.45f);
            geo::box(m,f,{side*.288f,1.251f,z},{.044f,.038f,.022f},.57f);
            for(float h:{.853f,1.195f})
                rod({side*.343f,h,z},{side*.373f,h,z},.022f,.47f);
        }
        m.kind=surface_kind::kShackle;
        const Vec lamp(side*.479f,sg==1 ? 1.226f:1.142f,-1.35f);
        rod({side*.28f,.93f,-1.27f},lamp,.024f,.5f);
        geo::Frame shade=f;
        shade.o=f.point(lamp);
        if(sg<0) {
            shade.z=glm::normalize(f.z+.53f*f.y);
            shade.y=glm::cross(shade.z,shade.x);
        }
        auto axis=geo::frameFromY(shade.o,-shade.z,shade.x);
        geo::lathe(m,axis,{{.028f,-.161f},{.068f,-.129f},{.118f,-.065f},
                          {.139f,.007f},{.127f,.048f},{.111f,.042f},{.079f,-.016f}},20,.56f,false);
        shade.o-=.036f*shade.z;
        m.kind=surface_kind::kAnchor;
        geo::ring(m,shade,.124f,.124f,.012f,22,6,.37f);
        m.kind=surface_kind::kVoid;
        geo::cylinder(m,shade.o+.059f*shade.z,shade.o+.041f*shade.z,.095f,.094f,18,0);
        coachwork::optic(m,shade,sg>0);
        if(sg>0) {
            m.kind=surface_kind::kSteel;
            for(int k=0;k<3;++k) {
                Vec p=shade.o+shade.y*(.043f*(k-1))-.022f*shade.z;
                geo::cylinder(m,p-.114f*shade.x,p+.114f*shade.x,.005f,.005f,4,.43f);
            }
        }
    }
    m.kind=surface_kind::kAnchor;
    rod({0,1.27f,-1.453f},{0,1.375f,-1.453f},.041f,.54f);
    rod({0,1.364f,-1.453f},{0,1.39f,-1.453f},.063f,.44f);
    rod({0,1.296f,-1.47f},{0,1.296f,-.607f},.013f,.63f);
    // The folded windscreen and its one surviving diagonal stay.
    for(int sg:{-1,1}) {
        const float x=.51f*sg;
        rod({x,.69f,-.53f},{x,1.21f,-.53f},.029f,.51f);
        rod({x,1.19f,-.53f},{x-.022f,1.64f,-.31f},.021f,.43f);
    }
    rod({-.53f,1.64f,-.31f},{.49f,1.64f,-.31f},.024f,.53f);
    rod({-.51f,1.21f,-.53f},{.51f,1.21f,-.53f},.023f,.46f);
    rod({-.52f,.69f,-.83f},{-.52f,1.21f,-.53f},.014f,.58f);
    // The salvaged seat has sprung flutes, with three missing rolls.
    m.kind=surface_kind::kRail;
    for(int sg:{-1,1}) {
        const float x=.534f*sg;
        rod({x,.83f,.22f},{x,1.245f,.28f},.017f,.62f);
        rod({x,1.238f,.28f},{x,1.238f,.75f},.019f,.57f);
        geo::box(m,f,{x,.99f,.87f},{.026f,.255f,.026f},.54f);
        rod({x,.99f,.385f},{x,.99f,1.101f},.018f,.42f);
        for(int i=0;i<4;++i) {
            float z=.29f+i*.213f;
            rod({x,1.06f,z},{x+.05f*sg,1.06f,z},.017f,.59f);
        }
    }
    geo::box(m, f, glm::vec3(0.0f, 0.78f, -1.10f), glm::vec3(0.22f, 0.16f, 0.30f), 0.5f);
    m.kind=surface_kind::kTimber;
    geo::box(m, f, glm::vec3(0.0f, 0.78f, 0.10f), glm::vec3(0.55f, 0.08f, 0.30f), 0.5f);
    geo::box(m, f, glm::vec3(0.0f, 1.02f, 0.38f), glm::vec3(0.55f, 0.26f, 0.06f), 0.5f);
    geo::box(m, f, glm::vec3(0.0f, 0.78f, 0.85f), glm::vec3(0.55f, 0.08f, 0.28f), 0.5f);
    {
        m.kind=surface_kind::kShackle;
        const glm::vec3 a = f.point(glm::vec3(0.30f, 0.85f, -0.42f));
        const glm::vec3 b = f.point(glm::vec3(0.34f, 1.18f, -0.15f));
        geo::cylinder(m, a, b, 0.026f, 0.024f, 6, 0.5f);
        geo::Frame wf;
        wf.o = b;
        wf.z = glm::normalize(b - a);
        wf.x = glm::normalize(glm::cross(wf.z, f.y));
        wf.y = glm::cross(wf.z, wf.x);
        m.kind=surface_kind::kTimber;
        geo::ring(m,wf,.20f,.20f,.019f,32,7,.64f);
        m.kind=surface_kind::kBronze;
        geo::cylinder(m,b-wf.z*.044f,b+wf.z*.043f,.044f,.036f,12,.51f);
        for (int sp = 0; sp < 3; ++sp) {
            const float ang = geo::kTwoPi * (float)sp / 3.0f;
            geo::cylinder(m, wf.o, wf.o + wf.x * (std::cos(ang) * 0.19f) + wf.y * (std::sin(ang) * 0.19f),
                          0.012f, 0.010f, 4, 0.5f);
        }
    }
    m.kind=surface_kind::kTimber;
    geo::box(m, f, glm::vec3(0.0f, 0.85f, 1.12f), glm::vec3(0.52f, 0.28f, 0.42f), 0.45f);
    for (int side = -1; side <= 1; side += 2) {
        m.kind=surface_kind::kShackle;
        geo::box(m, f, glm::vec3(0.78f * (float)side, 0.52f, 0.15f), glm::vec3(0.13f, 0.025f, 0.85f), 0.5f);
        m.kind=surface_kind::kRail;
        geo::box(m, f, glm::vec3(0.55f * (float)side, 1.0f, 0.55f), glm::vec3(0.020f, 0.24f, 0.30f), 0.55f);
    }
    // The bent fenders are fitted with the body and door below.
    geo::tube(m, {f.point(glm::vec3(0.45f, 0.30f, 1.02f)), f.point(glm::vec3(0.55f, 0.24f, 1.40f)),
                  f.point(glm::vec3(0.80f, 0.22f, 1.55f))}, 0.030f, 5, 0.5f, true);
    {
        glm::vec3 c = f.point({1.024f,.55f,.20f});
        c.y=bankY(c.z-kZ0w,c.x)+.479f;
        const auto df = tiltedFrame(c,10.f,66.f,4.f);
        m.kind=surface_kind::kTimber;
        geo::box(m,df,{},glm::vec3(.55f,.016f,.42f),.6f);
        coachwork::carriage(m,f,df);
    }
}

// ===========================================================================
// rubble: silt mounds, coal, planks, trunks, broken crate
// ===========================================================================
void buildRubble(MeshData& m) {
    geo::Rng rng(1912u);
    // Slivers of wood, delaminated plates and chips following the
    // continuous bed. No full-size conical piles layered over the ground.
    for(int i=0;i<180;++i) {
        const float s = rng.range(40.42f,59.62f);
        const float x = rng.signedUnit()*(floorHalf(s)-.36f);
        const float y = bankY(s,x);
        const float r = .012f+.106f*std::pow(rng.next(),2.6f);
        if(i%3) {
            m.kind=i%4 ? surface_kind::kAnchor : surface_kind::kRock;
            geo::blob(m,glm::vec3(x,y,kZ0w+s),glm::vec3(r,.45f*r,r*.68f),.46f,rng.nextU32(),3,5,.77f);
        } else {
            m.kind=i%2 ? surface_kind::kTimber : surface_kind::kShackle;
            auto f=tiltedFrame({x,y+.004f,kZ0w+s},rng.range(0.f,165.f),rng.signedUnit()*8.f,rng.signedUnit()*7.f);
            geo::prism(m,f,{{-2*r,0},{-.14f*r,-.21f*r},{1.72f*r,-.1f*r},{.39f*r,.19f*r}},.36f*r,.59f);
        }
    }
    m.kind = surface_kind::kTimber;
    for (int i = 0; i < 18; ++i) {
        const float s = rng.range(41.0f, 59.0f);
        const float x = rng.range(-4.6f, 4.6f);
        const float len = rng.range(0.5f, 1.6f);
        geo::Frame f = tiltedFrame(glm::vec3(x, bankY(s,x) + 0.014f, kZ0w + s),
                                   rng.range(0.0f, 360.0f), rng.signedUnit() * 8.0f, rng.signedUnit() * 8.0f);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(len * 0.5f, 0.022f, rng.range(0.08f, 0.16f)), 0.55f);
    }
    for (int i = 0; i < 3; ++i) {
        m.kind=surface_kind::kTimber;
        geo::Frame f = tiltedFrame(glm::vec3(-3.0f + 0.9f * (float)i, kSiltTop + 0.20f, kZ0w + 51.2f + 0.7f * (float)i),
                                   rng.range(0.0f, 360.0f), rng.signedUnit() * 10.0f, rng.signedUnit() * 6.0f);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(0.40f, 0.17f, 0.26f), 0.6f);
        m.kind=surface_kind::kShackle;
        geo::box(m,f,{0,.083f,0},{.411f,.012f,.27f},.43f);
        for (int st = -1; st <= 1; st += 2) {
            auto p=glm::vec3(.39f*st,0,0);
            geo::tube(m,{f.point(p+glm::vec3(0,0,-.083f)),f.point(p+glm::vec3(.05f*st,-.029f,-.083f)),
                         f.point(p+glm::vec3(.05f*st,-.029f,.083f)),f.point(p+glm::vec3(0,0,.083f))},.017f,5,.54f);
            geo::box(m, f, glm::vec3(0.22f * (float)st, 0.0f, 0.0f), glm::vec3(0.025f, 0.18f, 0.27f), 0.7f);
        }
    }
    {
        m.kind=surface_kind::kTimber;
        const glm::vec3 c(-3.2f, kSiltTop + 0.25f, kZ0w + 47.9f);
        for (int i = 0; i < 6; ++i) {
            const float x=c.x+rng.signedUnit()*.7f,z=c.z+rng.signedUnit()*.7f;
            const float h=rng.range(.35f,.6f), tilt=rng.signedUnit()*16.f;
            const float y=bankY(z-kZ0w,x)+h*std::abs(std::sin(kDeg*tilt))*.74f;
            auto f=tiltedFrame({x,y,z},rng.range(0.f,360.f),tilt,rng.signedUnit()*4.f);
            geo::box(m,f,{},glm::vec3(h,.025f,.11f),.6f);
        }
    }
}

void buildPipesAndCables(MeshData& m) {
    m.kind = surface_kind::kSteel;
    {
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 12; ++i) {
            const float s = kS0 + 0.4f + (kS1 - kS0 - 0.8f) * (float)i / 12.0f;
            path.push_back(wallPoint(s, 6.9f, 1.0f) + glm::vec3(-0.26f, -0.05f * std::sin((float)i * 1.7f), 0.0f));
        }
        geo::tube(m, path, 0.085f, 6, 0.45f, false);
    }
    geo::tube(m, {glm::vec3(-3.6f, ceilY(44.4f, -3.6f) - 0.06f, kZ0w + 44.2f),
                  glm::vec3(-3.5f, 8.0f, kZ0w + 44.4f), glm::vec3(-3.4f, 6.6f, kZ0w + 44.6f),
                  glm::vec3(-3.1f, 5.6f, kZ0w + 44.7f)}, 0.075f, 6, 0.55f, true);
    geo::tube(m, {glm::vec3(2.9f, ceilY(52.4f, 2.9f) - 0.05f, kZ0w + 52.2f),
                  glm::vec3(2.8f, 7.4f, kZ0w + 52.4f), glm::vec3(2.6f, 6.4f, kZ0w + 52.5f)}, 0.060f, 6, 0.55f, true);
    geo::cylinder(m, glm::vec3(-4.9f, kSiltTop, kZ0w + 41.0f),
                  glm::vec3(-4.9f, ceilY(41.0f, -4.9f) - 0.3f, kZ0w + 41.0f), 0.14f, 0.13f, 8, 0.5f);
    for (int k = 0; k < 3; ++k) {
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 10; ++i) {
            const float s = kS0 + 1.0f + (kS1 - kS0 - 2.0f) * (float)i / 10.0f;
            const float sag = 0.25f * std::sin(3.14159f * (float)i / 10.0f);
            path.push_back(wallPoint(s, 7.7f, -1.0f) + glm::vec3(0.22f + 0.05f * (float)k, -0.15f - sag, 0.0f));
        }
        geo::tube(m, path, 0.024f, 5, 0.55f, false);
    }
    // two cable runs that came down with the deck fittings, now draped into the hold
    geo::tube(m, {glm::vec3(-3.9f, ceilY(42.6f, -3.9f) - 0.20f, kZ0w + 42.6f),
                  glm::vec3(-3.2f, 6.0f, kZ0w + 43.4f), glm::vec3(-2.4f, 1.2f, kZ0w + 44.2f),
                  glm::vec3(-1.4f, kSiltTop + 0.06f, kZ0w + 45.3f)}, 0.030f, 5, 0.5f, true);
    geo::tube(m, {glm::vec3(4.3f, ceilY(50.4f, 4.3f) - 0.22f, kZ0w + 50.4f),
                  glm::vec3(3.8f, 5.0f, kZ0w + 49.6f), glm::vec3(3.1f, 1.0f, kZ0w + 48.9f),
                  glm::vec3(2.2f, kSiltTop + 0.06f, kZ0w + 48.2f)}, 0.026f, 5, 0.55f, true);
}

}  // namespace

Room build() {
    Room room;
    MeshData& m = room.mesh;
    m.vertices.reserve(60000);
    m.indices.reserve(180000);
    buildFloor(m);
    buildWalls(m);
    buildBulkhead(m, kS0, -1, true);
    buildBulkhead(m, kS1, 1, false);
    buildCeiling(m);
    buildStiffeners(m);
    buildHatch(m);
    buildCrates(m);
    buildMail(m);
    addCar(m);
    buildRubble(m);
    buildPipesAndCables(m);

    room.name = "forward cargo hold";
    room.roomId = 1;
    const float py = ceilY(kHatchS, 0.0f) + 0.005f;
    auto mouth=[](const well::Opening& h,glm::vec4* portal){
        const float z0=kZ0w+h.sill(),z1=kZ0w+h.lintel();
        const float y=ceilY(h.center,0.f)+.005f;
        portal[0]={-h.inner(),y,z0,1};
        portal[1]={ h.inner(),y,z0,1};
        portal[2]={ h.inner(),y,z1,1};
        portal[3]={-h.inner(),y,z1,1};
    };
    mouth(well::cargo[0],room.portal);
    mouth(well::cargo[1],room.otherPortals.emplace_back().data());
    room.boundsMin = glm::vec3(-kXWall - 0.25f, kSiltTop - 0.20f, kZ0w + kS0 - 0.15f);
    room.boundsMax = glm::vec3(kXWall + 0.25f, ceilY(kS1, 0.0f) + 0.20f, kZ0w + kS1 + 0.15f);

    logger::info("interior_cargo: %zu verts, %zu tris; portal y=%.3f; safe world (%.2f, %.2f, %.2f)",
                 room.mesh.vertices.size(), room.mesh.triangles(), py, manifest::safeOrigin.x, manifest::safeOrigin.y, manifest::safeOrigin.z);
    return room;
}

}  // namespace interior_cargo
