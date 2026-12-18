#include "scene/argonaut.hpp"

#include "scene/geo.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// =============================================================================
// DSV ARGONAUT - the three-person submersible that hovers over the wreck and
// carries the floodlights that light the site.
//
// Built in LOCAL space: origin at the centre of the 3.0 m pressure sphere, +Y up,
// -Z forward. The independently aimed lamp bank hangs above the site.
// The scene places this mesh at the Argus light position:
// the Argus spot light sits exactly at the LOCAL ORIGIN, so the visible lamp heads
// and viewports live on the -Z / -Y side of the vehicle.
//
// Layout (all metres):
//   * 3.0 m pressure sphere, equatorial + two latitude seams, flattened bottom
//     with the lock ring / bell hatch under it.
//   * two viewports in the front face (+/-0.45 x, -0.15 y, r 0.22) and one small
//     top-front viewport; recessed dark glass, raised steel rims, bolt rings.
//   * conning tower (r 0.5, 0.35 high) on top with the bell hatch, handwheel,
//     antenna mast (1.2 m) and a sensor pod.
//   * two HMI flood heads (r 0.16, 0.3 long) + two small LED lamps on a lamp bar
//     under the front: the big lights of the whole scene, so they are built as
//     visible machinery (yoke, ribbed housing, bezel, dark lens), not glow cards.
//   * four vertical thruster ducts (shrouded rings r 0.35, three-bladed rotors)
//     hanging from a square exostructure frame at the lower corners.
//   * two landing skids with feet + cross braces, tool basket and grab rails.
//   * two folded manipulator arms (three segments + hydraulic actuators + a
//     three-finger claw), stowed against the front sides.
//   * the umbilical: strain-relieved cable curving up and aft ~20 m into the dark.
//
// Every face is emitted with geo::quadFacing / geo::triFacing so normals point
// outward. The final assembly assigns the active vessel its own paint materials.
// =============================================================================
namespace argonaut {
namespace {

using namespace geo;

constexpr float kPiF = 3.14159265358979f;
constexpr float kDeg = kPiF / 180.0f;
constexpr float kSphereR = 1.5f;

// The vehicle is a working, maintained machine: nearly no active rust.
constexpr float kWearBody = 0.20f;
constexpr float kWearClean = 0.10f;
constexpr float kWearBracket = 0.26f;

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------
glm::vec3 unitOr(const glm::vec3& v, const glm::vec3& fallback = glm::vec3(0.0f, 1.0f, 0.0f)) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

// Frame whose local +Y is yAxis (for lathes / tubes along an axis).
Frame frameY(const glm::vec3& origin, const glm::vec3& yAxis, const glm::vec3& xHint) {
    return frameFromY(origin, yAxis, xHint);
}

// Frame whose local +Z is zAxis (for rings: geo::ring lays its major circle in
// the frame's local XY plane, so this puts the ring perpendicular to zAxis).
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

// Point on the pressure sphere in direction dir.
glm::vec3 sphereSurface(const glm::vec3& dir) { return unitOr(dir) * kSphereR; }

// Convenience wrappers around geo::tube.  Declaring them here (all of them, so the
// unqualified name resolves to this overload set) keeps the builders readable: a
// constant radius for the whole path and the "same cap both ends" shorthand.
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

// Torus whose major circle lies in the plane perpendicular to axis.
void addTorus(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, float radius, float minor,
              int nMajor, int nMinor, float wear) {
    const Frame f = frameZ(centre, axis, std::abs(unitOr(axis).y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                                        : glm::vec3(1.0f, 0.0f, 0.0f));
    ring(m, f, radius, radius, minor, nMajor, nMinor, wear);
}

// A ring of bolt heads sitting on a tangent-plane frame (frame local +Y = outward).
void addBoltRing(MeshData& m, const Frame& tangent, float radius, int count, float boltR, float depth,
                 float wear) {
    for (int i = 0; i < count; ++i) {
        const float a = kTwoPi * (float)i / (float)count;
        const glm::vec3 p = tangent.point(glm::vec3(std::cos(a) * radius, 0.0f, std::sin(a) * radius));
        cylinder(m, p - tangent.y * 0.004f, p + tangent.y * depth, boltR, boltR * 0.82f, 6, wear, true);
    }
}

// Small navigation / marker light: a little housing with an EMISSIVE lens disc.
// (surface_kind::kEmissive makes the shader output radiance directly, so it blooms.)
void addMarkerLight(MeshData& m, const glm::vec3& position, const glm::vec3& dir, float housingR,
                    float wear) {
    const glm::vec3 n = unitOr(dir);
    const Frame f = frameY(position, n, std::abs(n.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                             : glm::vec3(1.0f, 0.0f, 0.0f));
    lathe(m, f,
          {glm::vec2(housingR * 0.85f, 0.0f), glm::vec2(housingR, housingR * 0.5f),
           glm::vec2(housingR, housingR * 1.4f)},
          8, wear, false);
    m.kind = surface_kind::kEmissive;
    lathe(m, f, {glm::vec2(housingR * 0.80f, housingR * 1.4f), glm::vec2(housingR * 0.45f, housingR * 1.75f),
                 glm::vec2(0.0f, housingR * 1.85f)},
          8, 0.0f, false);
    m.kind = surface_kind::kSteel;
}

// Catmull-Rom point through p1 at t in [0,1] within the p0..p3 window.
glm::vec3 catmull(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3,
                  float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

// Resample a control polyline as a smooth catmull-rom curve with perSegment steps.
std::vector<glm::vec3> smoothPath(const std::vector<glm::vec3>& ctrl, int perSegment) {
    std::vector<glm::vec3> out;
    if (ctrl.size() < 2) return ctrl;
    out.reserve(ctrl.size() * (size_t)perSegment);
    for (size_t i = 0; i + 1 < ctrl.size(); ++i) {
        const glm::vec3& p0 = ctrl[i > 0 ? i - 1 : 0];
        const glm::vec3& p1 = ctrl[i];
        const glm::vec3& p2 = ctrl[i + 1];
        const glm::vec3& p3 = ctrl[i + 2 < ctrl.size() ? i + 2 : ctrl.size() - 1];
        for (int k = 0; k < perSegment; ++k) {
            out.push_back(catmull(p0, p1, p2, p3, (float)k / (float)perSegment));
        }
    }
    out.push_back(ctrl.back());
    return out;
}

// ---------------------------------------------------------------------------
// pressure sphere + viewports
// ---------------------------------------------------------------------------
void buildPressureSphere(MeshData& m) {
    m.kind = surface_kind::kSteel;

    // Flattened bottom (cut plane y = -1.18), bell-hatch lock ring protruding below.
    const float cutY = -1.18f;
    const float cutR = std::sqrt(std::max(0.01f, kSphereR * kSphereR - cutY * cutY));
    const float cutTheta = std::asin(cutY / kSphereR);   // radians, negative

    std::vector<glm::vec2> profile;
    profile.push_back(glm::vec2(0.00f, -1.355f));   // bell-hatch bottom face
    profile.push_back(glm::vec2(0.28f, -1.355f));
    profile.push_back(glm::vec2(0.40f, -1.335f));
    profile.push_back(glm::vec2(0.40f, cutY));      // lock-ring skirt outer wall
    profile.push_back(glm::vec2(cutR, cutY));       // flat annular bottom face (normal down)
    const int sphereSteps = 34;
    for (int i = 1; i <= sphereSteps; ++i) {
        const float a = cutTheta + (84.0f * kDeg - cutTheta) * (float)i / (float)sphereSteps;
        profile.push_back(glm::vec2(kSphereR * std::cos(a), kSphereR * std::sin(a)));
    }
    profile.push_back(glm::vec2(0.10f, 1.4967f));
    lathe(m, frameY(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
          profile, 64, kWearBody, true);

    // Welded seams: equatorial girth seam plus two latitude seams.
    addTorus(m, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), kSphereR, 0.020f, 40, 5, kWearClean);
    addTorus(m, glm::vec3(0.0f, 0.75f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
             std::sqrt(kSphereR * kSphereR - 0.75f * 0.75f), 0.013f, 32, 4, kWearClean);
    addTorus(m, glm::vec3(0.0f, -0.72f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
             std::sqrt(kSphereR * kSphereR - 0.72f * 0.72f), 0.013f, 32, 4, kWearClean);

    // Lock-ring bolts on the flat bottom annulus + a skirt seam.
    addTorus(m, glm::vec3(0.0f, cutY, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.40f, 0.022f, 20, 4,
             kWearClean);
    for (int i = 0; i < 8; ++i) {
        const float a = kTwoPi * (float)i / 8.0f;
        const glm::vec3 p(std::cos(a) * 0.62f, cutY + 0.01f, std::sin(a) * 0.62f);
        cylinder(m, p, p - glm::vec3(0.0f, 0.045f, 0.0f), 0.030f, 0.026f, 6, kWearBracket, true);
    }
}

// One viewport: recessed dark glass, steel hole wall, raised rim ring, bolt ring.
void addViewport(MeshData& m, const glm::vec3& dir, const glm::vec3& xHint, float glassR, float rimR,
                 float rimMinor, int boltCount) {
    const glm::vec3 n = unitOr(dir);
    const glm::vec3 p = n * kSphereR;
    const Frame f = frameY(p - n * 0.02f, n, xHint);   // local +Y = outward

    // hole wall (normals point inward toward the glass - correct for a recess)
    m.kind = surface_kind::kSteel;
    lathe(m, f, {glm::vec2(glassR, 0.03f), glm::vec2(glassR, -0.10f)}, 20, kWearClean, false);
    // dark glass disc at the bottom of the recess
    m.kind = surface_kind::kVoid;
    lathe(m, f, {glm::vec2(glassR, -0.10f), glm::vec2(0.0f, -0.10f)}, 20, 0.0f, false);
    // raised steel rim
    m.kind = surface_kind::kSteel;
    addTorus(m, p + n * 0.030f, n, rimR, rimMinor, 20, 6, kWearClean);
    addBoltRing(m, f, rimR + 0.055f, boltCount, 0.020f, 0.030f, kWearBracket);
}

void buildViewports(MeshData& m) {
    // Two main viewports in the nose, symmetric about the centreline.
    const float zFront = -std::sqrt(kSphereR * kSphereR - 0.45f * 0.45f - 0.15f * 0.15f);
    for (int side = -1; side <= 1; side += 2) {
        addViewport(m, glm::vec3((float)side * 0.45f, -0.15f, zFront), glm::vec3(0.0f, 1.0f, 0.0f),
                    0.215f, 0.252f, 0.030f, 8);
    }
    // Small top-front viewport (conning position).
    addViewport(m, unitOr(glm::vec3(0.06f, 0.62f, -0.78f)), glm::vec3(0.0f, 0.78f, 0.62f), 0.145f,
                0.178f, 0.024f, 6);
}

// ---------------------------------------------------------------------------
// conning tower, hatch, masts
// ---------------------------------------------------------------------------
void buildConningTower(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const Frame up = frameY(glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f));

    // tower shell: buried flange, straight barrel, top flange
    lathe(m, up,
          {glm::vec2(0.66f, 1.14f), glm::vec2(0.66f, 1.20f), glm::vec2(0.52f, 1.24f),
           glm::vec2(0.52f, 1.56f), glm::vec2(0.58f, 1.60f), glm::vec2(0.58f, 1.66f),
           glm::vec2(0.36f, 1.68f)},
          20, kWearBody, false);
    addTorus(m, glm::vec3(0.0f, 1.59f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.56f, 0.018f, 20, 4,
             kWearClean);

    // bell hatch on top (domed disc, hinge lug)
    lathe(m, frameY(glm::vec3(0.0f, 1.68f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)),
          {glm::vec2(0.34f, 0.0f), glm::vec2(0.34f, 0.035f), glm::vec2(0.30f, 0.065f),
           glm::vec2(0.20f, 0.085f), glm::vec2(0.0f, 0.095f)},
          20, kWearBody, false);
    {
        const Frame h = frameY(glm::vec3(0.28f, 1.70f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        box(m, h, glm::vec3(0.10f, 0.03f, 0.0f), glm::vec3(0.10f, 0.045f, 0.13f), kWearBracket);
    }
    // hatch handwheel: rim + three spokes + hub
    {
        const glm::vec3 hub(0.0f, 1.79f, 0.0f);
        addTorus(m, hub, glm::vec3(0.0f, 1.0f, 0.0f), 0.115f, 0.014f, 16, 4, kWearClean);
        cylinder(m, hub, hub + glm::vec3(0.0f, 0.05f, 0.0f), 0.035f, 0.030f, 8, kWearClean, true);
        for (int i = 0; i < 3; ++i) {
            const float a = kTwoPi * (float)i / 3.0f;
            const glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
            const Frame s = frameZ(hub, d, glm::vec3(0.0f, 1.0f, 0.0f));
            box(m, s, glm::vec3(0.0f, 0.02f, 0.0f), glm::vec3(0.115f, 0.012f, 0.012f), kWearClean);
        }
    }

    // antenna mast (1.2 m) with a yard and a whip antenna
    tube(m, {{0.14f, 1.72f, 0.16f}, {0.16f, 2.30f, 0.18f}, {0.20f, 2.92f, 0.20f}},
         {0.030f, 0.024f, 0.018f}, 6, kWearClean, true, true);
    blob(m, glm::vec3(0.205f, 2.94f, 0.20f), glm::vec3(0.045f, 0.055f, 0.045f), 0.25f, 7u, 4, 6,
         kWearClean);
    cylinder(m, glm::vec3(0.06f, 2.55f, 0.18f), glm::vec3(0.42f, 2.55f, 0.20f), 0.014f, 0.010f, 5,
             kWearClean, true);
    // mast-head all-round light: white marker visible from below as a small glare point
    addMarkerLight(m, glm::vec3(0.205f, 2.955f, 0.20f), glm::vec3(0.0f, 1.0f, 0.0f), 0.040f, kWearClean);
    addMarkerLight(m, glm::vec3(0.205f, 2.90f, 0.20f), glm::vec3(0.0f, -1.0f, 0.0f), 0.040f, kWearClean);
    tube(m, {{0.02f, 1.72f, 0.32f}, {-0.02f, 2.25f, 0.42f}, {-0.06f, 2.85f, 0.55f}}, 0.008f, 4,
         kWearClean, false);

    // sensor pod on the front of the tower
    {
        const glm::vec3 a(0.30f, 1.38f, -0.30f);
        const glm::vec3 b = a + unitOr(glm::vec3(0.05f, -0.35f, -0.94f)) * 0.34f;
        const Frame pod = frameY(a, unitOr(b - a), glm::vec3(1.0f, 0.0f, 0.0f));
        lathe(m, pod, {glm::vec2(0.055f, 0.0f), glm::vec2(0.075f, 0.05f), glm::vec2(0.075f, 0.24f),
                       glm::vec2(0.062f, 0.30f), glm::vec2(0.0f, 0.31f)},
              12, kWearBody, false);
        m.kind = surface_kind::kVoid;
        lathe(m, frameY(b, pod.y, glm::vec3(1.0f, 0.0f, 0.0f)),
              {glm::vec2(0.050f, 0.0f), glm::vec2(0.050f, -0.012f), glm::vec2(0.0f, -0.012f)}, 12, 0.0f,
              false);
        m.kind = surface_kind::kSteel;
        box(m, frameY(a - pod.y * 0.02f, pod.y, glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(0.0f),
            glm::vec3(0.05f, 0.03f, 0.05f), kWearBracket);
    }

    // grab rail around the tower front
    tube(m, {{-0.58f, 1.40f, -0.18f}, {-0.40f, 1.44f, -0.62f}, {0.0f, 1.46f, -0.76f},
             {0.40f, 1.44f, -0.62f}, {0.58f, 1.40f, -0.18f}},
         0.020f, 5, kWearClean, false);
}

// ---------------------------------------------------------------------------
// lamp rig: two HMI flood heads + two LED lamps
// ---------------------------------------------------------------------------
void addYokeLamp(MeshData& m, const glm::vec3& pivot, const glm::vec3& dir, float bodyR, float bodyLen,
                 float wear) {
    const glm::vec3 d = unitOr(dir);
    const glm::vec3 up = unitOr(glm::vec3(0.0f, 1.0f, 0.0f) - d * d.y);
    const glm::vec3 side = glm::cross(d, up);
    const Frame axis = frameY(pivot, d, up);

    // pivot block on the lamp bar
    box(m, frameY(pivot, up, side), glm::vec3(0.0f), glm::vec3(0.10f, 0.09f, 0.10f), kWearBracket);
    // two yoke arms
    for (int s = -1; s <= 1; s += 2) {
        const Frame arm = frameY(pivot + d * 0.17f + side * ((float)s * 0.185f), d, up);
        box(m, arm, glm::vec3(0.0f), glm::vec3(0.17f, 0.022f, 0.030f), kWearBracket);
    }
    // ribbed lamp housing
    m.kind = surface_kind::kSteel;
    const std::vector<glm::vec2> housing = {
        glm::vec2(bodyR * 0.62f, 0.02f), glm::vec2(bodyR, 0.05f),  glm::vec2(bodyR, 0.10f),
        glm::vec2(bodyR * 1.12f, 0.11f), glm::vec2(bodyR, 0.12f), glm::vec2(bodyR, 0.19f),
        glm::vec2(bodyR * 1.12f, 0.20f), glm::vec2(bodyR, 0.21f), glm::vec2(bodyR, bodyLen - 0.02f),
        glm::vec2(bodyR * 0.94f, bodyLen)};
    lathe(m, axis, housing, 16, wear, false);
    // cooling fins around the housing
    for (int i = 0; i < 6; ++i) {
        const float a = kTwoPi * (float)i / 6.0f;
        const glm::vec3 radial = up * std::cos(a) + side * std::sin(a);
        const Frame fin = frameY(pivot + d * (bodyLen * 0.55f) + radial * (bodyR * 1.06f), d, up);
        box(m, fin, glm::vec3(0.0f), glm::vec3(bodyLen * 0.24f, 0.010f, 0.045f), wear);
    }
    // bezel, recess wall, then the glowing lens itself: this is the light source of the
    // whole scene, so the lens face is an emissive surface that blooms on camera.
    addTorus(m, pivot + d * (bodyLen + 0.005f), d, bodyR * 0.92f, 0.022f, 16, 5, kWearClean);
    {
        const Frame lens = frameY(pivot + d * (bodyLen + 0.012f), d, up);
        lathe(m, lens, {glm::vec2(bodyR * 0.86f, 0.0f), glm::vec2(bodyR * 0.86f, -0.035f)}, 16, kWearClean,
              false);
        m.kind = surface_kind::kEmissive;
        lathe(m, lens, {glm::vec2(bodyR * 0.84f, -0.035f), glm::vec2(bodyR * 0.58f, -0.02f),
                        glm::vec2(0.0f, -0.014f)},
              16, 0.0f, false);
        m.kind = surface_kind::kSteel;
    }
    // cable conduit from the housing back to the sphere
    const glm::vec3 back = pivot - d * 0.02f + up * (bodyR * 0.9f);
    tube(m, {back, back + up * 0.35f - d * 0.28f, back + up * 0.62f - d * 0.42f}, 0.024f, 6, kWearClean,
         true, false);
}

void buildLampRig(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // lamp bar under the nose, following the sphere
    tube(m, {{-1.02f, -0.66f, -0.88f}, {-0.55f, -0.90f, -1.08f}, {0.0f, -1.00f, -1.14f},
             {0.55f, -0.90f, -1.08f}, {1.02f, -0.66f, -0.88f}},
         0.048f, 8, kWearClean, true);
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side;
        // HMI flood head: big, angled down-forward
        const glm::vec3 pivot(sx * 0.62f, -1.02f, -1.06f);
        addYokeLamp(m, pivot, glm::vec3(sx * 0.16f, -0.62f, -0.77f), 0.160f, 0.30f, kWearBody);
        // bracket from the sphere down to the lamp bar
        const glm::vec3 anchor = sphereSurface(glm::vec3(sx * 0.55f, -0.62f, -0.78f));
        tube(m, {anchor, anchor + glm::vec3(sx * 0.10f, -0.22f, -0.10f), pivot},
             {0.045f, 0.040f, 0.038f}, 6, kWearBracket, true, false);
        // small LED work lamp further out
        const glm::vec3 led = sphereSurface(glm::vec3(sx * 0.78f, -0.52f, -0.72f)) + glm::vec3(0.0f, -0.10f, 0.0f);
        const glm::vec3 ledDir = unitOr(glm::vec3(sx * 0.30f, -0.52f, -0.80f));
        cylinder(m, led, led + ledDir * 0.20f, 0.062f, 0.058f, 10, kWearBody, true);
        addTorus(m, led + ledDir * 0.20f, ledDir, 0.056f, 0.014f, 10, 4, kWearClean);
        {
            const Frame ledLens = frameY(led + ledDir * 0.205f, ledDir, glm::vec3(sx, 0.0f, 0.0f));
            lathe(m, ledLens, {glm::vec2(0.050f, 0.0f), glm::vec2(0.050f, -0.02f)}, 10, kWearClean, false);
            m.kind = surface_kind::kEmissive;
            lathe(m, ledLens, {glm::vec2(0.048f, -0.02f), glm::vec2(0.030f, -0.01f), glm::vec2(0.0f, -0.008f)},
                  10, 0.0f, false);
            m.kind = surface_kind::kSteel;
        }
        // bracket for the LED lamp
        tube(m, {led, sphereSurface(glm::vec3(sx * 0.72f, -0.45f, -0.66f))}, 0.030f, 5, kWearBracket, true,
             false);
    }
    // small forward sonar dome under the nose
    {
        const glm::vec3 dir = unitOr(glm::vec3(0.0f, -0.62f, -0.54f));
        const glm::vec3 c = dir * (kSphereR - 0.02f);
        lathe(m, frameY(c, dir, glm::vec3(1.0f, 0.0f, 0.0f)),
              {glm::vec2(0.17f, 0.0f), glm::vec2(0.16f, 0.06f), glm::vec2(0.12f, 0.12f),
               glm::vec2(0.0f, 0.15f)},
              12, kWearBody, false);
    }
    // two small camera pods high on the nose
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side;
        const glm::vec3 p = sphereSurface(glm::vec3(sx * 0.58f, 0.44f, -1.10f));
        const glm::vec3 dir = unitOr(glm::vec3(sx * 0.10f, -0.12f, -1.0f));
        const Frame f = frameY(p, dir, glm::vec3(1.0f, 0.0f, 0.0f));
        lathe(m, f, {glm::vec2(0.055f, 0.0f), glm::vec2(0.075f, 0.04f), glm::vec2(0.075f, 0.16f),
                     glm::vec2(0.060f, 0.19f)},
              10, kWearBody, false);
        m.kind = surface_kind::kVoid;
        lathe(m, frameY(p + dir * 0.19f, dir, glm::vec3(1.0f, 0.0f, 0.0f)),
              {glm::vec2(0.045f, 0.0f), glm::vec2(0.045f, -0.015f), glm::vec2(0.0f, -0.015f)}, 10, 0.0f,
              false);
        m.kind = surface_kind::kSteel;
    }
}

// ---------------------------------------------------------------------------
// thruster ducts + exostructure frame
// ---------------------------------------------------------------------------
void addThrusterDuct(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, float tiltSign) {
    const glm::vec3 a = unitOr(axis);
    const Frame duct = frameY(centre - a * 0.10f, a, tiltSign >= 0.0f ? glm::vec3(1.0f, 0.0f, 0.0f)
                                                                    : glm::vec3(0.0f, 0.0f, 1.0f));
    m.kind=surface_kind::kSubTrim;
    // shroud: a thick band with rounded lips
    lathe(m, duct,
          {glm::vec2(0.335f, 0.0f), glm::vec2(0.400f, 0.0f), glm::vec2(0.400f, 0.20f),
           glm::vec2(0.335f, 0.20f)},
          20, kWearBody, false);
    lathe(m, duct, {glm::vec2(0.335f, 0.20f), glm::vec2(0.335f, 0.0f)}, 20, kWearBody, false);   // inner wall
    addTorus(m, centre + a * 0.10f, a, 0.355f, 0.040f, 20, 5, kWearBody);
    addTorus(m, centre - a * 0.10f, a, 0.355f, 0.040f, 20, 5, kWearBody);

    m.kind=surface_kind::kSteel;
    // three-bladed rotor on a hub
    const glm::vec3 hubCentre = centre - a * 0.01f;
    lathe(m, frameY(hubCentre - a * 0.05f, a, glm::vec3(1.0f, 0.0f, 0.0f)),
          {glm::vec2(0.105f, 0.0f), glm::vec2(0.105f, 0.05f), glm::vec2(0.075f, 0.09f),
           glm::vec2(0.055f, 0.12f)},
          10, kWearClean, false);
    cylinder(m, hubCentre - a * 0.10f, hubCentre + a * 0.04f, 0.032f, 0.032f, 6, kWearClean, true);
    for (int i = 0; i < 3; ++i) {
        const float ang = kTwoPi * (float)i / 3.0f;
        const Frame base = frameZ(hubCentre, a, glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::vec3 radial = base.x * std::cos(ang) + base.y * std::sin(ang);
        const glm::vec3 tangent = -base.x * std::sin(ang) + base.y * std::cos(ang);
        // blade: flat paddle pitched 28 degrees about the radial axis
        const glm::vec3 bladeThick = unitOr(a * std::cos(28.0f * kDeg) + tangent * std::sin(28.0f * kDeg));
        const Frame blade = frameY(hubCentre + radial * 0.20f, bladeThick, radial);
        box(m, blade, glm::vec3(0.0f), glm::vec3(0.135f, 0.008f, 0.075f), kWearClean);
    }
    // motor pod under the duct
    lathe(m, frameY(centre - a * 0.30f, a, glm::vec3(1.0f, 0.0f, 0.0f)),
          {glm::vec2(0.085f, 0.0f), glm::vec2(0.105f, 0.04f), glm::vec2(0.105f, 0.16f),
           glm::vec2(0.085f, 0.19f)},
          10, kWearBody, false);
}

void buildExostructure(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const float frameY0 = -0.52f;
    const glm::vec3 corner[4] = {glm::vec3(-1.26f, frameY0, -0.98f), glm::vec3(1.26f, frameY0, -0.98f),
                                 glm::vec3(1.26f, frameY0, 0.98f), glm::vec3(-1.26f, frameY0, 0.98f)};
    for (int i = 0; i < 4; ++i) {
        const glm::vec3& a = corner[i];
        const glm::vec3& b = corner[(i + 1) % 4];
        tube(m, {a, glm::mix(a, b, 0.5f) + glm::vec3(0.0f, -0.03f, 0.0f), b}, 0.066f, 8, kWearBody, true);
        // corner gusset
        const Frame g = frameY(a, glm::vec3(0.0f, 1.0f, 0.0f), unitOr(glm::vec3(1.0f, 0.0f, 1.0f)));
        box(m, g, glm::vec3(0.0f), glm::vec3(0.09f, 0.045f, 0.09f), kWearBracket);
        // strut from the frame corner up to the sphere shell
        tube(m, {a, sphereSurface(a)}, 0.042f, 6, kWearBracket, true, false);
        // small navigation marker light on the two forward corners (visible from below)
        if (a.z < 0.0f) {
            addMarkerLight(m, a + glm::vec3(a.x * 0.08f, 0.10f, -0.05f),
                           unitOr(glm::vec3(a.x * 0.35f, -0.55f, -0.75f)), 0.045f, kWearClean);
        }
    }

    // four thrusters: (x, z) corners, hanging below the frame on short pylons
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            const glm::vec3 centre((float)sx * 1.18f, -1.02f, (float)sz * 0.92f);
            // slight outward/inward tilt of the thrust axis
            const glm::vec3 axis((float)sx * 0.10f, 1.0f, (float)sz * 0.08f);
            const Frame top = frameY(centre, unitOr(axis), glm::vec3((float)sx, 0.0f, 0.0f));
            const glm::vec3 ductTop = centre + top.y * 0.10f;
            // pylon from the exostructure corner down to the duct cap
            const glm::vec3 frameCorner((float)sx * 1.26f, frameY0, (float)sz * 0.98f);
            tube(m, {frameCorner, glm::mix(frameCorner, ductTop, 0.55f), ductTop}, {0.052f, 0.046f, 0.040f},
                 6, kWearBracket, true, false);
            // angled brace back to the sphere
            tube(m, {ductTop + glm::vec3((float)sx * 0.24f, 0.02f, (float)sz * 0.20f),
                     sphereSurface(glm::vec3((float)sx * 0.98f, -0.80f, (float)sz * 0.78f))},
                 0.034f, 5, kWearBracket, true, false);
            addThrusterDuct(m, centre, axis, (float)(sx * sz));
        }
    }
}

// ---------------------------------------------------------------------------
// skids, tool basket, grab rails
// ---------------------------------------------------------------------------
void buildSkids(MeshData& m) {
    m.kind = surface_kind::kSteel;
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side * 0.88f;
        const std::vector<glm::vec3> path = {
            {sx, -1.20f, -0.34f}, {sx, -1.68f, -0.62f}, {sx, -1.84f, -0.12f},
            {sx, -1.84f, 0.52f},  {sx, -1.66f, 0.96f},  {sx, -1.20f, 1.04f},
        };
        tube(m, path, {0.055f, 0.050f, 0.055f, 0.055f, 0.050f, 0.045f}, 8, kWearBody, true);
        // feet
        for (float zf : {-0.70f, 0.94f}) {
            const glm::vec3 p(sx, -1.86f, zf);
            cylinder(m, p + glm::vec3(0.0f, 0.03f, 0.0f), p - glm::vec3(0.0f, 0.05f, 0.0f), 0.065f,
                     0.115f, 10, kWearBody, true);
        }
        // struts up to the sphere
        tube(m, {{sx, -1.58f, -0.44f}, sphereSurface(glm::vec3((float)side * 0.52f, -0.86f, -0.42f))},
             0.040f, 6, kWearBracket, true, false);
        tube(m, {{sx, -1.62f, 0.74f}, sphereSurface(glm::vec3((float)side * 0.48f, -0.90f, 0.62f))},
             0.040f, 6, kWearBracket, true, false);
    }
    // cross braces between the skids
    for (float z : {-0.30f, 0.62f}) {
        tube(m, {{-0.88f, -1.78f, z}, {0.88f, -1.78f, z}}, 0.038f, 6, kWearBracket, true, false);
    }
    // grab rails on the sphere equator
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side;
        const glm::vec3 a = sphereSurface(glm::vec3(sx * 0.90f, -0.10f, 0.70f));
        const glm::vec3 b = sphereSurface(glm::vec3(sx * 0.55f, -0.10f, 1.05f));
        tube(m, {a, glm::mix(a, b, 0.5f) + glm::vec3(0.06f * sx, 0.0f, 0.0f), b}, 0.022f, 5,
             kWearClean, false);
    }
    // tool basket under the belly: tray with low walls, core tubes and a sample box
    {
        const Frame f = frameY(glm::vec3(0.0f, -1.42f, 0.34f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        m.kind = surface_kind::kDeck;
        box(m, f, glm::vec3(0.0f, -0.10f, 0.0f), glm::vec3(0.52f, 0.02f, 0.42f), 0.15f);
        m.kind = surface_kind::kSteel;
        box(m, f, glm::vec3(0.0f, 0.0f, -0.44f), glm::vec3(0.52f, 0.12f, 0.02f), kWearBracket);
        box(m, f, glm::vec3(0.0f, 0.0f, 0.44f), glm::vec3(0.52f, 0.12f, 0.02f), kWearBracket);
        box(m, f, glm::vec3(-0.54f, 0.0f, 0.0f), glm::vec3(0.02f, 0.12f, 0.42f), kWearBracket);
        box(m, f, glm::vec3(0.54f, 0.0f, 0.0f), glm::vec3(0.02f, 0.12f, 0.42f), kWearBracket);
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 p((float)(i * 2 - 1) * 0.24f, -0.02f, 0.10f);
            cylinder(m, f.point(p), f.point(p + glm::vec3(0.0f, 0.26f, 0.0f)), 0.075f, 0.070f, 8,
                     kWearClean, true);
        }
        box(m, f, glm::vec3(0.0f, 0.02f, -0.20f), glm::vec3(0.16f, 0.11f, 0.12f), kWearBracket);
        // basket suspension struts
        for (int side = -1; side <= 1; side += 2) {
            const float sx = (float)side;
            tube(m, {sphereSurface(glm::vec3(sx * 0.30f, -0.92f, 0.30f)), glm::vec3(sx * 0.50f, -1.40f, 0.30f)},
                 0.030f, 5, kWearBracket, true, false);
        }
    }
}

// ---------------------------------------------------------------------------
// folded manipulator arms
// ---------------------------------------------------------------------------
void addClawFinger(MeshData& m, const glm::vec3& wrist, const glm::vec3& axis, const glm::vec3& radial,
                   const glm::vec3& side) {
    const glm::vec3 base = wrist + radial * 0.075f;
    const glm::vec3 mid = base + axis * 0.10f + radial * 0.035f;
    const glm::vec3 tip = wrist + axis * 0.20f + radial * 0.020f - side * 0.012f;
    tube(m, {base, mid, tip}, {0.030f, 0.024f, 0.012f}, 6, kWearBody, true);
    box(m, frameY(mid, unitOr(axis * 0.5f - radial), side), glm::vec3(0.0f),
        glm::vec3(0.026f, 0.010f, 0.014f), kWearBracket);
}

void addManipulatorArm(MeshData& m, int side) {
    const float sx = (float)side;
    m.kind = surface_kind::kSteel;

    // shoulder mount on the lower front flank
    const glm::vec3 shoulder = sphereSurface(glm::vec3(sx * 0.78f, -0.62f, -0.62f));
    const glm::vec3 radial = unitOr(shoulder);
    const Frame mount = frameY(shoulder, radial, glm::vec3(0.0f, 1.0f, 0.0f));
    box(m, mount, glm::vec3(0.0f, 0.02f, 0.0f), glm::vec3(0.13f, 0.06f, 0.13f), kWearBracket);
    cylinder(m, shoulder + radial * 0.06f, shoulder + radial * 0.16f, 0.115f, 0.115f, 12, kWearBody,
             true);

    // shoulder -> elbow (upper arm), folded down and slightly outboard
    const glm::vec3 elbow(shoulder.x + sx * 0.34f, shoulder.y - 0.46f, shoulder.z - 0.30f);
    tube(m, {shoulder + radial * 0.10f, glm::mix(shoulder, elbow, 0.5f), elbow},
         {0.085f, 0.078f, 0.068f}, 8, kWearBody, true);
    // elbow joint disc
    cylinder(m, elbow + glm::vec3(-sx * 0.10f, 0.0f, 0.06f), elbow + glm::vec3(sx * 0.10f, 0.0f, 0.06f),
             0.095f, 0.095f, 10, kWearBody, true);
    {
        const glm::vec3 a = shoulder + glm::vec3(sx * 0.12f, -0.06f, 0.05f);
        const glm::vec3 b = elbow + glm::vec3(-sx * 0.02f, 0.10f, 0.08f);
        const glm::vec3 mid = glm::mix(a, b, 0.55f);
        cylinder(m, a, mid, 0.052f, 0.048f, 8, kWearBody, true);
        cylinder(m, mid, b, 0.024f, 0.020f, 6, kWearClean, true);
    }

    // elbow -> wrist (forearm folded back under the vehicle)
    const glm::vec3 wrist = elbow + glm::vec3(-sx * 0.10f, -0.30f, 0.52f);
    tube(m, {elbow, glm::mix(elbow, wrist, 0.5f), wrist}, {0.070f, 0.062f, 0.054f}, 8, kWearBody, true);
    cylinder(m, wrist - glm::vec3(sx * 0.08f, 0.0f, 0.0f), wrist + glm::vec3(sx * 0.08f, 0.0f, 0.0f),
             0.080f, 0.080f, 10, kWearBody, true);
    {
        const glm::vec3 a = elbow + glm::vec3(0.0f, 0.06f, 0.06f);
        const glm::vec3 b = wrist + glm::vec3(0.0f, 0.06f, 0.04f);
        cylinder(m, a, glm::mix(a, b, 0.6f), 0.040f, 0.036f, 6, kWearBody, true);
        cylinder(m, glm::mix(a, b, 0.6f), b, 0.018f, 0.015f, 5, kWearClean, true);
    }

    // wrist -> claw (third segment)
    const glm::vec3 clawAxis = unitOr(glm::vec3(-sx * 0.10f, -0.34f, 0.94f));
    const glm::vec3 hand = wrist + clawAxis * 0.16f;
    cylinder(m, wrist, hand, 0.052f, 0.046f, 8, kWearBody, true);
    cylinder(m, hand, hand + clawAxis * 0.05f, 0.060f, 0.050f, 10, kWearBody, true);
    // three fingers around the wrist axis
    const glm::vec3 fRadial = unitOr(glm::cross(clawAxis, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 fUp = glm::cross(clawAxis, fRadial);
    for (int i = 0; i < 3; ++i) {
        const float a = kTwoPi * (float)i / 3.0f + 0.4f;
        const glm::vec3 radialDir = unitOr(fRadial * std::cos(a) + fUp * std::sin(a));
        addClawFinger(m, hand + clawAxis * 0.04f, clawAxis, radialDir, glm::cross(clawAxis, radialDir));
    }
    // cable bundle along the arm, sagging slightly
    tube(m, {shoulder + radial * 0.12f, glm::mix(shoulder, elbow, 0.55f) + glm::vec3(0.03f, -0.05f, 0.10f),
             elbow + glm::vec3(0.03f, -0.04f, 0.06f), glm::mix(elbow, wrist, 0.6f) + glm::vec3(0.02f, -0.03f, 0.05f),
             wrist + glm::vec3(0.02f, -0.02f, 0.02f)},
         0.016f, 4, kWearClean, false);
}

// ---------------------------------------------------------------------------
// umbilical
// ---------------------------------------------------------------------------
void buildUmbilical(MeshData& m) {
    m.kind = surface_kind::kSteel;
    const glm::vec3 root(0.0f, 1.52f, 0.46f);
    const glm::vec3 rootDir = unitOr(glm::vec3(0.02f, 0.72f, 0.69f));

    // strain-relief cone with ribs
    lathe(m, frameY(root, rootDir, glm::vec3(0.0f, 1.0f, 0.0f)),
          {glm::vec2(0.150f, 0.0f), glm::vec2(0.155f, 0.05f), glm::vec2(0.132f, 0.07f),
           glm::vec2(0.138f, 0.12f), glm::vec2(0.115f, 0.15f), glm::vec2(0.120f, 0.20f),
           glm::vec2(0.098f, 0.25f), glm::vec2(0.098f, 0.31f), glm::vec2(0.076f, 0.37f),
           glm::vec2(0.066f, 0.95f)},
          12, kWearBody, false);

    // cable: rises off the tower and curves up and aft, ~20 m into the dark
    const glm::vec3 start = root + rootDir * 0.90f;
    // Lateral S: from below the vehicle the cable swings port, then back, so it
    // reads against the dark water instead of hiding behind its own flood glow.
    std::vector<glm::vec3> ctrl = {
        start,
        {0.80f, 2.15f, 1.02f},
        {1.85f, 3.10f, 1.95f},
        {2.40f, 4.70f, 3.30f},
        {1.90f, 6.90f, 4.95f},
        {0.70f, 9.60f, 6.45f},
        {-0.50f, 13.0f, 7.70f},
        {-1.25f, 17.0f, 8.45f},
        {-1.00f, 21.0f, 8.75f},
    };
    const std::vector<glm::vec3> path = smoothPath(ctrl, 4);
    std::vector<float> radii(path.size());
    for (size_t i = 0; i < path.size(); ++i) {
        const float t = (float)i / (float)(path.size() - 1);
        radii[i] = 0.062f + 0.006f * std::sin(t * 31.0f) + 0.004f * std::cos(t * 13.0f);
    }
    tube(m, path, radii, 8, kWearBody, true, true);

    // thin service hose running alongside the first few metres
    std::vector<glm::vec3> hose;
    for (size_t i = 0; i < path.size() / 2; ++i) hose.push_back(path[i] + glm::vec3(0.06f, 0.0f, -0.05f));
    tube(m, hose, 0.022f, 5, kWearClean, true, false);

    // cable-management A-frame where the cable leaves the tower
    {
        const glm::vec3 foot = glm::vec3(0.0f, 1.60f, 0.20f);
        const glm::vec3 top = root + rootDir * 0.45f;
        for (int s = -1; s <= 1; s += 2) {
            tube(m, {foot + glm::vec3((float)s * 0.30f, 0.0f, 0.0f), top}, 0.026f, 5, kWearBracket,
                 true, false);
        }
        box(m, frameY(foot, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(0.0f),
            glm::vec3(0.34f, 0.03f, 0.06f), kWearBracket);
    }

    // clamps close to the vehicle
    for (int k = 1; k <= 4; ++k) {
        const size_t i = std::min(path.size() - 1, (size_t)(k * 3));
        const glm::vec3 tangent = unitOr(path[std::min(path.size() - 1, i + 1)] - path[i > 0 ? i - 1 : 0]);
        addTorus(m, path[i], tangent, 0.080f, 0.018f, 12, 4, kWearClean);
    }
    // position-beacon bands: small emissive collars that trace the cable through the
    // dark, so the umbilical reads from below instead of vanishing into the water.
    for (int k = 0; k < 3; ++k) {
        const size_t i = std::min(path.size() - 2, (size_t)(10 + k * 7));
        const glm::vec3 tangent = unitOr(path[i + 1] - path[i]);
        m.kind = surface_kind::kEmissive;
        lathe(m, frameY(path[i] - tangent * 0.035f, tangent, glm::vec3(1.0f, 0.0f, 0.0f)),
              {glm::vec2(radii[i] + 0.010f, 0.0f), glm::vec2(radii[i] + 0.010f, 0.07f)}, 8, 0.0f, false);
        m.kind = surface_kind::kSteel;
    }

    // breakaway sleeve a couple of metres up the cable
    {
        const size_t i = 6;
        const glm::vec3 tangent = unitOr(path[i + 1] - path[i]);
        lathe(m, frameY(path[i], tangent, glm::vec3(1.0f, 0.0f, 0.0f)),
              {glm::vec2(0.085f, -0.16f), glm::vec2(0.085f, -0.13f), glm::vec2(0.105f, -0.10f),
               glm::vec2(0.105f, 0.10f), glm::vec2(0.085f, 0.13f), glm::vec2(0.085f, 0.16f)},
              12, kWearBody, false);
    }
}

// ---------------------------------------------------------------------------
// final assembly
// ---------------------------------------------------------------------------
}  // namespace

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;
    m.vertices.reserve(24000);
    m.indices.reserve(72000);

    buildPressureSphere(m);
    for(auto& v:m.vertices) if(v.kind==surface_kind::kSteel && v.wear==kWearBody)
    {
        v.kind=surface_kind::kSubHull;
        if(v.position.y>-1.179f && v.position.y<1.496f)
            v.normal=unitOr(v.position);
    }
    buildViewports(m);
    buildConningTower(m);
    buildLampRig(m);
    buildExostructure(m);
    buildSkids(m);
    for (int side = -1; side <= 1; side += 2) addManipulatorArm(m, side);
    buildUmbilical(m);

    // Guard rails and independently visible port and starboard beacons.
    for(float side:{-1.f,1.f}) {
        m.kind=surface_kind::kSubTrim;
        tube(m,{{side*1.04f,-.51f,-.98f},{1.335f*side,-.522f,-1.222f},
                {1.354f*side,-.895f,-1.27f}},.031f,8,kWearBody);
        tube(m,{{side*.87f,-1.8f,.02f},{side*.87f,-1.81f,-.67f},
                {side*.714f,-1.69f,-1.13f},{side*.505f,-1.52f,-1.18f}},
             .025f,8,kWearClean);
        const glm::vec3 p{side*1.136f,.90f,-.61f};
        const glm::vec3 dir=unitOr(p);
        m.kind=surface_kind::kSubFrame;
        cylinder(m,dir*1.476f,dir*1.598f,.082f,.070f,14,kWearBracket,true);
        m.kind=surface_kind::kSubLens;
        cylinder(m,dir*1.598f,dir*1.686f,.058f,.047f,14,kWearClean,true);
        m.kind=surface_kind::kSubFrame;
        cylinder(m,dir*1.687f,dir*1.698f,.052f,.044f,14,kWearBracket,true);
        m.kind=surface_kind::kSubTrim;
        const glm::vec3 pillar{side*1.255f,-.52f,.98f};
        tube(m,{pillar,pillar+glm::vec3(.14f*side,.31f,0),
                pillar+glm::vec3(.14f*side,.48f,-1.98f),pillar+glm::vec3(0,0,-1.96f)},
             .024f,7,kWearClean);
    }
    for(auto& v:m.vertices) if(v.kind==surface_kind::kSteel || v.kind==surface_kind::kDeck)
        v.kind=surface_kind::kSubFrame;

    return m;
}

}  // namespace argonaut
