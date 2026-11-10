#include "scene/railings.hpp"
#include "scene/hull.hpp"
#include <vector>
#include <cmath>
#include <algorithm>

// Instanced stanchions (1.5 m spacing, 3 horizontal rails) along the forecastle
// deck edge. A deliberate 8 m gap is left on the starboard (+X) side to match the
// 2024 expedition finding of a collapsed bow railing section.
namespace railings {
namespace {

using namespace hull::shape;

inline float fracf(float x) { return x - std::floor(x); }
inline float hash21(glm::vec2 p) {
    return fracf(std::sin(glm::dot(p, glm::vec2(127.1f, 311.7f))) * 43758.5453f);
}
inline float vnoise2(glm::vec2 p) {
    glm::vec2 i = glm::floor(p);
    glm::vec2 f = p - i;
    f = f * f * (3.0f - 2.0f * f);
    float a = hash21(i);
    float b = hash21(i + glm::vec2(1.0f, 0.0f));
    float c = hash21(i + glm::vec2(0.0f, 1.0f));
    float d = hash21(i + glm::vec2(1.0f, 1.0f));
    return glm::mix(glm::mix(a, b, f.x), glm::mix(c, d, f.x), f.y);
}
inline float wearAt(glm::vec3 p, float bias) {
    float n = 0.5f * vnoise2(glm::vec2(p.z * 0.35f, p.y * 0.5f)) +
              0.5f * vnoise2(glm::vec2(p.z * 1.1f + 5.0f, p.y * 1.2f + 2.0f));
    return std::min(1.0f, bias + 0.25f * n);
}

void addQuadAuto(MeshData& m, Vertex a, Vertex b, Vertex c, Vertex d, glm::vec3 wantN) {
    glm::vec3 gn = glm::cross(b.position - a.position, c.position - a.position);
    if (glm::dot(gn, wantN) < 0.0f) std::swap(b, d);
    m.addQuad(a, b, c, d);
}

Vertex makeV(glm::vec3 p, glm::vec3 n, glm::vec2 uv, float wear) {
    Vertex v;
    v.position = p;
    v.normal = glm::normalize(n);
    v.uv = uv;
    v.wear = wear;
    return v;
}

// Tube swept along a polyline; outward normals are enforced per quad.
void addTube(MeshData& m, const std::vector<glm::vec3>& path, float radius,
             int sides, float wearBias, bool capEnds) {
    if (path.size() < 2) return;
    std::vector<std::vector<glm::vec3>> rings(path.size());
    std::vector<glm::vec3> tangents(path.size());
    for (size_t k = 0; k < path.size(); ++k) {
        glm::vec3 t;
        if (k == 0) t = path[1] - path[0];
        else if (k + 1 == path.size()) t = path[k] - path[k - 1];
        else t = path[k + 1] - path[k - 1];
        float l = glm::length(t);
        tangents[k] = l > 1e-6f ? t / l : glm::vec3(0.0f, 1.0f, 0.0f);
    }
    glm::vec3 prevU(1.0f, 0.0f, 0.0f);
    std::vector<float> arc(path.size(), 0.0f);
    for (size_t k = 0; k < path.size(); ++k) {
        const glm::vec3& t = tangents[k];
        glm::vec3 u = prevU - t * glm::dot(prevU, t);
        if (glm::length(u) < 1e-4f) u = glm::cross(t, glm::vec3(0.0f, 0.0f, 1.0f));
        u = glm::normalize(u);
        prevU = u;
        glm::vec3 v = glm::cross(t, u);
        if (k > 0) arc[k] = arc[k - 1] + glm::length(path[k] - path[k - 1]);
        rings[k].resize((size_t)sides);
        for (int a = 0; a < sides; ++a) {
            float ang = 6.2831853f * (float)a / (float)sides;
            glm::vec3 dir = std::cos(ang) * u + std::sin(ang) * v;
            rings[k][(size_t)a] = path[k] + dir * radius;
        }
    }
    for (size_t k = 0; k + 1 < path.size(); ++k) {
        for (int a = 0; a < sides; ++a) {
            int b = (a + 1) % sides;
            glm::vec3 p0 = rings[k][(size_t)a], p1 = rings[k][(size_t)b];
            glm::vec3 p2 = rings[k + 1][(size_t)b], p3 = rings[k + 1][(size_t)a];
            glm::vec3 mid = (p0 + p1 + p2 + p3) * 0.25f;
            glm::vec3 c0 = (path[k] + path[k + 1]) * 0.5f;
            glm::vec3 wantN = mid - c0;
            float w = wearAt(mid, wearBias);
            Vertex va = makeV(p0, wantN, glm::vec2(arc[k], (float)a * radius), w);
            Vertex vb = makeV(p1, wantN, glm::vec2(arc[k], (float)b * radius), w);
            Vertex vc = makeV(p2, wantN, glm::vec2(arc[k + 1], (float)b * radius), w);
            Vertex vd = makeV(p3, wantN, glm::vec2(arc[k + 1], (float)a * radius), w);
            addQuadAuto(m, va, vb, vc, vd, wantN);
        }
    }
    if (capEnds) {
        auto cap = [&](size_t k, bool front) {
            glm::vec3 c = path[k];
            glm::vec3 nrm = front ? -tangents[k] : tangents[k];
            for (int a = 0; a < sides; ++a) {
                int b = (a + 1) % sides;
                Vertex va = makeV(c, nrm, glm::vec2(0.0f), 0.9f);
                Vertex vb = makeV(rings[k][(size_t)a], nrm, glm::vec2(1.0f, 0.0f), 0.9f);
                Vertex vc = makeV(rings[k][(size_t)b], nrm, glm::vec2(1.0f, 1.0f), 0.9f);
                glm::vec3 gn = glm::cross(vb.position - va.position, vc.position - va.position);
                if (glm::dot(gn, nrm) < 0.0f) std::swap(vb, vc);
                m.addTriangle(va, vb, vc);
            }
        };
        cap(0, true);
        cap(path.size() - 1, false);
    }
}

bool isGap(float s) { return s > 9.0f && s < 17.0f; }
constexpr float kRailHeight = 1.06f;

glm::vec3 railBase(float s, float side) {
    float y = fcTop(s);
    float x = halfWidthAt(s, y) - 0.10f;
    return glm::vec3(side * x, y + 0.055f, kZ0 + s);
}

void addRailRun(MeshData& m, float s0, float s1, float side, float height,
                float sagAtAft, float wearBias) {
    if (s1 - s0 < 0.4f) return;
    std::vector<glm::vec3> path;
    int n = std::max(3, (int)std::round((s1 - s0) / 0.5f));
    for (int i = 0; i <= n; ++i) {
        float s = s0 + (s1 - s0) * (float)i / (float)n;
        glm::vec3 p = railBase(s, side) + glm::vec3(0.0f, height, 0.0f);
        if (sagAtAft > 0.0f) {
            float t = (s - s0) / (s1 - s0);
            p.y -= sagAtAft * std::sin(3.14159265f * t);
        }
        path.push_back(p);
    }
    addTube(m, path, 0.042f, 8, wearBias, true);
}

}  // namespace

// ---------------------------------------------------------------------------
MeshData build() {
    MeshData m;
    const float sStart = 2.2f;
    const float sEnd = 44.6f;
    const float railHeights[3] = { 0.33f, 0.68f, 1.04f };

    for (int sideIdx = 0; sideIdx < 2; ++sideIdx) {
        float side = sideIdx == 0 ? 1.0f : -1.0f;   // +1 starboard, -1 port
        bool hasGap = side > 0.0f;
        struct Run { float a, b; };
        std::vector<Run> runs;
        if (!hasGap) runs.push_back({sStart, sEnd});
        else {
            runs.push_back({sStart, 8.85f});
            runs.push_back({17.15f, sEnd});
        }
        for (auto& run : runs) {
            for (int k = 0; k < 3; ++k) {
                addRailRun(m, run.a, run.b, side, railHeights[k], 0.0f, 0.88f);
            }
        }
        // stanchions every 1.5 m
        for (float s = sStart; s <= sEnd + 0.01f; s += 1.5f) {
            if (hasGap && s > 8.8f && s < 17.2f) continue;
            glm::vec3 base = railBase(s, side);
            float lean = 0.0f;
            glm::vec3 leanDir(0.0f);
            if (hasGap) {
                if (std::abs(s - 8.9f) < 1.2f) {
                    lean = 1.0f;
                    leanDir = glm::vec3(0.34f, -0.02f, 0.10f);
                } else if (std::abs(s - 17.1f) < 1.2f) {
                    lean = 1.0f;
                    leanDir = glm::vec3(0.42f, -0.06f, -0.06f);
                }
            }
            bool broken = hasGap && std::abs(s - (17.0f + 1.5f)) < 0.3f;
            float h = broken ? 0.42f : kRailHeight;
            glm::vec3 top = base + glm::vec3(0.0f, h, 0.0f) + leanDir * (h > 0.5f ? 1.0f : 0.4f);
            std::vector<glm::vec3> path;
            path.push_back(base);
            path.push_back(glm::mix(base, top, 0.5f));
            path.push_back(top);
            addTube(m, path, 0.056f, 8, 0.85f, true);
            std::vector<glm::vec3> collar;
            collar.push_back(base + glm::vec3(0.0f, -0.05f, 0.0f));
            collar.push_back(base + glm::vec3(0.0f, 0.09f, 0.0f));
            addTube(m, collar, 0.092f, 8, 0.80f, true);
        }
    }
    // railing wraps around the stem head
    for (int k = 0; k < 3; ++k) {
        glm::vec3 pPort = railBase(sStart, -1.0f) + glm::vec3(0.0f, railHeights[k], 0.0f);
        glm::vec3 pStar = railBase(sStart, 1.0f) + glm::vec3(0.0f, railHeights[k], 0.0f);
        glm::vec3 pBow(0.0f, fcTop(1.1f) + 0.055f + railHeights[k] * 0.95f, kZ0 + 1.1f);
        std::vector<glm::vec3> path;
        path.push_back(pPort);
        path.push_back(glm::mix(pPort, pBow, 0.55f));
        path.push_back(pBow);
        path.push_back(glm::mix(pStar, pBow, 0.55f));
        path.push_back(pStar);
        addTube(m, path, 0.042f, 8, 0.92f, true);
    }
    // collapsed rail section drooping into the starboard gap (2024 finding)
    {
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 9; ++i) {
            float t = (float)i / 9.0f;
            float s = 8.85f + t * 2.4f;
            glm::vec3 p = railBase(s, 1.0f) + glm::vec3(0.0f, kRailHeight - 0.10f, 0.0f);
            p.y -= 1.45f * t * t;
            p.x += 0.60f * t * t;
            path.push_back(p);
        }
        addTube(m, path, 0.036f, 6, 0.96f, true);
    }
    // bent stanchion fallen inside the gap
    {
        glm::vec3 base = railBase(11.2f, 1.0f);
        std::vector<glm::vec3> path;
        path.push_back(base + glm::vec3(0.0f, -0.02f, 0.0f));
        path.push_back(base + glm::vec3(0.28f, 0.24f, 0.05f));
        path.push_back(base + glm::vec3(0.66f, 0.16f, 0.10f));
        path.push_back(base + glm::vec3(1.02f, -0.12f, 0.13f));
        addTube(m, path, 0.046f, 6, 0.97f, true);
    }
    return m;
}

}  // namespace railings
