#include "scene/deckgear.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-B/C weather-deck machinery of the bow piece, baked in world space:
//   * well deck: No. 2 / No. 3 cargo hatches blown open (coamings, dark trunks, the
//     No. 3 coaming bent and torn, hatch covers fallen on the deck)
//   * two cargo-derrick pairs: eight-metre kingposts, one boom still raised on its
//     rigging, one snapped and lying diagonally over the deck, two gone (wire ends
//     left dangling), winches at the feet and slack wires trailing everywhere
//   * the foremast: stepped at s ~ 39.6, fallen aft, resting on the hatch coamings
//     with its crow's nest still clinging to it near the outer end
//   * well-deck bulwark freeing ports
// The forecastle gear (vents, windlass, capstans, cables...) lives in fittings.cpp,
// anchors.cpp and forecastle.cpp.
namespace deckgear {
namespace {

using namespace hull::shape;

// ---------------------------------------------------------------------------
// deck helpers
// ---------------------------------------------------------------------------
float wellCamber(float s, float x) {
    const float half = std::max(0.05f, halfWidthAt(s, wellFloor(s)) - 0.16f);
    const float u = clamp01(std::abs(x) / half);
    return 0.18f * (1.0f - u * u);
}
float wellDeckY(float s, float x) { return wellFloor(s) + wellCamber(s, x); }
glm::vec3 onWell(float s, float x, float lift = 0.0f) {
    return glm::vec3(x, wellDeckY(s, x) + lift, kZ0 + s);
}
// Athwartship position of the inner face of the well-deck bulwark (same surface the
// hull's sideWallGrid builds), positive to starboard.
float bulwarkFaceX(float s, float y) {
    return std::max(0.006f, halfWidthAt(s, y) - gunwaleThick(s, wellTop(s)));
}

geo::Frame upright(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}
// Frame whose XY plane is horizontal (ring major circle lies flat).
geo::Frame flatFrame(const glm::vec3& origin) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(1.0f, 0.0f, 0.0f);
    f.y = glm::vec3(0.0f, 0.0f, -1.0f);
    f.z = glm::vec3(0.0f, 1.0f, 0.0f);
    return f;
}
// Plate lying in a plane with yaw and tilt from horizontal.
geo::Frame plateFrame(const glm::vec3& centre, float yawDeg, float tiltDeg) {
    const float yaw = yawDeg * kDegToRad;
    const float tilt = tiltDeg * kDegToRad;
    geo::Frame f;
    f.o = centre;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    const glm::vec3 aft(std::sin(yaw), 0.0f, std::cos(yaw));
    f.y = glm::normalize(glm::vec3(0.0f, std::cos(tilt), 0.0f) + aft * std::sin(tilt));
    f.z = glm::cross(f.x, f.y);
    return f;
}

void discFacing(MeshData& m, const glm::vec3& centre, const glm::vec3& normal, float radius, int sides, float wear) {
    const glm::vec3 hint = std::abs(normal.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 u = glm::normalize(glm::cross(hint, normal));
    const glm::vec3 v = glm::cross(normal, u);
    for (int i = 0; i < sides; ++i) {
        const float a0 = geo::kTwoPi * (float)i / (float)sides;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)sides;
        geo::triFacing(m, geo::vertex(centre, normal, glm::vec2(0.5f), wear),
                       geo::vertex(centre + (u * std::cos(a0) + v * std::sin(a0)) * radius, normal, glm::vec2(0, 0), wear),
                       geo::vertex(centre + (u * std::cos(a1) + v * std::sin(a1)) * radius, normal, glm::vec2(1, 0), wear),
                       normal);
    }
}

// Slack wire with catenary sag between two points.
void addWire(MeshData& m, const glm::vec3& a, const glm::vec3& b, float sag, float radius, float wear = 0.5f,
             int sides = 5) {
    const glm::vec3 delta = b - a;
    const float hlen = glm::length(glm::vec2(delta.x, delta.z));
    const glm::vec3 sway = hlen > 1e-3f ? glm::normalize(glm::vec3(-delta.z / hlen, 0.0f, delta.x / hlen))
                                        : glm::vec3(1.0f, 0.0f, 0.0f);
    std::vector<glm::vec3> path;
    const int n = 8;
    const float phase = geo::hash1(a.x * 3.7f + a.z * 1.3f) * geo::kTwoPi;
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)n;
        glm::vec3 p = glm::mix(a, b, t);
        p.y -= sag * 4.0f * t * (1.0f - t);
        p += sway * (std::sin(t * 5.1f + phase) * 0.035f);
        path.push_back(p);
    }
    geo::tube(m, path, std::vector<float>(path.size(), radius), sides, wear, false, false);
}

// Coiled mooring/halyard wire lying on the deck.
void addCoil(MeshData& m, const glm::vec3& centre, float scale, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    for (int k = 0; k < 3; ++k) {
        const float r = (0.55f - 0.16f * (float)k) * scale;
        geo::Frame f = flatFrame(centre + glm::vec3(rng.range(-0.05f, 0.05f), 0.035f * (float)k, rng.range(-0.05f, 0.05f)));
        geo::ring(m, f, r, r * (0.82f + 0.1f * rng.next()), 0.022f, 14, 4, wear);
    }
}

// Two rails with rungs, from foot to top (works leaning or lying flat).
void addLadder(MeshData& m, const glm::vec3& foot, const glm::vec3& top, float width, int rungCount, float wear) {
    const glm::vec3 axis = top - foot;
    const float len = glm::length(axis);
    if (len < 0.2f) return;
    const glm::vec3 along = axis / len;
    glm::vec3 side = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), along);
    side = glm::length(side) > 1e-3f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 a = foot + side * (0.5f * width * (float)s);
        const glm::vec3 b = top + side * (0.5f * width * (float)s);
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 4; ++i) {
            const float t = (float)i / 4.0f;
            glm::vec3 p = glm::mix(a, b, t);
            p += side * (0.05f * std::sin(t * 3.1f));       // the rails are a little out of true
            path.push_back(p);
        }
        geo::tube(m, path, 0.032f, 5, wear, true);
    }
    for (int i = 1; i <= rungCount; ++i) {
        const float t = (float)i / (float)(rungCount + 1);
        const glm::vec3 c = foot + axis * t;
        geo::tube(m, {c - side * (0.5f * width), c + side * (0.5f * width)}, 0.021f, 5, wear, true);
    }
}

// Ragged open end of a snapped tube (a handful of torn petals).
void addJaggedEnd(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, const glm::vec3& radialHint, float radius,
                  int teeth, float length, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    glm::vec3 u = radialHint - axis * glm::dot(radialHint, axis);
    u = glm::length(u) > 1e-3f ? glm::normalize(u) : glm::normalize(glm::cross(axis, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 v = glm::cross(axis, u);
    for (int i = 0; i < teeth; ++i) {
        const float a0 = geo::kTwoPi * (float)i / (float)teeth;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)teeth;
        const glm::vec3 p0 = centre + (u * std::cos(a0) + v * std::sin(a0)) * radius;
        const glm::vec3 p1 = centre + (u * std::cos(a1) + v * std::sin(a1)) * radius;
        const glm::vec3 n = glm::normalize(axis * 2.0f + (p0 + p1 - 2.0f * centre) * 0.4f);
        const glm::vec3 tip = centre + axis * (length * rng.range(0.5f, 1.0f)) +
                              (u * std::cos((a0 + a1) * 0.5f) + v * std::sin((a0 + a1) * 0.5f)) * radius * 1.6f;
        geo::triFacing(m, geo::vertex(p0, n, glm::vec2(0.0f), wear), geo::vertex(p1, n, glm::vec2(1.0f, 0.0f), wear),
                       geo::vertex(tip, n, glm::vec2(0.5f, 1.0f), wear), n);
    }
}

// ---------------------------------------------------------------------------
// cargo hatch: coaming + dark trunk + (optionally) a bent/torn side
// ---------------------------------------------------------------------------
void addCoamingSide(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& out, float height,
                    int segments, float warpMid, float leanMid, int skipSegment, bool ribs, float wear) {
    const float th = 0.055f;
    std::vector<glm::vec3> bot((size_t)segments + 1), top((size_t)segments + 1), botIn((size_t)segments + 1),
        topIn((size_t)segments + 1);
    for (int i = 0; i <= segments; ++i) {
        const float t = (float)i / (float)segments;
        glm::vec3 p = glm::mix(a, b, t);
        const float s = p.z - kZ0;
        const float deck = wellDeckY(s, p.x);
        const float bump = std::sin(kPi * t);
        bot[(size_t)i] = glm::vec3(p.x, deck - 0.10f, p.z);
        top[(size_t)i] = glm::vec3(p.x, deck + height + warpMid * bump, p.z) + out * (leanMid * bump);
        botIn[(size_t)i] = bot[(size_t)i] - out * th;
        topIn[(size_t)i] = top[(size_t)i] - out * th;
    }
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 topNormal = glm::normalize(up * 2.0f + out * 0.25f);
    for (int i = 0; i < segments; ++i) {
        if (i == skipSegment) continue;
        const size_t i0 = (size_t)i, i1 = (size_t)i + 1;
        const glm::vec2 uvA(0.0f, (float)i), uvB(1.0f, (float)i), uvC(1.0f, (float)i + 1.0f), uvD(0.0f, (float)i + 1.0f);
        // outer face
        geo::quadFacing(m, geo::vertex(bot[i0], out, uvA, wear), geo::vertex(bot[i1], out, uvB, wear),
                        geo::vertex(top[i1], out, uvC, wear), geo::vertex(top[i0], out, uvD, wear), out);
        // inner face
        geo::quadFacing(m, geo::vertex(botIn[i0], -out, uvA, wear), geo::vertex(botIn[i1], -out, uvB, wear),
                        geo::vertex(topIn[i1], -out, uvC, wear), geo::vertex(topIn[i0], -out, uvD, wear), -out);
        // top flange
        geo::quadFacing(m, geo::vertex(top[i0], topNormal, uvA, wear), geo::vertex(top[i1], topNormal, uvB, wear),
                        geo::vertex(topIn[i1], topNormal, uvC, wear), geo::vertex(topIn[i0], topNormal, uvD, wear),
                        topNormal);
    }
    // vertical stiffener ribs on the outside of the long sides
    if (ribs) {
        for (int r = 1; r <= 3; ++r) {
            const float t = (float)r / 4.0f;
            glm::vec3 p = glm::mix(a, b, t);
            const float s = p.z - kZ0;
            const float deck = wellDeckY(s, p.x);
            geo::Frame f;
            f.o = glm::vec3(p.x, deck - 0.10f, p.z);
            f.x = glm::normalize(glm::cross(out, up));
            f.y = up;
            f.z = glm::cross(f.x, f.y);
            geo::box(m, f, glm::vec3(0.0f, (height + 0.10f) * 0.5f, -0.05f),
                     glm::vec3(0.045f, (height + 0.10f) * 0.5f, 0.045f), wear);
        }
    }
}

// Real hole under the coaming: hull.cpp cuts the well-deck plating inside the coaming
// footprint, so the shaft drops a full 1.45 m into the dark hold.
void addHatchTrunk(MeshData& m, float sC, float halfX, float halfS, float height, bool withLadder, float wear) {
    const float th = 0.055f;
    const float ix = std::max(0.2f, halfX - th), is = std::max(0.2f, halfS - th);
    const float z0 = kZ0 + sC - is, z1 = kZ0 + sC + is;
    const float xL = -ix, xR = ix;
    const float yDeck = wellDeckY(sC, 0.0f);
    const float yBot = yDeck - 1.45f;
    const float yMid = yDeck + height - 0.32f;      // coaming plate ends, the hold starts

    auto wall = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& inward) {
        const float yTopA = wellDeckY(a.z - kZ0, a.x) + height;
        const float yTopB = wellDeckY(b.z - kZ0, b.x) + height;
        m.kind = surface_kind::kSteel;
        geo::quadFacing(m, geo::vertex(glm::vec3(a.x, yMid, a.z), inward, glm::vec2(0.0f), wear),
                        geo::vertex(glm::vec3(b.x, yMid, b.z), inward, glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(glm::vec3(b.x, yTopB, b.z), inward, glm::vec2(1.0f, 1.0f), wear),
                        geo::vertex(glm::vec3(a.x, yTopA, a.z), inward, glm::vec2(0.0f, 1.0f), wear), inward);
        m.kind = surface_kind::kVoid;
        geo::quadFacing(m, geo::vertex(glm::vec3(a.x, yBot, a.z), inward, glm::vec2(0.0f), 0.2f),
                        geo::vertex(glm::vec3(b.x, yBot, b.z), inward, glm::vec2(1.0f, 0.0f), 0.2f),
                        geo::vertex(glm::vec3(b.x, yMid, b.z), inward, glm::vec2(1.0f, 1.0f), 0.2f),
                        geo::vertex(glm::vec3(a.x, yMid, a.z), inward, glm::vec2(0.0f, 1.0f), 0.2f), inward);
    };
    wall(glm::vec3(xL, 0.0f, z0), glm::vec3(xR, 0.0f, z0), glm::vec3(0.0f, 0.0f, 1.0f));
    wall(glm::vec3(xR, 0.0f, z1), glm::vec3(xR, 0.0f, z0), glm::vec3(-1.0f, 0.0f, 0.0f));
    wall(glm::vec3(xR, 0.0f, z1), glm::vec3(xL, 0.0f, z1), glm::vec3(0.0f, 0.0f, -1.0f));
    wall(glm::vec3(xL, 0.0f, z0), glm::vec3(xL, 0.0f, z1), glm::vec3(1.0f, 0.0f, 0.0f));

    // black floor of the hold
    m.kind = surface_kind::kVoid;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    geo::quadFacing(m, geo::vertex(glm::vec3(xL, yBot, z0), up, glm::vec2(0.0f), 0.2f),
                    geo::vertex(glm::vec3(xR, yBot, z0), up, glm::vec2(1.0f, 0.0f), 0.2f),
                    geo::vertex(glm::vec3(xR, yBot, z1), up, glm::vec2(1.0f, 1.0f), 0.2f),
                    geo::vertex(glm::vec3(xL, yBot, z1), up, glm::vec2(0.0f, 1.0f), 0.2f), up);
    m.kind = surface_kind::kSteel;
    if (withLadder) {
        addLadder(m, glm::vec3(xR - 0.28f, yBot + 0.05f, kZ0 + sC - 0.9f),
                  glm::vec3(xR - 0.28f, yDeck + height + 0.35f, kZ0 + sC - 0.9f), 0.42f, 6, wear + 0.1f);
    }
}

// The hull cut is a few decimetres wider than the coaming (it drops whole grid quads);
// a silted landing plate around each coaming covers the ragged edge.
void addHatchFlange(MeshData& m, float sC, float halfX, float halfS, float width, float wear) {
    const float z0 = kZ0 + sC - halfS, z1 = kZ0 + sC + halfS;
    m.kind = surface_kind::kSteel;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto put = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3) {
        auto lift = [&](glm::vec3 p) {
            p.y = wellDeckY(p.z - kZ0, p.x) + 0.012f;
            return geo::vertex(p, up, glm::vec2(p.x, p.z), wear);
        };
        geo::quadFacing(m, lift(p0), lift(p1), lift(p2), lift(p3), up);
    };
    put(glm::vec3(-halfX, 0.0f, z0), glm::vec3(halfX, 0.0f, z0), glm::vec3(halfX + width, 0.0f, z0 - width),
        glm::vec3(-halfX - width, 0.0f, z0 - width));
    put(glm::vec3(halfX, 0.0f, z1), glm::vec3(-halfX, 0.0f, z1), glm::vec3(-halfX - width, 0.0f, z1 + width),
        glm::vec3(halfX + width, 0.0f, z1 + width));
    put(glm::vec3(halfX, 0.0f, z0), glm::vec3(halfX, 0.0f, z1), glm::vec3(halfX + width, 0.0f, z1 + width),
        glm::vec3(halfX + width, 0.0f, z0 - width));
    put(glm::vec3(-halfX, 0.0f, z1), glm::vec3(-halfX, 0.0f, z0), glm::vec3(-halfX - width, 0.0f, z0 - width),
        glm::vec3(-halfX - width, 0.0f, z1 + width));
    m.kind = surface_kind::kSteel;
}
void addCargoHatch(MeshData& m, float sC, float halfX, float halfS, float height, bool bent, float wear,
                   uint32_t seed) {
    const float z0 = kZ0 + sC - halfS, z1 = kZ0 + sC + halfS;
    const glm::vec3 A(-halfX, 0.0f, z0), B(halfX, 0.0f, z0), C(halfX, 0.0f, z1), D(-halfX, 0.0f, z1);
    const glm::vec3 outF(0.0f, 0.0f, -1.0f), outS(1.0f, 0.0f, 0.0f), outA(0.0f, 0.0f, 1.0f), outP(-1.0f, 0.0f, 0.0f);
    if (!bent) {
        addCoamingSide(m, A, B, outF, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, B, C, outS, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, C, D, outA, height, 6, 0.03f, 0.0f, -1, true, wear);
        addCoamingSide(m, D, A, outP, height, 6, 0.02f, 0.02f, -1, true, wear);
    } else {
        addCoamingSide(m, A, B, outF, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, B, C, outS, height, 6, 0.0f, 0.0f, -1, false, wear);
        addCoamingSide(m, C, D, outA, height, 6, -0.04f, 0.26f, 2, true, wear);
        addCoamingSide(m, D, A, outP, height, 6, -0.20f, -0.16f, -1, true, wear);
        // torn flap of the aft coaming, peeled outward where a segment let go
        const float t0 = 2.0f / 6.0f, t1 = 3.0f / 6.0f;
        glm::vec3 a = glm::mix(C, D, t0), b = glm::mix(C, D, t1);
        a.y = wellDeckY(a.z - kZ0, a.x) + height - 0.04f;
        b.y = wellDeckY(b.z - kZ0, b.x) + height - 0.04f;
        const glm::vec3 n = glm::normalize(glm::vec3(0.0f, 0.55f, 0.84f));
        const glm::vec3 am = glm::mix(a, b, 0.5f) + outA * 0.32f + glm::vec3(0.0f, 0.20f, 0.0f);
        geo::quadFacing(m, geo::vertex(a, n, glm::vec2(0.0f), wear), geo::vertex(b, n, glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(am + (b - a) * 0.5f + outA * 0.55f + glm::vec3(0.0f, 0.42f, 0.0f), n,
                                    glm::vec2(0.6f, 1.0f), wear),
                        geo::vertex(am, n, glm::vec2(0.3f, 0.6f), wear), n);
        geo::quadFacing(m, geo::vertex(am, n, glm::vec2(0.3f, 0.6f), wear),
                        geo::vertex(am + (b - a) * 0.5f + outA * 0.55f + glm::vec3(0.0f, 0.42f, 0.0f), n,
                                    glm::vec2(0.6f, 1.0f), wear),
                        geo::vertex(b, n, glm::vec2(1.0f, 0.0f), wear),
                        geo::vertex(a, n, glm::vec2(0.0f), wear), n);
    }
    addHatchFlange(m, sC, halfX, halfS, 0.62f, wear + 0.05f);
    // No. 2 hatch (s 48.9) is the entrance to the W3 forward cargo hold: it stays open all
    // the way down instead of getting the 1.45 m black trunk. No. 3 keeps the trunk.
    if (sC > 50.0f) addHatchTrunk(m, sC, halfX, halfS, height, !bent, wear);

    // corner posts
    const glm::vec3 corners[4] = {A, B, C, D};
    for (const glm::vec3& c : corners) {
        const float deck = wellDeckY(c.z - kZ0, c.x);
        geo::Frame f = upright(glm::vec3(c.x, deck - 0.12f, c.z));
        geo::box(m, f, glm::vec3(0.0f, (height + 0.26f) * 0.5f, 0.0f),
                 glm::vec3(0.10f, (height + 0.26f) * 0.5f, 0.10f), wear + 0.1f);
    }
    (void)seed;
}

void addCoverPlate(MeshData& m, const glm::vec3& centre, float yawDeg, float tiltDeg, float halfX, float halfZ,
                   float wear, bool bentCorner) {
    geo::Frame f = plateFrame(centre, yawDeg, tiltDeg);
    const float th = 0.08f;
    m.kind = surface_kind::kSteel;
    geo::box(m, f, glm::vec3(0.0f), glm::vec3(halfX, th, halfZ), wear);
    m.kind = surface_kind::kDeck;                 // silt has settled on the upper face only
    geo::box(m, f, glm::vec3(0.0f, th + 0.012f, 0.0f), glm::vec3(halfX * 0.965f, 0.012f, halfZ * 0.965f), wear);
    m.kind = surface_kind::kSteel;
    for (int i = -1; i <= 1; ++i) {
        geo::box(m, f, glm::vec3((float)i * halfX * 0.60f, th + 0.05f, 0.0f), glm::vec3(0.05f, 0.055f, halfZ * 0.95f),
                 wear + 0.15f);
    }
    for (int i = -1; i <= 1; i += 2) {
        geo::box(m, f, glm::vec3((float)i * halfX * 0.85f, th + 0.03f, halfZ * 0.80f), glm::vec3(0.06f, 0.08f, 0.06f),
                 wear);
    }
    if (bentCorner) {
        const glm::vec3 c = f.point(glm::vec3(halfX * 0.92f, 0.05f, halfZ * 0.85f));
        geo::Frame f2 = plateFrame(c, yawDeg + 22.0f, tiltDeg + 26.0f);
        geo::box(m, f2, glm::vec3(0.35f, 0.0f, 0.0f), glm::vec3(0.42f, 0.035f, 0.30f), wear + 0.2f);
    }
}

// ---------------------------------------------------------------------------
// derricks
// ---------------------------------------------------------------------------
void addKingpost(MeshData& m, float s, float x, float height, uint32_t seed, float wear) {
    geo::Rng rng(seed);
    const glm::vec3 base = onWell(s, x, -0.05f);
    const geo::Frame f = upright(base, rng.range(-0.7f, 0.7f));
    geo::lathe(m, f, {{0.52f, 0.0f}, {0.52f, 0.10f}, {0.38f, 0.16f}, {0.36f, 0.52f}, {0.30f, 0.58f}}, 14, wear, false);

    const float leanX = rng.range(-0.10f, 0.10f), leanZ = rng.range(-0.09f, 0.09f);
    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int nodes = 7;
    for (int i = 0; i <= nodes; ++i) {
        const float t = (float)i / (float)nodes;
        glm::vec3 p = base + glm::vec3(0.0f, 0.42f + (height - 0.42f) * t, 0.0f);
        p += f.x * (leanX * t * t) + f.z * (leanZ * t * t);
        path.push_back(p);
        radius.push_back(0.285f - 0.140f * t);
    }
    geo::tube(m, path, radius, 12, wear, true, true);
    const glm::vec3 top = path.back();
    const glm::vec3 axis = glm::normalize(top - path[(size_t)nodes - 1]);
    // head casting
    geo::lathe(m, geo::frameFromY(top - axis * 0.05f, axis, f.x), {{0.20f, 0.0f}, {0.23f, 0.05f}, {0.13f, 0.10f}, {0.0f, 0.11f}},
               10, wear, true);
    // collars
    for (int k = 0; k < 3; ++k) {
        const float t = 0.16f + 0.28f * (float)k;
        const glm::vec3 p = base + glm::vec3(0.0f, 0.42f + (height - 0.42f) * t, 0.0f) + f.x * (leanX * t * t) +
                            f.z * (leanZ * t * t);
        const glm::vec3 a = glm::normalize((path.back() - path[0]));
        geo::Frame rf = geo::frameFromY(p, a, f.x);
        geo::ring(m, rf, radius[(size_t)std::min(nodes, (int)(t * (float)nodes))] + 0.02f,
                  radius[(size_t)std::min(nodes, (int)(t * (float)nodes))] + 0.02f, 0.035f, 12, 4, wear);
    }
    // sheave block at the masthead
    geo::Frame sf;
    sf.o = top + f.y * 0.16f;
    sf.x = f.x;
    sf.y = f.y;
    sf.z = f.z;
    geo::box(m, sf, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.14f, 0.12f, 0.09f), wear);
    geo::Frame rf = sf;
    rf.o = top + f.y * 0.16f;
    geo::ring(m, rf, 0.15f, 0.15f, 0.035f, 12, 4, wear);

    // standing rigging: two stays down to the deck, one guy to the bulwark
    addWire(m, top + f.y * 0.10f, onWell(s - 3.8f, x * 0.45f, 0.08f), 0.30f, 0.020f, wear + 0.1f);
    addWire(m, top + f.y * 0.10f, onWell(s + 3.6f, x * 0.80f, 0.08f), 0.26f, 0.020f, wear + 0.1f);
    const float sideSign = x >= 0.0f ? 1.0f : -1.0f;
    const float bs = std::min(kSuperstructureS0 - 2.0f, s + 3.0f);
    addWire(m, top + f.y * 0.10f,
            glm::vec3(sideSign * (bulwarkFaceX(bs, wellTop(bs)) - 0.10f), wellTop(bs) + 0.06f, kZ0 + bs), 0.22f, 0.018f,
            wear + 0.1f);
}

void addBoom(MeshData& m, const glm::vec3& heel, const glm::vec3& head, float r0, float r1, bool snapped,
             float wear) {
    const glm::vec3 axis = head - heel;
    const float len = glm::length(axis);
    if (len < 0.5f) return;
    const glm::vec3 dir = axis / len;
    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int nodes = 8;
    for (int i = 0; i <= nodes; ++i) {
        const float t = (float)i / (float)nodes;
        glm::vec3 p = heel + dir * (len * t);
        p.y -= 0.10f * len * 0.10f * t * t;            // the tube droops between its supports
        p += glm::vec3(0.0f, 0.0f, std::sin(t * 2.6f) * 0.10f);
        path.push_back(p);
        radius.push_back(r0 + (r1 - r0) * t);
    }
    geo::tube(m, path, radius, 10, wear, true, !snapped);
    // heel eye (gooseneck)
    geo::Frame rf;
    rf.o = heel;
    rf.z = dir;
    rf.x = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), dir) + glm::vec3(0.0001f, 0.0f, 0.0f));
    rf.y = glm::cross(rf.z, rf.x);
    geo::ring(m, rf, 0.16f, 0.16f, 0.045f, 12, 4, wear);
    // head sheave block
    geo::Frame bf;
    bf.o = head;
    bf.x = rf.x;
    bf.y = rf.y;
    bf.z = rf.z;
    geo::box(m, bf, glm::vec3(0.0f, 0.0f, -0.10f), glm::vec3(0.11f, 0.14f, 0.07f), wear);
    if (snapped) addJaggedEnd(m, head, dir, glm::vec3(0.0f, 1.0f, 0.0f), r1, 6, 0.55f, wear + 0.2f, 77u);
}

void addWinch(MeshData& m, const glm::vec3& foot, float yawDeg, float scale, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    const geo::Frame f = upright(foot, yawDeg * kDegToRad);
    const float k = scale;
    // bedplate
    geo::box(m, f, glm::vec3(0.0f, 0.09f * k, 0.0f), glm::vec3(1.28f * k, 0.09f * k, 0.62f * k), wear);
    // two drums on a common shaft (axis = local X)
    const glm::vec3 shaftDir = f.x;
    for (int d = -1; d <= 1; d += 2) {
        const glm::vec3 o = f.point(glm::vec3((float)d * 0.28f * k, 0.62f * k, 0.0f));
        geo::Frame df = geo::frameFromY(o - shaftDir * (0.26f * k), shaftDir, f.z);
        geo::lathe(m, df,
                   {{0.10f, 0.0f},   {0.42f, 0.02f}, {0.46f, 0.055f}, {0.46f, 0.085f}, {0.38f, 0.105f},
                    {0.38f, 0.40f},  {0.46f, 0.42f}, {0.46f, 0.45f},  {0.10f, 0.47f}},
                   12, wear, true);
        (void)rng;
    }
    geo::cylinder(m, f.point(glm::vec3(-0.66f * k, 0.62f * k, 0.0f)), f.point(glm::vec3(0.66f * k, 0.62f * k, 0.0f)),
                  0.075f * k, 0.075f * k, 6, wear);
    // bearing pedestals
    for (int d = -1; d <= 1; d += 2) {
        geo::box(m, f, glm::vec3((float)d * 0.74f * k, 0.40f * k, 0.0f),
                 glm::vec3(0.085f * k, 0.31f * k, 0.26f * k), wear);
    }
    // steam engine block at the aft end, flywheel and a couple of pipes
    geo::box(m, f, glm::vec3(0.0f, 0.44f * k, 1.02f * k), glm::vec3(0.62f * k, 0.36f * k, 0.36f * k), wear);
    geo::box(m, f, glm::vec3(0.0f, 0.80f * k, 0.96f * k), glm::vec3(0.30f * k, 0.10f * k, 0.26f * k),
             wear + 0.1f);
    {
        geo::Frame wf;
        wf.o = f.point(glm::vec3(0.0f, 0.72f * k, 1.34f * k));
        wf.x = f.z;
        wf.y = f.y;
        wf.z = f.x;             // normal along the drum axis -> wheel faces out along local X
        geo::ring(m, wf, 0.38f * k, 0.38f * k, 0.055f * k, 16, 5, wear + 0.15f);
    }
    geo::cylinder(m, f.point(glm::vec3(0.0f, 0.62f * k, 0.75f * k)),
                  f.point(glm::vec3(0.0f, 0.62f * k, 0.20f * k)), 0.055f * k, 0.055f * k, 6, wear);
    // warping head
    geo::lathe(m, upright(f.point(glm::vec3(0.0f, 0.18f * k, -0.72f * k)), yawDeg * kDegToRad),
               {{0.26f * k, 0.0f}, {0.26f * k, 0.06f * k}, {0.17f * k, 0.16f * k}, {0.15f * k, 0.34f * k},
                {0.22f * k, 0.42f * k}, {0.22f * k, 0.50f * k}, {0.0f, 0.52f * k}},
               10, wear + 0.05f, true);
    (void)rng;
}

// ---------------------------------------------------------------------------
void addCrowsNest(MeshData& m, const glm::vec3& centre, const glm::vec3& mastDir) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float tilt = 48.0f * kDegToRad;      // crushed over on its side by the fall
    // it collapsed toward the bow, so its open top faces back up at the survey lights
    const glm::vec3 leanDir = glm::normalize(glm::vec3(0.22f, 0.0f, -1.0f));
    const glm::vec3 n = glm::normalize(up * std::sin(tilt) + leanDir * std::cos(tilt));
    const geo::Frame f = geo::frameFromY(centre, n, up);
    const float wear = 0.55f;
    // 2.2 m diameter platform around the mast
    m.kind = surface_kind::kSteel;
    const std::vector<glm::vec2> plate = {{0.46f, -0.065f}, {1.10f, -0.065f}, {1.10f, 0.06f}, {0.46f, 0.06f}};
    geo::lathe(m, f, plate, 24, wear, false);
    // what is left of the canvas screen: a torn cylindrical band, open on one side
    const float panels[2][2] = {{0.60f, 2.92f}, {3.28f, 5.96f}};
    for (int p = 0; p < 2; ++p) {
        const int seg = 7;
        std::vector<glm::vec3> lo, hi, outw;
        for (int k = 0; k <= seg; ++k) {
            const float t = (float)k / (float)seg;
            const float a = panels[p][0] + (panels[p][1] - panels[p][0]) * t;
            const float topH = 0.58f + 0.035f * std::sin(t * 9.7f + (float)p * 2.1f);
            const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
            lo.push_back(f.point(radial * 1.075f));
            hi.push_back(f.point(radial * 1.075f + glm::vec3(0.0f, topH, 0.0f)));
            outw.push_back(f.dir(radial));
        }
        for (int k = 0; k < seg; ++k) {
            geo::quadFacing(m, geo::vertex(lo[(size_t)k], outw[(size_t)k], glm::vec2(0.0f), wear + 0.2f),
                            geo::vertex(lo[(size_t)k + 1], outw[(size_t)k + 1], glm::vec2(1.0f, 0.0f), wear + 0.2f),
                            geo::vertex(hi[(size_t)k + 1], outw[(size_t)k + 1], glm::vec2(1.0f, 1.0f), wear + 0.2f),
                            geo::vertex(hi[(size_t)k], outw[(size_t)k], glm::vec2(0.0f, 1.0f), wear + 0.2f),
                            outw[(size_t)k]);
        }
    }
    // the rim rail, still standing over both screen panels
    for (int arc = 0; arc < 2; ++arc) {
        std::vector<glm::vec3> path;
        const float a0 = arc == 0 ? 0.52f : 3.20f;
        const float a1 = arc == 0 ? 2.98f : 5.98f;
        for (int k = 0; k <= 9; ++k) {
            const float t = (float)k / 9.0f;
            const float a = a0 + (a1 - a0) * t;
            glm::vec3 p = f.point(glm::vec3(std::cos(a) * 1.04f, 0.62f, std::sin(a) * 1.04f));
            p.y -= 0.06f * std::sin(t * kPi);
            path.push_back(p);
        }
        geo::tube(m, path, 0.026f, 5, wear + 0.2f, true);
    }
    // railing stubs in the torn-open side, bent by the fall
    geo::Rng rng(2024u);
    for (int i = 0; i < 6; ++i) {
        const float a = -0.22f + 0.72f * (float)i / 5.0f;
        const glm::vec3 base = f.point(glm::vec3(std::cos(a) * 1.02f, 0.06f, std::sin(a) * 1.02f));
        const float h = rng.range(0.35f, 0.92f);
        const glm::vec3 tip = f.point(glm::vec3(std::cos(a) * (1.02f + rng.signedUnit() * 0.12f), 0.06f + h,
                                                std::sin(a) * (1.02f + rng.signedUnit() * 0.12f)));
        geo::tube(m, {base, glm::mix(base, tip, 0.6f), tip}, 0.030f, 5, wear + 0.2f * rng.next(), true);
    }
    // two diagonal braces from the platform rim down to the mast
    const glm::vec3 mastFoot = centre - mastDir * 0.95f;
    for (int k = -1; k <= 1; k += 2) {
        const glm::vec3 a = f.point(glm::vec3((float)k * 0.86f, -0.05f, 0.0f));
        const glm::vec3 b = mastFoot + f.x * (0.24f * (float)k) + f.y * 0.10f;
        geo::tube(m, {a, glm::mix(a, b, 0.55f) + f.y * 0.05f, b}, 0.026f, 5, wear, true);
    }
    // ladder rungs on the upper side of the mast below the nest
    const glm::vec3 side = glm::normalize(glm::cross(mastDir, up));
    for (int k = 1; k <= 7; ++k) {
        const glm::vec3 p = centre - mastDir * (0.42f * (float)k) + up * 0.23f;
        geo::tube(m, {p - side * 0.25f, p + side * 0.25f}, 0.020f, 5, wear, true);
    }
}

void addForemast(MeshData& m) {
    const float sButt = 40.1f, sTip = 60.3f;
    auto mastX = [&](float s) {
        const float t = clamp01((s - sButt) / (sTip - sButt));
        return 0.55f - 2.30f * t + 0.20f * std::sin(t * 2.5f);
    };
    auto radiusAt = [&](float s) {
        const float t = clamp01((s - sButt) / (sTip - sButt));
        return 0.45f - 0.25f * t;
    };
    struct Key {
        float s, y;
    };
    std::vector<Key> keys;
    keys.push_back({sButt, wellDeckY(sButt, mastX(sButt)) + radiusAt(sButt)});
    for (float sc : {46.75f, 51.05f}) {
        const float r = radiusAt(sc);
        keys.push_back({sc, wellDeckY(sc, mastX(sc)) + 0.65f + r});
    }
    for (float sc : {53.25f, 57.15f}) {
        const float r = radiusAt(sc);
        keys.push_back({sc, wellDeckY(sc, mastX(sc)) + 0.63f + r});
    }
    keys.push_back({sTip, wellDeckY(sTip, mastX(sTip)) + radiusAt(sTip)});
    std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.s < b.s; });

    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int samples = 14;
    for (int i = 0; i <= samples; ++i) {
        const float s = sButt + (sTip - sButt) * (float)i / (float)samples;
        float y = keys.back().y;
        for (size_t k = 0; k + 1 < keys.size(); ++k) {
            if (s >= keys[k].s && s <= keys[k + 1].s) {
                const float t = (s - keys[k].s) / std::max(1e-4f, keys[k + 1].s - keys[k].s);
                y = keys[k].y + (keys[k + 1].y - keys[k].y) * t;
                if (k == 0) y -= 0.05f * std::sin(kPi * t);     // a little sag between the step and the hatch
                break;
            }
        }
        glm::vec3 p(mastX(s), y, kZ0 + s);
        p.x += 0.045f * std::sin(s * 0.55f);                    // the tube is bent after a century on the bottom
        p.y += 0.02f * std::cos(s * 0.7f);
        path.push_back(p);
        radius.push_back(radiusAt(s));
    }
    geo::tube(m, path, radius, 14, 0.55f, true, true);
    const glm::vec3 butt = path.front();
    const glm::vec3 tip = path.back();
    auto pointAt = [&](float s) {
        const float u = clamp01((s - sButt) / (sTip - sButt)) * (float)samples;
        const int i0 = std::min(samples - 1, std::max(0, (int)u));
        return glm::mix(path[(size_t)i0], path[(size_t)i0 + 1], clamp01(u - (float)i0));
    };
    auto dirAt = [&](float s) {
        const glm::vec3 a = pointAt(std::max(sButt, s - 0.6f));
        const glm::vec3 b = pointAt(std::min(sTip, s + 0.6f));
        return glm::normalize(b - a);
    };
    const glm::vec3 buttAxis = glm::normalize(butt - path[1]);
    const glm::vec3 tipAxis = glm::normalize(tip - path[(size_t)samples - 1]);

    // the mast step: a heavy cast pedestal with the foot wrenched out of it
    {
        const glm::vec3 step = onWell(39.55f, 0.0f, -0.06f);
        geo::lathe(m, upright(step), {{0.92f, 0.0f}, {0.92f, 0.10f}, {0.74f, 0.18f}, {0.66f, 0.32f}, {0.58f, 0.40f},
                                      {0.58f, 0.52f}, {0.46f, 0.58f}},
                   16, 0.6f, false);
        for (int k = 0; k < 6; ++k) {
            const float a = geo::kTwoPi * (float)k / 6.0f + 0.3f;
            const glm::vec3 p = step + glm::vec3(std::cos(a) * 0.80f, 0.10f, std::sin(a) * 0.80f);
            geo::cylinder(m, p, p + glm::vec3(0.0f, 0.14f, 0.0f), 0.075f, 0.060f, 6, 0.7f);
        }
        // torn mast coat / wedges still on the step
        geo::box(m, upright(onWell(39.9f, 0.20f, 0.30f), 0.4f), glm::vec3(0.0f), glm::vec3(0.34f, 0.18f, 0.30f), 0.75f);
        addJaggedEnd(m, butt, buttAxis, glm::vec3(0.0f, 1.0f, 0.0f), radiusAt(sButt), 7, 0.50f, 0.7f, 31u);
    }
    // snapped tip
    addJaggedEnd(m, tip, tipAxis, glm::vec3(0.0f, 1.0f, 0.0f), radiusAt(sTip), 6, 0.45f, 0.65f, 53u);
    // mast bands
    for (float bs : {41.4f, 43.6f, 45.6f, 49.6f, 52.2f}) {
        const glm::vec3 p = pointAt(bs);
        geo::Frame rf = geo::frameFromY(p, dirAt(bs), glm::vec3(0.0f, 1.0f, 0.0f));
        const float r = radiusAt(bs) + 0.025f;
        geo::ring(m, rf, r, r, 0.040f, 14, 4, 0.65f);
    }
    // crow's nest near the outer end
    {
        const float nestS = 57.5f;
        addCrowsNest(m, pointAt(nestS), dirAt(nestS));
    }
    // steel saddles where the fallen mast lies on the hatch coamings
    for (float sc : {46.75f, 51.05f, 53.25f, 57.15f}) {
        const glm::vec3 p = pointAt(sc);
        const float top = wellDeckY(sc, p.x) + (sc < 52.0f ? 0.62f : 0.60f);
        for (int side = -1; side <= 1; side += 2) {
            geo::box(m, upright(glm::vec3(p.x + 0.42f * (float)side, top, p.z), 0.0f),
                     glm::vec3(0.0f, 0.09f, 0.0f), glm::vec3(0.12f, 0.09f, 0.30f), 0.62f);
        }
    }
    // mast coat still clinging to the foot, and the wedges that were driven under it
    {
        geo::Frame rf = geo::frameFromY(pointAt(40.75f), dirAt(40.75f), glm::vec3(0.0f, 1.0f, 0.0f));
        geo::ring(m, rf, radiusAt(40.75f) + 0.055f, radiusAt(40.75f) + 0.055f, 0.050f, 14, 4, 0.75f);
        const glm::vec3 b = pointAt(40.3f);
        const float deck = wellDeckY(40.3f, b.x);
        for (int side = -1; side <= 1; side += 2) {
            geo::Frame f = upright(glm::vec3(b.x + 0.62f * (float)side, deck + 0.14f, b.z), 0.35f * (float)side);
            geo::box(m, f, glm::vec3(0.0f), glm::vec3(0.16f, 0.14f, 0.26f), 0.7f);
        }
    }
    // a deck prop block under the span between the step and the hatch
    {
        const glm::vec3 p = pointAt(43.0f);
        const float r = radiusAt(43.0f);
        const float deck = wellDeckY(43.0f, p.x);
        geo::box(m, upright(glm::vec3(p.x, deck - 0.05f, p.z), 0.2f), glm::vec3(0.0f, 0.0f, 0.0f),
                 glm::vec3(0.42f, std::max(0.05f, p.y - r - deck + 0.05f), 0.36f), 0.7f);
    }
    // snapped stays trailing with catenary sag
    {
        const float bs = 55.0f;
        const float sideSign = -1.0f;
        const float bs2 = 54.5f;
        const glm::vec3 start = pointAt(bs) + glm::vec3(0.0f, 0.15f, 0.0f);
        addWire(m, start,
                glm::vec3(sideSign * (bulwarkFaceX(bs2, wellTop(bs2)) - 0.08f), wellTop(bs2) + 0.05f, kZ0 + bs2), 0.75f,
                0.026f, 0.6f);
        const glm::vec3 start2 = tip + glm::vec3(0.2f, 0.15f, -0.4f);
        addWire(m, start2,
                glm::vec3(bulwarkFaceX(57.0f, wellTop(57.0f)) - 0.10f, wellTop(57.0f) + 0.04f, kZ0 + 51.0f), 0.45f,
                0.024f, 0.6f);
        // a halyard that came down with the mast and is now trailing over the deck
        std::vector<glm::vec3> trail;
        const glm::vec3 a = pointAt(sButt + 0.32f * (sTip - sButt));
        trail.push_back(a + glm::vec3(0.0f, -0.30f, 0.0f));
        glm::vec3 onDeck = onWell(47.8f, 2.4f, 0.06f);
        trail.push_back(glm::mix(a, onDeck, 0.5f) + glm::vec3(0.0f, 0.25f, 0.0f));
        trail.push_back(glm::vec3(onDeck.x - 0.4f, onDeck.y + 0.25f, onDeck.z - 0.6f));
        trail.push_back(onDeck);
        trail.push_back(onWell(49.8f, 3.6f, 0.05f));
        trail.push_back(onWell(50.8f, 4.2f, 0.05f));
        geo::tube(m, trail, std::vector<float>(trail.size(), 0.024f), 5, 0.65f, false, false);
        addCoil(m, onWell(51.6f, 4.6f, 0.02f), 0.9f, 0.6f, 91u);
    }
}

// ---------------------------------------------------------------------------
// well-deck bulwark freeing ports (rectangular, at the foot of the bulwark)
// ---------------------------------------------------------------------------
void addFreeingPort(MeshData& m, float s, float side, float wear) {
    const float y0 = wellFloor(s) + 0.10f;
    const float y1 = wellFloor(s) + 0.54f;
    const float z0 = kZ0 + s - 0.34f;
    const float z1 = kZ0 + s + 0.34f;
    const glm::vec3 inward(-side, 0.0f, 0.0f);
    auto faceX = [&](float z, float y) {
        const float ss = z - kZ0;
        return side * (bulwarkFaceX(ss, y) - 0.02f);
    };
    const float d = 0.085f;      // depth of the recess (pocket protrudes into the deck)
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // pocket side walls
    m.kind = surface_kind::kSteel;
    const float xa0 = faceX(z0, y0), xa1 = faceX(z0, y1), xb0 = faceX(z1, y0), xb1 = faceX(z1, y1);
    const float backSign = side;      // back face sits toward the deck side
    auto back = [&](float x) { return x - side * d; };
    // four walls from the mouth (on the bulwark face) to the recessed back
    geo::quadFacing(m, geo::vertex(glm::vec3(xa0, y0, z0), up, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb0, y0, z1), up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), up, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa0), y0, z0), up, glm::vec2(0.0f, 0.4f), wear), up);
    geo::quadFacing(m, geo::vertex(glm::vec3(xa1, y1, z0), -up, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb1, y1, z1), -up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), -up, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), -up, glm::vec2(0.0f, 0.4f), wear), -up);
    const glm::vec3 aftN(0.0f, 0.0f, 1.0f), fwdN(0.0f, 0.0f, -1.0f);
    geo::quadFacing(m, geo::vertex(glm::vec3(xa0, y0, z0), aftN, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xa1, y1, z0), aftN, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), aftN, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa0), y0, z0), aftN, glm::vec2(0.0f, 0.4f), wear), aftN);
    geo::quadFacing(m, geo::vertex(glm::vec3(xb0, y0, z1), fwdN, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb1, y1, z1), fwdN, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), fwdN, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), fwdN, glm::vec2(0.0f, 0.4f), wear), fwdN);
    // dark back face
    m.kind = surface_kind::kVoid;
    const glm::vec3 out(-side, 0.0f, 0.0f);
    geo::quadFacing(m, geo::vertex(glm::vec3(back(xa0), y0, z0), out, glm::vec2(0.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), out, glm::vec2(1.0f, 0.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), out, glm::vec2(1.0f, 1.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), out, glm::vec2(0.0f, 1.0f), 0.2f), out);
    m.kind = surface_kind::kSteel;
    // rim strip proud of the plate
    const glm::vec3 rimN = inward;
    const float rimW = 0.05f;
    auto rimQuad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& e) {
        geo::quadFacing(m, geo::vertex(a, rimN, glm::vec2(0.0f), wear + 0.2f),
                        geo::vertex(b, rimN, glm::vec2(1.0f, 0.0f), wear + 0.2f),
                        geo::vertex(c, rimN, glm::vec2(1.0f, 1.0f), wear + 0.2f),
                        geo::vertex(e, rimN, glm::vec2(0.0f, 1.0f), wear + 0.2f), rimN);
    };
    const float px0 = faceX(z0, y0) - side * 0.015f;
    const float px1 = faceX(z1, y0) - side * 0.015f;
    // bottom and top rim bars
    rimQuad(glm::vec3(px0, y0 - rimW, z0), glm::vec3(px1, y0 - rimW, z1), glm::vec3(px1, y0, z1), glm::vec3(px0, y0, z0));
    rimQuad(glm::vec3(px0, y1, z0), glm::vec3(px1, y1, z1), glm::vec3(px1, y1 + rimW, z1), glm::vec3(px0, y1 + rimW, z0));
}

}  // namespace

// ---------------------------------------------------------------------------
MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;

    // --- cargo hatches No. 2 and No. 3 ------------------------------------------------
    addCargoHatch(m, 48.9f, 2.75f, 2.15f, 0.62f, false, 0.45f, 7u);
    addCargoHatch(m, 55.2f, 2.65f, 1.95f, 0.60f, true, 0.5f, 11u);

    // covers blown off / fallen
    addCoverPlate(m, onWell(52.0f, 3.2f, 0.13f), 18.0f, 4.0f, 2.55f, 1.85f, 0.35f, true);
    addCoverPlate(m, onWell(57.8f, 4.4f, 0.13f), -32.0f, 6.0f, 1.75f, 1.30f, 0.35f, true);
    // one cover leaning into the No. 3 hold, aft-starboard corner
    addCoverPlate(m, onWell(56.7f, 1.9f, 0.62f), -24.0f, 24.0f, 1.55f, 1.05f, 0.3f, false);
    // broken hatch beam lying across the walkway
    {
        geo::Frame f = upright(onWell(50.2f, -3.6f, 0.10f), 0.55f);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(1.55f, 0.10f, 0.14f), 0.55f);
    }

    // --- cargo derricks ---------------------------------------------------------------
    addKingpost(m, 43.6f, 4.8f, 8.0f, 101u, 0.5f);
    addKingpost(m, 43.6f, -4.8f, 8.0f, 103u, 0.62f);
    addKingpost(m, 52.6f, 4.8f, 8.0f, 107u, 0.48f);
    addKingpost(m, 52.6f, -4.8f, 8.0f, 109u, 0.58f);

    // one boom still raised on its rigging (aft pair, starboard)
    {
        const glm::vec3 top = onWell(52.6f, 4.8f, 7.95f);
        const glm::vec3 heel = onWell(53.2f, 4.95f, 1.12f);
        const glm::vec3 dir = glm::normalize(glm::vec3(0.42f, 0.74f, 0.52f));
        const glm::vec3 head = heel + dir * 8.0f;
        addBoom(m, heel, head, 0.20f, 0.115f, false, 0.45f);
        // topping lift from the boom head back to the masthead
        addWire(m, head, top, 0.22f, 0.018f, 0.5f);
        // cargo fall hanging from the head with its block
        addWire(m, head, head - glm::vec3(0.35f, 2.6f, 0.15f), 0.0f, 0.016f, 0.5f);
        geo::box(m, upright(head - glm::vec3(0.35f, 2.75f, 0.15f)), glm::vec3(0.0f), glm::vec3(0.13f, 0.18f, 0.09f), 0.55f);
        // the boom's topping-lift pendant lying slack on the deck
        addWire(m, heel + glm::vec3(0.4f, 0.1f, 0.6f), onWell(53.9f, 6.4f, 0.05f), 0.10f, 0.016f, 0.5f);
    }
    // one boom snapped and lying diagonally across the deck (fore pair, port)
    {
        const glm::vec3 heel = onWell(44.3f, -4.55f, 0.30f);
        glm::vec3 head = onWell(47.05f, 1.9f, 0.35f);
        head.y = wellDeckY(47.05f, 1.9f) + 0.95f;          // the broken end is propped on the hatch coaming
        const std::vector<glm::vec3> path = {heel,
                                             glm::mix(heel, head, 0.45f) + glm::vec3(0.0f, 0.16f, 0.0f),
                                             glm::mix(heel, head, 0.80f) + glm::vec3(0.0f, 0.12f, 0.0f),
                                             head};
        geo::tube(m, path, {0.19f, 0.17f, 0.14f, 0.12f}, 10, 0.55f, true, false);
        addJaggedEnd(m, head, glm::normalize(head - path[2]), glm::vec3(1.0f, 0.0f, 0.0f), 0.12f, 6, 0.5f, 0.7f, 41u);
        // the piece that broke off is lying near the kingpost
        geo::Frame bf = upright(onWell(42.6f, -3.4f, 0.16f), -0.7f);
        geo::box(m, bf, glm::vec3(0.0f), glm::vec3(1.30f, 0.16f, 0.14f), 0.5f);
        geo::cylinder(m, onWell(42.2f, -2.7f, 0.15f), onWell(41.0f, -2.1f, 0.15f), 0.12f, 0.09f, 8, 0.6f);
    }
    // the two missing booms leave their wire ends dangling
    {
        const glm::vec3 topA = onWell(43.6f, 4.8f, 7.95f);
        addWire(m, topA + glm::vec3(0.0f, 0.10f, 0.0f), topA - glm::vec3(0.35f, 4.2f, 0.6f), 0.0f, 0.018f, 0.6f);
        geo::Frame sf = flatFrame(topA - glm::vec3(0.35f, 4.35f, 0.6f));
        geo::ring(m, sf, 0.13f, 0.13f, 0.035f, 10, 4, 0.6f);
        const glm::vec3 topB = onWell(52.6f, -4.8f, 7.95f);
        addWire(m, topB + glm::vec3(0.0f, 0.08f, 0.0f), topB - glm::vec3(-0.9f, 3.0f, 0.6f), 0.0f, 0.018f, 0.6f);
        addWire(m, topB + glm::vec3(0.0f, 0.06f, 0.0f), topB - glm::vec3(1.1f, 2.2f, -0.5f), 0.0f, 0.016f, 0.6f);
    }
    // winches at the kingpost feet
    addWinch(m, onWell(42.1f, -3.3f, 0.0f), 12.0f, 0.85f, 0.5f, 71u);
    addWinch(m, onWell(54.3f, 3.9f, 0.0f), -96.0f, 0.9f, 0.55f, 73u);
    // slack wires trailing over the deck
    addWire(m, onWell(43.6f, 4.8f, 7.6f), onWell(41.4f, 2.6f, 0.05f), 0.55f, 0.020f, 0.55f);
    addWire(m, onWell(51.9f, 4.4f, 6.6f), onWell(49.4f, 5.9f, 0.05f), 0.70f, 0.020f, 0.55f);
    addWire(m, onWell(45.4f, 1.0f, 0.05f), onWell(43.0f, 4.0f, 0.05f), 0.06f, 0.022f, 0.55f);
    addCoil(m, onWell(45.8f, 2.4f, 0.02f), 1.0f, 0.55f, 61u);
    addCoil(m, onWell(58.6f, -3.4f, 0.02f), 0.85f, 0.6f, 67u);

    // --- the foremast ---------------------------------------------------------------
    addForemast(m);

    // --- bulwark freeing ports -------------------------------------------------------
    for (float s = 36.5f; s < 60.0f; s += 3.0f) {
        addFreeingPort(m, s, 1.0f, 0.45f);
        addFreeingPort(m, s, -1.0f, 0.45f);
    }

    logger::info("deckgear: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace deckgear
