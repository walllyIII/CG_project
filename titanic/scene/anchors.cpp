#include "scene/anchors.hpp"
#include "scene/hull.hpp"
#include <vector>
#include <cmath>
#include <algorithm>

// Two anchors stowed in the hawse pipes (port/starboard) + the centre anchor and
// a run of chain on the forecastle deck.
namespace anchors {
namespace {

using namespace hull::shape;

// ---- small helpers --------------------------------------------------------
struct Frame {
    glm::vec3 o{0.0f};
    glm::vec3 x{1.0f, 0.0f, 0.0f};
    glm::vec3 y{0.0f, 1.0f, 0.0f};
    glm::vec3 z{0.0f, 0.0f, 1.0f};
};

glm::vec3 toWorld(const Frame& f, glm::vec3 l) {
    return f.o + f.x * l.x + f.y * l.y + f.z * l.z;
}
glm::vec3 dirWorld(const Frame& f, glm::vec3 l) {
    return f.x * l.x + f.y * l.y + f.z * l.z;
}
Vertex makeV(glm::vec3 p, glm::vec3 n, glm::vec2 uv, float wear) {
    Vertex v;
    v.position = p;
    v.normal = glm::normalize(n);
    v.uv = uv;
    v.wear = wear;
    return v;
}
void addQuadAuto(MeshData& m, Vertex a, Vertex b, Vertex c, Vertex d, glm::vec3 wantN) {
    glm::vec3 gn = glm::cross(b.position - a.position, c.position - a.position);
    if (glm::dot(gn, wantN) < 0.0f) std::swap(b, d);
    m.addQuad(a, b, c, d);
}
void addTriAuto(MeshData& m, Vertex a, Vertex b, Vertex c, glm::vec3 wantN) {
    glm::vec3 gn = glm::cross(b.position - a.position, c.position - a.position);
    if (glm::dot(gn, wantN) < 0.0f) std::swap(b, c);
    m.addTriangle(a, b, c);
}

// Oriented box: half extents in the anchor's local space, rotated by rotZ.
void addBoxLocal(MeshData& m, const Frame& f, glm::vec3 c, glm::vec3 h, float rotZ,
                 float wear) {
    float cs = std::cos(rotZ), sn = std::sin(rotZ);
    glm::vec3 ax(std::cos(rotZ) * h.x, std::sin(rotZ) * h.x, 0.0f);
    glm::vec3 ay(-std::sin(rotZ) * h.y, std::cos(rotZ) * h.y, 0.0f);
    glm::vec3 az(0.0f, 0.0f, h.z);
    (void)cs; (void)sn;
    glm::vec3 nl[3] = { glm::normalize(ax), glm::normalize(ay), glm::normalize(az) };
    auto corner = [&](int sx, int sy, int sz) {
        return c + ax * (float)sx + ay * (float)sy + az * (float)sz;
    };
    auto face = [&](glm::vec3 a, glm::vec3 b, glm::vec3 e, glm::vec3 d, glm::vec3 n) {
        Vertex va = makeV(toWorld(f, a), dirWorld(f, n), glm::vec2(a.x + a.z, a.y), wear);
        Vertex vb = makeV(toWorld(f, b), dirWorld(f, n), glm::vec2(b.x + b.z, b.y), wear);
        Vertex vc = makeV(toWorld(f, e), dirWorld(f, n), glm::vec2(e.x + e.z, e.y), wear);
        Vertex vd = makeV(toWorld(f, d), dirWorld(f, n), glm::vec2(d.x + d.z, d.y), wear);
        addQuadAuto(m, va, vb, vc, vd, dirWorld(f, n));
    };
    face(corner(1, -1, 1), corner(1, -1, -1), corner(1, 1, -1), corner(1, 1, 1), nl[0]);
    face(corner(-1, -1, -1), corner(-1, -1, 1), corner(-1, 1, 1), corner(-1, 1, -1), -nl[0]);
    face(corner(-1, 1, 1), corner(1, 1, 1), corner(1, 1, -1), corner(-1, 1, -1), nl[1]);
    face(corner(-1, -1, -1), corner(1, -1, -1), corner(1, -1, 1), corner(-1, -1, 1), -nl[1]);
    face(corner(-1, -1, 1), corner(-1, 1, 1), corner(1, 1, 1), corner(1, -1, 1), nl[2]);
    face(corner(1, -1, -1), corner(1, 1, -1), corner(-1, 1, -1), corner(-1, -1, -1), -nl[2]);
}

// triangular plate (fluke), thickness 2*thick along local z
void addFluke(MeshData& m, const Frame& f, glm::vec3 a, glm::vec3 b, glm::vec3 c,
              float thick, float wear) {
    glm::vec3 za(0.0f, 0.0f, thick);
    glm::vec3 nplus = dirWorld(f, glm::vec3(0.0f, 0.0f, 1.0f));
    Vertex va = makeV(toWorld(f, a + za), nplus, glm::vec2(0.0f), wear);
    Vertex vb = makeV(toWorld(f, b + za), nplus, glm::vec2(1.0f, 0.0f), wear);
    Vertex vc = makeV(toWorld(f, c + za), nplus, glm::vec2(1.0f, 1.0f), wear);
    addTriAuto(m, va, vb, vc, nplus);
    Vertex va2 = makeV(toWorld(f, a - za), -nplus, glm::vec2(0.0f), wear);
    Vertex vb2 = makeV(toWorld(f, b - za), -nplus, glm::vec2(1.0f, 0.0f), wear);
    Vertex vc2 = makeV(toWorld(f, c - za), -nplus, glm::vec2(1.0f, 1.0f), wear);
    addTriAuto(m, va2, vb2, vc2, -nplus);
    glm::vec3 pts[3] = { a, b, c };
    for (int i = 0; i < 3; ++i) {
        glm::vec3 p0 = pts[i], p1 = pts[(i + 1) % 3];
        glm::vec3 nrm = glm::normalize(glm::cross(p1 - p0, za));
        Vertex q0 = makeV(toWorld(f, p0 + za), dirWorld(f, nrm), glm::vec2(0.0f), wear);
        Vertex q1 = makeV(toWorld(f, p1 + za), dirWorld(f, nrm), glm::vec2(1.0f, 0.0f), wear);
        Vertex q2 = makeV(toWorld(f, p1 - za), dirWorld(f, nrm), glm::vec2(1.0f, 1.0f), wear);
        Vertex q3 = makeV(toWorld(f, p0 - za), dirWorld(f, nrm), glm::vec2(0.0f, 1.0f), wear);
        addQuadAuto(m, q0, q1, q2, q3, dirWorld(f, nrm));
    }
}

// torus ring, major circle in the frame's local XY plane
void addRing(MeshData& m, const Frame& f, float majorR, float minorR, int nMaj, int nMin,
             float wear) {
    std::vector<std::vector<glm::vec3>> rings((size_t)nMaj);
    for (int i = 0; i < nMaj; ++i) {
        float a = 6.2831853f * (float)i / (float)nMaj;
        glm::vec3 c(std::cos(a) * majorR, std::sin(a) * majorR, 0.0f);
        glm::vec3 radial(std::cos(a), std::sin(a), 0.0f);
        rings[(size_t)i].resize((size_t)nMin);
        for (int j = 0; j < nMin; ++j) {
            float b = 6.2831853f * (float)j / (float)nMin;
            rings[(size_t)i][(size_t)j] =
                c + (radial * std::cos(b) + glm::vec3(0.0f, 0.0f, std::sin(b))) * minorR;
        }
    }
    for (int i = 0; i < nMaj; ++i) {
        int i2 = (i + 1) % nMaj;
        float a = 6.2831853f * ((float)i + 0.5f) / (float)nMaj;
        glm::vec3 ringC(std::cos(a) * majorR, std::sin(a) * majorR, 0.0f);
        for (int j = 0; j < nMin; ++j) {
            int j2 = (j + 1) % nMin;
            glm::vec3 p0 = rings[(size_t)i][(size_t)j], p1 = rings[(size_t)i][(size_t)j2];
            glm::vec3 p2 = rings[(size_t)i2][(size_t)j2], p3 = rings[(size_t)i2][(size_t)j];
            glm::vec3 mid = (p0 + p1 + p2 + p3) * 0.25f;
            glm::vec3 wantN = mid - ringC;
            Vertex va = makeV(toWorld(f, p0), dirWorld(f, wantN), glm::vec2((float)i, (float)j), wear);
            Vertex vb = makeV(toWorld(f, p1), dirWorld(f, wantN), glm::vec2((float)i, (float)j2), wear);
            Vertex vc = makeV(toWorld(f, p2), dirWorld(f, wantN), glm::vec2((float)i2, (float)j2), wear);
            Vertex vd = makeV(toWorld(f, p3), dirWorld(f, wantN), glm::vec2((float)i2, (float)j), wear);
            addQuadAuto(m, va, vb, vc, vd, dirWorld(f, wantN));
        }
    }
}

// flat disc (dark hawse pipe mouth)
void addDisc(MeshData& m, const Frame& f, float radius, int sides, float wear) {
    glm::vec3 n = dirWorld(f, glm::vec3(0.0f, 0.0f, 1.0f));
    for (int i = 0; i < sides; ++i) {
        float a0 = 6.2831853f * (float)i / (float)sides;
        float a1 = 6.2831853f * (float)(i + 1) / (float)sides;
        Vertex va = makeV(toWorld(f, glm::vec3(0.0f, 0.0f, 0.0f)), n, glm::vec2(0.0f), wear);
        Vertex vb = makeV(toWorld(f, glm::vec3(std::cos(a0) * radius, std::sin(a0) * radius, 0.0f)),
                          n, glm::vec2(1.0f, 0.0f), wear);
        Vertex vc = makeV(toWorld(f, glm::vec3(std::cos(a1) * radius, std::sin(a1) * radius, 0.0f)),
                          n, glm::vec2(1.0f, 1.0f), wear);
        addTriAuto(m, va, vb, vc, n);
    }
}

// ---- one stock anchor: crown at local origin, shank +Y, thickness +Z -------
void addAnchor(MeshData& m, const Frame& f, float sc, float wear) {
    // crown + shank
    addBoxLocal(m, f, glm::vec3(0.0f, 0.08f * sc, 0.0f), glm::vec3(0.30f, 0.13f, 0.17f) * sc, 0.0f, wear);
    addBoxLocal(m, f, glm::vec3(0.0f, 0.95f * sc, 0.0f), glm::vec3(0.15f, 0.85f, 0.12f) * sc, 0.0f, wear);
    addBoxLocal(m, f, glm::vec3(0.0f, 2.25f * sc, 0.0f), glm::vec3(0.115f, 0.50f, 0.095f) * sc, 0.0f, wear);
    // stock
    addBoxLocal(m, f, glm::vec3(0.0f, 2.42f * sc, 0.0f), glm::vec3(0.78f, 0.075f, 0.085f) * sc, 0.0f, wear);
    addBoxLocal(m, f, glm::vec3(0.80f * sc, 2.42f * sc, 0.0f), glm::vec3(0.085f, 0.105f, 0.105f) * sc, 0.0f, wear);
    addBoxLocal(m, f, glm::vec3(-0.80f * sc, 2.42f * sc, 0.0f), glm::vec3(0.085f, 0.105f, 0.105f) * sc, 0.0f, wear);
    // arms (curving up and out from the crown)
    for (int side = -1; side <= 1; side += 2) {
        glm::vec2 pts[5] = { glm::vec2(0.04f * side, 0.14f), glm::vec2(0.30f * side, 0.20f),
                             glm::vec2(0.54f * side, 0.50f), glm::vec2(0.65f * side, 0.93f),
                             glm::vec2(0.63f * side, 1.32f) };
        for (int i = 0; i < 4; ++i) {
            glm::vec2 d = pts[i + 1] - pts[i];
            float len = glm::length(d);
            float rot = std::atan2(d.y, d.x);
            glm::vec2 mid = (pts[i] + pts[i + 1]) * 0.5f;
            addBoxLocal(m, f, glm::vec3(mid.x * sc, mid.y * sc, 0.0f),
                        glm::vec3(len * 0.55f, 0.105f, 0.14f) * sc, rot, wear);
        }
        // fluke at the arm tip
        glm::vec3 a(0.63f * side * sc, 1.30f * sc, 0.0f);
        glm::vec3 b(0.42f * side * sc, 1.76f * sc, 0.0f);
        glm::vec3 c(0.86f * side * sc, 1.68f * sc, 0.0f);
        if (side < 0) std::swap(b, c);
        addFluke(m, f, a, b, c, 0.10f * sc, wear);
    }
    // shackle ring at the shank top (in the local YZ plane)
    Frame ringF = f;
    ringF.o = toWorld(f, glm::vec3(0.0f, 2.86f * sc, 0.0f));
    ringF.x = f.y;
    ringF.y = f.z;
    ringF.z = f.x;
    addRing(m, ringF, 0.155f * sc, 0.048f * sc, 8, 4, wear);
}

// ---- generic cylinder along an arbitrary axis -----------------------------
void addCylinder(MeshData& m, glm::vec3 a, glm::vec3 b, float radius, int sides, float wear) {
    glm::vec3 axis = b - a;
    float len = glm::length(axis);
    if (len < 1e-4f) return;
    axis /= len;
    glm::vec3 ref = std::abs(glm::dot(axis, glm::vec3(1.0f, 0.0f, 0.0f))) < 0.9f
                        ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 u = glm::normalize(glm::cross(axis, ref));
    glm::vec3 v = glm::cross(axis, u);
    std::vector<glm::vec3> r0((size_t)sides), r1((size_t)sides);
    for (int i = 0; i < sides; ++i) {
        float ang = 6.2831853f * (float)i / (float)sides;
        glm::vec3 d = std::cos(ang) * u + std::sin(ang) * v;
        r0[(size_t)i] = a + d * radius;
        r1[(size_t)i] = b + d * radius;
    }
    for (int i = 0; i < sides; ++i) {
        int j = (i + 1) % sides;
        glm::vec3 p0 = r0[(size_t)i], p1 = r0[(size_t)j], p2 = r1[(size_t)j], p3 = r1[(size_t)i];
        glm::vec3 mid = (p0 + p1 + p2 + p3) * 0.25f;
        glm::vec3 c0 = (a + b) * 0.5f;
        glm::vec3 wantN = mid - c0;
        Vertex va = makeV(p0, wantN, glm::vec2(0.0f, (float)i), wear);
        Vertex vb = makeV(p1, wantN, glm::vec2(0.0f, (float)j), wear);
        Vertex vc = makeV(p2, wantN, glm::vec2(len, (float)j), wear);
        Vertex vd = makeV(p3, wantN, glm::vec2(len, (float)i), wear);
        addQuadAuto(m, va, vb, vc, vd, wantN);
    }
    for (int i = 0; i < sides; ++i) {
        int j = (i + 1) % sides;
        Vertex c = makeV(a, -axis, glm::vec2(0.0f), wear);
        Vertex va = makeV(r0[(size_t)i], -axis, glm::vec2(0.0f), wear);
        Vertex vb = makeV(r0[(size_t)j], -axis, glm::vec2(1.0f, 1.0f), wear);
        addTriAuto(m, c, va, vb, -axis);
        Vertex c2 = makeV(b, axis, glm::vec2(0.0f), wear);
        Vertex va2 = makeV(r1[(size_t)i], axis, glm::vec2(0.0f), wear);
        Vertex vb2 = makeV(r1[(size_t)j], axis, glm::vec2(1.0f, 1.0f), wear);
        addTriAuto(m, c2, va2, vb2, axis);
    }
}

// ---- chain link -----------------------------------------------------------
void addChainLink(MeshData& m, glm::vec3 centre, glm::vec3 dir, glm::vec3 planeNormal,
                  float wear) {
    Frame f;
    f.o = centre;
    f.z = glm::normalize(planeNormal);
    glm::vec3 xAxis = glm::normalize(dir - f.z * glm::dot(dir, f.z));
    f.x = xAxis;
    f.y = glm::cross(f.z, f.x);
    // slightly irregular pentagon link (reads as a chain link at distance)
    const glm::vec2 pts[5] = { glm::vec2(0.25f, 0.0f), glm::vec2(0.07f, 0.14f),
                               glm::vec2(-0.13f, 0.10f), glm::vec2(-0.13f, -0.10f),
                               glm::vec2(0.07f, -0.14f) };
    for (int i = 0; i < 5; ++i) {
        glm::vec2 p0 = pts[i], p1 = pts[(i + 1) % 5];
        glm::vec2 d = p1 - p0;
        float len = glm::length(d);
        float rot = std::atan2(d.y, d.x);
        glm::vec2 mid = (p0 + p1) * 0.5f;
        addBoxLocal(m, f, glm::vec3(mid.x, mid.y, 0.0f),
                    glm::vec3(len * 0.52f + 0.02f, 0.038f, 0.038f), rot, wear);
    }
}

// Build the local frame from the starboard hull surface, then mirror every
// vector for the port side (mirroring a cross product is not the same as the
// cross product of mirrored vectors - that would flip the anchor inside out).
Frame hullFrame(float s, float yMid, float tangentSpacing, float liftSpacing,
                glm::vec3& midOut, bool mirror) {
    glm::vec3 pMid = surfacePoint(s, yMid);
    glm::vec3 pTop = surfacePoint(s, yMid + liftSpacing);
    glm::vec3 pBot = surfacePoint(s, yMid - liftSpacing);
    glm::vec3 pFwd = surfacePoint(s + tangentSpacing, yMid);
    glm::vec3 pAft = surfacePoint(s - tangentSpacing, yMid);
    glm::vec3 Y = glm::normalize(pTop - pBot);
    glm::vec3 T = glm::normalize(pFwd - pAft);
    glm::vec3 Z = glm::normalize(glm::cross(Y, T));   // outward hull normal
    glm::vec3 X = glm::normalize(glm::cross(Y, Z));
    Frame f;
    f.o = pMid;
    f.x = X;
    f.y = Y;
    f.z = Z;
    if (mirror) {
        f.o.x = -f.o.x;
        f.x.x = -f.x.x;
        f.y.x = -f.y.x;
        f.z.x = -f.z.x;
    }
    midOut = f.o;
    return f;
}

// ---- stow the starboard/port bow anchor + hawse pipe ----------------------
void addHawseAnchor(MeshData& m, bool port) {
    const float s = 9.0f;
    glm::vec3 pMid;
    Frame f = hullFrame(s, 7.3f, 1.6f, 1.4f, pMid, port);
    const float sc = 1.30f;
    f.o = pMid - f.y * 1.95f + f.z * 0.55f;   // crown below the hawse, proud of the hull
    addAnchor(m, f, sc, 0.75f);

    // hawse pipe: dark mouth + raised rim near the stem head
    glm::vec3 hMid;
    Frame hf = hullFrame(s, 9.15f, 1.4f, 1.2f, hMid, port);
    hf.o = hMid + hf.z * 0.05f;
    addDisc(m, hf, 0.50f, 12, 1.0f);
    Frame rimF = hf;
    rimF.o = hMid + hf.z * 0.10f;
    addRing(m, rimF, 0.54f, 0.085f, 12, 5, 0.95f);
}

}  // namespace

// ---------------------------------------------------------------------------
MeshData build() {
    MeshData m;
    addHawseAnchor(m, false);
    addHawseAnchor(m, true);

    // centre anchor lying on the forecastle deck (shank pointing aft)
    const float sCrown = 20.0f;
    float deckY = fcDeck(sCrown) + 0.30f;
    Frame f;
    f.o = glm::vec3(0.0f, deckY + 0.16f, kZ0 + sCrown);
    f.x = glm::vec3(1.0f, 0.0f, 0.0f);
    f.y = glm::vec3(0.0f, 0.0f, 1.0f);
    f.z = glm::vec3(0.0f, -1.0f, 0.0f);
    const float sc = 1.15f;
    addAnchor(m, f, sc, 0.8f);

    // chain run aft along the deck, alternating link planes
    const float linkPitch = 0.46f;
    const int linkCount = 22;
    glm::vec3 start = f.o + f.y * (2.95f * sc);
    for (int i = 0; i < linkCount; ++i) {
        float z = start.z + 0.10f + linkPitch * (float)i;
        float s = z - kZ0;
        float y = fcDeck(s) + 0.30f + 0.09f;
        glm::vec3 centre(0.0f, y, z);
        glm::vec3 dir(0.0f, 0.0f, 1.0f);
        glm::vec3 nrm = (i % 2 == 0) ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        addChainLink(m, centre, dir, nrm, 0.9f);
    }

    // ---- two hawse chain runs curving aft over the forecastle deck ----------
    // Very characteristic of the wreck Bow: each bower chain comes up the hawse
    // pipe and runs aft/inboard over the deck toward the windlass.
    for (int side = -1; side <= 1; side += 2) {
        auto deckY = [](float s, float x) {
            float xe = std::max(0.02f, halfWidthAt(s, fcDeck(s)) - 0.18f);
            float u = std::max(-1.0f, std::min(1.0f, x / xe));
            return fcDeck(s) + 0.30f * (1.0f - u * u);
        };
        // sample the run: from the hawse chain pipe aft and inboard to the windlass
        std::vector<glm::vec3> path;
        const int segs = 26;
        for (int i = 0; i <= segs; ++i) {
            float t = (float)i / (float)segs;
            float s = 9.6f + 15.2f * t;
            float x = (float)side * 1.85f * std::pow(1.0f - t, 1.55f);
            path.push_back(glm::vec3(x, deckY(s, x) + 0.10f, kZ0 + s));
        }
        // walk the path at ~1 m link pitch, alternating link planes
        float travelled = 0.0f;
        int linkIdx = 0;
        glm::vec3 prev = path[0];
        for (size_t i = 1; i < path.size(); ++i) {
            glm::vec3 seg = path[i] - prev;
            float segLen = glm::length(seg);
            while (travelled + segLen >= 0.95f) {
                float need = 0.95f - travelled;
                glm::vec3 centre = prev + glm::normalize(seg) * need;
                glm::vec3 dir = glm::normalize(seg);
                glm::vec3 nrm = (linkIdx % 2 == 0)
                                    ? glm::vec3(0.0f, 1.0f, 0.0f)
                                    : glm::normalize(glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)));
                addChainLink(m, centre, dir, nrm, 0.9f);
                ++linkIdx;
                travelled = 0.0f;
                segLen -= need;
                prev = centre;
                seg = path[i] - prev;
                segLen = glm::length(seg);
            }
            travelled += segLen;
            prev = path[i];
        }
    }
    // windlass / chain drum on the forecastle deck where the two runs meet
    {
        float s = 25.2f;
        float y = fcDeck(s) + 0.30f + 0.42f;
        addCylinder(m, glm::vec3(-2.0f, y, kZ0 + s), glm::vec3(2.0f, y, kZ0 + s), 0.40f, 10, 0.8f);
        addBoxLocal(m, Frame{glm::vec3(-1.2f, y - 0.42f, kZ0 + s), glm::vec3(1, 0, 0),
                             glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)},
                    glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.22f, 0.42f, 0.22f), 0.0f, 0.7f);
        addBoxLocal(m, Frame{glm::vec3(1.2f, y - 0.42f, kZ0 + s), glm::vec3(1, 0, 0),
                             glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)},
                    glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.22f, 0.42f, 0.22f), 0.0f, 0.7f);
    }
    return m;
}

}  // namespace anchors
