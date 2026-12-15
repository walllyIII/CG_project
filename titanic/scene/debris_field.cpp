#include "scene/debris_field.hpp"
#include "scene/geo.hpp"
#include "engine/noise.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// W5 debris trail: z = +160 .. +520 (360 m), density decaying with distance, all
// pieces grounded on noise::seabedHeight and half buried in the sediment.
//
// The "depressions" around the big pieces are modelled as raised sediment rims and
// paired drag-mark ridges (mud pushed aside), because the seabed surface itself is
// owned by scene/seabed.cpp and must not be dug into from here.
//
// Budget: <= 150k triangles (actual is printed at build time).
namespace debris_field {
namespace {

using geo::Frame;

constexpr uint32_t kSeed = 0x0DEB715u;
constexpr float kZStart = 160.0f;
constexpr float kZEnd = 520.0f;

float mud(float x, float z) { return noise::seabedHeight(x, z); }

// --- placement helpers -------------------------------------------------------
Frame upright(const glm::vec3& o, float yaw = 0.0f) {
    Frame f;
    f.o = o;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

// Frame whose +Z is an arbitrary axis.
Frame axisFrame(const glm::vec3& centre, const glm::vec3& axis, const glm::vec3& xHint) {
    Frame f;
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

// Trail density: 1.0 just aft of the break, decaying to ~0.2 at z = 520.
float trailDensity(float z) {
    const float t = (z - kZStart) / (kZEnd - kZStart);
    return 0.16f + 0.84f * std::exp(-2.1f * t);
}

float gaussian(geo::Rng& rng) {
    // sum of three uniforms: mean 1.5, std 0.5 -> rescale to ~unit sigma
    return (rng.next() + rng.next() + rng.next() - 1.5f) * 2.0f;
}

// Rejection-sample a point in the trail corridor. Lateral spread widens with
// distance, like a real debris field fanning out from the break.
bool sampleTrail(geo::Rng& rng, float& x, float& z, float spread) {
    z = rng.range(kZStart, kZEnd);
    if (rng.next() > trailDensity(z)) return false;
    const float sigma = spread + 0.052f * (z - kZStart);
    x = gaussian(rng) * sigma;
    return std::abs(x) < 98.0f;
}

// Tries a few times to drop one piece somewhere along the trail.
bool placeOne(geo::Rng& rng, float& x, float& z, float spread) {
    for (int i = 0; i < 40; ++i) {
        if (sampleTrail(rng, x, z, spread)) return true;
    }
    return false;
}

// --- tiny mesh helpers -------------------------------------------------------
void emitGrid(MeshData& m, const std::vector<glm::vec3>& p, int rows, int cols, const std::vector<glm::vec3>& n,
              float wear) {
    for (int i = 0; i + 1 < rows; ++i) {
        for (int j = 0; j + 1 < cols; ++j) {
            const int id[4] = {i * cols + j, (i + 1) * cols + j, (i + 1) * cols + j + 1, i * cols + j + 1};
            Vertex v[4];
            for (int k = 0; k < 4; ++k) {
                v[k].position = p[(size_t)id[k]];
                v[k].normal = n[(size_t)id[k]];
                v[k].uv = glm::vec2((float)j / (float)(cols - 1), (float)i / (float)(rows - 1));
                v[k].wear = wear;
            }
            m.addQuad(v[0], v[1], v[2], v[3]);
        }
    }
}

// A bent, twisted sheet with real thickness (propeller-blade fragments, torn plate).
// The sheet lies in the frame XY plane, sizeX by sizeZ, and is pushed through the
// mud at the low edge so it reads as half buried.
void addSheet(MeshData& m, geo::Rng& rng, const Frame& f, float sizeX, float sizeZ, int rows, int cols,
              float slope, float bend, float twist, float thickness, float wear) {
    std::vector<glm::vec3> top((size_t)rows * (size_t)cols), bottom = top, nrm = top;
    const float phase = rng.range(0.0f, 6.283f);
    for (int i = 0; i < rows; ++i) {
        const float v = (float)i / (float)(rows - 1) - 0.5f;
        for (int j = 0; j < cols; ++j) {
            const float u = (float)j / (float)(cols - 1) - 0.5f;
            float h = slope * u * sizeX;
            h += bend * (u * u + 0.6f * v * v) * sizeX * 0.4f;
            h += twist * std::sin(u * 3.0f + phase) * v * sizeZ * 0.35f;
            const glm::vec3 local(u * sizeX, h, v * sizeZ);
            top[(size_t)i * (size_t)cols + (size_t)j] = f.point(local + glm::vec3(0.0f, 0.5f * thickness, 0.0f));
            bottom[(size_t)i * (size_t)cols + (size_t)j] =
                f.point(local - glm::vec3(0.0f, 0.5f * thickness, 0.0f));
        }
    }
    // normals by central differences of the mid-surface
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < cols; ++j) {
            const int im = std::max(0, i - 1), ip = std::min(rows - 1, i + 1);
            const int jm = std::max(0, j - 1), jp = std::min(cols - 1, j + 1);
            const glm::vec3 du = top[(size_t)i * (size_t)cols + (size_t)jp] - top[(size_t)i * (size_t)cols + (size_t)jm];
            const glm::vec3 dv = top[(size_t)ip * (size_t)cols + (size_t)j] - top[(size_t)im * (size_t)cols + (size_t)j];
            glm::vec3 n = glm::cross(dv, du);
            const float len = glm::length(n);
            nrm[(size_t)i * (size_t)cols + (size_t)j] = len > 1e-8f ? n / len : f.y;
        }
    }
    emitGrid(m, top, rows, cols, nrm, wear);
    std::vector<glm::vec3> nDown = nrm;
    for (glm::vec3& n : nDown) n = -n;
    // bottom skin: reverse rows so the winding agrees with the downward normal
    std::vector<glm::vec3> bottomFlip((size_t)rows * (size_t)cols);
    std::vector<glm::vec3> nFlip((size_t)rows * (size_t)cols);
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < cols; ++j) {
            const int src = (rows - 1 - i) * cols + j;
            bottomFlip[(size_t)i * (size_t)cols + (size_t)j] = bottom[(size_t)src];
            nFlip[(size_t)i * (size_t)cols + (size_t)j] = nDown[(size_t)src];
        }
    }
    emitGrid(m, bottomFlip, rows, cols, nFlip, wear);
    // rim: join the boundary loops
    std::vector<glm::vec3> loopTop, loopBottom, loopN;
    for (int j = 0; j < cols; ++j) {
        loopTop.push_back(top[(size_t)j]);
        loopBottom.push_back(bottom[(size_t)j]);
        loopN.push_back(-f.z);
    }
    for (int i = 1; i < rows; ++i) {
        const int j = cols - 1;
        loopTop.push_back(top[(size_t)i * (size_t)cols + (size_t)j]);
        loopBottom.push_back(bottom[(size_t)i * (size_t)cols + (size_t)j]);
        loopN.push_back(f.x);
    }
    for (int j = cols - 2; j >= 0; --j) {
        const int i = rows - 1;
        loopTop.push_back(top[(size_t)i * (size_t)cols + (size_t)j]);
        loopBottom.push_back(bottom[(size_t)i * (size_t)cols + (size_t)j]);
        loopN.push_back(f.z);
    }
    for (int i = rows - 2; i >= 0; --i) {
        const int j = 0;
        loopTop.push_back(top[(size_t)i * (size_t)cols + (size_t)j]);
        loopBottom.push_back(bottom[(size_t)i * (size_t)cols + (size_t)j]);
        loopN.push_back(-f.x);
    }
    for (size_t k = 0; k < loopTop.size(); ++k) {
        const size_t k1 = (k + 1) % loopTop.size();
        geo::quadFacing(m, geo::vertex(loopTop[k], loopN[k], glm::vec2(0.0f), wear),
                        geo::vertex(loopTop[k1], loopN[k1], glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(loopBottom[k1], loopN[k1], glm::vec2(1.0f, 1.0f), wear),
                        geo::vertex(loopBottom[k], loopN[k], glm::vec2(0.0f, 1.0f), wear),
                        glm::normalize(loopN[k] + loopN[k1]));
    }
}

// --- large hero pieces -------------------------------------------------------

// Single-ended boiler: 4.8 m diameter, 6.1 m long, three furnace doors at the front
// end, reinforcement rings, a domed rear end, a steam dome and cast saddles.
void addBoiler(MeshData& m, float cx, float cz, float yaw, float roll, float sink, uint32_t seed) {
    geo::Rng rng(seed);
    m.kind = surface_kind::kSteel;
    const float radius = 2.40f;
    const float halfLen = 3.05f;
    const float wear = 0.55f + 0.18f * rng.next();
    const float centreY = mud(cx, cz) + radius - sink;

    Frame f;
    f.o = glm::vec3(cx, centreY, cz);
    f.z = glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));      // boiler axis, horizontal
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 side = glm::normalize(glm::cross(up, f.z));
    f.y = glm::normalize(up * std::cos(roll) + side * std::sin(roll));   // rolled a little
    f.x = glm::normalize(glm::cross(f.y, f.z));

    // shell: three slightly barrelled sections so it is not a perfect cylinder
    {
        std::vector<glm::vec3> path;
        std::vector<float> rad;
        const int n = 6;
        for (int i = 0; i <= n; ++i) {
            const float t = (float)i / (float)n;
            path.push_back(f.point(glm::vec3(0.0f, 0.0f, -halfLen + 2.0f * halfLen * t)));
            rad.push_back(radius * (0.985f + 0.015f * std::sin(3.14159f * t)));
        }
        geo::tube(m, path, rad, 24, wear, false, false);
    }

    // domed rear end
    {
        const glm::vec3 rear = f.point(glm::vec3(0.0f, 0.0f, -halfLen));
        const Frame d = geo::frameFromY(rear, -f.z, f.x);
        geo::lathe(m, d,
                   {{radius * 0.99f, 0.0f}, {radius * 0.94f, 0.22f}, {radius * 0.80f, 0.45f},
                    {radius * 0.55f, 0.64f}, {radius * 0.28f, 0.76f}, {0.0f, 0.80f}},
                   24, wear, true);
    }

    // front face: flat plate with three furnace doors
    {
        const glm::vec3 face = f.point(glm::vec3(0.0f, 0.0f, halfLen));
        const glm::vec3 n = f.z;
        for (int a = 0; a < 24; ++a) {
            const float a0 = geo::kTwoPi * (float)a / 24.0f;
            const float a1 = geo::kTwoPi * (float)(a + 1) / 24.0f;
            const glm::vec3 p0 = face + f.x * (std::cos(a0) * radius) + f.y * (std::sin(a0) * radius);
            const glm::vec3 p1 = face + f.x * (std::cos(a1) * radius) + f.y * (std::sin(a1) * radius);
            geo::triFacing(m, geo::vertex(face, n, glm::vec2(0.5f), wear),
                           geo::vertex(p0, n, glm::vec2(0.0f), wear),
                           geo::vertex(p1, n, glm::vec2(1.0f, 0.0f), wear), n);
        }
        // front rim lip
        geo::ring(m, axisFrame(face, f.z, f.x), radius * 1.01f, radius * 1.01f, 0.075f, 24, 4, wear);
        // the three furnace mouths: black fireboxes with cast-iron surrounds, two of the
        // doors long since swung open on their hinges (this is what makes a boiler read)
        for (int door = 0; door < 3; ++door) {
            const float dx = -1.42f + 1.42f * (float)door;
            Frame d = f;
            d.o = face + f.x * dx + f.y * (-0.10f);
            const float dw = 0.50f, dh = 0.42f;      // half extents of the furnace mouth
            // raised cast-iron surround: four bars so the black mouth stays visible
            geo::box(m, d, glm::vec3(0.0f, dh + 0.055f, 0.035f), glm::vec3(dw + 0.11f, 0.055f, 0.055f), wear);
            geo::box(m, d, glm::vec3(0.0f, -dh - 0.055f, 0.035f), glm::vec3(dw + 0.11f, 0.055f, 0.055f), wear);
            geo::box(m, d, glm::vec3(-dw - 0.055f, 0.0f, 0.035f), glm::vec3(0.055f, dh, 0.055f), wear);
            geo::box(m, d, glm::vec3(dw + 0.055f, 0.0f, 0.035f), glm::vec3(0.055f, dh, 0.055f), wear);
            // black firebox mouth, proud of the front plate by a few millimetres
            m.kind = surface_kind::kVoid;
            geo::box(m, d, glm::vec3(0.0f, 0.0f, 0.015f), glm::vec3(dw, dh, 0.010f), 0.0f);
            m.kind = surface_kind::kSteel;
            // the door plate itself: middle one shut, the outer two hanging open
            if (door == 1) {
                geo::box(m, d, glm::vec3(0.0f, 0.0f, 0.075f), glm::vec3(dw - 0.01f, dh - 0.01f, 0.035f),
                         std::min(1.0f, wear + 0.25f));
                geo::cylinder(m, d.point(glm::vec3(-0.10f, -0.16f, 0.12f)), d.point(glm::vec3(-0.10f, 0.16f, 0.12f)),
                              0.024f, 0.024f, 6, std::min(1.0f, wear + 0.3f), false);
            } else {
                const float swing = (door == 0 ? 1.15f : 0.75f);
                Frame dd = d;
                dd.o = d.point(glm::vec3(-dw, 0.0f, 0.02f));      // hinge line on the left edge
                const float c = std::cos(swing), s = std::sin(swing);
                const glm::vec3 xAxis = d.x, zAxis = d.z;
                dd.x = glm::normalize(xAxis * c + zAxis * s);
                dd.z = glm::normalize(zAxis * c - xAxis * s);
                geo::box(m, dd, glm::vec3(dw, 0.0f, 0.0f), glm::vec3(dw, dh, 0.035f),
                         std::min(1.0f, wear + 0.25f));
                // hinge knuckles on the edge and the handle bar on the free edge
                for (int h = -1; h <= 1; h += 2) {
                    geo::cylinder(m, dd.point(glm::vec3(0.0f, 0.20f * (float)h, 0.05f)),
                                  dd.point(glm::vec3(0.0f, 0.26f * (float)h, 0.05f)), 0.035f, 0.035f, 6, wear, true);
                }
                geo::cylinder(m, dd.point(glm::vec3(1.6f * dw, -0.16f, 0.06f)),
                              dd.point(glm::vec3(1.6f * dw, 0.16f, 0.06f)), 0.024f, 0.024f, 6,
                              std::min(1.0f, wear + 0.3f), false);
            }
            // soot streak above the mouth
            geo::box(m, d, glm::vec3(0.0f, dh + 0.20f, 0.0f), glm::vec3(dw * 0.9f, 0.035f, 0.02f), 0.92f);
        }
        // small oval manhole above the doors
        {
            Frame d = f;
            d.o = face + f.y * 1.05f + f.z * -0.02f;
            geo::ring(m, axisFrame(d.o, f.z, f.x), 0.26f, 0.20f, 0.035f, 12, 4, wear);
        }
    }

    // reinforcement rings around the shell
    for (float lz : {-2.30f, -1.15f, 0.0f, 1.15f, 2.30f}) {
        const glm::vec3 c = f.point(glm::vec3(0.0f, 0.0f, lz));
        geo::ring(m, axisFrame(c, f.z, f.y), radius * 1.015f, radius * 1.015f, 0.070f, 24, 4,
                  0.6f + 0.1f * rng.next());
    }

    // steam dome + safety valve pipe on top
    {
        const glm::vec3 top = f.point(glm::vec3(0.0f, radius * 0.97f, -0.55f));
        const Frame t = geo::frameFromY(top, f.y, f.x);
        geo::lathe(m, t, {{0.52f, 0.0f}, {0.52f, 0.12f}, {0.44f, 0.26f}, {0.30f, 0.38f}, {0.0f, 0.44f}}, 14, wear, true);
        std::vector<glm::vec3> pipe = {t.point(glm::vec3(0.0f, 0.34f, 0.0f)), t.point(glm::vec3(0.30f, 0.52f, 0.0f)),
                                       t.point(glm::vec3(0.30f, 0.78f, 0.0f)), t.point(glm::vec3(0.12f, 0.90f, 0.0f))};
        geo::tube(m, pipe, 0.075f, 8, std::min(1.0f, wear + 0.15f), true);
        // small side valve
        geo::cylinder(m, f.point(glm::vec3(0.0f, radius * 0.55f, 1.9f)), f.point(glm::vec3(0.0f, radius * 0.55f, 2.35f)),
                      0.075f, 0.075f, 8, wear, true);
    }

    // cast-iron saddles under the shell, half sunk in the mud
    for (float lz : {-2.05f, 2.05f}) {
        geo::box(m, f, glm::vec3(0.0f, -radius + 0.18f, lz), glm::vec3(1.10f, 0.30f, 0.28f), std::min(1.0f, wear + 0.2f));
    }

    // coal spill from the furnace end
    {
        geo::Rng spill(seed ^ 0x9E3779B9u);
        for (int i = 0; i < 4; ++i) {
            const float a = spill.range(0.0f, 6.283f), d = spill.range(0.8f, 2.6f);
            const glm::vec3 p = f.point(glm::vec3(std::cos(a) * d, -radius + 0.15f, halfLen + spill.range(-1.0f, 1.0f)));
            const float sz = spill.range(0.25f, 0.55f);
            m.kind = surface_kind::kRock;
            geo::blob(m, glm::vec3(p.x, mud(p.x, p.z) + sz * 0.22f, p.z), glm::vec3(sz, sz * 0.32f, sz),
                      0.35f, spill.nextU32(), 3, 6, 0.96f);
            m.kind = surface_kind::kSteel;
        }
    }
}

// Coal: low black heaps (kRock with wear ~1.0 renders as coal) plus loose lumps.
void addCoalHeap(MeshData& m, geo::Rng& rng, float x, float z, float size) {
    m.kind = surface_kind::kRock;
    const float base = mud(x, z);
    geo::blob(m, glm::vec3(x, base + size * 0.16f, z),
              glm::vec3(size, size * 0.30f + 0.04f, size * rng.range(0.7f, 1.0f)),
              0.42f, rng.nextU32(), 3, 7, 0.95f + 0.05f * rng.next());
    const int bits = 2 + (int)(rng.next() * 3.0f);
    for (int i = 0; i < bits; ++i) {
        const float a = rng.range(0.0f, 6.283f), d = rng.range(0.5f, 1.9f) * size;
        const float bx = x + std::cos(a) * d, bz = z + std::sin(a) * d;
        const float s = size * rng.range(0.12f, 0.30f);
        geo::blob(m, glm::vec3(bx, mud(bx, bz) + s * 0.20f, bz), glm::vec3(s, s * 0.40f, s), 0.50f,
                  rng.nextU32(), 3, 6, 0.97f);
    }
    m.kind = surface_kind::kSteel;
}


// --- small china / glassware -------------------------------------------------
void addPlateStack(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;   // pale ceramic
    const int count = 9 + (int)(rng.next() * 8.0f);
    const float lean = rng.range(0.05f, 0.42f);
    const float yaw = rng.range(0.0f, 6.283f);
    const glm::vec3 axis = glm::normalize(glm::vec3(std::sin(lean) * std::cos(yaw), std::cos(lean),
                                                    std::sin(lean) * std::sin(yaw)));
    const glm::vec3 start(x, mud(x, z) - 0.045f, z);
    const Frame f = geo::frameFromY(start, axis, glm::vec3(1.0f, 0.0f, 0.0f));
    float h = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float r = rng.range(0.112f, 0.152f);
        const float th = rng.range(0.012f, 0.018f);
        const glm::vec3 p = f.point(glm::vec3(rng.range(-0.007f, 0.007f), h, rng.range(-0.007f, 0.007f)));
        geo::cylinder(m, p, p + axis * th, r, r, 10, 0.06f + 0.10f * rng.next(), true);
        h += th + rng.range(0.0f, 0.004f);
        // the upper plates have slid / cracked
        if (i > count - 3) {
            const glm::vec3 q = f.point(glm::vec3(rng.range(-0.05f, 0.05f), h, rng.range(-0.05f, 0.05f)));
            geo::cylinder(m, q, q + axis * th, r * 0.9f, r * 0.9f, 9, 0.10f, true);
            h += th + 0.01f;
        }
    }
    m.kind = surface_kind::kSteel;
}

void addBottle(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;   // dark glass
    const bool lying = rng.next() < 0.80f;
    const float h = rng.range(0.27f, 0.34f);
    const float rad = 0.042f;
    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    glm::vec3 start;
    if (lying) {
        const float a = rng.range(0.0f, 6.283f);
        axis = glm::vec3(std::cos(a), 0.0f, std::sin(a));
        start = glm::vec3(x, mud(x, z) + rad * 0.85f, z);
    } else {
        start = glm::vec3(x, mud(x, z) - 0.03f, z);
    }
    const Frame f = geo::frameFromY(start, axis, glm::vec3(0.0f, 1.0f, 0.0f));
    const float scale = h / 0.315f;
    std::vector<glm::vec2> profile = {{0.0f, 0.0f},          {rad, 0.005f},         {rad, 0.185f},
                                      {rad * 0.82f, 0.215f}, {rad * 0.42f, 0.248f}, {rad * 0.32f, 0.255f},
                                      {rad * 0.32f, 0.298f}, {rad * 0.42f, 0.306f}, {rad * 0.42f, 0.315f},
                                      {0.0f, 0.315f}};
    for (glm::vec2& p : profile) p.y *= scale;
    geo::lathe(m, f, profile, 8, rng.range(0.10f, 0.28f), true);
    m.kind = surface_kind::kSteel;
}

void addTeacup(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;
    const bool upright = rng.next() < 0.35f;
    const float tip = rng.range(0.2f, 1.35f);
    glm::vec3 axis = upright ? glm::normalize(glm::vec3(rng.signedUnit() * 0.25f, 1.0f, rng.signedUnit() * 0.25f))
                             : glm::normalize(glm::vec3(std::cos(rng.range(0.0f, 6.283f)) * std::sin(tip), std::cos(tip),
                                                        std::sin(rng.range(0.0f, 6.283f)) * std::sin(tip)));
    const glm::vec3 start(x, mud(x, z) + 0.012f, z);
    const Frame f = geo::frameFromY(start, axis, glm::vec3(1.0f, 0.0f, 0.0f));
    geo::lathe(m, f, {{0.024f, 0.0f}, {0.030f, 0.010f}, {0.040f, 0.048f}, {0.044f, 0.070f}, {0.040f, 0.074f}}, 8,
               0.08f, false);
    // handle (only some survive)
    if (rng.next() < 0.45f) {
        const Frame hf = axisFrame(f.point(glm::vec3(0.042f, 0.040f, 0.0f)), f.y, f.x);
        geo::ring(m, hf, 0.020f, 0.024f, 0.006f, 8, 3, 0.1f);
    }
    m.kind = surface_kind::kSteel;
}

void addPorthole(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kSteel;
    const float tilt = rng.range(0.0f, 0.9f);
    const float yaw = rng.range(0.0f, 6.283f);
    const glm::vec3 up = glm::normalize(glm::vec3(std::sin(tilt) * std::cos(yaw), std::cos(tilt),
                                                  std::sin(tilt) * std::sin(yaw)));
    const Frame f = geo::frameFromY(glm::vec3(x, mud(x, z) + 0.05f, z), up, glm::vec3(1.0f, 0.0f, 0.0f));
    const Frame flat = axisFrame(f.o, up, f.x);   // ring lies in the porthole plane
    geo::ring(m, flat, 0.21f, 0.21f, 0.040f, 14, 5, rng.range(0.2f, 0.4f));
    m.kind = surface_kind::kVoid;
    {
        std::vector<glm::vec2> disc;
        for (int i = 0; i < 14; ++i) {
            const float a = geo::kTwoPi * (float)i / 14.0f;
            disc.push_back(glm::vec2(std::cos(a) * 0.19f, std::sin(a) * 0.19f));
        }
        geo::prism(m, flat, disc, 0.012f, 0.0f);
    }
    m.kind = surface_kind::kSteel;
    // hinge lug and two brass dogs
    geo::box(m, flat, glm::vec3(0.24f, 0.0f, 0.0f), glm::vec3(0.05f, 0.045f, 0.03f), 0.3f);
    for (int k = -1; k <= 1; k += 2) {
        geo::box(m, flat, glm::vec3(std::cos(1.2f) * 0.20f, std::sin(1.2f) * 0.20f * (float)k, 0.0f),
                 glm::vec3(0.035f, 0.03f, 0.05f), 0.3f);
    }
}


// --- ship fittings / furniture ----------------------------------------------
void addDavitAt(MeshData& m, const Frame& f, float wear) {
    geo::box(m, f, glm::vec3(0.0f, 0.09f, 0.0f), glm::vec3(0.36f, 0.09f, 0.52f), wear);
    // quarter-circle arm in the local YZ plane
    std::vector<glm::vec3> path = {f.point(glm::vec3(0.0f, 0.14f, 0.10f)), f.point(glm::vec3(0.0f, 1.45f, 0.22f)),
                                   f.point(glm::vec3(0.0f, 2.85f, 0.28f)), f.point(glm::vec3(0.0f, 4.05f, 0.55f)),
                                   f.point(glm::vec3(0.0f, 4.70f, 1.15f)), f.point(glm::vec3(0.0f, 4.80f, 1.85f))};
    geo::tube(m, path, {0.17f, 0.14f, 0.12f, 0.11f, 0.10f, 0.09f}, 10, wear, true, true);
    // diagonal brace back to the base
    geo::tube(m, {f.point(glm::vec3(0.0f, 0.16f, 0.10f)), f.point(glm::vec3(0.0f, 2.20f, -0.45f)),
                  f.point(glm::vec3(0.0f, 2.75f, 0.20f))}, 0.075f, 8, std::min(1.0f, wear + 0.1f), true);
    // head sheave block and hook fall
    geo::box(m, f, glm::vec3(0.0f, 4.78f, 1.98f), glm::vec3(0.12f, 0.18f, 0.10f), wear);
    geo::ring(m, axisFrame(f.point(glm::vec3(0.0f, 4.78f, 1.98f)), f.x, f.y), 0.11f, 0.11f, 0.03f, 10, 4, wear);
    geo::cylinder(m, f.point(glm::vec3(0.0f, 4.62f, 1.98f)), f.point(glm::vec3(0.0f, 3.10f, 1.98f)), 0.018f, 0.018f, 5,
                  std::min(1.0f, wear + 0.2f), false);
    // winch drum at the foot
    geo::cylinder(m, f.point(glm::vec3(-0.26f, 0.42f, 0.52f)), f.point(glm::vec3(0.26f, 0.42f, 0.52f)), 0.19f, 0.19f,
                  10, wear, true);
    geo::box(m, f, glm::vec3(0.0f, 0.22f, 0.52f), glm::vec3(0.34f, 0.12f, 0.20f), wear);
}

void addDavit(MeshData& m, geo::Rng& rng, float x, float z, int mode) {
    m.kind = surface_kind::kSteel;
    const float yaw = rng.range(0.0f, 6.283f);
    Frame f = upright(glm::vec3(x, mud(x, z), z), yaw);
    if (mode == 0) {
        // still standing, leaning over as the deck it was bolted to gave way
        const float lean = rng.range(0.12f, 0.34f);
        const float la = yaw + 1.5707963f;
        const glm::vec3 tilt(std::cos(la), 0.0f, std::sin(la));
        f.y = glm::normalize(f.y * std::cos(lean) + tilt * std::sin(lean));
        f.x = glm::normalize(glm::cross(f.y, f.z));
        f.z = glm::normalize(glm::cross(f.x, f.y));
        f.o += glm::vec3(0.0f, -0.25f, 0.0f);
    } else {
        // lying on its side: the davit plane is now flat on the mud
        f.y = glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));
        f.z = glm::vec3(-std::sin(yaw), 0.0f, std::cos(yaw));
        f.x = glm::vec3(0.0f, 1.0f, 0.0f);
        f.o = glm::vec3(x, mud(x, z) + 0.32f, z);
    }
    addDavitAt(m, f, 0.55f + 0.2f * rng.next());
}

void addRadiator(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kSteel;
    const float yaw = rng.range(0.0f, 6.283f);
    const bool lying = rng.next() < 0.5f;
    Frame f = upright(glm::vec3(x, mud(x, z), z), yaw);
    if (lying) {
        // on its side: the row of sections lies along the mud
        f.y = glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));
        f.z = glm::vec3(-std::sin(yaw), 0.0f, std::cos(yaw));
        f.x = glm::vec3(0.0f, 1.0f, 0.0f);
        f.o = glm::vec3(x, mud(x, z) + 0.12f, z);
    } else {
        f.o += glm::vec3(0.0f, -0.06f, 0.0f);
    }
    const float wear = 0.5f + 0.2f * rng.next();
    for (int i = 0; i < 12; ++i) {
        const float t = (float)i / 11.0f;
        const glm::vec3 c = f.point(glm::vec3(0.0f, 0.32f, -0.55f + 1.10f * t));
        const Frame cf = geo::frameFromY(c, f.y, f.x);
        geo::box(m, cf, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.075f, 0.28f, 0.022f), wear);
    }
    for (int row = -1; row <= 1; row += 2) {
        geo::cylinder(m, f.point(glm::vec3(0.0f, 0.32f + (float)row * 0.29f, -0.62f)),
                      f.point(glm::vec3(0.0f, 0.32f + (float)row * 0.29f, 0.62f)), 0.055f, 0.055f, 8, wear, true);
    }
    for (int end = -1; end <= 1; end += 2) {
        geo::box(m, f, glm::vec3(0.0f, 0.03f, (float)end * 0.55f), glm::vec3(0.08f, 0.05f, 0.10f), wear);
    }
}

void addTileSlab(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;
    const float yaw = rng.range(0.0f, 6.283f);
    const float slope = rng.range(-0.10f, 0.10f);
    Frame f = upright(glm::vec3(x, mud(x, z) - 0.01f, z), yaw);
    f.y = glm::normalize(f.y + f.x * slope);
    f.x = glm::normalize(glm::cross(f.y, f.z));
    f.z = glm::normalize(glm::cross(f.x, f.y));
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.72f, 0.028f, 0.46f), 0.10f);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 6; ++j) {
            const float u = -0.54f + 0.36f * (float)i;
            const float v = -0.38f + 0.152f * (float)j;
            geo::box(m, f, glm::vec3(u, 0.038f, v), glm::vec3(0.165f, 0.014f, 0.064f), 0.08f);
        }
    }
    m.kind = surface_kind::kSteel;
}

void addBathtub(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;   // white porcelain
    const float yaw = rng.range(0.0f, 6.283f);
    const bool tipped = rng.next() < 0.4f;
    Frame f = upright(glm::vec3(x, mud(x, z) - 0.06f, z), yaw);
    if (tipped) {
        f.y = glm::normalize(glm::vec3(std::cos(yaw), 0.55f, std::sin(yaw)));
        f.z = glm::normalize(glm::cross(f.y, glm::vec3(1.0f, 0.0f, 0.0f)));
        f.x = glm::normalize(glm::cross(f.y, f.z));
        f.o = glm::vec3(x, mud(x, z) + 0.16f, z);
    }
    const int N = 14;
    const float ax = 0.86f, az = 0.40f;
    std::vector<glm::vec3> outerLo, outerHi, innerHi, innerLo;
    for (int i = 0; i < N; ++i) {
        const float a = geo::kTwoPi * (float)i / (float)N;
        const float ca = std::cos(a), sa = std::sin(a);
        // superellipse (power 4) = rounded rectangle tank footprint
        const float rr = std::pow(std::pow(std::abs(ca), 4.0f) + std::pow(std::abs(sa), 4.0f), -0.25f);
        const float px = ca * rr * ax, pz = sa * rr * az;
        const float ix = px * 0.90f, iz = pz * 0.82f;
        outerLo.push_back(f.point(glm::vec3(px, 0.00f, pz)));
        outerHi.push_back(f.point(glm::vec3(px, 0.55f, pz)));
        innerHi.push_back(f.point(glm::vec3(ix, 0.55f, iz)));
        innerLo.push_back(f.point(glm::vec3(ix, 0.14f, iz)));
    }
    const glm::vec3 up = f.dir(glm::vec3(0.0f, 1.0f, 0.0f));
    for (int i = 0; i < N; ++i) {
        const int i1 = (i + 1) % N;
        const glm::vec3 outer = glm::normalize(0.5f * (outerLo[(size_t)i] + outerHi[(size_t)i]) - f.o);
        geo::quadFacing(m, geo::vertex(outerLo[(size_t)i], outer, glm::vec2(0.0f), 0.06f),
                        geo::vertex(outerLo[(size_t)i1], outer, glm::vec2(1.0f, 0.0f), 0.06f),
                        geo::vertex(outerHi[(size_t)i1], outer, glm::vec2(1.0f, 1.0f), 0.06f),
                        geo::vertex(outerHi[(size_t)i], outer, glm::vec2(0.0f, 1.0f), 0.06f), outer);
        // rim
        const glm::vec3 rimN = up;
        geo::quadFacing(m, geo::vertex(outerHi[(size_t)i], rimN, glm::vec2(0.0f), 0.06f),
                        geo::vertex(outerHi[(size_t)i1], rimN, glm::vec2(1.0f, 0.0f), 0.06f),
                        geo::vertex(innerHi[(size_t)i1], rimN, glm::vec2(1.0f, 1.0f), 0.06f),
                        geo::vertex(innerHi[(size_t)i], rimN, glm::vec2(0.0f, 1.0f), 0.06f), rimN);
        // inner wall faces the water it once held
        const glm::vec3 inner = glm::normalize(0.5f * (innerHi[(size_t)i] + innerLo[(size_t)i]) - f.o);
        geo::quadFacing(m, geo::vertex(innerHi[(size_t)i], -inner, glm::vec2(0.0f), 0.05f),
                        geo::vertex(innerHi[(size_t)i1], -inner, glm::vec2(1.0f, 0.0f), 0.05f),
                        geo::vertex(innerLo[(size_t)i1], -inner, glm::vec2(1.0f, 1.0f), 0.05f),
                        geo::vertex(innerLo[(size_t)i], -inner, glm::vec2(0.0f, 1.0f), 0.05f), -inner);
        // floor wedge
        geo::triFacing(m, geo::vertex(f.point(glm::vec3(0.0f, 0.14f, 0.0f)), up, glm::vec2(0.5f), 0.05f),
                       geo::vertex(innerLo[(size_t)i], up, glm::vec2(0.0f), 0.05f),
                       geo::vertex(innerLo[(size_t)i1], up, glm::vec2(1.0f), 0.05f), up);
    }
    m.kind = surface_kind::kSteel;
}

void addSuitcase(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kRock;   // dark leather
    const float yaw = rng.range(0.0f, 6.283f);
    Frame f = upright(glm::vec3(x, mud(x, z) + 0.10f, z), yaw);
    f.y = glm::normalize(f.y + f.x * rng.range(-0.20f, 0.20f));
    f.x = glm::normalize(glm::cross(f.y, f.z));
    f.z = glm::normalize(glm::cross(f.x, f.y));
    const float wear = 0.22f + 0.12f * rng.next();
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.38f, 0.115f, 0.24f), wear);
    for (int k = -1; k <= 1; k += 2) {
        geo::box(m, f, glm::vec3((float)k * 0.16f, 0.0f, 0.0f), glm::vec3(0.022f, 0.125f, 0.245f), wear + 0.1f);
    }
    geo::box(m, f, glm::vec3(0.0f, 0.125f, 0.22f), glm::vec3(0.10f, 0.022f, 0.028f), wear + 0.1f);
    m.kind = surface_kind::kSteel;
}

void addShoe(MeshData& m, geo::Rng& rng, const glm::vec3& pos, float yaw) {
    m.kind = surface_kind::kRock;   // dark leather, organic parts long gone
    Frame f = upright(glm::vec3(pos.x, mud(pos.x, pos.z) + 0.035f, pos.z), yaw);
    std::vector<glm::vec3> path = {f.point(glm::vec3(0.0f, 0.0f, -0.14f)), f.point(glm::vec3(0.0f, 0.012f, -0.05f)),
                                   f.point(glm::vec3(0.0f, 0.020f, 0.06f)), f.point(glm::vec3(0.0f, 0.006f, 0.15f))};
    std::vector<glm::vec2> half = {{0.042f, 0.050f}, {0.058f, 0.070f}, {0.055f, 0.048f}, {0.032f, 0.020f}};
    geo::loft(m, path, half, glm::vec3(1.0f, 0.0f, 0.0f), 8, 0.28f + 0.1f * rng.next(), true, true, 2.5f);
    geo::box(m, f, glm::vec3(0.0f, 0.020f, -0.11f), glm::vec3(0.044f, 0.028f, 0.035f), 0.3f);
    m.kind = surface_kind::kSteel;
}

void addSafe(MeshData& m, float x, float z) {
    m.kind = surface_kind::kSteel;
    // lying door-up in the mud: exactly the kind of thing the salvage list is after
    const float yaw = 0.7f;
    Frame f;
    f.o = glm::vec3(x, mud(x, z) + 0.30f, z);
    f.z = glm::vec3(0.0f, 1.0f, 0.0f);                         // door faces up
    f.y = glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw));
    f.x = glm::normalize(glm::cross(f.y, f.z));
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.38f, 0.30f, 0.42f), 0.32f);
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.43f), glm::vec3(0.31f, 0.25f, 0.03f), 0.30f);
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.46f), glm::vec3(0.35f, 0.29f, 0.015f), 0.40f);
    for (int k = -1; k <= 1; k += 2) {
        geo::cylinder(m, f.point(glm::vec3((float)k * 0.24f, 0.0f, 0.47f)),
                      f.point(glm::vec3((float)k * 0.24f, 0.0f, 0.56f)), 0.035f, 0.035f, 6, 0.3f, true);
    }
    // dial and handle
    geo::ring(m, axisFrame(f.point(glm::vec3(0.08f, 0.04f, 0.47f)), f.z, f.x), 0.09f, 0.09f, 0.012f, 12, 4, 0.2f);
    geo::cylinder(m, f.point(glm::vec3(-0.12f, 0.0f, 0.47f)), f.point(glm::vec3(-0.12f, 0.0f, 0.60f)), 0.022f, 0.022f,
                  6, 0.3f, true);
    // an open lid hinge crack: dark line across the door
    geo::box(m, f, glm::vec3(0.0f, 0.0f, 0.475f), glm::vec3(0.31f, 0.010f, 0.006f), 0.9f);
}

void addShipBell(MeshData& m, float x, float z) {
    m.kind = surface_kind::kSteel;
    const float yaw = 1.9f;
    const glm::vec3 axis = glm::normalize(glm::vec3(std::cos(yaw) * 0.9f, 0.18f, std::sin(yaw) * 0.9f));
    const Frame f = geo::frameFromY(glm::vec3(x, mud(x, z) + 0.22f, z), axis, glm::vec3(0.0f, 1.0f, 0.0f));
    geo::lathe(m, f,
               {{0.0f, 0.0f},   {0.25f, 0.02f}, {0.27f, 0.06f}, {0.24f, 0.20f},
                {0.18f, 0.32f}, {0.12f, 0.38f}, {0.10f, 0.40f}, {0.0f, 0.41f}},
               14, 0.25f, true);
    for (int side = -1; side <= 1; side += 2) {
        geo::cylinder(m, f.point(glm::vec3((float)side * 0.15f, 0.10f, 0.0f)),
                      f.point(glm::vec3((float)side * 0.21f, 0.58f, 0.0f)), 0.035f, 0.030f, 6, 0.3f, true);
    }
    geo::cylinder(m, f.point(glm::vec3(-0.23f, 0.58f, 0.0f)), f.point(glm::vec3(0.23f, 0.58f, 0.0f)), 0.030f, 0.030f,
                  6, 0.3f, true);
    geo::cylinder(m, f.point(glm::vec3(0.0f, 0.36f, 0.0f)), f.point(glm::vec3(0.0f, 0.08f, 0.0f)), 0.020f, 0.020f,
                  5, 0.35f, true);
}

void addPropBlade(MeshData& m, geo::Rng& rng, float x, float z) {
    m.kind = surface_kind::kSteel;
    const float yaw = rng.range(0.0f, 6.283f);
    Frame f = upright(glm::vec3(x, mud(x, z) + 0.22f, z), yaw);
    f.y = glm::normalize(f.y + f.x * rng.range(-0.5f, 0.5f) + f.z * rng.range(-0.4f, 0.4f));
    f.x = glm::normalize(glm::cross(f.y, f.z));
    f.z = glm::normalize(glm::cross(f.x, f.y));
    addSheet(m, rng, f, rng.range(1.5f, 2.3f), rng.range(0.42f, 0.62f), 4, 8, rng.range(0.35f, 0.65f),
             rng.range(0.4f, 0.8f), rng.range(0.8f, 1.6f), 0.10f, 0.5f + 0.2f * rng.next());
    // broken root stub where it tore off the boss
    geo::blob(m, f.point(glm::vec3(0.0f, 0.1f, 0.0f)), glm::vec3(0.22f, 0.18f, 0.26f), 0.35f, rng.nextU32(), 5, 7,
              0.6f);
}

// --- sediment rims + drag marks ---------------------------------------------
// Raised rim of mud pushed up around a large piece: reads as the depression the
// object made without cutting the seabed mesh (which scene/seabed.cpp owns).
void addRimMound(MeshData& m, geo::Rng& rng, float cx, float cz, float rx, float rz, float yaw, float height) {
    m.kind = surface_kind::kSediment;
    const int sectors = 22, rings = 4;
    const int cols = sectors + 1;
    std::vector<glm::vec3> p((size_t)(rings + 1) * (size_t)cols);
    std::vector<glm::vec3> nrm = p;
    const float ca = std::cos(yaw), sa = std::sin(yaw);
    const float phase = rng.range(0.0f, 6.283f);
    for (int r = 0; r <= rings; ++r) {
        const float t = (float)r / (float)rings;
        for (int s = 0; s <= sectors; ++s) {
            const float a = geo::kTwoPi * (float)s / (float)sectors;
            const float lump = 1.0f + 0.16f * std::sin(a * 3.0f + phase) + 0.09f * std::sin(a * 7.0f + 2.0f * phase);
            const float radial = (0.50f + 0.95f * t) * lump;
            const float lx = std::cos(a) * rx * radial;
            const float lz = std::sin(a) * rz * radial;
            const float x = cx + lx * ca - lz * sa;
            const float z = cz + lx * sa + lz * ca;
            float h = -0.035f;
            if (r > 0 && r < rings) {
                h += height * std::pow(std::sin(3.14159f * t), 1.3f) * (0.65f + 0.55f * lump);
            }
            p[(size_t)r * (size_t)cols + (size_t)s] = glm::vec3(x, mud(x, z) + h, z);
        }
    }
    for (int r = 0; r <= rings; ++r) {
        for (int s = 0; s <= sectors; ++s) {
            const int rm = std::max(0, r - 1), rp = std::min(rings, r + 1);
            const int sm = (s - 1 + sectors) % sectors, sp = (s + 1) % sectors;
            const glm::vec3 dr = p[(size_t)rp * (size_t)cols + (size_t)s] - p[(size_t)rm * (size_t)cols + (size_t)s];
            const glm::vec3 ds =
                p[(size_t)r * (size_t)cols + (size_t)sp] - p[(size_t)r * (size_t)cols + (size_t)sm];
            glm::vec3 nn = glm::cross(dr, ds);
            if (nn.y < 0.0f) nn = -nn;
            nrm[(size_t)r * (size_t)cols + (size_t)s] = glm::normalize(nn);
        }
    }
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            const int i0 = r * cols + s, i1 = i0 + 1, i2 = i0 + cols + 1, i3 = i0 + cols;
            const glm::vec3 facing =
                glm::normalize(nrm[(size_t)i0] + nrm[(size_t)i1] + nrm[(size_t)i2] + nrm[(size_t)i3]);
            const float wear = 0.08f;
            geo::quadFacing(m, geo::vertex(p[(size_t)i0], nrm[(size_t)i0], glm::vec2((float)s / sectors, (float)r / rings), wear),
                            geo::vertex(p[(size_t)i1], nrm[(size_t)i1], glm::vec2((float)(s + 1) / sectors, (float)r / rings), wear),
                            geo::vertex(p[(size_t)i2], nrm[(size_t)i2], glm::vec2((float)(s + 1) / sectors, (float)(r + 1) / rings), wear),
                            geo::vertex(p[(size_t)i3], nrm[(size_t)i3], glm::vec2((float)s / sectors, (float)(r + 1) / rings), wear),
                            facing);
        }
    }
    m.kind = surface_kind::kSteel;
}

// Drag mark: two low ridges of pushed-aside mud with the (hidden) groove between.
void addDragMark(MeshData& m, geo::Rng& rng, float x0, float z0, float x1, float z1, float width, float height) {
    m.kind = surface_kind::kSediment;
    const int rows = 9, cols = 5;
    std::vector<glm::vec3> p((size_t)rows * cols), nrm((size_t)rows * cols);
    const glm::vec2 a(x0, z0), b(x1, z1);
    const glm::vec2 d = b - a;
    const float dl = std::max(glm::length(d), 1e-3f);
    const glm::vec2 n(-d.y / dl, d.x / dl);
    const float wobble = rng.range(-2.2f, 2.2f);
    for (int i = 0; i < rows; ++i) {
        const float t = (float)i / (float)(rows - 1);
        const float cx = a.x + d.x * t + n.x * std::sin(3.14159f * t) * wobble;
        const float cz = a.y + d.y * t + n.y * std::sin(3.14159f * t) * wobble;
        const float fade = std::sin(3.14159f * t);
        for (int j = 0; j < cols; ++j) {
            const float u = (float)j / (float)(cols - 1) - 0.5f;
            const float x = cx + n.x * (u * width);
            const float z = cz + n.y * (u * width);
            const float crest = std::exp(-((std::abs(u) - 0.33f) / 0.13f) * ((std::abs(u) - 0.33f) / 0.13f));
            const float h = -0.035f + height * crest * fade;
            p[(size_t)i * (size_t)cols + (size_t)j] = glm::vec3(x, mud(x, z) + h, z);
        }
    }
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < cols; ++j) {
            const int im = std::max(0, i - 1), ip = std::min(rows - 1, i + 1);
            const int jm = std::max(0, j - 1), jp = std::min(cols - 1, j + 1);
            const glm::vec3 dr = p[(size_t)ip * (size_t)cols + (size_t)j] - p[(size_t)im * (size_t)cols + (size_t)j];
            const glm::vec3 ds = p[(size_t)i * (size_t)cols + (size_t)jp] - p[(size_t)i * (size_t)cols + (size_t)jm];
            glm::vec3 nn = glm::cross(dr, ds);
            if (nn.y < 0.0f) nn = -nn;
            nrm[(size_t)i * (size_t)cols + (size_t)j] = glm::normalize(nn);
        }
    }
    for (int i = 0; i + 1 < rows; ++i) {
        for (int j = 0; j + 1 < cols; ++j) {
            const int i0 = i * cols + j, i1 = i0 + 1, i2 = i0 + cols + 1, i3 = i0 + cols;
            const glm::vec3 facing =
                glm::normalize(nrm[(size_t)i0] + nrm[(size_t)i1] + nrm[(size_t)i2] + nrm[(size_t)i3]);
            geo::quadFacing(m, geo::vertex(p[(size_t)i0], nrm[(size_t)i0], glm::vec2(0.0f, (float)i / (rows - 1)), 0.08f),
                            geo::vertex(p[(size_t)i1], nrm[(size_t)i1], glm::vec2(1.0f, (float)i / (rows - 1)), 0.08f),
                            geo::vertex(p[(size_t)i2], nrm[(size_t)i2], glm::vec2(1.0f, (float)(i + 1) / (rows - 1)), 0.08f),
                            geo::vertex(p[(size_t)i3], nrm[(size_t)i3], glm::vec2(0.0f, (float)(i + 1) / (rows - 1)), 0.08f),
                            facing);
        }
    }
    m.kind = surface_kind::kSteel;
}

// --- general fine clutter ----------------------------------------------------
void addClutter(MeshData& m, geo::Rng& rng, int clusters) {
    for (int c = 0; c < clusters; ++c) {
        float x, z;
        if (!placeOne(rng, x, z, 26.0f)) continue;
        const int pieces = 1 + (int)(rng.next() * 4.0f);
        for (int k = 0; k < pieces; ++k) {
            const float a = rng.range(0.0f, 6.283f), d = rng.range(0.2f, 1.8f);
            const float px = x + std::cos(a) * d, pz = z + std::sin(a) * d;
            const int type = (int)(rng.next() * 3.0f);
            m.kind = rng.next() < 0.55f ? surface_kind::kSteel : surface_kind::kRock;
            Frame f = upright(glm::vec3(px, mud(px, pz) + 0.015f, pz), rng.range(0.0f, 6.283f));
            if (type == 0) {
                geo::box(m, f, glm::vec3(0.0f, 0.02f, 0.0f),
                         glm::vec3(rng.range(0.10f, 0.45f), 0.018f, rng.range(0.08f, 0.32f)), 0.55f);
            } else if (type == 1) {
                const float len = rng.range(0.2f, 0.9f);
                geo::cylinder(m, f.point(glm::vec3(-0.5f * len, 0.05f, 0.0f)),
                              f.point(glm::vec3(0.5f * len, 0.05f + rng.range(-0.06f, 0.12f), rng.range(-0.12f, 0.12f))),
                              0.024f, 0.018f, 6, 0.65f, true);
            } else {
                const float s = rng.range(0.05f, 0.18f);
                geo::blob(m, glm::vec3(px, mud(px, pz) + s * 0.28f, pz), glm::vec3(s, s * 0.5f, s), 0.5f,
                          rng.nextU32(), 3, 5, 0.5f);
            }
        }
    }
    m.kind = surface_kind::kSteel;
}

}  // namespace

// ===========================================================================
MeshData build() {
    MeshData m;
    m.vertices.reserve(80000);
    m.indices.reserve(260000);
    geo::Rng rng(kSeed);

    // ---- the five single-ended boilers, in a line down the trail -------------
    struct BoilerPlace {
        float x, z, yaw, roll, sink;
    };
    const BoilerPlace boilers[5] = {
        // #1 faces its three furnace doors back down the trail (towards the bow break)
        {-9.0f, 198.0f, -1.42f, 0.12f, 0.90f},
        {6.0f, 252.0f, 1.72f, -0.18f, 1.25f},
        {-4.0f, 308.0f, -0.55f, 0.22f, 0.80f},
        {10.0f, 372.0f, 2.10f, 0.06f, 1.35f},
        {-7.0f, 446.0f, 0.15f, -0.24f, 1.05f},
    };
    for (int i = 0; i < 5; ++i) {
        addBoiler(m, boilers[i].x, boilers[i].z, boilers[i].yaw, boilers[i].roll, boilers[i].sink,
                  kSeed + 17u * (uint32_t)i);
        addRimMound(m, rng, boilers[i].x, boilers[i].z, 6.1f, 4.6f, boilers[i].yaw, 0.17f);
        const float a = rng.range(0.0f, 6.283f);
        addDragMark(m, rng, boilers[i].x + std::cos(a) * 6.5f, boilers[i].z + std::sin(a) * 6.5f,
                    boilers[i].x + std::cos(a) * 18.0f, boilers[i].z + std::sin(a) * 18.0f, 1.7f, 0.10f);
    }

    // ---- davits: one still standing askew, two lying in the ooze -------------
    struct DavitPlace {
        float x, z;
        int mode;
    };
    const DavitPlace davits[3] = {{-27.0f, 205.0f, 0}, {31.0f, 288.0f, 1}, {-34.0f, 402.0f, 1}};
    for (int i = 0; i < 3; ++i) {
        addDavit(m, rng, davits[i].x, davits[i].z, davits[i].mode);
        addRimMound(m, rng, davits[i].x, davits[i].z, 5.0f, 3.6f, rng.range(0.0f, 6.283f), 0.13f);
        const float a = rng.range(0.0f, 6.283f);
        addDragMark(m, rng, davits[i].x + std::cos(a) * 5.0f, davits[i].z + std::sin(a) * 5.0f,
                    davits[i].x + std::cos(a) * 13.0f, davits[i].z + std::sin(a) * 13.0f, 1.3f, 0.08f);
    }

    // ---- the quiet hero props: bell, safe, propeller-blade fragments ---------
    addShipBell(m, 12.0f, 168.0f);
    addRimMound(m, rng, 12.0f, 168.0f, 1.7f, 1.5f, 0.4f, 0.07f);
    addDragMark(m, rng, 12.0f, 172.0f, 12.0f, 181.0f, 0.9f, 0.06f);
    addSafe(m, 14.0f, 336.0f);
    addRimMound(m, rng, 14.0f, 336.0f, 1.6f, 1.5f, 1.1f, 0.06f);
    {
        const float px[3] = {-16.0f, -11.0f, 3.0f};
        const float pz[3] = {462.0f, 474.0f, 486.0f};
        for (int i = 0; i < 3; ++i) {
            addPropBlade(m, rng, px[i], pz[i]);
            addRimMound(m, rng, px[i], pz[i], 2.6f, 2.0f, rng.range(0.0f, 6.283f), 0.09f);
        }
    }

    // ---- furniture and fittings --------------------------------------------
    struct Spot {
        float x, z;
    };
    const Spot radiators[3] = {{-14.0f, 244.0f}, {22.0f, 330.0f}, {-12.0f, 455.0f}};
    for (const Spot& s : radiators) {
        addRadiator(m, rng, s.x, s.z);
        addRimMound(m, rng, s.x, s.z, 1.4f, 1.2f, rng.range(0.0f, 6.283f), 0.06f);
    }
    const Spot tubs[3] = {{26.0f, 232.0f}, {-30.0f, 364.0f}, {8.0f, 488.0f}};
    for (const Spot& s : tubs) {
        addBathtub(m, rng, s.x, s.z);
        addRimMound(m, rng, s.x, s.z, 2.0f, 1.6f, rng.range(0.0f, 6.283f), 0.08f);
        addDragMark(m, rng, s.x + 2.0f, s.z, s.x + 9.0f, s.z + 1.5f, 0.10f, 0.05f);
    }
    const Spot tiles[5] = {{9.0f, 225.0f}, {-20.0f, 300.0f}, {15.0f, 390.0f}, {-22.0f, 470.0f}, {18.0f, 510.0f}};
    for (const Spot& s : tiles) addTileSlab(m, rng, s.x, s.z);
    for (int i = 0; i < 6; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 24.0f)) addSuitcase(m, rng, x, z);
    }
    // pairs of shoes: placed together, quietly, near the suitcases / bath
    const Spot shoePairs[4] = {{27.4f, 233.6f}, {-28.6f, 366.2f}, {9.0f, 489.4f}, {-6.0f, 258.0f}};
    for (const Spot& s : shoePairs) {
        const float yaw = rng.range(0.0f, 6.283f);
        addShoe(m, rng, glm::vec3(s.x - 0.11f, 0.0f, s.z), yaw + 0.06f);
        addShoe(m, rng, glm::vec3(s.x + 0.11f, 0.0f, s.z + 0.03f), yaw - 0.04f);
    }

    // ---- china and glass ---------------------------------------------------
    for (int i = 0; i < 8; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 22.0f)) addPlateStack(m, rng, x, z);
    }
    // three crate-sized groups of bottles + scattered ones
    const Spot bottleGroups[3] = {{-12.0f, 213.0f}, {19.0f, 296.0f}, {-16.0f, 420.0f}};
    for (const Spot& s : bottleGroups) {
        const int n = 4 + (int)(rng.next() * 4.0f);
        for (int i = 0; i < n; ++i) {
            addBottle(m, rng, s.x + rng.range(-1.3f, 1.3f), s.z + rng.range(-1.3f, 1.3f));
        }
    }
    for (int i = 0; i < 14; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 20.0f)) addBottle(m, rng, x, z);
    }
    for (int i = 0; i < 30; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 20.0f)) addTeacup(m, rng, x, z);
    }
    for (int i = 0; i < 14; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 22.0f)) addPorthole(m, rng, x, z);
    }

    // ---- coal: clusters of small black heaps all along the trail ------------
    for (int c = 0; c < 46; ++c) {
        float x, z;
        if (!placeOne(rng, x, z, 24.0f)) continue;
        const int heaps = 3 + (int)(rng.next() * 6.0f);
        for (int i = 0; i < heaps; ++i) {
            const float a = rng.range(0.0f, 6.283f), d = rng.range(0.5f, 4.5f);
            addCoalHeap(m, rng, x + std::cos(a) * d, z + std::sin(a) * d, rng.range(0.18f, 1.20f));
        }
    }
    for (int i = 0; i < 40; ++i) {
        float x, z;
        if (placeOne(rng, x, z, 26.0f)) addCoalHeap(m, rng, x, z, rng.range(0.15f, 0.9f));
    }

    // ---- fine clutter: the wreck is never tidy ------------------------------
    addClutter(m, rng, 90);

    logger::info("debris field: %zu verts, %zu tris (z %.0f..%.0f)", m.vertices.size(), m.triangles(), kZStart, kZEnd);
    return m;
}

}  // namespace debris_field
