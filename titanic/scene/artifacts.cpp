#include "scene/artifacts.hpp"
#include "scene/geo.hpp"
#include "scene/interior_boiler.hpp"
#include "scene/interior_marconi.hpp"
#include "scene/interior_stairs.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// ===========================================================================
// W4 pickup artifacts. Every item is built in LOCAL space around its anchor; the
// registry (pickups()) carries the world anchor, interaction radius and mesh. The
// scene uploads each mesh as its own draw item so a collected item can be hidden.
// Geometry is styled like the rest of the wreck (rusted steel, kDeck silt on tops,
// kVoid for dark openings) and stays low-poly: each item is a close-up prop.
// ===========================================================================
namespace artifacts {
namespace {

constexpr float kDeg = 0.01745329252f;

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline Vertex vtx(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float wear) {
    return geo::vertex(p, n, uv, clamp01(wear));
}

float wearNoise(const glm::vec3& p, float base, float salt) {
    const float a = geo::fbm2(p.x * 1.7f + salt, p.z * 1.7f - salt * 0.7f, 3);
    const float b = geo::fbm2(p.y * 2.3f + 11.0f, p.x * 1.1f + salt * 1.3f, 2);
    return clamp01(base + 0.45f * (a - 0.45f) + 0.2f * (b - 0.5f));
}

geo::Frame uprightFrame(const glm::vec3& o, float yawDeg) {
    const float y = yawDeg * kDeg;
    geo::Frame f;
    f.o = o;
    f.x = glm::vec3(std::cos(y), 0.0f, -std::sin(y));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(y), 0.0f, std::cos(y));
    return f;
}

geo::Frame tiltedFrame(const glm::vec3& o, float yawDeg, float rollDeg, float pitchDeg) {
    const float y = yawDeg * kDeg, r = rollDeg * kDeg, pt = pitchDeg * kDeg;
    const glm::vec3 ex(std::cos(y), 0.0f, -std::sin(y));
    const glm::vec3 ey(0.0f, 1.0f, 0.0f);
    geo::Frame f;
    f.o = o;
    f.x = ex * std::cos(r) + ey * std::sin(r);
    f.y = ey * std::cos(r) - ex * std::sin(r);
    f.z = glm::cross(f.x, f.y);
    const glm::vec3 ny = f.y * std::cos(pt) + f.z * std::sin(pt);
    const glm::vec3 nz = f.z * std::cos(pt) - f.y * std::sin(pt);
    f.y = ny;
    f.z = nz;
    return f;
}

// little box helper in a local frame (frame origin is the pickup anchor)
void localBox(MeshData& m, const geo::Frame& f, const glm::vec3& centre, const glm::vec3& half, float wear) {
    geo::box(m, f, centre, half, wear);
}

// ===========================================================================
// 1. the ship's bell: cast bronze bell on its hanger, slightly askew
// ===========================================================================
void buildBell(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // hanger rod up to the beam (the stairs room keeps the transverse beam itself)
    geo::tube(m, {glm::vec3(0.0f, 0.58f, 0.0f), glm::vec3(0.0f, 0.30f, 0.0f)}, 0.028f, 5, 0.55f, true);
    // crown loop
    {
        geo::Frame rf = geo::frameFromY(glm::vec3(0.0f, 0.27f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                                        glm::vec3(1.0f, 0.0f, 0.0f));
        geo::ring(m, rf, 0.075f, 0.075f, 0.024f, 10, 4, 0.5f);
    }
    // the bell body: a lathe from the mouth plane up to the crown
    const geo::Frame f = uprightFrame(glm::vec3(0.0f), 26.0f);
    const std::vector<glm::vec2> profile = {{0.335f, -0.30f}, {0.345f, -0.27f}, {0.315f, -0.16f},
                                            {0.265f, -0.03f}, {0.215f, 0.08f},  {0.165f, 0.17f},
                                            {0.120f, 0.235f}, {0.070f, 0.275f}, {0.0f, 0.29f}};
    geo::lathe(m, f, profile, 18, 0.42f, true);
    // three cast bands around the waist
    for (int i = 0; i < 3; ++i) {
        const float y = -0.21f + 0.075f * (float)i;
        const float r = 0.335f - 0.028f * (float)i;
        geo::Frame rf;
        rf.o = f.point(glm::vec3(0.0f, y, 0.0f));
        rf.x = glm::vec3(1.0f, 0.0f, 0.0f);
        rf.y = glm::vec3(0.0f, 0.0f, 1.0f);
        rf.z = glm::vec3(0.0f, -1.0f, 0.0f);
        geo::ring(m, rf, r, r, 0.010f, 16, 4, 0.5f);
    }
    // dark inside + clapper
    m.kind = surface_kind::kVoid;
    geo::blob(m, f.point(glm::vec3(0.0f, -0.20f, 0.0f)), glm::vec3(0.26f, 0.06f, 0.26f), 0.05f, 7u, 3, 10, 0.0f);
    m.kind = surface_kind::kSteel;
    geo::tube(m, {f.point(glm::vec3(0.0f, -0.22f, 0.0f)), f.point(glm::vec3(0.0f, -0.44f, 0.0f))}, 0.035f, 5, 0.45f, true);
    geo::blob(m, f.point(glm::vec3(0.0f, -0.47f, 0.0f)), glm::vec3(0.065f, 0.08f, 0.065f), 0.2f, 9u, 4, 7, 0.5f);
    // foundry mark: a small raised plate on the shoulder
    geo::box(m, f, glm::vec3(0.225f, 0.02f, 0.10f), glm::vec3(0.010f, 0.035f, 0.06f), 0.6f);
}

// ===========================================================================
// 2. the boiler-room nameplate: cast brass plate in a bolted frame
// ===========================================================================
void buildBoilerPlate(MeshData& m) {
    // local: +X right, +Y up, the plate front faces -Z (it hangs on the aft bulkhead
    // and is read from forward), matching interior_boiler::nameplatePos().
    m.kind = surface_kind::kSteel;
    // dark backing/mount plate bolted to the bulkhead
    geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f), glm::vec3(0.0f, 0.0f, 0.035f),
             glm::vec3(0.72f, 0.44f, 0.028f), 0.30f);
    // four stand-offs
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            geo::cylinder(m, glm::vec3(0.50f * (float)sx, 0.30f * (float)sy, 0.010f),
                          glm::vec3(0.50f * (float)sx, 0.30f * (float)sy, 0.085f), 0.030f, 0.030f, 6, 0.45f, true);
        }
    }
    // the brass plate itself, proud of the backing
    const glm::vec3 c(0.0f, 0.0f, -0.045f);
    geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f), c + glm::vec3(0.0f, 0.0f, -0.090f),
             glm::vec3(0.62f, 0.34f, 0.020f), 0.88f);
    geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f), c + glm::vec3(0.0f, 0.0f, -0.112f),
             glm::vec3(0.66f, 0.38f, 0.008f), 0.70f);   // raised bevel rim
    // engraved lettering: a wide title line + three text rows with a number block
    m.kind = surface_kind::kSteel;
    geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f), c + glm::vec3(-0.04f, 0.235f, -0.125f),
             glm::vec3(0.42f, 0.030f, 0.006f), 0.10f);
    for (int i = 0; i < 3; ++i) {
        geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f),
                 c + glm::vec3(-0.13f, 0.105f - 0.085f * (float)i, -0.125f), glm::vec3(0.30f, 0.017f, 0.006f), 0.10f);
        geo::box(m, uprightFrame(glm::vec3(0.0f), 0.0f),
                 c + glm::vec3(0.32f, 0.105f - 0.085f * (float)i, -0.125f), glm::vec3(0.09f, 0.017f, 0.006f), 0.10f);
    }
    // founder's crest: a small hexagon-ish boss
    geo::blob(m, c + glm::vec3(-0.42f, -0.20f, -0.115f), glm::vec3(0.045f, 0.045f, 0.012f), 0.1f, 3u, 4, 8, 0.6f);
    // corner bolts through the plate
    m.kind = surface_kind::kSteel;
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            geo::cylinder(m, c + glm::vec3(0.545f * (float)sx, 0.305f * (float)sy, -0.130f),
                          c + glm::vec3(0.545f * (float)sx, 0.305f * (float)sy, -0.160f), 0.026f, 0.024f, 6, 0.18f, true);
        }
    }
}
// ===========================================================================
// 3. the Marconi-room telegraph coil: a bench tuner with the coil on its rod
// ===========================================================================
void buildMarconiCoil(MeshData& m) {
    const geo::Frame f = tiltedFrame(glm::vec3(0.0f), 24.0f, 3.0f, 0.0f);
    m.kind = surface_kind::kTimber;
    // wooden base board + feet
    localBox(m, f, glm::vec3(0.0f, -0.185f, 0.0f), glm::vec3(0.31f, 0.022f, 0.20f), 0.55f);
    for (int sx = -1; sx <= 1; sx += 2) {
        localBox(m, f, glm::vec3(0.26f * (float)sx, -0.205f, 0.0f), glm::vec3(0.035f, 0.018f, 0.19f), 0.5f);
    }
    m.kind = surface_kind::kBronze;
    // brass end plates carrying the coil rod
    for (int sx = -1; sx <= 1; sx += 2) {
        localBox(m, f, glm::vec3(0.265f * (float)sx, -0.02f, 0.0f), glm::vec3(0.018f, 0.135f, 0.155f), 0.62f);
        for (int sz = -1; sz <= 1; sz += 2) {
            geo::cylinder(m, f.point(glm::vec3(0.265f * (float)sx, 0.095f, 0.125f * (float)sz)),
                          f.point(glm::vec3(0.265f * (float)sx, 0.125f, 0.125f * (float)sz)), 0.016f, 0.014f, 6, 0.3f, true);
        }
    }
    // helical winding around the horizontal rod (axis = local X)
    std::vector<glm::vec3> helix;
    const int turns = 19, perTurn = 23;
    const float radius = 0.105f, x0 = -0.235f, x1 = 0.235f;
    for (int i = 0; i <= turns * perTurn; ++i) {
        const float t = (float)i / (float)(turns * perTurn);
        const float a = geo::kTwoPi * (float)turns * t;
        helix.push_back(f.point(glm::vec3(x0 + (x1 - x0) * t, 0.045f + std::cos(a) * radius,
                                          std::sin(a) * radius)));
    }
    geo::tube(m,helix,.0081f,7,.37f,false);
    for(float side:{-1.f,1.f}) {
        auto axis=f.x*side;
        auto p=f.point({.266f*side,.045f,0});
        auto frame=geo::frameFromY(p,axis,f.y);
        geo::lathe(m,frame,{{.094f,-.028f},{.117f,-.017f},{.117f,.016f},{.103f,.023f},
                            {.049f,.024f},{.044f,.043f},{.023f,.058f}},26,.42f);
        for(int j=0;j<6;++j) {
            float a=j*geo::kTwoPi/6.f;
            auto pin=frame.point({.072f*std::sin(a),.021f,.072f*std::cos(a)});
            geo::cylinder(m,pin,pin+.011f*axis,.008f,.007f,6,.53f);
        }
    }
    m.kind=surface_kind::kSteel;
    // the rod through the coil + slider knob
    geo::cylinder(m, f.point(glm::vec3(-0.30f, 0.045f, 0.0f)), f.point(glm::vec3(0.30f, 0.045f, 0.0f)), 0.013f,
                  0.013f, 6, 0.4f, true);
    geo::cylinder(m, f.point(glm::vec3(0.10f, 0.045f, 0.0f)), f.point(glm::vec3(0.10f, 0.135f, 0.0f)), 0.020f,
                  0.018f, 6, 0.5f, true);
    geo::blob(m, f.point(glm::vec3(0.10f, 0.155f, 0.0f)), glm::vec3(0.032f, 0.028f, 0.032f), 0.15f, 5u, 4, 7, 0.4f);
    // selector lever and its quadrant
    localBox(m, f, glm::vec3(-0.16f, -0.145f, 0.145f), glm::vec3(0.07f, 0.010f, 0.045f), 0.6f);
    geo::cylinder(m, f.point(glm::vec3(-0.16f, -0.14f, 0.145f)), f.point(glm::vec3(-0.19f, -0.02f, 0.20f)), 0.012f,
                  0.010f, 5, 0.5f, true);
    geo::blob(m, f.point(glm::vec3(-0.19f, -0.01f, 0.20f)), glm::vec3(0.025f, 0.025f, 0.025f), 0.1f, 8u, 3, 7, 0.4f);
    // small engraved maker's plate on the base front edge
    localBox(m, f, glm::vec3(0.02f, -0.145f, -0.19f), glm::vec3(0.10f, 0.020f, 0.008f), 0.8f);
}

// ===========================================================================
// 4. the compass binnacle from the compass platform (s = 144)
// ===========================================================================
void buildBinnacle(MeshData& m) {
    const geo::Frame f = tiltedFrame(glm::vec3(0.0f), -20.0f, 6.0f, 0.0f);
    m.kind = surface_kind::kSteel;
    // brass base plate and its bolts
    localBox(m, f, glm::vec3(0.0f, -0.305f, 0.0f), glm::vec3(0.215f, 0.018f, 0.215f), 0.62f);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            geo::cylinder(m, f.point(glm::vec3(0.165f * (float)sx, -0.322f, 0.165f * (float)sz)),
                          f.point(glm::vec3(0.165f * (float)sx, -0.290f, 0.165f * (float)sz)), 0.020f, 0.018f, 6,
                          0.35f, true);
        }
    // turned pedestal
    const std::vector<glm::vec2> ped = {{0.20f, -0.30f}, {0.20f, -0.245f}, {0.135f, -0.17f},
                                        {0.115f, -0.08f}, {0.145f, -0.05f}};
    geo::lathe(m, f, ped, 14, 0.55f, false);
    // the binnacle drum
    const std::vector<glm::vec2> drum = {{0.215f, -0.055f}, {0.222f, 0.02f}, {0.210f, 0.095f}};
    geo::lathe(m, f, drum, 16, 0.6f, false);
    // domed brass hood + finial
    const std::vector<glm::vec2> hood = {{0.235f, 0.095f}, {0.230f, 0.155f}, {0.185f, 0.215f},
                                         {0.115f, 0.265f}, {0.045f, 0.292f}, {0.0f, 0.298f}};
    geo::lathe(m, f, hood, 16, 0.5f, true);
    geo::blob(m, f.point(glm::vec3(0.0f, 0.315f, 0.0f)), glm::vec3(0.032f, 0.035f, 0.032f), 0.1f, 3u, 4, 7, 0.4f);
    // the compass window: dark glass in a brass rim on the forward face
    m.kind = surface_kind::kVoid;
    geo::blob(m, f.point(glm::vec3(0.0f, 0.045f, -0.205f)), glm::vec3(0.105f, 0.085f, 0.020f), 0.08f, 6u, 4, 10,
              0.0f);
    m.kind = surface_kind::kSteel;
    {
        geo::Frame rf;
        rf.o = f.point(glm::vec3(0.0f, 0.045f, -0.215f));
        rf.x = f.x;
        rf.y = f.y;
        rf.z = glm::cross(rf.x, rf.y);
        geo::ring(m, rf, 0.118f, 0.100f, 0.018f, 14, 4, 0.45f);
    }
    // gimbal rings (vertical, fore-aft and athwartships)
    {
        geo::Frame g1;
        g1.o = f.point(glm::vec3(0.0f, 0.02f, 0.0f));
        g1.x = f.x;
        g1.y = f.y;
        g1.z = glm::cross(g1.x, g1.y);
        geo::ring(m, g1, 0.245f, 0.245f, 0.012f, 16, 4, 0.5f);
        geo::Frame g2;
        g2.o = f.point(glm::vec3(0.0f, 0.02f, 0.0f));
        g2.x = f.z;
        g2.y = f.y;
        g2.z = glm::cross(g2.x, g2.y);
        geo::ring(m, g2, 0.255f, 0.255f, 0.012f, 16, 4, 0.5f);
    }
    // the two compensating spheres on their brass arms
    for (int sx = -1; sx <= 1; sx += 2) {
        geo::cylinder(m, f.point(glm::vec3(0.20f * (float)sx, 0.04f, 0.0f)),
                      f.point(glm::vec3(0.29f * (float)sx, 0.06f, 0.0f)), 0.016f, 0.014f, 6, 0.5f, true);
        geo::blob(m, f.point(glm::vec3(0.315f * (float)sx, 0.065f, 0.0f)), glm::vec3(0.095f, 0.095f, 0.095f), 0.06f,
                  11u + (uint32_t)(sx + 1), 5, 9, 0.45f);
    }
    // hood handle
    geo::ring(m, f, 0.06f, 0.06f, 0.012f, 8, 4, 0.5f);
}

// ===========================================================================
// 5. the safe from the forward cargo hold (side quest)
// ===========================================================================
void buildSafe(MeshData& m) {
    // same orientation as the wreck of the cargo hold: door faces forward-inboard
    const geo::Frame f = tiltedFrame(glm::vec3(0.0f), -152.0f, 5.0f, 2.0f);
    m.kind = surface_kind::kSteel;
    const glm::vec3 half(0.44f, 0.44f, 0.38f);
    // body: five panels, the door is the local +z face
    for (int axis = 0; axis < 3; ++axis) {
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            if (axis == 2 && sgn > 0) continue;
            const float th = 0.035f;
            glm::vec3 h(0.0f), off(0.0f);
            if (axis == 0) {
                h = glm::vec3(th, half.y - th, half.z - th);
                off = glm::vec3((float)sgn * (half.x - th), 0.0f, 0.0f);
            } else if (axis == 1) {
                h = glm::vec3(half.x - th, th, half.z - th);
                off = glm::vec3(0.0f, (float)sgn * (half.y - th), 0.0f);
            } else {
                h = glm::vec3(half.x - th, half.y - th, th);
                off = glm::vec3(0.0f, 0.0f, (float)sgn * (half.z - th));
            }
            geo::box(m, f, off, h, 0.40f + 0.2f * (float)(sgn + 1));
        }
    }
    // door plate, slightly ajar (bent in at the top)
    {
        const geo::Frame df = tiltedFrame(f.point(glm::vec3(0.0f, 0.0f, half.z)), -152.0f, 5.0f, 6.0f);
        geo::box(m, df, glm::vec3(0.0f), glm::vec3(half.x - 0.06f, half.y - 0.06f, 0.030f), 0.35f);
        geo::box(m, df, glm::vec3(0.0f, 0.0f, -0.035f), glm::vec3(half.x - 0.03f, half.y - 0.03f, 0.020f), 0.5f);
        for (int hh = -1; hh <= 1; hh += 2) {
            geo::cylinder(m, df.point(glm::vec3(-half.x + 0.07f, 0.28f * (float)hh, 0.03f)),
                          df.point(glm::vec3(-half.x + 0.07f, 0.40f * (float)hh, 0.03f)), 0.035f, 0.035f, 6, 0.6f, true);
        }
        // combination dial
        geo::Frame dial;
        dial.o = df.point(glm::vec3(0.10f, 0.02f, 0.07f));
        dial.z = glm::normalize(df.z);
        dial.x = glm::normalize(glm::cross(dial.z, df.y));
        dial.y = glm::cross(dial.z, dial.x);
        geo::ring(m, dial, 0.105f, 0.105f, 0.018f, 12, 4, 0.7f);
        geo::cylinder(m, dial.o, dial.o + dial.z * 0.035f, 0.055f, 0.048f, 8, 0.65f, true);
        for (int sp = 0; sp < 3; ++sp) {
            const float ang = geo::kTwoPi * (float)sp / 3.0f;
            geo::cylinder(m, dial.o, dial.o + dial.x * (std::cos(ang) * 0.10f) + dial.y * (std::sin(ang) * 0.10f),
                          0.010f, 0.008f, 4, 0.7f, true);
        }
        // handle + keyhole plate
        geo::tube(m, {df.point(glm::vec3(0.26f, -0.14f, 0.05f)), df.point(glm::vec3(0.26f, -0.14f, 0.16f)),
                      df.point(glm::vec3(0.26f, -0.26f, 0.16f))}, 0.022f, 5, 0.6f, true);
        geo::box(m, df, glm::vec3(-0.20f, -0.14f, 0.05f), glm::vec3(0.05f, 0.07f, 0.012f), 0.6f);
    }
    // feet
    for (int fx = -1; fx <= 1; fx += 2)
        for (int fz = -1; fz <= 1; fz += 2) {
            geo::box(m, f, glm::vec3(0.33f * (float)fx, -half.y - 0.06f, 0.28f * (float)fz),
                     glm::vec3(0.07f, 0.07f, 0.07f), 0.5f);
        }
    // side handles
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        geo::Frame rf;
        rf.o = f.point(glm::vec3((float)sgn * (half.x + 0.03f), 0.18f, 0.0f));
        rf.z = glm::normalize(f.x * (float)sgn);
        rf.x = glm::normalize(glm::cross(rf.z, f.y));
        rf.y = glm::cross(rf.z, rf.x);
        geo::ring(m, rf, 0.12f, 0.10f, 0.020f, 10, 4, 0.6f);
    }
}

// The Marconi room models only the bench mount + clamp; the induction coil itself is this
// pickup, at the anchor exported by scene/interior_marconi.cpp.
// Compass platform: s = 144, base x = -3.6, platform top y = deckSurfaceY - 0.06 + 1.34.
const glm::vec3 kCompassBinnaclePos(-3.15f, 22.79f, 138.15f);
const glm::vec3 kSafePos(4.05f, -1.47f, 52.60f);

}  // namespace

std::vector<Pickup> pickups() {
    std::vector<Pickup> out;
    out.reserve(5);
    auto add = [&](const char* id, const char* name, const glm::vec3& pos, float radius, auto builder) {
        Pickup p;
        p.id = id;
        p.name = name;
        p.position = pos;
        p.radius = radius;
        builder(p.mesh);
        // Bake the world anchor into the mesh: every other scene builder is world-space and
        // scene.cpp draws pickups with an identity model. PickupInfo.position stays the
        // interaction anchor; if the integration later uses model = translate(position),
        // remove this offset loop (it would double-shift).
        for (Vertex& v : p.mesh.vertices) v.position += pos;
        logger::info("artifacts: %-18s %-22s pos (%.2f %.2f %.2f)  %zu tris", id, name, pos.x, pos.y, pos.z,
                     p.mesh.triangles());
        out.push_back(std::move(p));
    };
    add("ship_bell", "Ship's Bell", interior_stairs::keyItemPosition(), 1.20f, buildBell);
    add("boiler_nameplate", "Boiler Nameplate", interior_boiler::nameplatePos(), 0.95f, buildBoilerPlate);
    add("marconi_coil", "Marconi Coil", interior_marconi::keyItemPosition(), 1.00f, buildMarconiCoil);
    add("compass_binnacle", "Compass Binnacle", kCompassBinnaclePos, 1.10f, buildBinnacle);
    add("safe", "Safe", kSafePos, 1.25f, buildSafe);
    size_t total = 0;
    for (const Pickup& p : out) total += p.mesh.triangles();
    logger::info("artifacts: %zu pickups, %zu tris total", out.size(), total);
    return out;
}

}  // namespace artifacts
