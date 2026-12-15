#include "scene/plates.hpp"
#include "scene/geo.hpp"
#include "engine/noise.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-E (break debris): the large plates that were torn off the hull at the break and
// fell on the sediment astern of the bow piece (z ~ +150..+185).
//
// Each plate is a bent grid with real thickness (top and bottom skins joined by a rim
// all the way round the torn outline), half-buried: the low edge is pushed under the
// mud and the far edge lifts clear, so it reads as a sheet of steel that slammed down
// and sank into the ooze. One of them is left standing on edge at a lean.
//
// Grounding uses noise::seabedHeight (same function as the seabed mesh and the
// collision code), so the plates sit in the mud rather than on it.
// Budget: <= 25k triangles (actual is printed at build time).

namespace plates {
namespace {

using geo::Frame;

constexpr uint32_t kSeed = 0xB1A5E4u;

float mud(float x, float z) { return noise::seabedHeight(x, z); }

struct Sheet {
    int rows = 0, cols = 0;
    std::vector<glm::vec3> p;
    std::vector<glm::vec3> n;
    std::vector<uint8_t> cell;
    int idx(int i, int j) const { return i * cols + j; }
    bool present(int i, int j) const {
        return i >= 0 && j >= 0 && i + 1 < rows && j + 1 < cols &&
               cell[(size_t)i * (size_t)(cols - 1) + (size_t)j];
    }
};

// Bends the local sheet and fills a world-space grid. "slope" tilts the sheet inside
// its own plane (one edge down into the mud), "bend" dishes it, "roll" corrugates it,
// "curl" turns the edges up. "torn" is the chance a boundary cell is missing.
Sheet makeSheet(geo::Rng& rng, const Frame& frame, float sizeX, float sizeZ, int rows, int cols,
                float slope, float bend, float roll, float twist, float curl, float torn) {
    Sheet s;
    s.rows = rows;
    s.cols = cols;
    s.p.assign((size_t)rows * (size_t)cols, glm::vec3(0.0f));
    s.n.assign((size_t)rows * (size_t)cols, glm::vec3(0.0f, 1.0f, 0.0f));
    s.cell.assign((size_t)(rows - 1) * (size_t)(cols - 1), 1);

    const float phase = rng.range(0.0f, 6.283f);
    // battle damage: a hard crease across the sheet plus a few local dents. These are
    // what make the plate read as violently bent steel rather than a smooth shell.
    const float creaseAng = rng.range(0.0f, 3.1416f);
    const float creaseCa = std::cos(creaseAng), creaseSa = std::sin(creaseAng);
    const float creasePos = rng.range(-0.30f, 0.30f);
    const float creaseAmp = rng.range(-0.065f, 0.065f) * sizeX;
    const int dentCount = 4 + (int)rng.range(0.0f, 2.0f);
    std::vector<glm::vec4> dents;
    for (int k = 0; k < dentCount; ++k) {
        dents.push_back(glm::vec4(rng.range(-0.42f, 0.42f), rng.range(-0.42f, 0.42f),
                                  rng.range(-0.032f, 0.032f) * sizeX, rng.range(0.09f, 0.20f)));
    }
    for (int i = 0; i < rows; ++i) {
        const float v = (float)i / (float)(rows - 1) - 0.5f;
        for (int j = 0; j < cols; ++j) {
            const float u = (float)j / (float)(cols - 1) - 0.5f;
            const bool edgeU = (j == 0 || j == cols - 1);
            const bool edgeV = (i == 0 || i == rows - 1);
            const float eu = (edgeU ? rng.signedUnit() * 0.055f : 0.0f);
            const float ev = (edgeV ? rng.signedUnit() * 0.055f : 0.0f);
            const float x = (u + eu) * sizeX;
            const float z = (v + ev) * sizeZ;
            float h = slope * u * sizeX;
            h += bend * (u * u + 0.45f * v * v) * sizeX * 0.55f;
            h += roll * std::sin(u * 2.7f + phase) * sizeZ * 0.085f;
            h += twist * u * v * sizeZ * 0.09f;
            h += curl * std::pow(std::max(0.0f, std::abs(u) - 0.34f) / 0.16f, 2.0f) * sizeX * 0.11f;
            h += creaseAmp * std::abs(u * creaseCa + v * creaseSa - creasePos);   // hard fold line
            for (const glm::vec4& d : dents) {                              // local dents
                const float du = u - d.x, dv = v - d.y;
                h += d.z * std::exp(-(du * du + dv * dv) / (2.0f * d.w * d.w));
            }
            if (edgeU || edgeV) {
                h += rng.signedUnit() * 0.035f;
                h += 0.06f * std::sin(u * 9.0f + v * 7.0f + phase);
            }
            s.p[(size_t)s.idx(i, j)] = frame.point(glm::vec3(x, h, z));
        }
    }
    // Ragged outline: the missing cells are driven by a smooth 1D noise along each edge,
    // so the tear comes off in bites of two or three cells instead of a comb of single
    // quads. Corners get their own noise so they are eaten away more often.
    const float edgeSeedA = rng.range(0.0f, 31.0f);
    const float edgeSeedB = rng.range(0.0f, 31.0f);
    const float biteLevel = 1.0f - 0.95f * torn;
    for (int i = 0; i + 1 < rows; ++i) {
        for (int j = 0; j + 1 < cols; ++j) {
            const bool left = (j == 0), right = (j == cols - 2);
            const bool lower = (i == 0), upper = (i == rows - 2);
            if (!(left || right || lower || upper)) continue;
            float n = 0.0f;
            if (left) n = std::max(n, geo::fbm2(1.7f, (float)i * 0.62f + edgeSeedA, 3));
            if (right) n = std::max(n, geo::fbm2(23.3f, (float)i * 0.62f + edgeSeedA + 7.1f, 3));
            if (lower) n = std::max(n, geo::fbm2((float)j * 0.62f + edgeSeedB, 11.9f, 3));
            if (upper) n = std::max(n, geo::fbm2((float)j * 0.62f + edgeSeedB + 5.3f, 29.1f, 3));
            if (n > biteLevel) s.cell[(size_t)i * (size_t)(cols - 1) + (size_t)j] = 0;
        }
    }
    for (int i = 1; i + 2 < rows; ++i) {
        for (int j = 1; j + 2 < cols; ++j) s.cell[(size_t)i * (size_t)(cols - 1) + (size_t)j] = 1;
    }
    for (int i = 0; i < rows; ++i) {
        const int im = std::max(0, i - 1), ip = std::min(rows - 1, i + 1);
        for (int j = 0; j < cols; ++j) {
            const int jm = std::max(0, j - 1), jp = std::min(cols - 1, j + 1);
            const glm::vec3 dr = s.p[(size_t)s.idx(ip, j)] - s.p[(size_t)s.idx(im, j)];
            const glm::vec3 dc = s.p[(size_t)s.idx(i, jp)] - s.p[(size_t)s.idx(i, jm)];
            const glm::vec3 n = glm::cross(dr, dc);
            const float len = glm::length(n);
            s.n[(size_t)s.idx(i, j)] = len > 1e-9f ? n / len : frame.dir(glm::vec3(0.0f, 1.0f, 0.0f));
        }
    }
    return s;
}

// Sink the sheet so its lowest point sits "buried" metres under the local mud.
void groundSheet(Sheet& s, float buried) {
    float lowest = 1e9f;
    for (size_t k = 0; k < s.p.size(); ++k) {
        const float rel = s.p[k].y - mud(s.p[k].x, s.p[k].z);
        lowest = std::min(lowest, rel);
    }
    const float shift = -buried - lowest;
    for (glm::vec3& q : s.p) q.y += shift;
}

// Emit the sheet with real thickness: top skin, bottom skin and a rim along every free
// edge (outline, holes, torn notches). Rims are what make a plate read as a 10 cm slab
// of steel rather than a paper decal when the lamps get close.
void emitPlate(MeshData& m, const Sheet& s, float thickness, float wear) {
    const float half = 0.5f * thickness;
    m.kind = surface_kind::kSteel;
    auto top = [&](int i, int j) { return s.p[(size_t)s.idx(i, j)] + s.n[(size_t)s.idx(i, j)] * half; };
    auto bot = [&](int i, int j) { return s.p[(size_t)s.idx(i, j)] - s.n[(size_t)s.idx(i, j)] * half; };
    auto nAt = [&](int i, int j) { return s.n[(size_t)s.idx(i, j)]; };
    auto addQuad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                       const glm::vec3& facing, float w) {
        geo::quadFacing(m, geo::vertex(a, facing, glm::vec2(a.x, a.z), w),
                        geo::vertex(b, facing, glm::vec2(b.x, b.z), w),
                        geo::vertex(c, facing, glm::vec2(c.x, c.z), w),
                        geo::vertex(d, facing, glm::vec2(d.x, d.z), w), facing);
    };
    for (int i = 0; i + 1 < s.rows; ++i) {
        for (int j = 0; j + 1 < s.cols; ++j) {
            if (!s.present(i, j)) continue;
            const glm::vec3 n0 = glm::normalize(nAt(i, j) + nAt(i, j + 1) + nAt(i + 1, j) + nAt(i + 1, j + 1));
            addQuad(top(i, j), top(i, j + 1), top(i + 1, j + 1), top(i + 1, j), n0, wear);
            addQuad(bot(i, j), bot(i + 1, j), bot(i + 1, j + 1), bot(i, j + 1), -n0, wear);
            if (!s.present(i - 1, j)) {
                addQuad(top(i, j + 1), top(i, j), bot(i, j + 1), bot(i, j),
                        glm::normalize(glm::cross(n0, top(i, j) - top(i, j + 1))), wear);
            }
            if (!s.present(i + 1, j)) {
                addQuad(top(i + 1, j), top(i + 1, j + 1), bot(i + 1, j), bot(i + 1, j + 1),
                        glm::normalize(glm::cross(n0, top(i + 1, j + 1) - top(i + 1, j))), wear);
            }
            if (!s.present(i, j - 1)) {
                addQuad(top(i, j), top(i + 1, j), bot(i, j), bot(i + 1, j),
                        glm::normalize(glm::cross(n0, top(i + 1, j) - top(i, j))), wear);
            }
            if (!s.present(i, j + 1)) {
                addQuad(top(i + 1, j + 1), top(i, j + 1), bot(i + 1, j + 1), bot(i, j + 1),
                        glm::normalize(glm::cross(n0, top(i, j + 1) - top(i + 1, j + 1))), wear);
            }
        }
    }
}

// Frames / stiffeners still riveted to the plate: T-bars lying along the upper skin.
void addStiffeners(MeshData& m, const Sheet& s, float thickness) {
    m.kind = surface_kind::kSteel;
    const int ribRows[3] = {s.rows / 4, s.rows / 2, (3 * s.rows) / 4};
    for (int i : ribRows) {
        const int ci = std::max(0, std::min(s.rows - 2, i));
        for (int j = 0; j + 1 < s.cols; ++j) {
            if (!s.present(ci, j)) continue;
            const glm::vec3 a = s.p[(size_t)s.idx(ci, j)];
            const glm::vec3 b = s.p[(size_t)s.idx(ci, j + 1)];
            glm::vec3 dir = b - a;
            const float len = glm::length(dir);
            if (len < 1e-4f) continue;
            dir /= len;
            const glm::vec3 n = glm::normalize(s.n[(size_t)s.idx(ci, j)] + s.n[(size_t)s.idx(ci, j + 1)]);
            Frame f;
            f.o = 0.5f * (a + b) + n * (thickness * 0.5f + 0.045f);
            f.x = dir;
            f.y = n;
            f.z = glm::cross(f.x, f.y);
            geo::box(m, f, glm::vec3(0.0f), glm::vec3(len * 0.5f, 0.05f, 0.018f), 0.9f);
            geo::box(m, f, glm::vec3(0.0f, 0.10f, 0.0f), glm::vec3(len * 0.5f, 0.018f, 0.065f), 0.9f);
        }
    }
}

// A strip of plating peeled up along a free edge: a small curled sheet welded to the rim.
void addPeeledLip(MeshData& m, geo::Rng& rng, const Sheet& s, float thickness) {
    const bool topRow = rng.next() < 0.5f;
    const int i = topRow ? s.rows - 1 : 0;
    const int ci = topRow ? s.rows - 2 : 0;
    std::vector<std::vector<glm::vec3>> pts(2);
    std::vector<glm::vec3> base, tip;
    for (int j = 1; j + 1 < s.cols; ++j) {
        if (!s.present(ci, j)) continue;
        const glm::vec3 p = s.p[(size_t)s.idx(i, j)];
        const glm::vec3 n = s.n[(size_t)s.idx(ci, j)];
        base.push_back(p + n * (thickness * 0.5f));
        const float peel = rng.range(0.25f, 0.75f);
        tip.push_back(p + n * (thickness * 0.5f) + glm::normalize(n + glm::vec3(0.0f, 0.35f, 0.0f)) * peel);
    }
    if (base.size() < 2) return;
    m.kind = surface_kind::kSteel;
    for (size_t j = 0; j + 1 < base.size(); ++j) {
        const glm::vec3 a = base[j], b = base[j + 1], c = tip[j + 1], d = tip[j];
        const glm::vec3 facing = glm::normalize(glm::cross(b - a, d - a));
        geo::quadFacing(m, geo::vertex(a, facing, glm::vec2(a.x, a.z), 0.9f),
                        geo::vertex(b, facing, glm::vec2(b.x, b.z), 0.9f),
                        geo::vertex(c, facing, glm::vec2(c.x, c.z), 0.9f),
                        geo::vertex(d, facing, glm::vec2(d.x, d.z), 0.9f), facing);
    }
}

// ---------------------------------------------------------------------------
// the three big plates
// ---------------------------------------------------------------------------
struct BigPlate {
    float x, z;          // world position (y comes from grounding)
    float yawDeg;        // long-axis heading
    float tiltDeg;       // how far the plane normal leans off vertical (lying plates)
    float tiltDirDeg;    // direction the plane leans toward
    float sizeX, sizeZ;  // long / short dimension, metres
    float thickness;     // 0.08 .. 0.20 m
    float slope, bend, roll, twist, curl;   // shaping
    float buried;        // how deep the lowest edge sits in the mud
    bool standing;       // stand it on edge
    float leanDeg;       // lean of the standing plate
    bool ribs;
};

void addBigPlate(MeshData& m, geo::Rng& rng, const BigPlate& def) {
    const glm::vec3 along(std::cos(def.yawDeg * kDegToRad), 0.0f, std::sin(def.yawDeg * kDegToRad));
    const glm::vec3 tiltDir(std::cos(def.tiltDirDeg * kDegToRad), 0.0f,
                            std::sin(def.tiltDirDeg * kDegToRad));
    glm::vec3 normal;
    if (def.standing) {
        normal = glm::normalize(tiltDir * std::cos(def.leanDeg * kDegToRad) +
                                glm::vec3(0.0f, 1.0f, 0.0f) * std::sin(def.leanDeg * kDegToRad));
    } else {
        normal = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) * std::cos(def.tiltDeg * kDegToRad) +
                                tiltDir * std::sin(def.tiltDeg * kDegToRad));
    }
    Frame frame = geo::frameFromY(glm::vec3(def.x, 0.0f, def.z), normal, along);
    const int rows = def.standing ? 14 : 15;
    const int cols = def.standing ? 9 : 20;
    Sheet s = makeSheet(rng, frame, def.sizeX, def.sizeZ, rows, cols, def.slope, def.bend, def.roll,
                        def.twist, def.curl, 0.16f);
    groundSheet(s, def.buried);
    emitPlate(m, s, def.thickness, 0.9f);
    if (def.ribs) addStiffeners(m, s, def.thickness);
    addPeeledLip(m, rng, s, def.thickness);
}

// Smaller scraps and fragments scattered around the big plates.
void addScraps(MeshData& m, geo::Rng& rng, int count) {
    for (int k = 0; k < count; ++k) {
        const bool nearBreak = rng.next() < 0.35f;
        const float z = nearBreak ? rng.range(146.5f, 156.0f) : rng.range(150.0f, 193.0f);
        const float x = nearBreak ? rng.range(-14.0f, 22.0f) : rng.range(-30.0f, 30.0f);
        // keep clear of the hull: the bow piece is 28 m wide and ends at z ~ +145
        if (z < 150.0f && std::abs(x) < 15.0f) continue;
        const float sizeX = rng.range(0.4f, 2.6f);
        const float sizeZ = rng.range(0.35f, 1.9f);
        const float yaw = rng.range(0.0f, 360.0f);
        const glm::vec3 along(std::cos(yaw * kDegToRad), 0.0f, std::sin(yaw * kDegToRad));
        const bool onEdge = rng.next() < 0.30f;
        const float dir = rng.range(0.0f, 360.0f);
        const glm::vec3 tiltDir(std::cos(dir * kDegToRad), 0.0f, std::sin(dir * kDegToRad));
        glm::vec3 normal;
        if (onEdge) {
            const float lean = rng.range(62.0f, 88.0f);
            normal = glm::normalize(tiltDir * std::sin(lean * kDegToRad) +
                                    glm::vec3(0.0f, 1.0f, 0.0f) * std::cos(lean * kDegToRad));
        } else {
            const float tilt = rng.range(3.0f, 22.0f);
            normal = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) * std::cos(tilt * kDegToRad) +
                                    tiltDir * std::sin(tilt * kDegToRad));
        }
        Frame frame = geo::frameFromY(glm::vec3(x, 0.0f, z), normal, along);
        Sheet s = makeSheet(rng, frame, sizeX, sizeZ, 5, 6, rng.range(-0.10f, 0.10f),
                            rng.range(0.2f, 0.9f), rng.range(0.3f, 1.2f), rng.signedUnit() * 0.5f,
                            rng.range(0.2f, 1.0f), rng.range(0.18f, 0.34f));
        groundSheet(s, onEdge ? rng.range(0.25f, 0.7f) : rng.range(0.05f, 0.3f));
        emitPlate(m, s, rng.range(0.05f, 0.13f), 0.85f);
    }
}

}  // namespace

MeshData build() {
    MeshData m;
    m.vertices.reserve(42000);
    m.indices.reserve(120000);
    geo::Rng rng(kSeed);

    // Plate 1: torn from the starboard shell, lying tilted with its inboard edge dug
    // into the mud - the first big piece the lamps find when following the hull aft.
    BigPlate p1;
    p1.x = 17.5f;
    p1.z = 155.0f;
    p1.yawDeg = 18.0f;
    p1.tiltDeg = 13.0f;
    p1.tiltDirDeg = 160.0f;
    p1.sizeX = 13.5f;
    p1.sizeZ = 8.5f;
    p1.thickness = 0.14f;
    p1.slope = -0.10f;
    p1.bend = 0.55f;
    p1.roll = 0.55f;
    p1.twist = 0.5f;
    p1.curl = 0.8f;
    p1.buried = 0.30f;
    p1.standing = false;
    p1.leanDeg = 0.0f;
    p1.ribs = true;
    addBigPlate(m, rng, p1);

    // Plate 2: the largest, port side, heavily rolled and more than half swallowed.
    BigPlate p2;
    p2.x = -15.0f;
    p2.z = 167.0f;
    p2.yawDeg = -38.0f;
    p2.tiltDeg = 17.0f;
    p2.tiltDirDeg = 20.0f;
    p2.sizeX = 15.0f;
    p2.sizeZ = 9.5f;
    p2.thickness = 0.17f;
    p2.slope = 0.12f;
    p2.bend = 0.90f;
    p2.roll = 0.85f;
    p2.twist = -0.6f;
    p2.curl = 1.0f;
    p2.buried = 0.45f;
    p2.standing = false;
    p2.leanDeg = 0.0f;
    p2.ribs = true;
    addBigPlate(m, rng, p2);

    // Plate 3: standing on edge at a lean, its torn top edge curling over.
    BigPlate p3;
    p3.x = 7.0f;
    p3.z = 175.0f;
    p3.yawDeg = 82.0f;
    p3.tiltDeg = 0.0f;
    p3.tiltDirDeg = 250.0f;
    p3.sizeX = 9.5f;
    p3.sizeZ = 7.5f;
    p3.thickness = 0.16f;
    p3.slope = 0.20f;
    p3.bend = 0.55f;
    p3.roll = 0.55f;
    p3.twist = 0.4f;
    p3.curl = 1.0f;
    p3.buried = 0.95f;
    p3.standing = true;
    p3.leanDeg = 24.0f;
    p3.ribs = true;
    addBigPlate(m, rng, p3);

    // Plate 4: a medium sheet leaning against the standing one, one corner in the mud.
    BigPlate p4;
    p4.x = 10.5f;
    p4.z = 173.5f;
    p4.yawDeg = 8.0f;
    p4.tiltDeg = 38.0f;
    p4.tiltDirDeg = 300.0f;
    p4.sizeX = 6.0f;
    p4.sizeZ = 4.5f;
    p4.thickness = 0.11f;
    p4.slope = 0.16f;
    p4.bend = 0.70f;
    p4.roll = 0.70f;
    p4.twist = 0.5f;
    p4.curl = 0.9f;
    p4.buried = 0.35f;
    p4.standing = false;
    p4.leanDeg = 0.0f;
    p4.ribs = true;
    addBigPlate(m, rng, p4);

    // Two long torn strakes lying flat: bands of shell plating peeled off in one piece.
    for (int k = 0; k < 2; ++k) {
        BigPlate strip;
        strip.x = (k == 0) ? 21.0f : -22.0f;
        strip.z = (k == 0) ? 163.0f : 151.5f;
        strip.yawDeg = (k == 0) ? 62.0f : -24.0f;
        strip.tiltDeg = (k == 0) ? 8.0f : 6.0f;
        strip.tiltDirDeg = (k == 0) ? 40.0f : 210.0f;
        strip.sizeX = (k == 0) ? 11.5f : 9.0f;
        strip.sizeZ = 2.2f;
        strip.thickness = 0.10f;
        strip.slope = 0.05f;
        strip.bend = 0.35f;
        strip.roll = 0.30f;
        strip.twist = 0.35f;
        strip.curl = 0.9f;
        strip.buried = 0.22f;
        strip.standing = false;
        strip.leanDeg = 0.0f;
        strip.ribs = false;
        addBigPlate(m, rng, strip);
    }

    // Foreground pieces right at the foot of the break (z 149-152): when the camera sits
    // astern of the break and looks forward, the near seabed wedge is the only ground in
    // frame, so the debris has to start there to read in the shot.
    BigPlate p5;
    p5.x = 4.0f;
    p5.z = 149.5f;
    p5.yawDeg = -22.0f;
    p5.tiltDeg = 9.0f;
    p5.tiltDirDeg = 300.0f;
    p5.sizeX = 5.5f;
    p5.sizeZ = 3.8f;
    p5.thickness = 0.12f;
    p5.slope = 0.09f;
    p5.bend = 0.60f;
    p5.roll = 0.55f;
    p5.twist = 0.45f;
    p5.curl = 0.8f;
    p5.buried = 0.24f;
    p5.standing = false;
    p5.leanDeg = 0.0f;
    p5.ribs = true;
    addBigPlate(m, rng, p5);

    BigPlate p6;
    p6.x = -3.0f;
    p6.z = 151.5f;
    p6.yawDeg = 64.0f;
    p6.tiltDeg = 12.0f;
    p6.tiltDirDeg = 120.0f;
    p6.sizeX = 3.4f;
    p6.sizeZ = 2.4f;
    p6.thickness = 0.10f;
    p6.slope = -0.08f;
    p6.bend = 0.55f;
    p6.roll = 0.60f;
    p6.twist = -0.4f;
    p6.curl = 0.9f;
    p6.buried = 0.20f;
    p6.standing = false;
    p6.leanDeg = 0.0f;
    p6.ribs = false;
    addBigPlate(m, rng, p6);

    // A plate left leaning up out of the mud right in front of the break. When the camera
    // looks forward from astern, the near seabed is below the frame - but this sheet
    // stands up into it, so the break shot gets a foreground piece of steel.
    BigPlate p7;
    p7.x = -2.0f;
    p7.z = 150.5f;
    p7.yawDeg = 98.0f;
    p7.tiltDeg = 0.0f;
    p7.tiltDirDeg = 256.0f;
    p7.sizeX = 6.5f;
    p7.sizeZ = 5.5f;
    p7.thickness = 0.15f;
    p7.slope = 0.14f;
    p7.bend = 0.60f;
    p7.roll = 0.60f;
    p7.twist = 0.45f;
    p7.curl = 1.0f;
    p7.buried = 0.75f;
    p7.standing = true;
    p7.leanDeg = 38.0f;
    p7.ribs = true;
    addBigPlate(m, rng, p7);

    addScraps(m, rng, 26);

    logger::info("plates: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace plates
