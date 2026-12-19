#include "scene/hull.hpp"
#include "scene/geo.hpp"
#include "scene/well_layout.hpp"
#include "scene/bow_openings.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace hull {
namespace {

using namespace shape;

// ===========================================================================
// structured grids + emission (smooth normals from the grid)
// ===========================================================================
struct Grid {
    int rows = 0, cols = 0;
    std::vector<glm::vec3> p;
    std::vector<glm::vec2> uv;
    std::vector<float> wear;
    void init(int r, int c) {
        rows = r;
        cols = c;
        p.assign((size_t)r * c, glm::vec3(0.0f));
        uv.assign((size_t)r * c, glm::vec2(0.0f));
        wear.assign((size_t)r * c, 0.0f);
    }
    glm::vec3& P(int i, int j) { return p[(size_t)i * cols + j]; }
    const glm::vec3& P(int i, int j) const { return p[(size_t)i * cols + j]; }
    glm::vec2& UV(int i, int j) { return uv[(size_t)i * cols + j]; }
    float& W(int i, int j) { return wear[(size_t)i * cols + j]; }
};

// Smooth normals by central differences. Convention: grid normal = cross(dRow, dCol).
std::vector<glm::vec3> gridNormals(const Grid& g) {
    std::vector<glm::vec3> n(g.p.size(), glm::vec3(0.0f, 1.0f, 0.0f));
    for (int i = 0; i < g.rows; ++i) {
        const int im = i > 0 ? i - 1 : i, ip = i + 1 < g.rows ? i + 1 : i;
        for (int j = 0; j < g.cols; ++j) {
            const int jm = j > 0 ? j - 1 : j, jp = j + 1 < g.cols ? j + 1 : j;
            const glm::vec3 a = g.P(ip, j) - g.P(im, j);
            const glm::vec3 b = g.P(i, jp) - g.P(i, jm);
            const glm::vec3 nn = glm::cross(a, b);
            const float l = glm::length(nn);
            if (l > 1e-9f) n[(size_t)i * g.cols + j] = nn / l;
        }
    }
    return n;
}

// Emits a grid as quads. `flip` = the surface faces AGAINST the grid normal (winding
// and normals are both reversed). `mirrorX` mirrors the starboard half to port.
// Winding always agrees with the stored normal: the shader relies on gl_FrontFacing.
// `skip(i, j)` leaves a hole where it returns true.
void emitGrid(MeshData& m, const Grid& g, bool flip, bool mirrorX, bool (*skip)(const Grid&, int, int) = nullptr, bool stemBar=false) {
    const std::vector<glm::vec3> n = gridNormals(g);
    const bool reverse = (flip != mirrorX);
    for (int i = 0; i + 1 < g.rows; ++i) {
        for (int j = 0; j + 1 < g.cols; ++j) {
            if (skip && skip(g, i, j)) continue;
            const int id[4] = {i * g.cols + j, (i + 1) * g.cols + j, (i + 1) * g.cols + j + 1, i * g.cols + j + 1};
            Vertex v[4];
            for (int k = 0; k < 4; ++k) {
                const size_t idk = (size_t)id[k];
                glm::vec3 p = g.p[idk];
                glm::vec3 nn = flip ? -n[idk] : n[idk];
                if (mirrorX) {
                    p.x = -p.x;
                    nn.x = -nn.x;
                }
                v[k].position = p;
                v[k].normal = nn;
                v[k].uv = g.uv[idk];
                v[k].wear = clamp01(g.wear[idk]);
            }
            if ((m.kind==surface_kind::kHull || m.kind==surface_kind::kDeck) && v[0].position.z < kZ0+34.0f &&
                bow_openings::trimQuad(m,v,m.kind==surface_kind::kDeck,reverse)) continue;
            if (stemBar && bow_openings::trimStem(m,v,reverse)) continue;
            if (reverse) m.addQuad(v[3], v[2], v[1], v[0]);
            else m.addQuad(v[0], v[1], v[2], v[3]);
        }
    }
}

// ===========================================================================
// wear: 0 = stable dark scale, 1 = actively bleeding orange rust
// ===========================================================================
float baseWear(float s, float y) {
    const float n1 = geo::fbm2(s * 0.33f, y * 0.37f, 3);
    const float n2 = geo::fbm2(s * 0.075f + 7.3f, y * 0.085f + 3.1f, 2);
    return 0.10f + 0.45f * smoothstep(0.40f, 0.80f, n1) + 0.25f * smoothstep(0.50f, 0.85f, n2);
}

std::vector<float> makeColumns(float s0, float s1, float base, float growth) {
    std::vector<float> c;
    float s = s0;
    while (s < s1 - 1e-4f) {
        c.push_back(s);
        s += base + growth * (s - s0);
    }
    c.push_back(s1);
    return c;
}

// ===========================================================================
// shell plating. Columns are distances aft of the (raked) stem, so the first
// column lies exactly on the stem bar at every height.
// ===========================================================================
Grid shellGrid(const std::vector<float>& cols, float (*topAt)(float), int rows) {
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        const float t = cols[(size_t)j];
        for (int i = 0; i < rows; ++i) {
            const float fi = (float)i / (float)(rows - 1);
            float s = t, y = 0.0f;
            for (int it = 0; it < 3; ++it) {
                y = kShellBottomY + fi * (topAt(s) - kShellBottomY);
                s = t + stemS(y);
            }
            float x = halfWidthAt(s, y);
            // Knuckle: a horizontal crease along the forward shell. It is a real break in
            // curvature (the plating changes angle here), so bulge the shell over a narrow
            // height band and let the normals resolve the ridge.
            const float knuckle = 1.0f - smoothstep(18.0f, 30.0f, s);
            if (knuckle > 0.0f) {
                const float band = std::exp(-((y - 9.55f) * (y - 9.55f)) / (2.0f * 0.26f * 0.26f));
                x += 0.10f * band * knuckle;
            }
            g.P(i, j) = glm::vec3(x, y, kZ0 + s);
            float wear = baseWear(s, y);
            wear += 0.35f * smoothstep(0.90f, 1.0f, fi);                 // the sheer strake bleeds
            wear += 0.30f * std::exp(-((s - kHawseS) * (s - kHawseS) + (fcTop(s) - kHawseDrop - y) * (fcTop(s) - kHawseDrop - y)) / 4.0f);
            g.W(i, j) = clamp01(wear);
        }
    }
    for (int j = 0; j < g.cols; ++j) {
        float girth = 0.0f;
        for (int i = 0; i < g.rows; ++i) {
            if (i > 0) girth += glm::length(g.P(i, j) - g.P(i - 1, j));
            g.UV(i, j) = glm::vec2(g.P(i, j).z, girth);
        }
    }
    return g;
}

// ===========================================================================
// decks / gunwale inner face / top cap strips
// ===========================================================================
// Rows are laid out so that two of them run exactly along the sides of the No. 1
// hatch; together with columns at its fore and aft ends the hatch is a clean hole.
Grid fcDeckGrid(const std::vector<float>& cols) {
    const int rows = kDeckRows;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        const float s = cols[(size_t)j];
        const float xe = deckEdgeHalf(s);
        const float inner = std::min(kHatchHalf, 0.6f * xe);
        for (int i = 0; i < rows; ++i) {
            float x;
            if (i <= kDeckInnerRow0) x = lerpf(-xe, -inner, (float)i / (float)kDeckInnerRow0);
            else if (i <= kDeckInnerRow1) x = lerpf(-inner, inner, (float)(i - kDeckInnerRow0) / (float)(kDeckInnerRow1 - kDeckInnerRow0));
            else x = lerpf(inner, xe, (float)(i - kDeckInnerRow1) / (float)(rows - 1 - kDeckInnerRow1));
            g.P(i, j) = glm::vec3(x, deckYAt(s, x), kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, x);
            g.W(i, j) = clamp01(baseWear(s, 30.0f + x) + 0.3f * smoothstep(0.75f, 1.0f, std::abs(x) / xe));
        }
    }
    return g;
}

bool insideHatch(const Grid& g, int i, int j) {
    if (i < kDeckInnerRow0 || i >= kDeckInnerRow1) return false;
    const float s0 = g.P(i, j).z - kZ0, s1 = g.P(i, j + 1).z - kZ0;
    return s0 >= kHatchS0 - 1e-3f && s1 <= kHatchS1 + 1e-3f;
}

Grid sideWallGrid(const std::vector<float>& cols, float (*loAt)(float), float (*hiAt)(float)) {
    const int rows = 4;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        const float s = cols[(size_t)j];
        const float lo = loAt(s), hi = hiAt(s);
        for (int i = 0; i < rows; ++i) {
            const float f = (float)i / (float)(rows - 1);
            const float y = lo + f * (hi - lo);
            const float x = std::max(0.006f, halfWidthAt(s, y) - gunwaleThick(s, hi));
            g.P(i, j) = glm::vec3(x, y, kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, y);
            g.W(i, j) = clamp01(baseWear(s, y) + 0.25f);
        }
    }
    return g;
}

Grid topCapGrid(const std::vector<float>& cols, float (*topAt)(float), float crown) {
    const int rows = 4;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        const float s = cols[(size_t)j];
        const float y = topAt(s);
        const float xo = halfWidthAt(s, y);
        const float xi = std::max(0.004f, xo - gunwaleThick(s, y));
        for (int i = 0; i < rows; ++i) {
            const float f = (float)i / (float)(rows - 1);
            g.P(i, j) = glm::vec3(xi + (xo - xi) * f, y + crown * std::sin(3.14159265f * f), kZ0 + s);
            g.UV(i, j) = glm::vec2(kZ0 + s, f);
            g.W(i, j) = clamp01(0.35f + 0.5f * baseWear(s, y));
        }
    }
    return g;
}

bool insideWellHatch(const Grid& g, int i, int j) {
    // The floor grid has columns and rows exactly on both coamings.
    const auto c=(g.P(i,j)+g.P(i+1,j+1))*.5f;
    const float s=c.z-kZ0;
    for(auto h:well::cargo)
        if(s>h.first() && s<h.last() && std::abs(c.x)<h.halfX)return true;
    return false;
}

Grid wellFloorGrid(std::vector<float> cols) {
    for(auto h:well::cargo) {
        cols.push_back(h.first());
        cols.push_back(h.last());
    }
    std::sort(cols.begin(),cols.end());
    cols.erase(std::unique(cols.begin(),cols.end(),[](float a,float b){return std::abs(a-b)<.0001f;}),cols.end());
    const int rows = 15;
    Grid g;
    g.init(rows, (int)cols.size());
    for (int j = 0; j < (int)cols.size(); ++j) {
        const float s = cols[(size_t)j];
        const float fy = wellFloor(s);
        const float xe = std::max(0.02f, halfWidthAt(s, fy) - 0.16f);
        for (int i = 0; i < rows; ++i) {
            const float half=glm::mix(well::cargo[0].halfX,well::cargo[1].halfX,
                                      smoothstep(well::cargo[0].last(),well::cargo[1].first(),s));
            const int di=i-rows/2,k=std::abs(di);
            const float ax=k<=2?half*k*.5f:glm::mix(half,xe,(k-2)*.2f);
            const float x=di<0?-ax:ax;
            const float u=x/xe;
            g.P(i,j)={x,well::deck(s,x),kZ0+s};
            g.UV(i,j)={kZ0+s,x};
            g.W(i, j) = clamp01(baseWear(s, fy) + 0.25f * smoothstep(0.70f, 1.0f, std::abs(u)));
        }
    }
    return g;
}

// ===========================================================================
// forecastle break bulkhead (vertical plate at s = 45, facing aft over the well deck)
// ===========================================================================
void addBreakWall(MeshData& m) {
    const float s = kForecastleEndS;
    const float z = kZ0 + s;
    const float yb = wellFloor(s) - 0.6f;
    const float yt = fcTop(s);
    const int rows = 27, cols = 10;
    Grid g;
    g.init(rows, cols);
    for (int j = 0; j < cols; ++j) {
        const float f = (float)j / (float)(cols - 1);
        const float y = yb + f * (yt - yb);
        const float w = std::max(0.01f, halfWidthAt(s, y) - 0.02f);
        for (int i = 0; i < rows; ++i) {
            const float u = -1.0f + 2.0f * (float)i / (float)(rows - 1);
            g.P(i, j) = glm::vec3(u * w, y, z);
            g.UV(i, j) = glm::vec2(u * w, y);
            g.W(i, j) = clamp01(baseWear(s + u * w, y) + 0.3f * smoothstep(0.75f, 1.0f, f));
        }
    }
    emitGrid(m, g, false, false);
}

// ===========================================================================
// superstructure: two chamfered lofted blocks aft of s = 60
// ===========================================================================
void addSuperstructure(MeshData& m) {
    auto loftBlock = [&](float s0, float s1, float base0, float base1, float top0, float top1, float inset,
                         float chamfer) {
        const int n = (int)std::max(3.0f, (s1 - s0) / 8.0f);
        std::vector<float> cols;
        for (int k = 0; k <= n; ++k) cols.push_back(s0 + (s1 - s0) * (float)k / (float)n);
        const int loopRows = 8;
        Grid h;
        h.init(loopRows + 1, (int)cols.size());
        for (int j = 0; j < h.cols; ++j) {
            const float s = cols[(size_t)j];
            const float t = (s - s0) / std::max(1e-3f, s1 - s0);
            const float base = base0 + (base1 - base0) * t;
            const float top = top0 + (top1 - top0) * t;
            const float wb = std::max(1.0f, halfWidthAt(s, wellTop(s)) - inset);
            const float wt = std::max(0.8f, wb - chamfer);
            const float hh = top - base;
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
                const int pi = i % loopRows;
                h.P(i, j) = pts[pi];
                h.UV(i, j) = glm::vec2(kZ0 + s, (float)pi * 2.7f);
                h.W(i, j) = clamp01(0.15f + 0.6f * baseWear(s, pts[pi].y));
            }
        }
        emitGrid(m, h, false, false);
        auto capAt = [&](int jcol, bool front) {
            glm::vec3 centre(0.0f);
            for (int i = 0; i < loopRows; ++i) centre += h.P(i, jcol);
            centre /= (float)loopRows;
            const glm::vec3 nrm(0.0f, 0.0f, front ? -1.0f : 1.0f);
            for (int i = 0; i < loopRows; ++i) {
                geo::triFacing(m, geo::vertex(centre, nrm, glm::vec2(0.0f), 0.3f),
                               geo::vertex(h.P(i, jcol), nrm, glm::vec2(1.0f, 0.0f), 0.4f),
                               geo::vertex(h.P((i + 1) % loopRows, jcol), nrm, glm::vec2(1.0f, 1.0f), 0.4f), nrm);
            }
        };
        capAt(0, true);
        capAt(h.cols - 1, false);
    };
    loftBlock(60.0f, 139.8f, wellFloor(60.0f) + 0.06f, wellFloor(140.0f) + 0.06f, 15.20f, 15.55f, 0.55f, 1.9f);
    loftBlock(88.0f, 139.6f, 15.31f, 15.55f, 17.20f, 17.50f, 2.50f, 0.9f);
}

// ===========================================================================
// stem bar: a forged bar of elliptical section swept down the leading edge
// ===========================================================================
void addStemBar(MeshData& m) {
    const int n = 26;
    const int sides = 12;
    const float tEnd = (kStemHeadY - kShellBottomY) / kStemHeight;
    Grid g;
    g.init(sides + 1, n);
    const glm::vec3 tangent = glm::normalize(glm::vec3(0.0f, -kStemHeight, kStemRake));
    const glm::vec3 u = glm::normalize(glm::cross(tangent, glm::vec3(1.0f, 0.0f, 0.0f)));   // fore-aft, in the YZ plane
    const glm::vec3 v = glm::cross(tangent, u);                                             // athwartships
    float arc = 0.0f;
    glm::vec3 previous(0.0f);
    for (int k = 0; k < n; ++k) {
        const float t = -0.004f + (tEnd + 0.004f) * (float)k / (float)(n - 1);
        const glm::vec3 centre(0.0f, stemY(t), stemZ(t) + 0.07f);
        if (k > 0) arc += glm::length(centre - previous);
        previous = centre;
        const float deep = 0.19f, half = 0.085f;
        for (int a = 0; a <= sides; ++a) {
            const float ang = geo::kTwoPi * (float)a / (float)sides;
            g.P(a, k) = centre + std::cos(ang) * u * deep + std::sin(ang) * v * half;
            g.UV(a, k) = glm::vec2(arc, ang * half);
            g.W(a, k) = clamp01(0.30f + 0.5f * baseWear(arc, 3.0f));
        }
    }
    // cross(dRow, dCol) = cross(v, tangent) = u at angle 0: outward.
    emitGrid(m, g, false, false, nullptr, true);
    const glm::vec3 capNormal = -tangent;
    const glm::vec3 centre(0.0f, stemY(-0.004f), stemZ(-0.004f) + 0.07f);
    for (int a = 0; a < sides; ++a) {
        geo::triFacing(m, geo::vertex(centre, capNormal, glm::vec2(0.0f), 0.5f),
                       geo::vertex(g.P(a, 0), capNormal, glm::vec2(1.0f, 0.0f), 0.5f),
                       geo::vertex(g.P(a + 1, 0), capNormal, glm::vec2(1.0f, 1.0f), 0.5f), capNormal);
    }
}

// ===========================================================================
// aft cap of the hull (the torn break, far beyond the reach of the lamps)
// ===========================================================================
void addAftCap(MeshData& m, const Grid& shell) {
    const int j = shell.cols - 1;
    std::vector<glm::vec3> ringPoints;
    for (int i = shell.rows - 1; i >= 0; --i) {
        glm::vec3 p = shell.P(i, j);
        p.x = -p.x;
        ringPoints.push_back(p);
    }
    for (int i = 0; i < shell.rows; ++i) ringPoints.push_back(shell.P(i, j));
    glm::vec3 centre(0.0f);
    for (const glm::vec3& p : ringPoints) centre += p;
    centre /= (float)ringPoints.size();
    const glm::vec3 nrm(0.0f, 0.0f, 1.0f);
    for (size_t i = 0; i < ringPoints.size(); ++i) {
        const size_t k = (i + 1) % ringPoints.size();
        geo::triFacing(m, geo::vertex(centre, nrm, glm::vec2(0.0f), 0.7f),
                       geo::vertex(ringPoints[i], nrm, glm::vec2(1.0f, 0.0f), 0.9f),
                       geo::vertex(ringPoints[k], nrm, glm::vec2(1.0f, 1.0f), 0.9f), nrm);
    }
}

}  // namespace

// ===========================================================================
MeshData buildBow() {
    MeshData m;
    m.vertices.reserve(120000);
    m.indices.reserve(200000);

    const std::vector<float> fcCols = makeColumns(0.0f, kForecastleEndS, 0.19f, 0.011f);
    const std::vector<float> aftCols = makeColumns(kForecastleEndS, kLength, 1.2f, 0.018f);
    const std::vector<float> wellCols = makeColumns(kForecastleEndS, kSuperstructureS0, 0.25f, 0.05f);
    // Deck columns include the exact fore and aft edges of the No. 1 hatch.
    std::vector<float> deckCols;
    for (float s : makeColumns(0.30f, kForecastleEndS, 0.25f, 0.045f)) {
        if (std::abs(s - kHatchS0) < 0.45f || std::abs(s - kHatchS1) < 0.45f) continue;
        deckCols.push_back(s);
    }
    deckCols.push_back(kHatchS0);
    deckCols.push_back(kHatchS1);
    std::sort(deckCols.begin(), deckCols.end());

    // The shader draws strakes, rivets, portholes and rust run-off on everything tagged
    // kHull, silt-covered plating on kDeck and plain corroded steel on the rest.
    m.kind = surface_kind::kHull;
    const Grid shellFc = shellGrid(fcCols, fcTop, 88);
    const Grid shellAft = shellGrid(aftCols, wellTop, 26);
    emitGrid(m, shellFc, false, false);
    emitGrid(m, shellFc, false, true);
    emitGrid(m, shellAft, false, false);
    emitGrid(m, shellAft, false, true);

    m.kind = surface_kind::kSteel;
    m.append(bow_openings::build());
    addStemBar(m);
    addBreakWall(m);

    m.kind = surface_kind::kDeck;
    emitGrid(m, fcDeckGrid(deckCols), true, false, insideHatch);
    m.kind = surface_kind::kSteel;
    const Grid fcInner = sideWallGrid(deckCols, fcDeck, fcTop);
    emitGrid(m, fcInner, true, false);
    emitGrid(m, fcInner, true, true);
    const Grid fcCap = topCapGrid(deckCols, fcTop, 0.03f);
    emitGrid(m, fcCap, true, false);
    emitGrid(m, fcCap, true, true);

    // Well deck: floor, inner bulwark face and the cap of the bulwark top. Only the
    // 34..61 m stretch is open to the sky; aft of that the superstructure walls rise
    // from the same bulwark top (built by scene/superstructure.cpp).
    m.kind = surface_kind::kDeck;
    emitGrid(m, wellFloorGrid(wellCols), true, false, insideWellHatch);
    m.kind = surface_kind::kSteel;
    const Grid wellInner = sideWallGrid(wellCols, wellFloor, wellTop);
    emitGrid(m, wellInner, true, false);
    emitGrid(m, wellInner, true, true);
    const Grid wellCap = topCapGrid(aftCols, wellTop, 0.03f);
    emitGrid(m, wellCap, true, false);
    emitGrid(m, wellCap, true, true);

    // Aft of the break the shell is not capped: scene/wreckbreak.cpp builds the torn
    // cross-section (deck layers, frames, peeled plating) that closes the piece.

    logger::info("hull: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace hull
