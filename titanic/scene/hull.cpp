#include "scene/hull.hpp"
#include "engine/log.hpp"
#include <vector>
#include <cmath>
#include <algorithm>

namespace hull {
namespace {

using namespace shape;

// ===========================================================================
// small deterministic value noise (for the per-vertex wear attribute only)
// ===========================================================================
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
inline float fbm2(glm::vec2 p, int octaves) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * vnoise2(p);
        norm += amp;
        p = p * 2.03f + glm::vec2(17.3f, 9.1f);
        amp *= 0.5f;
    }
    return sum / norm;
}

// ===========================================================================
// structured grids + emission (smooth normals from the grid)
// ===========================================================================
struct Grid {
    int rows = 0, cols = 0;
    std::vector<glm::vec3> p;
    std::vector<glm::vec2> uv;
    std::vector<float> wear;
    void init(int r, int c) {
        rows = r; cols = c;
        p.assign((size_t)r * c, glm::vec3(0.0f));
        uv.assign((size_t)r * c, glm::vec2(0.0f));
        wear.assign((size_t)r * c, 0.0f);
    }
    glm::vec3& P(int i, int j) { return p[(size_t)i * cols + j]; }
    const glm::vec3& P(int i, int j) const { return p[(size_t)i * cols + j]; }
    glm::vec2& UV(int i, int j) { return uv[(size_t)i * cols + j]; }
    float& W(int i, int j) { return wear[(size_t)i * cols + j]; }
};

// Smooth normals by central differences.  Convention: vertex normal =
// cross(dRow, dCol); quad order (i,j),(i+1,j),(i+1,j+1),(i,j+1).
std::vector<glm::vec3> gridNormals(const Grid& g) {
    std::vector<glm::vec3> n(g.p.size(), glm::vec3(0.0f, 1.0f, 0.0f));
    for (int i = 0; i < g.rows; ++i) {
        int im = i > 0 ? i - 1 : i, ip = i + 1 < g.rows ? i + 1 : i;
        for (int j = 0; j < g.cols; ++j) {
            int jm = j > 0 ? j - 1 : j, jp = j + 1 < g.cols ? j + 1 : j;
            glm::vec3 a = g.P(ip, j) - g.P(im, j);
            glm::vec3 b = g.P(i, jp) - g.P(i, jm);
            glm::vec3 nn = glm::cross(a, b);
            float l = glm::length(nn);
            if (l > 1e-7f) n[(size_t)i * g.cols + j] = nn / l;
        }
    }
    return n;
}

// Emit a grid as quads.  mirrorX mirrors the starboard half to port (positions,
// normals and winding flip).  flip reverses winding w.r.t. the grid normal.
void emitGrid(MeshData& m, const Grid& g, bool flip, bool mirrorX) {
    std::vector<glm::vec3> n = gridNormals(g);
    bool reverse = (flip != mirrorX);
    for (int i = 0; i + 1 < g.rows; ++i) {
        for (int j = 0; j + 1 < g.cols; ++j) {
            int id[4] = { i * g.cols + j, (i + 1) * g.cols + j,
                          (i + 1) * g.cols + j + 1, i * g.cols + j + 1 };
            Vertex v[4];
            for (int k = 0; k < 4; ++k) {
                size_t idk = (size_t)id[k];
                glm::vec3 p = g.p[idk];
                glm::vec3 nn = n[idk];
                if (mirrorX) { p.x = -p.x; nn.x = -nn.x; }
                float l = glm::length(nn);
                v[k].position = p;
                v[k].normal = l > 1e-7f ? nn / l : glm::vec3(0.0f, 1.0f, 0.0f);
                v[k].uv = g.uv[idk];
                v[k].wear = glm::clamp(g.wear[idk], 0.0f, 1.0f);
            }
            if (reverse) m.addQuad(v[3], v[2], v[1], v[0]);
            else m.addQuad(v[0], v[1], v[2], v[3]);
        }
    }
}

// ===========================================================================
// primitive helpers
// ===========================================================================
void addTube(MeshData& m, const std::vector<glm::vec3>& path, float radius,
             int sides, float wear, bool capEnds) {
    if (path.size() < 2) return;
    Grid g;
    g.init(sides + 1, (int)path.size());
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
    float sLen = 0.0f;
    for (size_t k = 0; k < path.size(); ++k) {
        const glm::vec3& t = tangents[k];
        glm::vec3 u = prevU - t * glm::dot(prevU, t);
        if (glm::length(u) < 1e-4f) {
            glm::vec3 ref = std::abs(glm::dot(t, glm::vec3(1.0f, 0.0f, 0.0f))) < 0.9f
                                ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
            u = glm::cross(t, ref);
        }
        u = glm::normalize(u);
        prevU = u;
        glm::vec3 v = glm::cross(t, u);
        if (k > 0) sLen += glm::length(path[k] - path[k - 1]);
        for (int a = 0; a <= sides; ++a) {
            float ang = 6.2831853f * (float)a / (float)sides;
            glm::vec3 dir = std::cos(ang) * u + std::sin(ang) * v;
            g.P(a, (int)k) = path[k] + dir * radius;
            g.UV(a, (int)k) = glm::vec2(sLen, ang * radius);
            g.W(a, (int)k) = wear;
        }
    }
    emitGrid(m, g, false, false);
    if (capEnds) {
        auto addFan = [&](const std::vector<glm::vec3>& ring, const glm::vec3& center, bool rev) {
            for (size_t i = 0; i < ring.size(); ++i) {
                size_t j = (i + 1) % ring.size();
                Vertex a, b, c;
                a.position = center;
                a.normal = b.normal = c.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                b.position = ring[i];
                c.position = ring[j];
                a.uv = glm::vec2(0.0f); b.uv = glm::vec2(1.0f, 0.0f); c.uv = glm::vec2(1.0f, 1.0f);
                a.wear = b.wear = c.wear = wear;
                if (rev) m.addTriangle(a, c, b); else m.addTriangle(a, b, c);
            }
        };
        std::vector<glm::vec3> r0, r1;
        for (int a = 0; a < sides; ++a) { r0.push_back(g.P(a, 0)); r1.push_back(g.P(a, g.cols - 1)); }
        addFan(r0, path.front(), true);
        addFan(r1, path.back(), false);
    }
}

void addBox(MeshData& m, const glm::vec3& c, const glm::vec3& h, float yaw, float wear) {
    glm::vec3 ax0(std::cos(yaw), 0.0f, -std::sin(yaw));
    glm::vec3 ax1(0.0f, 1.0f, 0.0f);
    glm::vec3 ax2(std::sin(yaw), 0.0f, std::cos(yaw));
    ax0 *= h.x; ax1 *= h.y; ax2 *= h.z;
    auto corner = [&](int sx, int sy, int sz) {
        return c + ax0 * (float)sx + ax1 * (float)sy + ax2 * (float)sz;
    };
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 e, glm::vec3 d, glm::vec3 n) {
        Vertex va, vb, vc, vd;
        va.position = a; vb.position = b; vc.position = e; vd.position = d;
        va.normal = vb.normal = vc.normal = vd.normal = n;
        float w = h.x * 2.0f, hh = h.y * 2.0f;
        va.uv = glm::vec2(0.0f, 0.0f); vb.uv = glm::vec2(w, 0.0f);
        vc.uv = glm::vec2(w, hh); vd.uv = glm::vec2(0.0f, hh);
        va.wear = vb.wear = vc.wear = vd.wear = wear;
        m.addQuad(va, vb, vc, vd);
    };
    glm::vec3 n0 = glm::normalize(glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)));
    glm::vec3 n2 = glm::normalize(glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)));
    quad(corner(1, -1, -1), corner(1, -1, 1), corner(1, 1, 1), corner(1, 1, -1), n0);
    quad(corner(-1, -1, 1), corner(-1, -1, -1), corner(-1, 1, -1), corner(-1, 1, 1), -n0);
    quad(corner(-1, 1, -1), corner(1, 1, -1), corner(1, 1, 1), corner(-1, 1, 1), glm::vec3(0, 1, 0));
    quad(corner(-1, -1, 1), corner(1, -1, 1), corner(1, -1, -1), corner(-1, -1, -1), glm::vec3(0, -1, 0));
    quad(corner(-1, -1, 1), corner(-1, 1, 1), corner(1, 1, 1), corner(1, -1, 1), n2);
    quad(corner(1, -1, -1), corner(1, 1, -1), corner(-1, 1, -1), corner(-1, -1, -1), -n2);
}

// ===========================================================================
// wear
// ===========================================================================
inline float baseWear(float s, float y) {
    // Intact paint/rust plating stays low; bare-steel exposure is reserved for the
    // damage zones (see shellGrid / deck / cap) plus sparse fully-bare plate patches.
    float n1 = fbm2(glm::vec2(s * 0.33f, y * 0.37f), 3);
    float n2 = fbm2(glm::vec2(s * 0.075f + 7.3f, y * 0.085f + 3.1f), 2);
    float patch = fbm2(glm::vec2(s * 0.105f + 31.7f, y * 0.125f + 11.3f), 2);
    float base = 0.02f + 0.12f * smoothstep(0.45f, 0.85f, n1) + 0.05f * smoothstep(0.55f, 0.86f, n2);
    float damage = 0.85f * smoothstep(0.78f, 0.92f, patch);
    return base + damage;
}
inline float hawseWear(float s, float y) {
    const float hs = 9.0f, hy = 9.0f;
    float d2 = (s - hs) * (s - hs) + (y - hy) * (y - hy);
    return 0.85f * std::exp(-d2 / 3.0f);
}
inline float clampWear(float w) { return w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w); }

std::vector<float> makeColumns(float s0, float s1, float base, float growth) {
    std::vector<float> c;
    float s = s0;
    while (s < s1 - 1e-4f) {
        c.push_back(s);
        s += base + growth * s;
    }
    c.push_back(s1);
    return c;
}

// ===========================================================================
// shell
// ===========================================================================
Grid shellGrid(const std::vector<float>& cols, float (*topAt)(float)) {
    const int rows = 30;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        float s = cols[(size_t)j];
        float yb = sectionBottom(s);
        float yt = topAt(s);
        if (yt < yb + 0.02f) yt = yb + 0.02f;
        float span = kSectionTopRef - yb;
        if (span < 0.05f) span = 0.05f;
        float vTop = clamp01((yt - yb) / span);
        float c1x, c1y, c2x, c2y;
        sectionControls(s, c1x, c1y, c2x, c2y);
        float b = btopRef(s);
        for (int i = 0; i < rows; ++i) {
            float fi = (float)i / (float)(rows - 1);
            float v = vTop * fi;
            float t = invBez1(v, c1y, c2y);
            float x = b * bez1(t, c1x, c2x);
            float y = yb + v * span;
            g.P(i, j) = glm::vec3(x, y, kZ0 + s);
            float wear = baseWear(s, y);
            wear += 0.58f * smoothstep(0.86f, 1.0f, fi);              // bulwark top edge
            wear += 0.55f * smoothstep(0.30f, 0.0f, fi) * smoothstep(14.0f, 0.0f, s);
            wear += hawseWear(s, y);
            if (s < 46.0f) {
                float d = (y - fcDeck(s)) / 0.9f;
                wear += 0.30f * std::exp(-d * d);
            }
            if (s > 40.0f) {
                wear += 0.35f * smoothstep(40.0f, 45.0f, s) * smoothstep(0.55f, 1.0f, fi);
            }
            g.W(i, j) = clampWear(wear);
        }
    }
    for (int j = 0; j < g.cols; ++j) {
        float girth = 0.0f;
        for (int i = 1; i < g.rows; ++i) {
            girth += glm::length(g.P(i, j) - g.P(i - 1, j));
            g.UV(i, j).y = girth;
        }
        for (int i = 0; i < g.rows; ++i) g.UV(i, j).x = kZ0 + cols[(size_t)j];
    }
    return g;
}

// ===========================================================================
// decks / bulwark inner face / top cap strips
// ===========================================================================
float bulwarkThick(float s, float deckY) {
    return std::min(0.16f, 0.35f * halfWidthAt(s, deckY));
}

Grid fcDeckGrid(const std::vector<float>& cols) {
    const int rows = 19;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        float s = cols[(size_t)j];
        float deckY = fcDeck(s);
        float xe = halfWidthAt(s, deckY) - bulwarkThick(s, deckY);
        if (xe < 0.01f) xe = 0.01f;
        for (int i = 0; i < rows; ++i) {
            float u = -1.0f + 2.0f * (float)i / (float)(rows - 1);
            float camber = 0.30f * (1.0f - u * u);
            g.P(i, j) = glm::vec3(u * xe, deckY + camber, kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, u * xe);
            float wear = baseWear(s, deckY) + 0.5f * smoothstep(0.72f, 1.0f, std::abs(u));
            wear += 0.5f * smoothstep(40.0f, 45.0f, s);
            g.W(i, j) = clampWear(wear);
        }
    }
    return g;
}

Grid sideWallGrid(const std::vector<float>& cols, float (*loAt)(float), float (*hiAt)(float),
                  float topWear) {
    const int rows = 6;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        float s = cols[(size_t)j];
        float lo = loAt(s), hi = hiAt(s);
        for (int i = 0; i < rows; ++i) {
            float f = (float)i / (float)(rows - 1);
            float y = lo + f * (hi - lo);
            float x = halfWidthAt(s, y) - bulwarkThick(s, hi);
            if (x < 0.01f) x = 0.01f;
            g.P(i, j) = glm::vec3(x, y, kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, y);
            float wear = baseWear(s, y) + topWear * smoothstep(0.75f, 1.0f, f);
            wear += 0.40f * smoothstep(0.15f, 0.0f, f);
            g.W(i, j) = clampWear(wear);
        }
    }
    return g;
}

Grid topCapGrid(const std::vector<float>& cols, float (*topAt)(float), float crown) {
    const int rows = 5;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        float s = cols[(size_t)j];
        float y = topAt(s);
        float xo = halfWidthAt(s, y);
        float xi = std::max(0.005f, xo - bulwarkThick(s, y));
        for (int i = 0; i < rows; ++i) {
            float f = (float)i / (float)(rows - 1);
            float x = xi + (xo - xi) * f;
            float camber = crown * std::sin(3.14159265f * f);
            g.P(i, j) = glm::vec3(x, y + camber, kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, x);
            g.W(i, j) = clampWear(0.45f + 0.5f * baseWear(s, y) + 0.30f * std::sin(3.14159265f * f));
        }
    }
    return g;
}

Grid wellFloorGrid(const std::vector<float>& cols) {
    const int rows = 15;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        float s = cols[(size_t)j];
        float fy = wellFloor(s);
        float xe = halfWidthAt(s, fy) - 0.16f;
        if (xe < 0.02f) xe = 0.02f;
        for (int i = 0; i < rows; ++i) {
            float u = -1.0f + 2.0f * (float)i / (float)(rows - 1);
            float camber = 0.18f * (1.0f - u * u);
            g.P(i, j) = glm::vec3(u * xe, fy + camber, kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, u * xe);
            float wear = baseWear(s, fy) + 0.45f * smoothstep(0.70f, 1.0f, std::abs(u));
            g.W(i, j) = clampWear(wear);
        }
    }
    return g;
}

// ===========================================================================
// forecastle break wall (vertical plate at s = 45) + rounded top edge
// ===========================================================================
void addBreakWall(MeshData& m) {
    const float s = 45.0f;
    const float z = kZ0 + s;
    const float yb = sectionBottom(s);
    const float yt = fcTop(s);
    const int rows = 27, cols = 18;
    Grid g;
    g.init(rows, cols);
    for (int j = 0; j < cols; ++j) {
        float f = (float)j / (float)(cols - 1);
        float y = yb + f * (yt - yb);
        float w = std::max(0.01f, halfWidthAt(s, y) - 0.02f);
        for (int i = 0; i < rows; ++i) {
            float u = -1.0f + 2.0f * (float)i / (float)(rows - 1);
            g.P(i, j) = glm::vec3(u * w, y, z);
            g.UV(i, j) = glm::vec2(u * w, y);
            float wear = baseWear(s, y) + 0.25f * smoothstep(0.35f, 0.0f, std::abs(u));
            wear += 0.50f * smoothstep(0.75f, 1.0f, f);
            g.W(i, j) = clampWear(wear);
        }
    }
    emitGrid(m, g, false, false);
    std::vector<glm::vec3> path;
    const int n = 25;
    float wTop = std::max(0.01f, halfWidthAt(s, yt) - 0.02f);
    for (int i = 0; i < n; ++i) {
        float u = -1.0f + 2.0f * (float)i / (float)(n - 1);
        path.push_back(glm::vec3(u * wTop, yt + 0.02f, z - 0.02f));
    }
    addTube(m, path, 0.10f, 6, 0.85f, true);
}

// ===========================================================================
// superstructure: two chamfered lofted blocks aft of s = 60
// ===========================================================================
void addSuperstructure(MeshData& m) {
    auto loftBlock = [&](float s0, float s1, float base0, float base1,
                         float top0, float top1, float inset, float chamfer) {
        int n = (int)std::max(3.0f, (s1 - s0) / 8.0f);
        std::vector<float> cols;
        for (int k = 0; k <= n; ++k) cols.push_back(s0 + (s1 - s0) * (float)k / (float)n);
        const int loopRows = 8;
        Grid h;
        h.init(loopRows + 1, (int)cols.size());
        for (int j = 0; j < h.cols; ++j) {
            float s = cols[(size_t)j];
            float t = (s - s0) / std::max(1e-3f, s1 - s0);
            float base = base0 + (base1 - base0) * t;
            float top = top0 + (top1 - top0) * t;
            float wb = std::max(1.0f, halfWidthAt(s, wellTop(s)) - inset);
            float wt = std::max(0.8f, wb - chamfer);
            float hh = top - base;
            glm::vec3 pts[loopRows];
            pts[0] = glm::vec3(wb, base, kZ0 + s);
            pts[1] = glm::vec3(wb, base + 0.5f * hh, kZ0 + s);
            pts[2] = glm::vec3(wt, top, kZ0 + s);
            pts[3] = glm::vec3(wt * 0.72f, top + 0.06f, kZ0 + s);
            pts[4] = glm::vec3(-wt * 0.72f, top + 0.06f, kZ0 + s);
            pts[5] = glm::vec3(-wt, top, kZ0 + s);
            pts[6] = glm::vec3(-wb, base + 0.5f * hh, kZ0 + s);
            pts[7] = glm::vec3(-wb, base, kZ0 + s);
            for (int i = 0; i < loopRows + 1; ++i) {
                int pi = i % loopRows;
                h.P(i, j) = pts[pi];
                h.UV(i, j) = glm::vec2(kZ0 + s, (float)pi * 2.7f);
                h.W(i, j) = clampWear(0.22f + 0.45f * baseWear(s, pts[pi].y));
            }
        }
        emitGrid(m, h, false, false);
        auto capAt = [&](int jcol, bool front) {
            std::vector<glm::vec3> ring;
            glm::vec3 centre(0.0f);
            for (int i = 0; i < loopRows; ++i) {
                ring.push_back(h.P(i, jcol));
                centre += h.P(i, jcol);
            }
            centre /= (float)loopRows;
            glm::vec3 nrm(0.0f, 0.0f, front ? -1.0f : 1.0f);
            for (int i = 0; i < loopRows; ++i) {
                Vertex a, b, c;
                a.position = centre;
                b.position = ring[(size_t)i];
                c.position = ring[(size_t)(i + 1) % loopRows];
                a.normal = b.normal = c.normal = nrm;
                a.uv = glm::vec2(0.0f); b.uv = glm::vec2(1.0f, 0.0f); c.uv = glm::vec2(1.0f, 1.0f);
                a.wear = 0.35f; b.wear = 0.6f; c.wear = 0.6f;
                if (front) m.addTriangle(a, c, b); else m.addTriangle(a, b, c);
            }
        };
        capAt(0, true);
        capAt(h.cols - 1, false);
    };
    loftBlock(60.0f, 139.8f, wellFloor(60.0f) + 0.06f, wellFloor(140.0f) + 0.06f,
              15.20f, 15.55f, 0.55f, 1.9f);
    loftBlock(88.0f, 139.6f, 15.31f, 15.55f, 17.20f, 17.50f, 2.50f, 0.9f);
}

// ===========================================================================
// raked stem bar: a swept bar along the stem leading edge
// ===========================================================================
void addStemBar(MeshData& m) {
    std::vector<glm::vec3> path;
    std::vector<float> deep;   // fore-aft semi axis (stem plate depth)
    std::vector<float> half;   // athwartship semi axis (stem plate width)
    const int n = 30;
    for (int i = 0; i < n; ++i) {
        float t = 0.02f + 0.98f * (float)i / (float)(n - 1);
        path.push_back(glm::vec3(0.0f, stemY(t), stemZ(t)));
        deep.push_back(0.52f - 0.18f * t);
        half.push_back(0.115f - 0.03f * t);
    }
    const int sides = 12;
    Grid g;
    g.init(sides + 1, n);
    float sLen = 0.0f;
    for (int k = 0; k < n; ++k) {
        glm::vec3 t = (k == 0) ? path[1] - path[0]
                                : (k + 1 == n ? path[n - 1] - path[n - 2]
                                              : path[k + 1] - path[k - 1]);
        t = glm::normalize(t);
        glm::vec3 u = glm::normalize(glm::cross(t, glm::vec3(1.0f, 0.0f, 0.0f)));
        glm::vec3 v = glm::cross(t, u);
        if (k > 0) sLen += glm::length(path[k] - path[k - 1]);
        for (int a = 0; a <= sides; ++a) {
            float ang = 6.2831853f * (float)a / (float)sides;
            g.P(a, k) = path[k] + std::cos(ang) * u * deep[k] + std::sin(ang) * v * half[k];
            g.UV(a, k) = glm::vec2(sLen, ang * half[k]);
            g.W(a, k) = clampWear(0.62f + 0.35f * baseWear(sLen, path[k].y));
        }
    }
    emitGrid(m, g, false, false);
    std::vector<glm::vec3> r0;
    for (int a = 0; a < sides; ++a) r0.push_back(g.P(a, 0));
    glm::vec3 c0 = path[0] + (path[0] - path[1]) * 0.35f;
    for (int a = 0; a < sides; ++a) {
        Vertex va, vb, vc;
        va.position = c0;
        vb.position = r0[(size_t)a];
        vc.position = r0[(size_t)(a + 1) % sides];
        va.normal = vb.normal = vc.normal = glm::normalize(glm::vec3(0.0f, 1.0f, -0.6f));
        va.uv = glm::vec2(0.0f); vb.uv = glm::vec2(1.0f, 0.0f); vc.uv = glm::vec2(1.0f, 1.0f);
        va.wear = vb.wear = vc.wear = 0.85f;
        m.addTriangle(va, vb, vc);
    }
}

// ===========================================================================
// cheap deck fittings
// ===========================================================================
void addDeckFittings(MeshData& m) {
    auto deckYAt = [](float s, float x) {
        float xe = std::max(0.01f, halfWidthAt(s, fcDeck(s)) - bulwarkThick(s, fcDeck(s)));
        float u = std::max(-1.0f, std::min(1.0f, x / xe));
        return fcDeck(s) + 0.30f * (1.0f - u * u);
    };
    const float bollards[2][2] = { { 12.0f, 1.9f }, { 22.0f, 2.6f } };
    for (int k = 0; k < 2; ++k) {
        for (int side = -1; side <= 1; side += 2) {
            float s = bollards[k][0];
            float x = bollards[k][1] * (float)side;
            float y = deckYAt(s, x);
            std::vector<glm::vec3> p1, p2;
            p1.push_back(glm::vec3(x, y - 0.05f, kZ0 + s));
            p1.push_back(glm::vec3(x, y + 0.55f, kZ0 + s));
            addTube(m, p1, 0.17f, 8, 0.75f, true);
            p2.push_back(glm::vec3(x, y + 0.55f, kZ0 + s));
            p2.push_back(glm::vec3(x, y + 0.72f, kZ0 + s));
            addTube(m, p2, 0.24f, 8, 0.70f, true);
        }
    }
    {
        float s = 16.0f;
        float y = deckYAt(s, 0.0f);
        std::vector<glm::vec3> p1, p2;
        p1.push_back(glm::vec3(0.0f, y - 0.05f, kZ0 + s));
        p1.push_back(glm::vec3(0.0f, y + 0.45f, kZ0 + s));
        addTube(m, p1, 0.34f, 10, 0.80f, true);
        p2.push_back(glm::vec3(0.0f, y + 0.45f, kZ0 + s));
        p2.push_back(glm::vec3(0.0f, y + 0.95f, kZ0 + s));
        addTube(m, p2, 0.22f, 10, 0.80f, true);
    }
    const float vents[2][2] = { { 27.0f, 3.2f }, { 33.0f, -3.0f } };
    for (int k = 0; k < 2; ++k) {
        float s = vents[k][0];
        float x = vents[k][1];
        float y = deckYAt(s, x);
        std::vector<glm::vec3> p1, p2;
        p1.push_back(glm::vec3(x, y - 0.05f, kZ0 + s));
        p1.push_back(glm::vec3(x, y + 0.80f, kZ0 + s));
        p1.push_back(glm::vec3(x, y + 1.35f, kZ0 + s - 0.35f));
        addTube(m, p1, 0.13f, 8, 0.55f, true);
        p2.push_back(glm::vec3(x, y + 1.30f, kZ0 + s - 0.30f));
        p2.push_back(glm::vec3(x, y + 1.44f, kZ0 + s - 0.42f));
        addTube(m, p2, 0.26f, 8, 0.60f, true);
    }
    const float hatches[2] = { 49.0f, 55.5f };
    for (int k = 0; k < 2; ++k) {
        float s = hatches[k];
        float fy = wellFloor(s) + 0.18f;
        float w = std::max(0.3f, halfWidthAt(s, wellFloor(s)) - 0.9f);
        addBox(m, glm::vec3(0.0f, fy, kZ0 + s), glm::vec3(w * 0.75f, 0.22f, 2.6f), 0.0f, 0.70f);
    }
}

// ===========================================================================
// aft cap of the hull (torn break end)
// ===========================================================================
void addAftCap(MeshData& m, const Grid& shell) {
    const int j = shell.cols - 1;
    std::vector<glm::vec3> ring;
    for (int i = shell.rows - 1; i >= 0; --i) {
        glm::vec3 p = shell.P(i, j); p.x = -p.x; ring.push_back(p);
    }
    for (int i = 0; i < shell.rows; ++i) ring.push_back(shell.P(i, j));
    glm::vec3 centre(0.0f);
    for (auto& p : ring) centre += p;
    centre /= (float)ring.size();
    for (size_t i = 0; i < ring.size(); ++i) {
        size_t k = (i + 1) % ring.size();
        Vertex a, b, c;
        a.position = centre;
        b.position = ring[i];
        c.position = ring[k];
        a.normal = b.normal = c.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        a.uv = glm::vec2(0.0f); b.uv = glm::vec2(1.0f, 0.0f); c.uv = glm::vec2(1.0f, 1.0f);
        a.wear = 0.7f; b.wear = 0.9f; c.wear = 0.9f;
        m.addTriangle(a, b, c);
    }
}

} // namespace

// ===========================================================================
MeshData buildBow() {
    MeshData m;
    m.vertices.reserve(260000);
    m.indices.reserve(400000);

    std::vector<float> fcCols = makeColumns(0.35f, 45.0f, 0.30f, 0.055f);
    std::vector<float> aftCols = makeColumns(45.0f, 140.0f, 1.4f, 0.012f);

    Grid shellFc = shellGrid(fcCols, fcTop);
    Grid shellAft = shellGrid(aftCols, wellTop);
    emitGrid(m, shellFc, false, false);
    emitGrid(m, shellFc, false, true);
    emitGrid(m, shellAft, false, false);
    emitGrid(m, shellAft, false, true);

    addStemBar(m);
    addBreakWall(m);

    Grid deckGrid = fcDeckGrid(fcCols);
    emitGrid(m, deckGrid, true, false);
    Grid fcInner = sideWallGrid(fcCols, fcDeck, fcTop, 0.45f);
    emitGrid(m, fcInner, true, false);
    emitGrid(m, fcInner, true, true);
    Grid fcCap = topCapGrid(fcCols, fcTop, 0.06f);
    emitGrid(m, fcCap, true, false);
    emitGrid(m, fcCap, true, true);

    Grid wellFloorG = wellFloorGrid(aftCols);
    emitGrid(m, wellFloorG, true, false);
    Grid wellInner = sideWallGrid(aftCols, wellFloor, wellTop, 0.35f);
    emitGrid(m, wellInner, true, false);
    emitGrid(m, wellInner, true, true);
    Grid wellCap = topCapGrid(aftCols, wellTop, 0.04f);
    emitGrid(m, wellCap, true, false);
    emitGrid(m, wellCap, true, true);

    addSuperstructure(m);
    addDeckFittings(m);
    addAftCap(m, shellAft);

    // outward-winding sanity check: signed volume of the closed-ish pieces
    double vol = 0.0;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const glm::vec3& a = m.vertices[m.indices[i]].position;
        const glm::vec3& b = m.vertices[m.indices[i + 1]].position;
        const glm::vec3& c = m.vertices[m.indices[i + 2]].position;
        vol += (double)glm::dot(a, glm::cross(b, c)) / 6.0;
    }
    logger::info("hull: %zu verts, %zu tris, signed volume %.1f m^3",
                 m.vertices.size(), m.triangles(), vol);
    return m;
}

} // namespace hull
