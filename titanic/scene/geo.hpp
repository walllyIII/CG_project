#pragma once
#include "scene/mesh_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Small procedural-modelling toolkit shared by the scene builders (railings,
// anchors, deck fittings, rusticles, debris). Everything emits smooth-shaded,
// outward-facing triangles into a MeshData.
namespace geo {

constexpr float kTwoPi = 6.28318530718f;

// ---------------------------------------------------------------------------
// deterministic randomness
// ---------------------------------------------------------------------------
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed) : state(seed * 747796405u + 2891336453u) {}
    uint32_t nextU32() {
        state = state * 747796405u + 2891336453u;
        uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        return (word >> 22u) ^ word;
    }
    float next() { return (float)(nextU32() >> 8) * (1.0f / 16777216.0f); }      // [0, 1)
    float range(float a, float b) { return a + (b - a) * next(); }
    float signedUnit() { return next() * 2.0f - 1.0f; }
};

inline float fractf(float x) { return x - std::floor(x); }
inline float hash1(float n) { return fractf(std::sin(n * 127.1f + 311.7f) * 43758.5453f); }
inline float hash2(float x, float y) { return fractf(std::sin(x * 127.1f + y * 311.7f) * 43758.5453f); }
inline float vnoise2(float x, float y) {
    const float xi = std::floor(x), yi = std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2(xi, yi), b = hash2(xi + 1.0f, yi);
    const float c = hash2(xi, yi + 1.0f), d = hash2(xi + 1.0f, yi + 1.0f);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
inline float fbm2(float x, float y, int octaves) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise2(x, y);
        norm += amp;
        x = x * 2.03f + 17.3f;
        y = y * 2.03f + 9.1f;
        amp *= 0.5f;
    }
    return sum / norm;
}
inline float smooth01(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// ---------------------------------------------------------------------------
// vertices / faces
// ---------------------------------------------------------------------------
inline Vertex vertex(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    Vertex v;
    v.position = p;
    const float len = glm::length(n);
    v.normal = len > 1e-8f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
    v.uv = uv;
    v.wear = wear;
    return v;
}

// Quad / triangle whose winding is chosen so the geometric normal agrees with `facing`.
inline void quadFacing(MeshData& m, Vertex a, Vertex b, Vertex c, Vertex d, const glm::vec3& facing) {
    const glm::vec3 gn = glm::cross(b.position - a.position, c.position - a.position) +
                         glm::cross(c.position - a.position, d.position - a.position);
    if (glm::dot(gn, facing) < 0.0f) std::swap(b, d);
    m.addQuad(a, b, c, d);
}
inline void triFacing(MeshData& m, Vertex a, Vertex b, Vertex c, const glm::vec3& facing) {
    const glm::vec3 gn = glm::cross(b.position - a.position, c.position - a.position);
    if (glm::dot(gn, facing) < 0.0f) std::swap(b, c);
    m.addTriangle(a, b, c);
}

// Local coordinate frame (columns x, y, z + origin).
struct Frame {
    glm::vec3 o{0.0f};
    glm::vec3 x{1.0f, 0.0f, 0.0f};
    glm::vec3 y{0.0f, 1.0f, 0.0f};
    glm::vec3 z{0.0f, 0.0f, 1.0f};
    glm::vec3 point(const glm::vec3& l) const { return o + x * l.x + y * l.y + z * l.z; }
    glm::vec3 dir(const glm::vec3& l) const { return x * l.x + y * l.y + z * l.z; }
};

// Frame at `origin` whose +Y axis is `yAxis`; X is as close to `xHint` as possible.
inline Frame frameFromY(const glm::vec3& origin, const glm::vec3& yAxis, const glm::vec3& xHint) {
    Frame f;
    f.o = origin;
    f.y = glm::normalize(yAxis);
    glm::vec3 x = xHint - f.y * glm::dot(xHint, f.y);
    if (glm::dot(x, x) < 1e-8f) {
        x = std::abs(f.y.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
        x -= f.y * glm::dot(x, f.y);
    }
    f.x = glm::normalize(x);
    f.z = glm::cross(f.x, f.y);
    return f;
}

// ---------------------------------------------------------------------------
// primitives
// ---------------------------------------------------------------------------

// Tube swept along a polyline with a radius per point; smooth radial normals.
// uv = (angle fraction, arc length) or, with `unitV`, (angle fraction, 0..1 along).
inline void tube(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<float>& radius, int sides,
                 float wear, bool capStart, bool capEnd, bool unitV = false) {
    const int n = (int)path.size();
    if (n < 2) return;
    std::vector<glm::vec3> tangent((size_t)n);
    std::vector<float> arc((size_t)n, 0.0f);
    for (int k = 0; k < n; ++k) {
        glm::vec3 t = k == 0 ? path[1] - path[0] : (k == n - 1 ? path[(size_t)k] - path[(size_t)k - 1]
                                                                : path[(size_t)k + 1] - path[(size_t)k - 1]);
        const float len = glm::length(t);
        tangent[(size_t)k] = len > 1e-7f ? t / len : glm::vec3(0.0f, 1.0f, 0.0f);
        if (k > 0) arc[(size_t)k] = arc[(size_t)k - 1] + glm::length(path[(size_t)k] - path[(size_t)k - 1]);
    }
    const float total = std::max(arc[(size_t)n - 1], 1e-6f);

    const uint32_t base = (uint32_t)m.vertices.size();
    glm::vec3 u(0.0f);
    for (int k = 0; k < n; ++k) {
        const glm::vec3& t = tangent[(size_t)k];
        if (k == 0) {
            const glm::vec3 ref = std::abs(t.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            u = glm::normalize(glm::cross(ref, t));
        } else {
            u = u - t * glm::dot(u, t);       // parallel transport: no twist along the path
            const float len = glm::length(u);
            u = len > 1e-6f ? u / len : glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), t));
        }
        const glm::vec3 v = glm::cross(t, u);
        for (int a = 0; a <= sides; ++a) {
            const float ang = kTwoPi * (float)a / (float)sides;
            const glm::vec3 dir = std::cos(ang) * u + std::sin(ang) * v;
            Vertex vert = vertex(path[(size_t)k] + dir * radius[(size_t)k], dir,
                                 glm::vec2((float)a / (float)sides, unitV ? arc[(size_t)k] / total : arc[(size_t)k]), wear);
            vert.kind = m.kind;
            m.vertices.push_back(vert);
        }
    }
    const uint32_t ring = (uint32_t)sides + 1u;
    for (int k = 0; k + 1 < n; ++k) {
        for (int a = 0; a < sides; ++a) {
            const uint32_t i0 = base + (uint32_t)k * ring + (uint32_t)a;
            const uint32_t i1 = i0 + 1u, i2 = i0 + ring + 1u, i3 = i0 + ring;
            m.indices.insert(m.indices.end(), {i0, i1, i2, i0, i2, i3});
        }
    }
    // The rings run counter-clockwise when seen from the +tangent side, so the end cap
    // uses that order and the start cap the reverse (the shader flips normals of
    // back-facing triangles, so winding has to agree with the stored normal).
    auto cap = [&](int k, const glm::vec3& normal, bool reverse) {
        const uint32_t centre = (uint32_t)m.vertices.size();
        Vertex c = vertex(path[(size_t)k], normal, glm::vec2(0.5f, unitV ? (k == 0 ? 0.0f : 1.0f) : arc[(size_t)k]), wear);
        c.kind = m.kind;
        m.vertices.push_back(c);
        for (int a = 0; a <= sides; ++a) {
            Vertex r = m.vertices[base + (uint32_t)k * ring + (uint32_t)a];
            r.normal = normal;
            m.vertices.push_back(r);
        }
        for (int a = 0; a < sides; ++a) {
            const uint32_t i1 = centre + 1u + (uint32_t)a, i2 = centre + 2u + (uint32_t)a;
            if (reverse) m.indices.insert(m.indices.end(), {centre, i2, i1});
            else m.indices.insert(m.indices.end(), {centre, i1, i2});
        }
    };
    if (capStart) cap(0, -tangent[0], true);
    if (capEnd) cap(n - 1, tangent[(size_t)n - 1], false);
}

inline void tube(MeshData& m, const std::vector<glm::vec3>& path, float radius, int sides, float wear,
                 bool caps = true) {
    tube(m, path, std::vector<float>(path.size(), radius), sides, wear, caps, caps);
}

// Loft: super-elliptical cross-sections swept along a path. half[k] = (half width along
// `side`, half thickness across it) at path point k; `power` 2 = ellipse, 4+ = rounded box.
inline void loft(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<glm::vec2>& half,
                 const glm::vec3& side, int sides, float wear, bool capStart, bool capEnd, float power = 2.0f) {
    const int n = (int)path.size();
    if (n < 2) return;
    std::vector<glm::vec3> tangent((size_t)n);
    for (int k = 0; k < n; ++k) {
        glm::vec3 t = k == 0 ? path[1] - path[0] : (k == n - 1 ? path[(size_t)k] - path[(size_t)k - 1]
                                                                : path[(size_t)k + 1] - path[(size_t)k - 1]);
        const float len = glm::length(t);
        tangent[(size_t)k] = len > 1e-7f ? t / len : glm::vec3(0.0f, 1.0f, 0.0f);
    }
    const uint32_t base = (uint32_t)m.vertices.size();
    for (int k = 0; k < n; ++k) {
        const glm::vec3& t = tangent[(size_t)k];
        glm::vec3 u = side - t * glm::dot(side, t);
        const float len = glm::length(u);
        u = len > 1e-6f ? u / len : glm::normalize(glm::cross(std::abs(t.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f), t));
        const glm::vec3 v = glm::cross(t, u);
        const glm::vec2 h = glm::max(half[(size_t)k], glm::vec2(1e-4f));
        for (int a = 0; a <= sides; ++a) {
            const float ang = kTwoPi * (float)a / (float)sides;
            const float c = std::cos(ang), s = std::sin(ang);
            // radius of the unit superellipse |x|^p + |y|^p = 1 in direction (c, s)
            const float r = std::pow(std::pow(std::abs(c), power) + std::pow(std::abs(s), power), -1.0f / power);
            const float x = c * r, y = s * r;
            // gradient of the implicit function = outward normal
            const float gx = (x < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(x), power - 1.0f) / h.x;
            const float gy = (y < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(y), power - 1.0f) / h.y;
            Vertex vert = vertex(path[(size_t)k] + u * (x * h.x) + v * (y * h.y), u * gx + v * gy,
                                 glm::vec2((float)a / (float)sides, (float)k / (float)(n - 1)), wear);
            vert.kind = m.kind;
            m.vertices.push_back(vert);
        }
    }
    const uint32_t ring = (uint32_t)sides + 1u;
    for (int k = 0; k + 1 < n; ++k) {
        for (int a = 0; a < sides; ++a) {
            const uint32_t i0 = base + (uint32_t)k * ring + (uint32_t)a;
            const uint32_t i1 = i0 + 1u, i2 = i0 + ring + 1u, i3 = i0 + ring;
            m.indices.insert(m.indices.end(), {i0, i1, i2, i0, i2, i3});
        }
    }
    auto cap = [&](int k, const glm::vec3& normal, bool reverse) {
        const uint32_t centre = (uint32_t)m.vertices.size();
        Vertex c = vertex(path[(size_t)k], normal, glm::vec2(0.5f, k == 0 ? 0.0f : 1.0f), wear);
        c.kind = m.kind;
        m.vertices.push_back(c);
        for (int a = 0; a <= sides; ++a) {
            Vertex r = m.vertices[base + (uint32_t)k * ring + (uint32_t)a];
            r.normal = normal;
            m.vertices.push_back(r);
        }
        for (int a = 0; a < sides; ++a) {
            const uint32_t i1 = centre + 1u + (uint32_t)a, i2 = centre + 2u + (uint32_t)a;
            if (reverse) m.indices.insert(m.indices.end(), {centre, i2, i1});
            else m.indices.insert(m.indices.end(), {centre, i1, i2});
        }
    };
    if (capStart) cap(0, -tangent[0], true);
    if (capEnd) cap(n - 1, tangent[(size_t)n - 1], false);
}

// Straight (optionally tapered) cylinder from a to b.
inline void cylinder(MeshData& m, const glm::vec3& a, const glm::vec3& b, float r0, float r1, int sides, float wear,
                     bool caps = true) {
    tube(m, {a, b}, {r0, r1}, sides, wear, caps, caps);
}

// Oriented box: centre and half extents given in the local frame.
inline void box(MeshData& m, const Frame& f, const glm::vec3& centre, const glm::vec3& half, float wear) {
    const glm::vec3 axis[3] = {glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f)};
    for (int d = 0; d < 3; ++d) {
        const int d1 = (d + 1) % 3, d2 = (d + 2) % 3;
        for (int sign = -1; sign <= 1; sign += 2) {
            const glm::vec3 n = axis[d] * (float)sign;
            glm::vec3 corner[4];
            const float su[4] = {-1.0f, 1.0f, 1.0f, -1.0f}, sv[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
            Vertex v[4];
            for (int k = 0; k < 4; ++k) {
                corner[k] = centre + n * half[d] + axis[d1] * (su[k] * half[d1]) + axis[d2] * (sv[k] * half[d2]);
                v[k] = vertex(f.point(corner[k]), f.dir(n), glm::vec2(su[k] * half[d1], sv[k] * half[d2]), wear);
            }
            quadFacing(m, v[0], v[1], v[2], v[3], f.dir(n));
        }
    }
}

// Convex prism: polygon `outline` (local XY) extruded from z = -halfDepth to +halfDepth.
inline void prism(MeshData& m, const Frame& f, const std::vector<glm::vec2>& outline, float halfDepth, float wear) {
    const size_t n = outline.size();
    if (n < 3) return;
    glm::vec2 centre(0.0f);
    for (const glm::vec2& p : outline) centre += p;
    centre /= (float)n;
    for (int sign = -1; sign <= 1; sign += 2) {
        const glm::vec3 nl(0.0f, 0.0f, (float)sign);
        const float z = halfDepth * (float)sign;
        for (size_t i = 0; i < n; ++i) {
            const glm::vec2& a = outline[i];
            const glm::vec2& b = outline[(i + 1) % n];
            triFacing(m, vertex(f.point(glm::vec3(centre, z)), f.dir(nl), centre, wear),
                      vertex(f.point(glm::vec3(a, z)), f.dir(nl), a, wear),
                      vertex(f.point(glm::vec3(b, z)), f.dir(nl), b, wear), f.dir(nl));
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2& a = outline[i];
        const glm::vec2& b = outline[(i + 1) % n];
        const glm::vec2 edge = b - a;
        glm::vec3 nl(edge.y, -edge.x, 0.0f);
        if (glm::dot(glm::vec2(nl), 0.5f * (a + b) - centre) < 0.0f) nl = -nl;
        const glm::vec3 nw = f.dir(nl);
        quadFacing(m, vertex(f.point(glm::vec3(a, -halfDepth)), nw, glm::vec2(0.0f, 0.0f), wear),
                   vertex(f.point(glm::vec3(b, -halfDepth)), nw, glm::vec2(1.0f, 0.0f), wear),
                   vertex(f.point(glm::vec3(b, halfDepth)), nw, glm::vec2(1.0f, 1.0f), wear),
                   vertex(f.point(glm::vec3(a, halfDepth)), nw, glm::vec2(0.0f, 1.0f), wear), nw);
    }
}

// Surface of revolution around the frame's +Y axis. `profile` = (radius, height) pairs
// from bottom to top; consecutive identical radii/heights give hard edges for free
// because normals come from the profile segment.
inline void lathe(MeshData& m, const Frame& f, const std::vector<glm::vec2>& profile, int sides, float wear,
                  bool capTop = true) {
    for (size_t k = 0; k + 1 < profile.size(); ++k) {
        const glm::vec2 p0 = profile[k], p1 = profile[k + 1];
        const glm::vec2 d = p1 - p0;
        if (glm::dot(d, d) < 1e-10f) continue;
        const glm::vec2 n2 = glm::normalize(glm::vec2(d.y, -d.x));     // outward in (radius, height)
        for (int a = 0; a < sides; ++a) {
            const float a0 = kTwoPi * (float)a / (float)sides, a1 = kTwoPi * (float)(a + 1) / (float)sides;
            const glm::vec3 r0(std::cos(a0), 0.0f, std::sin(a0)), r1(std::cos(a1), 0.0f, std::sin(a1));
            auto vert = [&](const glm::vec2& p, const glm::vec3& radial, float u) {
                const glm::vec3 local = radial * p.x + glm::vec3(0.0f, p.y, 0.0f);
                const glm::vec3 normal = radial * n2.x + glm::vec3(0.0f, n2.y, 0.0f);
                return vertex(f.point(local), f.dir(normal), glm::vec2(u, p.y), wear);
            };
            const glm::vec3 facing = f.dir((r0 + r1) * n2.x + glm::vec3(0.0f, 2.0f * n2.y, 0.0f));
            quadFacing(m, vert(p0, r0, (float)a), vert(p0, r1, (float)a + 1.0f), vert(p1, r1, (float)a + 1.0f),
                       vert(p1, r0, (float)a), facing);
        }
    }
    if (capTop && !profile.empty() && profile.back().x > 1e-4f) {
        const glm::vec2 top = profile.back();
        const glm::vec3 up = f.dir(glm::vec3(0.0f, 1.0f, 0.0f));
        for (int a = 0; a < sides; ++a) {
            const float a0 = kTwoPi * (float)a / (float)sides, a1 = kTwoPi * (float)(a + 1) / (float)sides;
            triFacing(m, vertex(f.point(glm::vec3(0.0f, top.y, 0.0f)), up, glm::vec2(0.0f), wear),
                      vertex(f.point(glm::vec3(std::cos(a0) * top.x, top.y, std::sin(a0) * top.x)), up, glm::vec2(1.0f, 0.0f), wear),
                      vertex(f.point(glm::vec3(std::cos(a1) * top.x, top.y, std::sin(a1) * top.x)), up, glm::vec2(1.0f, 1.0f), wear),
                      up);
        }
    }
}

// Torus (or elliptical ring): major circle in the frame's XY plane, radii (rx, ry).
inline void ring(MeshData& m, const Frame& f, float rx, float ry, float minor, int nMajor, int nMinor, float wear) {
    std::vector<glm::vec3> path;
    for (int i = 0; i <= nMajor; ++i) {
        const float a = kTwoPi * (float)i / (float)nMajor;
        path.push_back(f.point(glm::vec3(std::cos(a) * rx, std::sin(a) * ry, 0.0f)));
    }
    // Closed loop: reuse the tube sweep, its parallel-transported frame closes up for planar loops.
    tube(m, path, std::vector<float>(path.size(), minor), nMinor, wear, false, false);
}

// One stud-link chain link (an elongated torus) centred at `centre`, long axis `along`,
// lying in the plane spanned by `along` and `side`.
inline void chainLink(MeshData& m, const glm::vec3& centre, const glm::vec3& along, const glm::vec3& side,
                      float length, float width, float bar, float wear) {
    Frame f;
    f.o = centre;
    f.x = glm::normalize(along);
    f.y = glm::normalize(side - f.x * glm::dot(side, f.x));
    f.z = glm::cross(f.x, f.y);
    ring(m, f, 0.5f * length - bar, 0.5f * width - bar, bar, 10, 5, wear);
}

// Lumpy closed blob (rock, clod, coral-like growth): a UV sphere displaced by noise.
inline void blob(MeshData& m, const glm::vec3& centre, const glm::vec3& radii, float lumpiness, uint32_t seed,
                 int rings, int sectors, float wear) {
    Rng rng(seed);
    const float ox = rng.range(0.0f, 50.0f), oy = rng.range(0.0f, 50.0f);
    const float yaw = rng.range(0.0f, kTwoPi);
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const uint32_t base = (uint32_t)m.vertices.size();
    std::vector<glm::vec3> points((size_t)(rings + 1) * (size_t)(sectors + 1));
    for (int i = 0; i <= rings; ++i) {
        const float v = (float)i / (float)rings;
        const float phi = v * 3.14159265f;
        for (int j = 0; j <= sectors; ++j) {
            const float u = (float)(j % sectors) / (float)sectors;
            const float theta = u * kTwoPi;
            glm::vec3 d(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            // Seamless displacement: noise sampled on the sphere itself.
            const float n = fbm2(d.x * 1.7f + d.y * 0.9f + ox, d.z * 1.7f - d.y * 1.1f + oy, 3);
            const float r = 1.0f + lumpiness * (n - 0.5f) * 2.0f;
            glm::vec3 p = d * radii * r;
            p = glm::vec3(p.x * cy - p.z * sy, p.y, p.x * sy + p.z * cy);
            points[(size_t)i * (size_t)(sectors + 1) + (size_t)j] = centre + p;
        }
    }
    auto at = [&](int i, int j) -> const glm::vec3& {
        i = std::max(0, std::min(rings, i));
        j = ((j % sectors) + sectors) % sectors;
        return points[(size_t)i * (size_t)(sectors + 1) + (size_t)j];
    };
    for (int i = 0; i <= rings; ++i) {
        for (int j = 0; j <= sectors; ++j) {
            const glm::vec3& p = points[(size_t)i * (size_t)(sectors + 1) + (size_t)j];
            glm::vec3 n = glm::cross(at(i, j + 1) - at(i, j - 1), at(i + 1, j) - at(i - 1, j));
            if (i == 0 || i == rings || glm::dot(n, n) < 1e-12f) n = p - centre;
            if (glm::dot(n, p - centre) < 0.0f) n = -n;
            Vertex vert = vertex(p, n, glm::vec2((float)j / (float)sectors, (float)i / (float)rings), wear);
            vert.kind = m.kind;
            m.vertices.push_back(vert);
        }
    }
    const uint32_t stride = (uint32_t)sectors + 1u;
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < sectors; ++j) {
            const uint32_t i0 = base + (uint32_t)i * stride + (uint32_t)j;
            const uint32_t i1 = i0 + 1u, i2 = i0 + stride + 1u, i3 = i0 + stride;
            m.indices.insert(m.indices.end(), {i0, i1, i2, i0, i2, i3});
        }
    }
}

}  // namespace geo
