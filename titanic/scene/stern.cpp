#include "scene/stern.hpp"

#include "engine/noise.hpp"
#include "scene/materials.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// =============================================================================
// W5 stern wreck section. Local ship frame: s = 0 at the torpedo break, +150 at the
// counter stern, +X starboard, +Y up (0 = the anchor sediment level). Everything below is
// built in that frame and transformed into world space at the end.
//
// The brief (v2 5.4) is the mirror image of the bow piece: nothing here is intact. The
// shell has peeled away so the silhouette is a rib cage - longitudinal frames and three
// levels of torn deck edges - with the collapsed deck pile on top. The counter stern still
// reads as a round stern because its frame ribs survive; the rudder and both wing
// propellers sit half buried in the sediment; the two reciprocating-engine cylinders lie
// exposed in the pile; the torn cross-section is closed by a dark backing so nobody sees
// into the void.
// =============================================================================
namespace stern {
namespace {

using namespace geo;

constexpr float kLiftY = 0.05f;      // local y = 0 sits on the anchor sediment level
constexpr float kMaxHalfBeam = 13.9f;
constexpr float kEdgeMargin = 1.25f; // torn deck edges / frame ends stick out past the plan

inline glm::vec3 L(float x, float y, float s) { return glm::vec3(x, y, s); }

// Plan half breadth: widest at the break, rounds into the counter stern.
float halfBeam(float s) {
    const float u = std::min(std::max(s / kLength, 0.0f), 1.0f);
    const float round = std::pow(std::max(0.0f, 1.0f - std::pow(u, 5.0f)), 0.42f);
    return kMaxHalfBeam * (1.0f - 0.22f * u * u) * round;
}

// Height of the surviving deck-edge line: climbs towards the counter stern.
float deckEdgeY(float s) { return 2.05f + 1.55f * smooth01(105.0f, 150.0f, s); }

// Silhouette of the collapsed deck pile; the Lead asked for 2-6 m above the sediment.
float pileTopY(float s) {
    const float u = std::min(std::max(s / kLength, 0.0f), 1.0f);
    const float bulge = std::exp(-std::pow((u - 0.42f) / 0.30f, 2.0f));
    return deckEdgeY(s) + 0.25f + 2.20f * bulge + 0.35f * vnoise2(s * 0.11f + 3.0f, 7.0f);
}

// The two exposed engine cylinders sit a little proud of the pile.
float engineTopY(float s) { return 5.05f + 0.075f * (s - 32.0f); }

// Local top of the collision solid at (x, s); -1e9 outside the piece.
float localTop(float x, float s) {
    if (s < 0.0f || s > kLength) return -1e9f;
    const float hb = halfBeam(std::min(s, kLength)) + kEdgeMargin;
    if (std::fabs(x) > hb) return -1e9f;
    float top = pileTopY(std::min(s, kLength));
    if (s > 32.0f && s < 47.0f && std::fabs(x) < 3.9f) top = std::max(top, engineTopY(s));
    return top;
}

// ---------------------------------------------------------------- primitives
// A torn plate: an irregular polygon extruded a few centimetres along its own normal.
void tornSlab(MeshData& m, Rng& rng, const glm::vec3& centre, const glm::vec3& normal, const glm::vec3& dirU,
              float halfX, float halfY, float thick, float wear, int corners) {
    Frame f = frameFromY(centre, normal, dirU);
    std::vector<glm::vec2> outline;
    outline.reserve((size_t)corners);
    for (int i = 0; i < corners; ++i) {
        const float a = kTwoPi * ((float)i + 0.18f * rng.signedUnit()) / (float)corners;
        const float r = 0.60f + 0.40f * rng.next();
        outline.push_back(glm::vec2(std::cos(a) * halfX * r, std::sin(a) * halfY * r));
    }
    prism(m, f, outline, thick, wear);
}

// A straight frame / beam between two points.
void beamBetween(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& upHint, float halfX,
                 float halfY, float wear) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) return;
    Frame f;
    f.o = 0.5f * (a + b);
    f.z = d / len;
    glm::vec3 x = glm::cross(f.z, upHint);
    if (glm::dot(x, x) < 1e-6f) x = std::abs(f.z.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    f.x = glm::normalize(glm::cross(f.z, x));
    f.y = glm::cross(f.z, f.x);
    box(m, f, glm::vec3(0.0f), glm::vec3(halfX, halfY, len * 0.5f), wear);
}

// A hanging rust column (the wreck is dissolving).
void rustColumn(MeshData& m, Rng& rng, const glm::vec3& top, float len) {
    std::vector<glm::vec3> path;
    for (int i = 0; i <= 2; ++i) {
        const float u = (float)i / 2.0f;
        path.push_back(top + glm::vec3(rng.signedUnit() * 0.06f * len * u, -len * u,
                                       rng.signedUnit() * 0.06f * len * u));
    }
    std::vector<float> radius = {0.11f * len + 0.02f, 0.07f * len + 0.02f, 0.03f * len + 0.01f};
    tube(m, path, radius, 4, rng.range(0.45f, 0.8f), true, true);
}

// One propeller: hub + blades in the plane perpendicular to the shaft axis.
void propeller(MeshData& m, Rng& rng, const glm::vec3& hub, const glm::vec3& axisIn, float radius, int blades,
               float wear, bool tornBlade) {
    const glm::vec3 axis = glm::normalize(axisIn);
    m.kind = surface_kind::kSteel;
    cylinder(m, hub - axis * 0.55f, hub + axis * 0.75f, 0.52f, 0.40f, 10, wear);
    const glm::vec3 ref = std::abs(axis.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 bx = glm::normalize(glm::cross(ref, axis));
    const glm::vec3 by = glm::cross(axis, bx);
    for (int b = 0; b < blades; ++b) {
        const float a = kTwoPi * (float)b / (float)blades + 0.35f;
        Frame bf;
        bf.o = hub;
        bf.z = axis;
        bf.x = bx * std::cos(a) + by * std::sin(a);
        bf.y = glm::cross(bf.z, bf.x);
        const float tip = radius * (tornBlade && b == 1 ? 0.62f : rng.range(0.94f, 1.02f));
        std::vector<glm::vec2> outline = {glm::vec2(0.55f, -0.62f), glm::vec2(0.55f, 0.62f),
                                          glm::vec2(tip * 0.72f, 0.44f), glm::vec2(tip, 0.05f),
                                          glm::vec2(tip * 0.78f, -0.30f)};
        if (tornBlade && b == 1) outline[3] = glm::vec2(tip, 0.34f);
        prism(m, bf, outline, 0.11f, wear);
    }
}

// ---------------------------------------------------------------- parts
// A. the torn cross-section: dark backing, deck-edge fringes, protruding frames.
void buildBreak(MeshData& m, Rng& rng) {
    m.kind = surface_kind::kVoid;
    {
        Frame f;
        f.o = L(0.0f, 1.2f, 1.5f);
        f.z = glm::vec3(0.0f, 0.0f, -1.0f);   // faces the bow (-s)
        f.x = glm::vec3(1.0f, 0.0f, 0.0f);
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        const std::vector<glm::vec2> outline = {glm::vec2(-12.8f, -2.6f), glm::vec2(12.8f, -2.6f),
                                               glm::vec2(11.2f, 0.4f),  glm::vec2(8.0f, 2.4f),
                                               glm::vec2(2.5f, 3.4f),   glm::vec2(-3.0f, 3.1f),
                                               glm::vec2(-8.5f, 2.2f),  glm::vec2(-12.2f, 0.6f)};
        prism(m, f, outline, 0.35f, 0.5f);
    }
    // deck-edge fringes sticking out of the tear (the mille-feuille cross-section)
    m.kind = surface_kind::kDeck;
    const float ys[7] = {-1.6f, -0.8f, 0.0f, 0.8f, 1.6f, 2.4f, 3.1f};
    for (int i = 0; i < 7; ++i) {
        const float y = ys[i];
        const float hb = halfBeam(2.0f) * (1.0f - 0.30f * smooth01(-1.5f, 3.4f, y));
        const float bulge = rng.range(0.4f, 2.2f);
        tornSlab(m, rng, L(rng.signedUnit() * 1.2f, y, -bulge), glm::vec3(0.0f, 1.0f, 0.18f),
                 glm::vec3(1.0f, 0.0f, 0.0f), hb, rng.range(1.2f, 2.4f), 0.09f, rng.range(0.45f, 0.75f), 9);
    }
    // transverse frames: bent T-bars protruding forward, spaced ~0.6 m
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < 9; ++i) {
        const float x = -11.0f + 2.75f * (float)i;
        const float h = std::sqrt(std::max(0.0f, 1.0f - (x / 13.2f) * (x / 13.2f)));
        const float yLo = -2.4f + 1.6f * h;
        const float yHi = 2.6f + 1.4f * h;
        const float y0 = yLo + (yHi - yLo) * rng.range(0.05f, 0.55f);
        const float y1 = std::min(yHi, y0 + rng.range(1.2f, 2.6f));
        beamBetween(m, L(x, y0, -rng.range(0.3f, 1.4f)), L(x + rng.signedUnit() * 0.15f, y1, 0.35f),
                    glm::vec3(0.0f, 0.0f, 1.0f), 0.06f, 0.18f, rng.range(0.5f, 0.8f));
        if (i % 2 == 0) {
            beamBetween(m, L(x + 0.02f, y1 - 0.1f, 0.1f),
                        L(x + rng.signedUnit() * 0.6f, y1 + rng.range(0.3f, 0.9f), -rng.range(0.5f, 1.6f)),
                        glm::vec3(1.0f, 0.0f, 0.0f), 0.14f, 0.045f, rng.range(0.5f, 0.8f));
        }
    }
    // curled shell plates peeling away at the tear
    m.kind = surface_kind::kHull;
    for (int i = 0; i < 4; ++i) {
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const float s = rng.range(0.5f, 6.0f);
        tornSlab(m, rng, L(side * (halfBeam(s) - 0.6f), rng.range(-0.8f, 2.4f), s),
                 glm::vec3(side * 0.85f, 0.3f, 0.4f), glm::vec3(0.0f, 0.0f, 1.0f), rng.range(2.0f, 4.0f),
                 rng.range(1.2f, 2.6f), 0.10f, rng.range(0.35f, 0.65f), 8);
    }
}

// B. longitudinal frame ribs on both sides + torn deck edges: the exposed rib cage.
void buildRibCage(MeshData& m, Rng& rng) {
    const float levels[7] = {-2.9f, -1.8f, -0.7f, 0.4f, 1.5f, 2.6f, 3.5f};
    m.kind = surface_kind::kSteel;
    for (int side = -1; side <= 1; side += 2) {
        for (int li = 0; li < 7; ++li) {
            const float y = levels[li];
            float s = rng.range(4.0f, 12.0f);
            while (s < 138.0f) {
                const float s1 = std::min(138.0f, s + rng.range(7.0f, 20.0f));
                const float hb0 = halfBeam(s);
                const float hb1 = halfBeam(s1);
                const float bend = rng.range(-0.35f, 0.25f);
                beamBetween(m, L(side * (hb0 - 0.12f), y + rng.signedUnit() * 0.05f, s),
                            L(side * (hb1 - 0.12f + bend), y + rng.signedUnit() * 0.12f, s1),
                            glm::vec3(0.0f, 1.0f, 0.0f), 0.055f, 0.22f, rng.range(0.45f, 0.8f));
                s = s1 + rng.range(1.5f, 6.0f);
            }
        }
    }
    // exposed deck edges: three torn strips per side, protruding outboard
    m.kind = surface_kind::kDeck;
    for (int side = -1; side <= 1; side += 2) {
        for (int level = 0; level < 3; ++level) {
            const float y = 2.35f + 1.05f * (float)level + rng.range(-0.15f, 0.15f);
            for (int k = 0; k < 7; ++k) {
                const float s = 8.0f + 19.0f * (float)k + rng.range(-3.0f, 3.0f);
                if (s > 136.0f) break;
                tornSlab(m, rng, L(side * (halfBeam(s) - 0.70f), y, s), glm::vec3(side * 0.32f, 0.95f, 0.0f),
                         glm::vec3(0.0f, 0.0f, 1.0f), rng.range(2.6f, 5.0f), rng.range(0.7f, 1.5f), 0.075f,
                         rng.range(0.4f, 0.75f), 8);
            }
        }
    }
    // shell shards still hanging on the lower plating
    m.kind = surface_kind::kHull;
    for (int i = 0; i < 10; ++i) {
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const float s = rng.range(8.0f, 132.0f);
        tornSlab(m, rng, L(side * (halfBeam(s) - 0.35f), rng.range(-3.2f, -0.2f), s),
                 glm::vec3(side * 0.95f, 0.25f, 0.1f), glm::vec3(0.0f, 0.0f, 1.0f), rng.range(1.4f, 3.2f),
                 rng.range(0.8f, 2.0f), 0.08f, rng.range(0.45f, 0.8f), 8);
    }
}

// C. the collapsed deck pile on top.
void buildDeckPile(MeshData& m, Rng& rng) {
    // dark mass under the plates so the gaps never look through into the water
    m.kind = surface_kind::kVoid;
    for (int i = 0; i < 7; ++i) {
        const float s = 16.0f + 19.0f * (float)i + rng.range(-3.0f, 3.0f);
        Frame f;                                  // outline horizontal, thickness vertical
        f.o = L(rng.signedUnit() * 1.2f, 0.28f, s);
        f.x = glm::vec3(0.0f, 0.0f, 1.0f);        // outline u along the ship axis
        f.y = glm::vec3(1.0f, 0.0f, 0.0f);        // outline v athwartships
        f.z = glm::vec3(0.0f, 1.0f, 0.0f);        // extrusion = up
        std::vector<glm::vec2> dark;
        for (int k = 0; k < 9; ++k) {
            const float a = kTwoPi * ((float)k + 0.15f * rng.signedUnit()) / 9.0f;
            const float r = 0.60f + 0.40f * rng.next();
            dark.push_back(glm::vec2(std::cos(a) * 11.0f * r, std::sin(a) * halfBeam(s) * 0.72f * r));
        }
        prism(m, f, dark, 0.60f, 0.15f);
    }
    // loose layers of plates, sagging towards the middle; denser on the stern half so the
    // mass reads as one collapsed pile instead of a scattered field
    for (int i = 0; i < 46; ++i) {
        const float s = (i < 26) ? rng.range(6.0f, 84.0f) : rng.range(78.0f, 143.0f);
        const float hb = halfBeam(s);
        const float y = rng.range(0.6f, pileTopY(s));
        const float x = rng.signedUnit() * hb * rng.range(0.1f, 0.85f);
        const float tilt = rng.range(0.0f, 0.55f);
        const float ang = rng.range(0.0f, kTwoPi);
        const glm::vec3 n = glm::normalize(glm::vec3(std::cos(ang) * tilt, 1.0f, std::sin(ang) * tilt));
        m.kind = (i % 7 == 3) ? surface_kind::kSteel : surface_kind::kDeck;
        tornSlab(m, rng, L(x, y, s), n, glm::vec3(std::cos(ang + 1.57f), 0.0f, std::sin(ang + 1.57f)),
                 rng.range(3.2f, 7.5f), rng.range(2.2f, 6.0f), rng.range(0.07f, 0.13f),
                 rng.range(0.35f, 0.8f), 10);
    }
    // plates jammed in vertically: silhouette interest
    for (int i = 0; i < 7; ++i) {
        const float s = rng.range(14.0f, 132.0f);
        const float hb = halfBeam(s);
        m.kind = surface_kind::kSteel;
        tornSlab(m, rng, L(rng.signedUnit() * hb * 0.6f, pileTopY(s) - rng.range(0.5f, 2.2f), s),
                 glm::normalize(glm::vec3(rng.signedUnit() * 0.9f, rng.range(0.25f, 0.7f),
                                          rng.signedUnit() * 0.4f)),
                 glm::vec3(0.0f, 0.0f, 1.0f), rng.range(1.6f, 3.4f), rng.range(1.2f, 2.8f), 0.10f,
                 rng.range(0.5f, 0.85f), 8);
    }
}

// D. the counter stern: surviving frame ribs, deck edge, rudder, wing propellers.
void buildCounterStern(MeshData& m, Rng& rng) {
    m.kind = surface_kind::kSteel;
    const float y0s[8] = {-2.0f, -1.2f, -0.4f, 0.4f, 1.2f, 2.0f, 2.7f, 3.3f};
    for (int side = -1; side <= 1; side += 2) {
        for (int li = 0; li < 8; ++li) {
            std::vector<glm::vec3> path;
            for (int i = 0; i <= 9; ++i) {
                const float u = (float)i / 9.0f;
                const float s = 116.0f + 34.0f * u;
                const float lift = 1.15f * smooth01(0.25f, 1.0f, u);
                path.push_back(L(side * (halfBeam(s) - 0.10f),
                                 y0s[li] + lift + 0.25f * std::sin(6.0f * u + (float)li), s));
            }
            tube(m, path, 0.20f, 6, rng.range(0.4f, 0.7f));
        }
    }
    // straps wrapping the counter
    for (int i = 0; i < 3; ++i) {
        const float y = -1.2f + 1.7f * (float)i;
        std::vector<glm::vec3> path;
        for (int k = 0; k <= 8; ++k) {
            const float u = (float)k / 8.0f;
            const float s = 140.0f + 9.0f * (1.0f - std::pow(2.0f * u - 1.0f, 2.0f));
            const float hb = halfBeam(s) * 1.02f;
            path.push_back(L(-hb + 2.0f * u * hb, y + 0.4f * std::sin(3.1f * u), s));
        }
        tube(m, path, 0.14f, 5, rng.range(0.35f, 0.6f));
    }
    // deck edge around the counter, following the rounded plan
    m.kind = surface_kind::kDeck;
    for (int side = -1; side <= 1; side += 2) {
        for (int k = 0; k < 6; ++k) {
            const float s = 118.0f + 5.5f * (float)k;
            tornSlab(m, rng, L(side * (halfBeam(s) - 0.55f), deckEdgeY(s), s),
                     glm::vec3(side * 0.25f, 0.96f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 2.6f,
                     rng.range(0.7f, 1.4f), 0.075f, rng.range(0.4f, 0.7f), 8);
        }
    }
    // torn plan outline of the counter itself: thin plates following the curve
    for (int k = 0; k < 7; ++k) {
        const float u = (float)k / 6.0f;
        const float s = 143.0f + 6.5f * u;
        const glm::vec3 a = L(0.0f, deckEdgeY(s) - 0.15f + 0.35f * u, s);
        const float hb = halfBeam(s);
        if (hb < 0.6f) continue;
        tornSlab(m, rng, a, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), hb * 0.9f, 1.1f,
                 0.07f, rng.range(0.4f, 0.7f), 7);
    }
    // rudder: tapered plate hanging under the counter, half buried
    {
        m.kind = surface_kind::kSteel;
        Frame f;
        f.o = L(0.0f, -1.2f, 148.4f);
        f.z = glm::vec3(1.0f, 0.0f, 0.06f);   // thickness direction (athwartships)
        f.x = glm::vec3(0.0f, 0.0f, 1.0f);    // chord along the ship axis
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        std::vector<glm::vec2> rudder = {glm::vec2(-1.7f, -3.4f), glm::vec2(1.5f, -3.4f), glm::vec2(1.9f, -1.1f),
                                         glm::vec2(1.2f, 1.2f),   glm::vec2(0.2f, 2.2f),   glm::vec2(-1.5f, 1.4f),
                                         glm::vec2(-2.1f, -0.7f)};
        prism(m, f, rudder, 0.32f, rng.range(0.45f, 0.7f));
        cylinder(m, L(0.3f, 2.9f, 149.2f), L(0.0f, -4.0f, 148.2f), 0.36f, 0.30f, 8, rng.range(0.45f, 0.6f));
        beamBetween(m, L(0.2f, 0.2f, 148.4f), L(0.2f, 1.1f, 150.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.10f, 0.10f,
                    rng.range(0.45f, 0.65f));
    }
    // wing propellers half buried; the centre one is a buried stub
    propeller(m, rng, L(8.1f, -0.85f, 142.6f), glm::vec3(0.0f, 0.0f, 1.0f), 3.15f, 4, rng.range(0.55f, 0.75f), true);
    propeller(m, rng, L(-8.1f, -1.25f, 142.6f), glm::vec3(0.0f, 0.0f, 1.0f), 3.15f, 4, rng.range(0.55f, 0.75f), false);
    m.kind = surface_kind::kSteel;
    cylinder(m, L(0.0f, -1.9f, 145.4f), L(0.0f, -1.9f, 144.2f), 0.7f, 0.55f, 8, 0.6f);
    for (int side = -1; side <= 1; side += 2) {
        cylinder(m, L(side * 8.1f, -0.85f, 142.0f), L(side * 5.8f, -0.6f, 144.4f), 0.42f, 0.30f, 7, 0.55f);
    }
}

// E. the two exposed reciprocating-engine cylinders on top of the pile.
void buildEngines(MeshData& m, Rng& rng) {
    m.kind = surface_kind::kSteel;
    {
        Frame f;                       // bedplate
        f.o = L(0.0f, 3.10f, 40.5f);
        f.x = glm::vec3(1.0f, 0.0f, 0.0f);
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        f.z = glm::vec3(0.0f, 0.0f, 1.0f);
        box(m, f, glm::vec3(0.0f), glm::vec3(3.6f, 0.35f, 6.4f), rng.range(0.5f, 0.75f));
    }
    for (int side = -1; side <= 1; side += 2) {
        const float x = side * 2.35f;
        const glm::vec3 a = L(x, 4.30f, 35.4f);
        const glm::vec3 b = L(x, 5.05f, 44.6f);   // tilted up towards the stern
        cylinder(m, a, b, 1.24f, 1.18f, 14, rng.range(0.5f, 0.75f));
        const glm::vec3 axis = glm::normalize(b - a);
        cylinder(m, a - axis * 0.16f, a + axis * 0.16f, 1.34f, 1.34f, 14, rng.range(0.55f, 0.8f));
        cylinder(m, b - axis * 0.16f, b + axis * 0.16f, 1.34f, 1.34f, 14, rng.range(0.55f, 0.8f));
        cylinder(m, a - axis * 0.15f, a - axis * 0.15f - glm::vec3(0.0f, 0.0f, 1.75f), 0.22f, 0.18f, 7,
                 rng.range(0.4f, 0.65f));
        std::vector<glm::vec3> pipe = {L(x + side * 1.05f, 4.65f, 38.5f), L(x + side * 2.2f, 5.4f, 37.0f),
                                       L(x + side * 2.6f, 4.2f, 34.2f)};
        tube(m, pipe, 0.17f, 6, rng.range(0.4f, 0.6f));
    }
    cylinder(m, L(-4.6f, 3.4f, 47.5f), L(4.6f, 3.4f, 47.5f), 0.42f, 0.42f, 10, rng.range(0.5f, 0.7f));
}

// F. the debris band: big torn plates and beams on the mud around the piece.
void buildDebrisBand(MeshData& m, Rng& rng) {
    const glm::mat4 xf = placement();
    const float anchorMud = noise::seabedHeight(kAnchorX, kAnchorZ);
    for (int i = 0; i < 18; ++i) {
        const float s = rng.range(-26.0f, 180.0f);
        const float x = rng.signedUnit() * rng.range(18.0f, 44.0f);
        glm::vec3 local = L(x, 0.0f, s);
        // sit each plate on the local sediment
        const glm::vec3 world = glm::vec3(xf * glm::vec4(local, 1.0f));
        local.y = noise::seabedHeight(world.x, world.z) - anchorMud - kLiftY + rng.range(-0.35f, 0.10f);
        const float tilt = rng.range(0.15f, 1.1f);
        const float ang = rng.range(0.0f, kTwoPi);
        m.kind = (i % 4 == 0) ? surface_kind::kSteel : surface_kind::kHull;
        tornSlab(m, rng, local, glm::normalize(glm::vec3(std::cos(ang) * tilt, 1.0f, std::sin(ang) * tilt)),
                 glm::vec3(std::cos(ang + 1.57f), 0.0f, std::sin(ang + 1.57f)), rng.range(2.5f, 7.0f),
                 rng.range(1.6f, 4.5f), rng.range(0.08f, 0.14f), rng.range(0.35f, 0.75f), 9);
    }
    // big pieces ripped off the stern lie right next to it (the densest 40 m band)
    for (int i = 0; i < 9; ++i) {
        const float s = rng.range(-10.0f, 168.0f);
        const float x = rng.signedUnit() * rng.range(11.0f, 24.0f);
        glm::vec3 local = L(x, 0.0f, s);
        const glm::vec3 world = glm::vec3(xf * glm::vec4(local, 1.0f));
        local.y = noise::seabedHeight(world.x, world.z) - anchorMud - kLiftY;
        const float tilt = rng.range(0.25f, 1.2f);
        const float ang = rng.range(0.0f, kTwoPi);
        m.kind = (i % 3 == 0) ? surface_kind::kHull : surface_kind::kDeck;
        tornSlab(m, rng, local + glm::vec3(0.0f, rng.range(-0.1f, 0.9f), 0.0f),
                 glm::normalize(glm::vec3(std::cos(ang) * tilt, 1.0f, std::sin(ang) * tilt)),
                 glm::vec3(std::cos(ang + 1.57f), 0.0f, std::sin(ang + 1.57f)), rng.range(2.0f, 4.5f),
                 rng.range(1.2f, 3.0f), rng.range(0.08f, 0.14f), rng.range(0.4f, 0.8f), 8);
    }
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < 9; ++i) {
        const float s = rng.range(-20.0f, 172.0f);
        const float x = rng.signedUnit() * rng.range(16.0f, 40.0f);
        glm::vec3 a = L(x, 0.0f, s);
        const glm::vec3 world = glm::vec3(xf * glm::vec4(a, 1.0f));
        a.y = noise::seabedHeight(world.x, world.z) - anchorMud - kLiftY + rng.range(-0.2f, 0.1f);
        const glm::vec3 b = a + glm::vec3(rng.signedUnit() * 2.0f, rng.range(0.0f, 0.5f), rng.signedUnit() * 8.0f);
        beamBetween(m, a, b, glm::vec3(0.0f, 1.0f, 0.0f), 0.19f, 0.34f, rng.range(0.4f, 0.7f));
    }
}

}  // namespace

// =============================================================================
// placement / public API
// =============================================================================
glm::mat4 placement() {
    const float mud = noise::seabedHeight(kAnchorX, kAnchorZ);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(kAnchorX, mud + kLiftY, kAnchorZ));
    m = glm::rotate(m, kYawDeg * kDegToRad, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, kListDeg * kDegToRad, glm::vec3(0.0f, 0.0f, 1.0f));
    return m;
}

glm::vec3 worldFromLocal(const glm::vec3& local) { return glm::vec3(placement() * glm::vec4(local, 1.0f)); }

glm::vec3 localFromWorld(const glm::vec3& world) {
    return glm::vec3(glm::inverse(placement()) * glm::vec4(world, 1.0f));
}

MeshData build() {
    MeshData m;
    Rng rng(0x5E7A9u);

    buildBreak(m, rng);
    buildRibCage(m, rng);
    buildDeckPile(m, rng);
    buildCounterStern(m, rng);
    buildEngines(m, rng);
    buildDebrisBand(m, rng);

    // hanging rust columns off the pile and the deck-edge frames
    m.kind = surface_kind::kRusticle;
    for (int i = 0; i < 34; ++i) {
        const float s = rng.range(2.0f, 148.0f);
        const float hb = halfBeam(s);
        const float x = rng.signedUnit() * hb * rng.range(0.55f, 1.0f);
        const float top = rng.next() < 0.5f ? pileTopY(s) - rng.range(0.0f, 1.2f) : deckEdgeY(s);
        rustColumn(m, rng, L(x, top, s), rng.range(0.4f, 2.1f));
    }

    // local -> world
    const glm::mat4 xf = placement();
    const glm::mat3 rot(xf);
    for (Vertex& v : m.vertices) {
        v.position = glm::vec3(xf * glm::vec4(v.position, 1.0f));
        v.normal = glm::normalize(rot * v.normal);
    }
    return m;
}

bool insideSolid(const glm::vec3& worldPoint) { return signedDistance(worldPoint, nullptr) > 0.0f; }

float signedDistance(const glm::vec3& worldPoint, glm::vec3* outNormal) {
    const glm::vec3 local = localFromWorld(worldPoint);
    const float s = local.z;
    const float ax = std::fabs(local.x);
    const float sC = std::min(std::max(s, 0.0f), kLength);
    const float hb = halfBeam(sC) + kEdgeMargin;
    const float top = localTop(local.x, s);
    // Faces of the solid: top (pile), lateral (plan), tear (s = 0), counter (s = kLength).
    // The top face only exists inside the plan; outside the plan the nearest face is lateral.
    float sd = 1.0e9f;
    glm::vec3 n(0.0f, 1.0f, 0.0f);
    if (top > -1.0e8f) sd = top - local.y;
    const float dLat = hb - ax;
    if (dLat < sd) { sd = dLat; n = glm::vec3(local.x >= 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f); }
    const float dTear = s;
    if (dTear < sd) { sd = dTear; n = glm::vec3(0.0f, 0.0f, -1.0f); }
    const float dCounter = kLength - s;
    if (dCounter < sd) { sd = dCounter; n = glm::vec3(0.0f, 0.0f, 1.0f); }
    if (outNormal) {
        const glm::mat3 rot(placement());
        *outNormal = glm::normalize(rot * n);
    }
    return sd;
}

float solidTop(float worldX, float worldZ) {
    // iterate twice so the starboard list (which mixes local x and y into world x/z) is
    // accounted for: the first pass uses a mid-height guess for the local y.
    const glm::mat4 xf = placement();
    const float datum = xf[3].y;
    float localY = 3.0f;
    float topLocal = 0.0f;
    float localX = 0.0f, localS = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const glm::vec3 local = localFromWorld(glm::vec3(worldX, datum + localY, worldZ));
        localX = local.x;
        localS = local.z;
        topLocal = localTop(localX, localS);
        if (topLocal < -1.0e8f) return -1.0e9f;
        localY = topLocal;
    }
    const glm::vec3 world = glm::vec3(xf * glm::vec4(localX, topLocal, localS, 1.0f));
    return world.y;
}

}  // namespace stern