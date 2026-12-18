#include "scene/ads_gear.hpp"

#include "scene/geo.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// =============================================================================
// W2/M3 - ADS-12 first-person gear, built in CAMERA space (origin = eye, +X right,
// +Y up, -Z forward, metres).  See scene/ads_gear.hpp for the contract.
//
// Composition notes:
//   * The visor is a real aperture: the opening edge is an arched rectangle whose
//     projection sits a few percent inside the 55 deg / 16:9 frustum, so the dark
//     helmet interior reads as a vignette and corners bite in deeper than the sides.
//     A small tube swept around the opening gives the metal lip that catches the
//     suit lamps.
//   * Below the visor: the chest console's top edge (an angled slab at y ~ -0.23,
//     z ~ -0.49, i.e. the bottom ~10% of the frame) with vent slots and a hose.
//   * Both arms come in from the lower corners: left hand carries the hand-held
//     floodlight / water-jet tool (emissive lens), right hand is a three-finger claw.
// =============================================================================
namespace ads_gear {
namespace {

using namespace geo;

constexpr float kPiF = 3.14159265358979f;
constexpr float kDeg = kPiF / 180.0f;

// The suit is maintained aluminium/steel: almost no active rust.
constexpr float kWearShell = 0.10f;
constexpr float kWearDark = 0.24f;
constexpr float kWearTool = 0.16f;

glm::vec3 unitOr(const glm::vec3& v, const glm::vec3& fallback = glm::vec3(0.0f, 1.0f, 0.0f)) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

Frame frameY(const glm::vec3& origin, const glm::vec3& yAxis, const glm::vec3& xHint) {
    return frameFromY(origin, yAxis, xHint);
}

Frame frameZ(const glm::vec3& origin, const glm::vec3& zAxis, const glm::vec3& xHint) {
    Frame f;
    f.o = origin;
    f.z = unitOr(zAxis, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 x = xHint - f.z * glm::dot(xHint, f.z);
    if (glm::dot(x, x) < 1e-8f) {
        const glm::vec3 alt = std::abs(f.z.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        x = alt - f.z * glm::dot(alt, f.z);
    }
    f.x = unitOr(x);
    f.y = glm::cross(f.z, f.x);
    return f;
}

void addTorus(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, float radius, float minor,
              int nMajor, int nMinor, float wear) {
    const glm::vec3 a = unitOr(axis);
    const Frame f = frameZ(centre, a, std::abs(a.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                          : glm::vec3(1.0f, 0.0f, 0.0f));
    ring(m, f, radius, radius, minor, nMajor, nMinor, wear);
}

// Convenience wrappers for geo::tube (constant radius over a whole path, and the
// "same cap both ends" shorthand).  Declared as a full overload set so unqualified
// tube(...) calls resolve here and forward to geo::tube.
void tube(MeshData& m, const std::vector<glm::vec3>& path, float radius, int sides, float wear,
          bool caps = true) {
    geo::tube(m, path, std::vector<float>(path.size(), radius), sides, wear, caps, caps);
}
void tube(MeshData& m, const std::vector<glm::vec3>& path, float radius, int sides, float wear,
          bool capStart, bool capEnd) {
    geo::tube(m, path, std::vector<float>(path.size(), radius), sides, wear, capStart, capEnd);
}
void tube(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<float>& radii, int sides,
          float wear, bool caps) {
    geo::tube(m, path, radii, sides, wear, caps, caps);
}
void tube(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<float>& radii, int sides,
          float wear, bool capStart, bool capEnd, bool unitV = false) {
    geo::tube(m, path, radii, sides, wear, capStart, capEnd, unitV);
}

// Rounded armour segment between two joints (superellipse loft, so it reads as a
// moulded exosuit shell rather than a pipe).
void armourSegment(MeshData& m, const glm::vec3& a, const glm::vec3& b, float halfA, float halfB,
                   const glm::vec3& sideHint, int sections, int sides, float wear) {
    const glm::vec3 axis = b - a;
    const float len = glm::length(axis);
    if (len < 1e-4f) return;
    std::vector<glm::vec3> path;
    std::vector<glm::vec2> half;
    path.reserve((size_t)sections + 1);
    half.reserve((size_t)sections + 1);
    for (int i = 0; i <= sections; ++i) {
        const float t = (float)i / (float)sections;
        // slight barrel/belly in the middle of the segment
        const float bulge = 1.0f + 0.10f * std::sin(kPiF * t);
        path.push_back(glm::mix(a, b, t));
        half.push_back(glm::vec2(glm::mix(halfA, halfB, t) * bulge, glm::mix(halfA, halfB, t) * bulge));
    }
    loft(m, path, half, sideHint, sides, wear, true, true, 3.4f);
}

// Flat armour plate / panel in a frame.
void plate(MeshData& m, const Frame& f, const glm::vec3& centre, const glm::vec3& half, float wear) {
    box(m, f, centre, half, wear);
}

// A short hydraulic actuator (barrel + piston rod) between two joints.
void actuator(MeshData& m, const glm::vec3& a, const glm::vec3& b, float barrelR, float rodR,
              float wear) {
    const glm::vec3 axis = b - a;
    const float len = glm::length(axis);
    if (len < 1e-4f) return;
    const glm::vec3 dir = axis / len;
    const glm::vec3 mid = a + dir * (len * 0.58f);
    cylinder(m, a, mid, barrelR, barrelR * 0.9f, 8, wear, true);
    cylinder(m, mid, b, rodR, rodR, 6, kWearTool, true);
    addTorus(m, mid, dir, barrelR * 1.02f, barrelR * 0.22f, 8, 3, wear);
}

// ---------------------------------------------------------------------------
// helmet visor + chest console
// ---------------------------------------------------------------------------
// The frustum is 55 deg vertical / 16:9: at depth d the half height is
// kTanHalf*d and the half width kTanHalf*aspect*d.  The visor is built from
// projections backwards: pick the depth of the deep edge of the dark border and the
// fraction of the half-frame the border should start at, and the inner edge lands
// exactly there.  Corners are arched inward so the vignette bites in at the corners.
constexpr float kTanHalf = 0.6008657f;   // tan(31 deg): the ADS camera fovY is 62 deg
constexpr float kAspect = 16.0f / 9.0f;
constexpr float kBrowDepth = 0.32f;      // deep edge of the dark border (m in front of eye)
constexpr float kBrowNear = 0.20f;       // near edge (pulled toward the eye)
constexpr float kBrowStart = 0.915f;     // border starts at this fraction of the half frame

// inner edge of the top/bottom band at horizontal position x (arch: corners bite in)
glm::vec3 visorTopInner(float x, float side) {
    const float xn = x / 0.46f;
    const float y = side * kBrowStart * kBrowDepth * kTanHalf * (1.0f - 0.20f * xn * xn);
    return glm::vec3(x, y, -kBrowDepth);
}
// inner edge of the left/right band at vertical position y
glm::vec3 visorSideInner(float y, float side) {
    const float yn = y / 0.25f;
    const float x = side * kBrowStart * kBrowDepth * kTanHalf * kAspect * (1.0f - 0.16f * yn * yn);
    return glm::vec3(x, y, -kBrowDepth);
}

void buildVisorAperture(MeshData& m) {
    m.kind = surface_kind::kSuit;   // dark helmet interior
    const int steps = 10;

    // --- top + bottom bands: strips from the deep inner edge toward the eye ---------
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < steps; ++i) {
            const float x0 = -0.52f + 1.04f * (float)i / (float)steps;
            const float x1 = -0.52f + 1.04f * (float)(i + 1) / (float)steps;
            const glm::vec3 a = visorTopInner(x0, (float)side);
            const glm::vec3 b = visorTopInner(x1, (float)side);
            // near/outer edge: pulled toward the eye and further out of frame
            const glm::vec3 a2(a.x * 1.16f, a.y + (float)side * 0.135f, -kBrowNear);
            const glm::vec3 b2(b.x * 1.16f, b.y + (float)side * 0.135f, -kBrowNear);
            const glm::vec3 facing = unitOr(glm::vec3(0.0f, (float)-side * 0.8f, 0.6f));
            quadFacing(m, vertex(a, facing, glm::vec2(0.0f), kWearDark),
                       vertex(b, facing, glm::vec2(1.0f, 0.0f), kWearDark),
                       vertex(b2, facing, glm::vec2(1.0f, 1.0f), kWearDark),
                       vertex(a2, facing, glm::vec2(0.0f, 1.0f), kWearDark), facing);
        }
        // a chunky pad on the top band (top only): the brow edge detail
        if (side > 0) {
            m.kind = surface_kind::kSuit;
            for (int k = -1; k <= 1; k += 2) {
                const glm::vec3 c((float)k * 0.235f, 0.198f, -0.29f);
                const Frame f = frameZ(c, glm::vec3(0.0f, -0.75f, 0.66f), glm::vec3(1.0f, 0.0f, 0.0f));
                plate(m, f, glm::vec3(0.0f), glm::vec3(0.070f, 0.026f, 0.020f), 0.40f);
            }
            m.kind = surface_kind::kSuit;
        }
    }

    // --- left + right bands ------------------------------------------------------
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < steps; ++i) {
            const float y0 = -0.30f + 0.60f * (float)i / (float)steps;
            const float y1 = -0.30f + 0.60f * (float)(i + 1) / (float)steps;
            const glm::vec3 a = visorSideInner(y0, (float)side);
            const glm::vec3 b = visorSideInner(y1, (float)side);
            const glm::vec3 a2(a.x + (float)side * 0.12f, a.y * 1.15f, -kBrowNear);
            const glm::vec3 b2(b.x + (float)side * 0.12f, b.y * 1.15f, -kBrowNear);
            const glm::vec3 facing = unitOr(glm::vec3((float)-side * 0.8f, 0.0f, 0.6f));
            quadFacing(m, vertex(a, facing, glm::vec2(0.0f), kWearDark),
                       vertex(b, facing, glm::vec2(1.0f, 0.0f), kWearDark),
                       vertex(b2, facing, glm::vec2(1.0f, 1.0f), kWearDark),
                       vertex(a2, facing, glm::vec2(0.0f, 1.0f), kWearDark), facing);
        }
    }

    // --- metal lip around the aperture ------------------------------------------
    std::vector<glm::vec3> loop;
    const int arc = 12;
    for (int i = 0; i <= arc; ++i) {
        const float x = -0.46f + 0.92f * (float)i / (float)arc;
        loop.push_back(visorTopInner(x, 1.0f));
    }
    for (int i = 0; i <= arc; ++i) {
        const float y = 0.25f - 0.50f * (float)i / (float)arc;
        loop.push_back(visorSideInner(y, 1.0f));
    }
    for (int i = 0; i <= arc; ++i) {
        const float x = 0.46f - 0.92f * (float)i / (float)arc;
        loop.push_back(visorTopInner(x, -1.0f));
    }
    for (int i = 0; i <= arc; ++i) {
        const float y = -0.25f + 0.50f * (float)i / (float)arc;
        loop.push_back(visorSideInner(y, -1.0f));
    }
    loop.push_back(loop.front());
    m.kind = surface_kind::kSuit;   // dark visor lip (no bright ring around the view)
    tube(m, loop, 0.009f, 6, 0.18f, false, false);
    m.kind = surface_kind::kSuit;

    // --- chin guard + chest console ---------------------------------------------
    {
        // chin: a dark wedge under the aperture, visible along the bottom edge
        const glm::vec3 top(0.0f, -0.150f, -0.30f);
        const glm::vec3 down = unitOr(glm::vec3(0.0f, -0.75f, -0.66f));
        const Frame f = frameZ(top, down, glm::vec3(1.0f, 0.0f, 0.0f));
        plate(m, f, glm::vec3(0.0f, 0.075f, 0.0f), glm::vec3(0.26f, 0.062f, 0.028f), kWearDark);
    }
    {
        // chest console: top edge ~10% up from the bottom of the frame, panel running
        // away/down from it; the raised lip catches the suit lamps.
        const glm::vec3 top(0.0f, -0.245f, -0.480f);
        const glm::vec3 down = unitOr(glm::vec3(0.0f, -0.62f, -0.78f));
        const Frame f = frameZ(top, down, glm::vec3(1.0f, 0.0f, 0.0f));
        plate(m, f, glm::vec3(0.0f, 0.012f, 0.150f), glm::vec3(0.30f, 0.012f, 0.150f), kWearShell);
        m.kind = surface_kind::kSuitAmber;
        plate(m, f, glm::vec3(0.0f, -0.006f, 0.006f), glm::vec3(0.30f, 0.014f, 0.012f), 0.40f);
        m.kind = surface_kind::kSuit;
        // three instrument recesses on the visible face
        for (int i = 0; i < 3; ++i) {
            const float x = -0.13f + 0.13f * (float)i;
            const Frame g = frameZ(f.point(glm::vec3(x, -0.014f, 0.075f)), down, glm::vec3(1.0f, 0.0f, 0.0f));
            plate(m, g, glm::vec3(0.0f), glm::vec3(0.040f, 0.006f, 0.030f), kWearDark);
        }
        // hoses running off both ends of the console
        m.kind = surface_kind::kSuit;
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 a = f.point(glm::vec3((float)side * 0.26f, 0.0f, 0.03f));
            const glm::vec3 b = f.point(glm::vec3((float)side * 0.38f, -0.02f, 0.10f));
            tube(m, {a, b}, 0.016f, 6, 0.30f, true, false);
        }
    }
}

// ---------------------------------------------------------------------------
// left arm: armoured suit arm + hand-held floodlight / water-jet tool
// ---------------------------------------------------------------------------
constexpr glm::vec3 rigOffset(-.212f,-.184f,.030f);
constexpr glm::vec3 leftElbow(-.300f,-.300f,-.480f);
constexpr glm::vec3 leftWrist(-.200f,-.120f,-.680f);
glm::vec3 toolDirection(){return unitOr({.120f,.095f,-1.f});}
glm::vec3 toolGrip(){return leftWrist+unitOr(leftWrist-leftElbow)*.055f-glm::vec3(0,.010f,0);}
void buildLeftArmGeometry(MeshData& m) {
    m.kind = surface_kind::kSuit;   // dark exosuit shell
    const glm::vec3 shoulder(-0.330f, -0.500f, -0.260f);
    const glm::vec3 elbow=leftElbow, wrist=leftWrist;
    const glm::vec3 armDir = unitOr(elbow - shoulder);
    const glm::vec3 foreDir = unitOr(wrist - elbow);

    // shoulder pauldron: big rounded shell that reads at the lower-left edge
    {
        const glm::vec3 outN = unitOr(glm::vec3(-0.30f, 0.55f, 0.78f));
        const Frame f = frameZ(shoulder, outN, glm::vec3(0.0f, 0.0f, -1.0f));
        plate(m, f, glm::vec3(0.0f), glm::vec3(0.105f, 0.078f, 0.062f), kWearShell);
        plate(m, f, glm::vec3(0.0f, 0.0f, -0.075f), glm::vec3(0.084f, 0.058f, 0.020f), kWearDark);
        addTorus(m, shoulder + armDir * 0.03f, armDir, 0.074f, 0.015f, 12, 4, kWearTool);
    }
    // upper arm + elbow
    armourSegment(m, shoulder + armDir * 0.06f, elbow, 0.065f, 0.055f, glm::vec3(1.0f, 0.0f, 0.0f), 4, 12,
                  0.42f);
    addTorus(m, glm::mix(shoulder, elbow, 0.55f), armDir, 0.063f, 0.010f, 10, 3, 0.35f);
    addTorus(m, elbow, armDir, 0.057f, 0.018f, 12, 4, 0.38f);
    // forearm: the chunky gauntlet
    armourSegment(m, elbow + foreDir * 0.02f, wrist, 0.076f, 0.062f, glm::vec3(1.0f, 0.0f, 0.0f), 4, 12,
                  0.42f);
    for (int i = 0; i < 3; ++i) {
        const float t = 0.22f + 0.24f * (float)i;
        addTorus(m, glm::mix(elbow, wrist, t), foreDir, 0.074f - 0.005f * (float)i, 0.009f, 12, 3, 0.36f);
    }
    addTorus(m, wrist, foreDir, 0.064f, 0.014f, 12, 4, 0.38f);
    // elbow actuator (upper arm to wrist)
    actuator(m, glm::mix(shoulder, elbow, 0.65f) + glm::vec3(-0.055f, 0.015f, 0.030f),
             glm::mix(elbow, wrist, 0.35f) + glm::vec3(-0.045f, 0.010f, 0.030f), 0.030f, 0.014f, kWearTool);
    // cable loom along the outside of the arm
    tube(m, {shoulder + glm::vec3(-0.05f, 0.03f, 0.02f), glm::mix(shoulder, elbow, 0.6f) + glm::vec3(-0.075f, 0.02f, 0.025f),
             elbow + glm::vec3(-0.075f, 0.02f, 0.02f), glm::mix(elbow, wrist, 0.55f) + glm::vec3(-0.085f, 0.02f, 0.02f),
             wrist + glm::vec3(-0.06f, 0.02f, 0.02f)},
         {0.014f, 0.014f, 0.014f, 0.013f, 0.012f}, 5, kWearDark, true, false);

    // --- hand-held tool ------------------------------------------------------
    const glm::vec3 toolDir=toolDirection(), grip=toolGrip();
    const glm::vec3 toolUp = unitOr(glm::vec3(0.0f, 1.0f, 0.0f) - toolDir * toolDir.y);
    const Frame tool = frameY(grip, toolDir, toolUp);
    m.kind = surface_kind::kSuit;
    // fist wrapping the handle
    plate(m, frameY(grip, foreDir, toolUp), glm::vec3(0.0f), glm::vec3(0.050f, 0.055f, 0.042f), kWearShell);
    // body: ribbed cylinder with a rear cap
    lathe(m, tool,
          {glm::vec2(0.030f, -0.115f), glm::vec2(0.043f, -0.100f), glm::vec2(0.043f, -0.060f),
           glm::vec2(0.050f, -0.055f), glm::vec2(0.043f, -0.050f), glm::vec2(0.043f, 0.010f),
           glm::vec2(0.050f, 0.018f), glm::vec2(0.043f, 0.026f), glm::vec2(0.043f, 0.080f),
           glm::vec2(0.050f, 0.088f), glm::vec2(0.046f, 0.096f)},
          12, kWearTool, false);
    // forward bezel + the lamp lens (the tool is a light source, so the lens glows)
    m.kind = surface_kind::kSuitAmber;
    addTorus(m, tool.point(glm::vec3(0.0f, 0.104f, 0.0f)), toolDir, 0.045f, 0.010f, 14, 3, kWearShell);
    m.kind = surface_kind::kEmissive;
    lathe(m, frameY(tool.point(glm::vec3(0.0f, 0.106f, 0.0f)), toolDir, toolUp),
          {glm::vec2(0.036f, 0.0f), glm::vec2(0.036f, -0.010f), glm::vec2(0.0f, -0.006f)}, 14, 0.0f, false);
    m.kind = surface_kind::kSuit;
    // water-jet nozzle under the lamp head
    {
        const glm::vec3 nozzle = grip + toolDir * 0.16f + glm::vec3(0.0f, -0.050f, 0.0f);
        cylinder(m, nozzle, nozzle + toolDir * 0.070f, 0.013f, 0.009f, 8, kWearTool, true);
        addTorus(m, nozzle + toolDir * 0.070f, toolDir, 0.010f, 0.003f, 8, 3, kWearShell);
    }
    // lamp housing on top of the tool body (with cooling fins)
    {
        const glm::vec3 base = grip + toolDir * 0.02f + toolUp * 0.048f;
        const Frame lamp = frameY(base, toolDir, toolUp);
        m.kind = surface_kind::kSuitAmber;   // warm painted lamp housing
        lathe(m, lamp, {glm::vec2(0.030f, -0.010f), glm::vec2(0.038f, 0.005f), glm::vec2(0.038f, 0.070f),
                        glm::vec2(0.032f, 0.080f)},
              10, kWearShell, false);
        m.kind = surface_kind::kSuit;
        // two cable ties from the lamp back to the gauntlet
        tube(m, {base + glm::vec3(0.0f, 0.0f, 0.10f), wrist + glm::vec3(0.02f, 0.03f, -0.02f)}, 0.010f, 4,
             kWearDark, true, false);
    }
    // grip hand: three finger blocks curled around the handle
    for (int i = 0; i < 3; ++i) {
        const glm::vec3 f = grip + toolDir * (-0.045f + 0.035f * (float)i) + toolUp * (-0.020f);
        const Frame ff = frameY(f, toolUp, toolDir);
        plate(m, ff, glm::vec3(0.0f), glm::vec3(0.020f, 0.028f, 0.020f), kWearShell);
    }
}

// ---------------------------------------------------------------------------
// right arm: armoured suit arm + three-finger manipulator claw
// ---------------------------------------------------------------------------
void buildRightArmGeometry(MeshData& m) {
    m.kind = surface_kind::kSuit;   // dark exosuit shell
    const glm::vec3 shoulder(0.330f, -0.500f, -0.260f);
    const glm::vec3 elbow(0.300f, -0.300f, -0.480f);
    const glm::vec3 armDir = unitOr(elbow - shoulder);

    // shoulder + upper arm
    {
        const glm::vec3 outN = unitOr(glm::vec3(0.30f, 0.55f, 0.78f));
        const Frame f = frameZ(shoulder, outN, glm::vec3(0.0f, 0.0f, -1.0f));
        plate(m, f, glm::vec3(0.0f), glm::vec3(0.105f, 0.078f, 0.062f), kWearShell);
        plate(m, f, glm::vec3(0.0f, 0.0f, -0.075f), glm::vec3(0.084f, 0.058f, 0.020f), kWearDark);
        addTorus(m, shoulder + armDir * 0.03f, armDir, 0.074f, 0.015f, 12, 4, kWearTool);
    }
    armourSegment(m, shoulder + armDir * 0.06f, elbow, 0.065f, 0.055f, glm::vec3(1.0f, 0.0f, 0.0f), 4, 12,
                  0.42f);
    addTorus(m, glm::mix(shoulder, elbow, 0.55f), armDir, 0.063f, 0.010f, 10, 3, 0.35f);
    addTorus(m, elbow, armDir, 0.057f, 0.018f, 12, 4, 0.38f);
    geo::blob(m,elbow,{.069f,.069f,.069f},.015f,108u,9,15,kWearTool);
    tube(m,{shoulder+glm::vec3(.04f,.022f,0),elbow+glm::vec3(.062f,.02f,0)},.012f,6,kWearDark,true);
}

}  // namespace

MeshData buildHelmetFrame() {
    MeshData m;
    m.kind = surface_kind::kSteel;
    buildVisorAperture(m);   // includes the chin guard and chest console
    return m;
}

glm::vec3 nozzle() {
    return toolGrip()+toolDirection()*.230f-glm::vec3(0,.050f,0)+rigOffset;
}
MeshData buildLeftArm() {
    MeshData m;
    m.kind = surface_kind::kSteel;
    buildLeftArmGeometry(m);
    return m;
}

// Local +Y points down the hydraulic shaft. All collars have constant
// radius and the fingers pivot at the pins rather than scaling shut.
std::array<MeshData,JointCount> manipulator() {
    std::array<MeshData,JointCount> parts;
    using V=glm::vec3;
    const V y(0,1,0);
    for(int i=0;i<3;++i){
        auto& p=parts[size_t(i)];
        float radius=.069f-.012f*i;
        p.kind=surface_kind::kSuit;
        geo::lathe(p,Frame{},{{radius,.0f},{radius,1.f}},16,kWearTool,false);
        p.kind=i==0?surface_kind::kSuitAmber:surface_kind::kSuit;
        for(float k:{.07f,.83f,.94f})
            cylinder(p,y*k,y*(k+.045f),radius+.005f,radius+.005f,16,kWearShell,true);
        for(float s:{-1.f,1.f}){
            V hose{s*radius,0,0};
            cylinder(p,hose+.109f*y,hose+.83f*y,.007f,.007f,7,kWearDark,true);
        }
    }
    auto& w=parts[Wrist];
    w.kind=surface_kind::kSuit;
    geo::blob(w,{0,0,0},{.064f,.064f,.064f},.015f,18u,10,15,kWearTool);
    geo::lathe(w,Frame{},{{.063f,.012f},{.068f,.04f},{.053f,.065f},{.063f,.083f},{.062f,.101f}},18,kWearShell);
    w.kind=surface_kind::kSuitAmber;
    addTorus(w,y*.043f,y,.068f,.0041f,18,6,kWearTool);
    addTorus(w,y*.085f,y,.064f,.005f,18,6,kWearTool);
    for(int i=0;i<3;++i){
        auto& p=parts[Finger0+i];
        const V zero(0),mid(.029f,.084f,0),tip(.003f,.145f,0);
        p.kind=surface_kind::kSuit;
        cylinder(p,{0,0,-.025f},{0,0,.025f},.021f,.021f,12,kWearTool,true);
        p.kind=surface_kind::kSuitAmber;
        tube(p,{zero,mid,tip},{.019f,.016f,.012f},9,kWearShell,true,true);
        p.kind=surface_kind::kSuit;
        cylinder(p,mid-V(0,0,.019f),mid+V(0,0,.019f),.016f,.016f,10,kWearTool,true);
        plate(p,frameY(tip,unitOr(tip-mid),{1,0,0}),{0,.002f,0},{.011f,.014f,.014f},kWearDark);
    }
    return parts;
}

Actuators reach(glm::vec3 tip,float grip) {
    using V=glm::vec3;
    const V elbow{.48f,-.47f,-.454f};
    const V dir=unitOr(tip-elbow,{0,0,-1});
    const float span=std::max(.061f,glm::length(tip-elbow)-.245f);
    const V wrist=elbow+dir*span;
    const auto axis=frameFromY(wrist,dir,V(0,1,0));
    auto matrix=[](V o,V x,V y,V z) {
        return glm::mat4(glm::vec4(x,0),glm::vec4(y,0),glm::vec4(z,0),glm::vec4(o,1));
    };
    Actuators pose;
    for(int i=0;i<3;++i) {
        const float length=span/(3.f-2.f*.14f);
        pose[size_t(i)]=matrix(elbow+dir*(i*.86f*length),axis.x,length*dir,axis.z);
    }
    pose[Wrist]=matrix(wrist,axis.x,dir,axis.z);
    const float angle=glm::clamp(grip,0.f,1.f)*.33f-.061f;
    for(int i=0;i<3;++i){
        const float a=kTwoPi*i/3.f+1.05f;
        const V x=axis.x*std::cos(a)+axis.z*std::sin(a);
        const V pivot=wrist+.10f*dir+.051f*x;
        pose[Finger0+i]=matrix(pivot,x*std::cos(angle)+dir*std::sin(angle),
                              dir*std::cos(angle)-x*std::sin(angle),glm::cross(x,dir));
    }
    return pose;
}

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;
    const MeshData helmet = buildHelmetFrame();
    MeshData left = buildLeftArm();
    MeshData right;
    buildRightArmGeometry(right);
    // Clear the centre of the sightline. Right elbow matches reach().
    for(auto& v:left.vertices) v.position+=rigOffset;
    for(auto& v:right.vertices) v.position+=glm::vec3(.18f,-.17f,.026f);
    m.vertices.reserve(helmet.vertices.size() + left.vertices.size() + right.vertices.size());
    m.indices.reserve(helmet.indices.size() + left.indices.size() + right.indices.size());
    m.append(helmet);
    m.append(left);
    m.append(right);
    return m;
}

}  // namespace ads_gear
