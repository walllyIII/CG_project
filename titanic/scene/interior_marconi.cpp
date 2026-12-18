#include "scene/interior_marconi.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// ===========================================================================
// W3 interior area 5: the Marconi wireless room inside the collapsed officers' /
// Marconi deckhouse on the boat deck (s 131.2..141.6 -> world z 125.2..135.6).
//
//   * sealed room: boat-deck floor (cambered, ~y 21.2) up to a steel ceiling at
//     y = 23.10, with one rectangular ceiling opening (x -1.75..+1.75,
//     z 129.0..132.6) where the deckhouse roof collapsed - that is the portal;
//   * wireless cabin aft of a torn partition: the operator's bench with the spark-gap
//     transmitter, dial panel, Morse key and the induction-coil mount (the coil body
//     is a W4 pickup; interior_marconi::keyItemPosition() exports its position);
//   * the paper-tape desk with the tape machine and a strip of tape trailing onto the
//     deck, filing cabinets, a bunk and an officer's desk forward;
//   * conduits, a valve wheel, fallen ceiling plates, silt drifts and debris.
//
// World space, inward-facing surfaces; the shell is closed except for the ceiling
// opening (scene/rooms.hpp roomId 5).
// ===========================================================================
namespace interior_marconi {
namespace {

using namespace hull::shape;

constexpr float kPi = 3.14159265359f;

// room box (inner faces)
constexpr float kRoomX = 4.02f;
constexpr float kFore = 125.75f;
constexpr float kAft = 135.05f;
constexpr float kFloorDepth = 0.06f;
constexpr float kCeil = 23.10f;
constexpr float kCeilT = 0.12f;
constexpr float kPortalX = 1.75f;
constexpr float kPortalZ0 = 129.00f;
constexpr float kPortalZ1 = 132.60f;
constexpr float kPartZ = 130.90f;          // wireless-cabin partition
constexpr float kLowest = 20.92f;          // walls start below the floor surface

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------
inline float wearAt(float x, float y, float z) {
    const float n = geo::fbm2(x * 0.31f + z * 0.27f + 9.0f, y * 0.35f + 3.0f, 3);
    return clamp01(0.08f + 0.55f * n);
}
inline glm::vec3 V(float x, float y, float z) { return glm::vec3(x, y, z); }

void flatQuad(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
              const glm::vec3& d, const glm::vec3& n, float wear) {
    geo::quadFacing(m, geo::vertex(a, n, glm::vec2(a.x + a.z, a.y), wear),
                    geo::vertex(b, n, glm::vec2(b.x + b.z, b.y), wear),
                    geo::vertex(c, n, glm::vec2(c.x + c.z, c.y), wear),
                    geo::vertex(d, n, glm::vec2(d.x + d.z, d.y), wear), n);
}

void boxAB(MeshData& m, const glm::vec3& lo, const glm::vec3& hi, float wear) {
    const glm::vec3 nx(1.0f, 0.0f, 0.0f), ny(0.0f, 1.0f, 0.0f), nz(0.0f, 0.0f, 1.0f);
    flatQuad(m, V(hi.x, lo.y, lo.z), V(hi.x, lo.y, hi.z), V(hi.x, hi.y, hi.z), V(hi.x, hi.y, lo.z), nx, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, hi.y, lo.z), V(lo.x, hi.y, hi.z), V(lo.x, lo.y, hi.z), -nx, wear);
    flatQuad(m, V(lo.x, hi.y, lo.z), V(hi.x, hi.y, lo.z), V(hi.x, hi.y, hi.z), V(lo.x, hi.y, hi.z), ny, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, lo.y, hi.z), V(hi.x, lo.y, hi.z), V(hi.x, lo.y, lo.z), -ny, wear);
    flatQuad(m, V(lo.x, lo.y, hi.z), V(hi.x, lo.y, hi.z), V(hi.x, hi.y, hi.z), V(lo.x, hi.y, hi.z), nz, wear);
    flatQuad(m, V(lo.x, lo.y, lo.z), V(lo.x, hi.y, lo.z), V(hi.x, hi.y, lo.z), V(hi.x, lo.y, lo.z), -nz, wear);
}

void boxEdges(MeshData& m, const glm::vec3& o, const glm::vec3& ex, const glm::vec3& ey,
              const glm::vec3& ez, float wear) {
    const glm::vec3 nx = glm::normalize(ex), ny = glm::normalize(ey), nz = glm::normalize(ez);
    auto v = [&](int i, int j, int k, const glm::vec3& n) {
        return geo::vertex(o + ex * (float)i + ey * (float)j + ez * (float)k, n,
                           glm::vec2((float)i + (float)k, (float)j), wear);
    };
    geo::quadFacing(m, v(1, 0, 0, nx), v(1, 1, 0, nx), v(1, 1, 1, nx), v(1, 0, 1, nx), nx);
    geo::quadFacing(m, v(0, 0, 0, -nx), v(0, 0, 1, -nx), v(0, 1, 1, -nx), v(0, 1, 0, -nx), -nx);
    geo::quadFacing(m, v(0, 1, 0, ny), v(1, 1, 0, ny), v(1, 1, 1, ny), v(0, 1, 1, ny), ny);
    geo::quadFacing(m, v(0, 0, 0, -ny), v(0, 0, 1, -ny), v(1, 0, 1, -ny), v(1, 0, 0, -ny), -ny);
    geo::quadFacing(m, v(0, 0, 1, nz), v(1, 0, 1, nz), v(1, 1, 1, nz), v(0, 1, 1, nz), nz);
    geo::quadFacing(m, v(0, 0, 0, -nz), v(0, 1, 0, -nz), v(1, 1, 0, -nz), v(1, 0, 0, -nz), -nz);
}

std::vector<float> axisGrid(float a, float b, float step) {
    std::vector<float> out;
    const int n = std::max(1, (int)std::ceil((b - a) / step));
    for (int i = 0; i <= n; ++i) out.push_back(a + (b - a) * (float)i / (float)n);
    return out;
}

// boat-deck camber, identical to scene/superstructure.cpp / scene/boatdeck.cpp
inline float deckY(float z, float x) {
    const float s = z - kZ0;
    const float hw = std::max(0.5f, boatDeckHalf(s));
    const float u = std::min(1.0f, std::abs(x) / hw);
    return kBoatDeckY + kDeckCamber * (1.0f - u * u);
}
inline float floorY(float z, float x) { return deckY(z, x) + 0.03f; }

// ---------------------------------------------------------------------------
// shell: floor, four bulkheads, ceiling ring with the collapsed roof opening
// ---------------------------------------------------------------------------
void buildShell(MeshData& m) {
    // floor (cambered boat-deck plating with silt)
    {
        m.kind = surface_kind::kDeck;
        const std::vector<float> xs = axisGrid(-kRoomX, kRoomX, 0.82f);
        const std::vector<float> zs = axisGrid(kFore, kAft, 0.92f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            for (size_t i = 0; i + 1 < xs.size(); ++i) {
                const glm::vec3 p0(xs[i], floorY(zs[j], xs[i]), zs[j]);
                const glm::vec3 p1(xs[i + 1], floorY(zs[j], xs[i + 1]), zs[j]);
                const glm::vec3 p2(xs[i + 1], floorY(zs[j + 1], xs[i + 1]), zs[j + 1]);
                const glm::vec3 p3(xs[i], floorY(zs[j + 1], xs[i]), zs[j + 1]);
                flatQuad(m, p0, p1, p2, p3, up, wearAt(0.5f * (xs[i] + xs[i + 1]), 21.2f, 0.5f * (zs[j] + zs[j + 1])));
            }
        }
    }
    // four bulkheads, inward facing, with ribs and conduits added later
    m.kind = surface_kind::kSteel;
    auto sideWall = [&](float x, float facing) {   // facing +1: normal +X (port wall), -1: starboard
        const std::vector<float> zs = axisGrid(kFore, kAft, 1.1f);
        for (size_t i = 0; i + 1 < zs.size(); ++i) {
            const float z0 = zs[i], z1 = zs[i + 1];
            const glm::vec3 p0(x, kLowest, z0), p1(x, kLowest, z1);
            const glm::vec3 p2(x, kCeil, z1), p3(x, kCeil, z0);
            flatQuad(m, p0, p1, p2, p3, V(facing, 0.0f, 0.0f),
                     wearAt(x, 22.0f, 0.5f * (z0 + z1)));
        }
    };
    sideWall(-kRoomX, 1.0f);
    sideWall(kRoomX, -1.0f);
    auto endWall = [&](float z, float facing) {
        const std::vector<float> xs = axisGrid(-kRoomX, kRoomX, 1.1f);
        for (size_t i = 0; i + 1 < xs.size(); ++i) {
            const float x0 = xs[i], x1 = xs[i + 1];
            const glm::vec3 p0(x0, kLowest, z), p1(x1, kLowest, z);
            const glm::vec3 p2(x1, kCeil, z), p3(x0, kCeil, z);
            flatQuad(m, p0, p1, p2, p3, V(0.0f, 0.0f, facing),
                     wearAt(0.5f * (x0 + x1), 22.0f, z));
        }
    };
    endWall(kFore, 1.0f);
    endWall(kAft, -1.0f);
    // ceiling ring around the collapsed-roof opening; underside faces down, plus the
    // hole rim and the top surface (visible through the gapped deckhouse roof above)
    {
        struct Patch {
            float x0, x1, z0, z1;
        };
        const Patch patches[4] = {
            {-kRoomX, kRoomX, kFore, kPortalZ0},
            {-kRoomX, kRoomX, kPortalZ1, kAft},
            {-kRoomX, -kPortalX, kPortalZ0, kPortalZ1},
            {kPortalX, kRoomX, kPortalZ0, kPortalZ1},
        };
        const glm::vec3 down(0.0f, -1.0f, 0.0f), up(0.0f, 1.0f, 0.0f);
        for (const Patch& p : patches) {
            const std::vector<float> xs = axisGrid(p.x0, p.x1, 1.1f);
            const std::vector<float> zs = axisGrid(p.z0, p.z1, 1.1f);
            for (size_t j = 0; j + 1 < zs.size(); ++j) {
                for (size_t i = 0; i + 1 < xs.size(); ++i) {
                    const float wear = wearAt(0.5f * (xs[i] + xs[i + 1]), kCeil, 0.5f * (zs[j] + zs[j + 1]));
                    flatQuad(m, V(xs[i], kCeil, zs[j]), V(xs[i + 1], kCeil, zs[j]), V(xs[i + 1], kCeil, zs[j + 1]),
                             V(xs[i], kCeil, zs[j + 1]), down, wear);
                    flatQuad(m, V(xs[i], kCeil + kCeilT, zs[j]), V(xs[i + 1], kCeil + kCeilT, zs[j]),
                             V(xs[i + 1], kCeil + kCeilT, zs[j + 1]), V(xs[i], kCeil + kCeilT, zs[j + 1]), up, wear);
                }
            }
        }
        // rim of the opening (facing into the hole), so the roof reads as thick plating
        const float y0 = kCeil, y1 = kCeil + kCeilT;
        flatQuad(m, V(-kPortalX, y0, kPortalZ0), V(-kPortalX, y1, kPortalZ0), V(-kPortalX, y1, kPortalZ1),
                 V(-kPortalX, y0, kPortalZ1), V(1.0f, 0.0f, 0.0f), 0.5f);
        flatQuad(m, V(kPortalX, y0, kPortalZ0), V(kPortalX, y0, kPortalZ1), V(kPortalX, y1, kPortalZ1),
                 V(kPortalX, y1, kPortalZ0), V(-1.0f, 0.0f, 0.0f), 0.5f);
        flatQuad(m, V(-kPortalX, y0, kPortalZ0), V(kPortalX, y0, kPortalZ0), V(kPortalX, y1, kPortalZ0),
                 V(-kPortalX, y1, kPortalZ0), V(0.0f, 0.0f, 1.0f), 0.5f);
        flatQuad(m, V(-kPortalX, y0, kPortalZ1), V(-kPortalX, y1, kPortalZ1), V(kPortalX, y1, kPortalZ1),
                 V(kPortalX, y0, kPortalZ1), V(0.0f, 0.0f, -1.0f), 0.5f);
    }
}

// torn wireless-cabin partition with a doorway
void buildPartition(MeshData& m) {
    m.kind = surface_kind::kSteel;
    struct Panel {
        float x0, x1;
    };
    const Panel panels[2] = {{-kRoomX, -0.75f}, {0.55f, kRoomX}};
    for (const Panel& p : panels) {
        const std::vector<float> xs = axisGrid(p.x0, p.x1, 0.85f);
        for (size_t i = 0; i + 1 < xs.size(); ++i) {
            const float x0 = xs[i], x1 = xs[i + 1];
            const float yb = floorY(kPartZ, 0.5f * (x0 + x1)) - 0.05f;
            const float top = kCeil - 0.18f - 0.55f * geo::fbm2(x0 * 0.7f + 3.0f, 4.0f, 2) -
                              0.20f * (float)(i % 2);
            const float wear = wearAt(0.5f * (x0 + x1), 22.0f, kPartZ);
            flatQuad(m, V(x0, yb, kPartZ - 0.04f), V(x1, yb, kPartZ - 0.04f), V(x1, top, kPartZ - 0.04f),
                     V(x0, top, kPartZ - 0.04f), V(0.0f, 0.0f, -1.0f), wear);
            flatQuad(m, V(x0, yb, kPartZ + 0.04f), V(x0, top, kPartZ + 0.04f), V(x1, top, kPartZ + 0.04f),
                     V(x1, yb, kPartZ + 0.04f), V(0.0f, 0.0f, 1.0f), wear);
            flatQuad(m, V(x0, top, kPartZ - 0.04f), V(x1, top, kPartZ - 0.04f), V(x1, top, kPartZ + 0.04f),
                     V(x0, top, kPartZ + 0.04f), V(0.0f, 1.0f, 0.0f), wear);
        }
    }
    // door frame posts beside the opening
    for (int k = -1; k <= 1; k += 2) {
        const float x = k < 0 ? -0.75f : 0.55f;
        boxEdges(m, V(x - 0.05f, floorY(kPartZ, x), kPartZ - 0.09f), V(0.10f, 0.0f, 0.0f),
                 V(0.0f, 2.0f, 0.0f), V(0.0f, 0.0f, 0.18f), 0.5f);
    }
    // a buckled plate torn off the partition, leaning in the cabin
    boxEdges(m, V(-1.9f, floorY(131.6f, -1.4f), 131.6f), V(1.5f, 0.75f, 0.4f), V(0.0f, 0.06f, 0.0f),
             V(0.25f, 0.0f, 1.3f), 0.55f);
}

// ---------------------------------------------------------------------------
// wireless cabin: operator's bench, spark-gap transmitter, induction-coil mount
// ---------------------------------------------------------------------------
inline glm::vec3 coilPos() {
    const float top = floorY(134.45f, 2.25f) + 0.90f;
    return glm::vec3(2.25f, top + 0.30f, 134.45f);
}

void radioBench(MeshData& m) {
    const float x0 = 0.05f, x1 = 3.30f, z0 = 133.98f, z1 = 134.88f;
    const float top = floorY(134.4f, 1.4f) + 0.90f;
    m.kind = surface_kind::kTimber;
    boxAB(m, V(x0, top - 0.07f, z0), V(x1, top, z1), 0.35f);       // bench top
    boxAB(m, V(x0 + 0.06f, top - 0.58f, z0 + 0.05f), V(x1 - 0.06f, top - 0.52f, z1 - 0.05f), 0.4f);
    m.kind = surface_kind::kSteel;
    for (int ix = 0; ix < 2; ++ix) {
        for (int iz = 0; iz < 2; ++iz) {
            const float x = ix == 0 ? x0 + 0.08f : x1 - 0.08f;
            const float z = iz == 0 ? z0 + 0.08f : z1 - 0.08f;
            boxEdges(m, V(x - 0.03f, floorY(z, x), z - 0.03f), V(0.06f, 0.0f, 0.0f),
                     V(0.0f, top - 0.02f - floorY(z, x), 0.0f), V(0.0f, 0.0f, 0.06f), 0.5f);
        }
    }
    // Mount the gauges on the front face as well as the surviving
    // vertical panel. Add a flanged, bolted tray and cloth-covered leads.
    m.kind=surface_kind::kShackle;
    boxAB(m,V(.17f,top+.009f,134.03f),V(1.45f,top+.066f,134.76f),.63f);
    for(int i=0;i<3;++i) {
        float x=.437f+.363f*i;
        glm::vec3 face(x,top+.302f,134.069f);
        glm::vec3 n(0,0,-1);
        geo::cylinder(m,face-.026f*n,face+.017f*n,.116f,.108f,26,.39f);
        m.kind=surface_kind::kVoid;
        geo::cylinder(m,face+.016f*n,face+.023f*n,.086f,.086f,26,.68f);
        m.kind=surface_kind::kSteel;
        m.kind=surface_kind::kBronze;
        geo::Frame bezel;
        bezel.o=face+.023f*n;
        geo::ring(m,bezel,.094f,.094f,.007f,36,7,.36f);
        for(int k=0;k<4;++k) {
            float angle=k*geo::kTwoPi/4.f+.78f;
            auto screw=face+V(std::cos(angle)*.101f,std::sin(angle)*.101f,-.016f);
            geo::cylinder(m,screw,screw+.011f*n,.006f,.005f,6,.38f);
        }
        m.kind=surface_kind::kSteel;
        for(int j=0;j<21;++j) {
            float a=.35f+2.45f*j/20.f;
            auto d=V(std::cos(a),std::sin(a),0);
            geo::tube(m,{face+.026f*n+d*(j%2?.069f:.058f),face+.026f*n+d*.08f},j%2?.0017f:.0029f,5,.61f);
        }
        geo::tube(m,{face+.028f*n,face+.03f*n+V(.04f-.04f*i,.055f,0)},.005f,5,.68f);
        geo::cylinder(m,face+.031f*n,face+.046f*n,.012f,.011f,6,.42f);
        m.kind=surface_kind::kShackle;
        auto knob=face-V(0,.173f,0);
        geo::cylinder(m,knob,knob+n*.067f,.047f,.034f,16,.47f);
        for(int k=0;k<13;++k) {
            float a=geo::kTwoPi*k/13.f;
            auto r=V(std::cos(a),std::sin(a),0);
            geo::cylinder(m,knob+r*.045f+.01f*n,knob+r*.034f+.067f*n,.005f,.004f,5,.36f);
        }
        m.kind=surface_kind::kSteel;
        geo::cylinder(m,knob+n*.067f,knob+n*.078f,.014f,.01f,8,.44f);
        m.kind=surface_kind::kShackle;
    }
    // Rounded, hanging leads. The peak height is constrained on both
    // ends so no segment cuts through the top surface.
    for(int i=0;i<4;++i) {
        const float x=.30f+i*.069f;
        const auto lug=V(x,top+.128f,134.03f);
        geo::cylinder(m,lug+V(0,0,.068f),lug,.018f,.016f,8,.46f);
        const auto end=V(1.56f+i*.064f,top+.067f,134.28f);
        geo::cylinder(m,end-V(0,.067f,0),end,.019f,.016f,7,.58f);
        std::vector<glm::vec3> curve{lug,V(x-.006f,top+.123f,133.973f)};
        for(int k=0;k<=28;++k) {
            float u=k/28.f;
            float w=.5f-.5f*std::cos(u*kPi);
            float dip=std::sin(kPi*u);
            curve.push_back(V(glm::mix(x,end.x,w),top+.103f-.04f*u-(.25f+.042f*i)*dip,
                              133.926f-.12f*dip-.041f*std::sin(u*5.f+i)));
        }
        curve.push_back(V(end.x,top+.077f,134.04f));
        curve.push_back(end);
        geo::tube(m,curve,.0085f,7,.49f+.08f*i);
    }
    // Corner guards and inset faceplate screws.
    m.kind=surface_kind::kShackle;
    for(float x:{.22f,1.40f}) {
        boxAB(m,V(x-.013f,top+.067f,134.055f),V(x+.013f,top+.462f,134.081f),.4f);
        for (float y:{.081f,.264f,.45f})
            geo::cylinder(m,V(x,top+y,134.065f),V(x,top+y,134.041f),.014f,.011f,7,.42f);
    }
    for(float h:{.063f,.464f})
        boxAB(m,V(.215f,top+h-.008f,134.054f),V(1.406f,top+h+.008f,134.084f),.42f);
    m.kind=surface_kind::kRail;
    // Spark-gap transmitter with its insulated terminals and selector panel.
    boxEdges(m, V(0.22f, top, 134.08f), V(1.18f, 0.0f, 0.0f), V(0.0f, 0.48f, 0.0f), V(0.0f, 0.0f, 0.66f), 0.5f);
    boxAB(m,V(.207f,top+.48f,134.59f),V(1.397f,top+.719f,134.793f),.44f);
    m.kind=surface_kind::kShackle;
    for(int i=0;i<7;++i) {
        const auto pos=V(.321f+.159f*i,top+.596f,134.579f);
        geo::cylinder(m,pos+V(0,0,.021f),pos-V(0,0,.027f),.048f,.041f,12,.63f);
        m.kind=surface_kind::kSteel;
        geo::cylinder(m,pos-V(0,0,.027f),pos-V(0,0,.047f),.022f,.017f,7,.54f);
        geo::cylinder(m,pos-V(0,0,.045f),pos+V(i==3?.043f:-.036f,.042f,-.076f),.007f,.011f,6,.48f);
        m.kind=surface_kind::kShackle;
    }
    for(int k=0;k<2;++k) {
        const float sx=.532f+.49f*k;
        auto centre=V(sx,top+.48f,134.341f);
        auto upright=geo::frameFromY(centre,V(0,1,0),V(1,0,0));
        m.kind=surface_kind::kAnchor;
        geo::lathe(m,upright,{{.072f,0},{.072f,.021f},{.048f,.032f},{.047f,.139f},{.036f,.154f},{.026f,.182f}},16,.36f);
        for(int i=0;i<3;++i) {
            const float h=.039f+.036f*i;
            m.kind=surface_kind::kSteel;
            geo::lathe(m,upright,{{.048f,h},{.071f,h+.006f},{.068f,h+.014f},{.046f,h+.019f}},18,.6f,false);
        }
        geo::cylinder(m,centre+V(0,.165f,0),centre+V(0,.228f,0),.017f,.014f,9,.4f);
        m.kind=surface_kind::kBronze;
        auto contact=centre+V(0,.229f,0);
        auto end=contact+V(k==0?.188f:-.188f,0,0);
        geo::cylinder(m,contact,end,.011f,.011f,8,.51f);
        geo::blob(m,end,V(.041f,.041f,.041f),.046f,621u+k,9,13,.46f);
    }
    m.kind=surface_kind::kSteel;
    // induction-coil mount (the coil body is the W4 pickup)
    const glm::vec3 coil = coilPos();
    boxAB(m, V(coil.x - 0.19f, top, coil.z - 0.19f), V(coil.x + 0.19f, top + 0.06f, coil.z + 0.19f), 0.45f);
    geo::ring(m, geo::frameFromY(V(coil.x, top + 0.07f, coil.z), V(0.0f, 1.0f, 0.0f), V(1.0f, 0.0f, 0.0f)),
              0.14f, 0.14f, 0.017f, 12, 3, 0.5f);
    m.kind=surface_kind::kShackle;
    for(float sign:{-1.f,1.f}) {
        const auto p=coil+V(.225f*sign,-.3f,0);
        boxAB(m,p-V(.037f,0,.125f),p+V(.037f,.105f,.125f),.68f);
    }
    // Morse key + a small detector box + a logbook
    boxAB(m, V(1.62f, top, 134.30f), V(1.90f, top + 0.07f, 134.58f), 0.4f);
    geo::cylinder(m, V(1.69f, top + 0.07f, 134.44f), V(1.83f, top + 0.11f, 134.44f), 0.013f, 0.022f, 5, 0.4f);
    boxAB(m, V(2.55f, top, 134.25f), V(2.86f, top + 0.22f, 134.66f), 0.45f);
    m.kind = surface_kind::kDeck;
    boxEdges(m, V(2.72f, top + 0.01f, 134.34f), V(0.30f, 0.0f, 0.0f), V(0.0f, 0.035f, 0.0f), V(0.0f, 0.0f, 0.22f),
             0.25f);
    m.kind = surface_kind::kSteel;
}

// ---------------------------------------------------------------------------
// paper-tape desk, tape machine and the loose strip of tape
// ---------------------------------------------------------------------------
void tapeDesk(MeshData& m) {
    const float x0 = -3.55f, x1 = -1.05f, z0 = 133.55f, z1 = 134.80f;
    const float top = floorY(134.1f, -2.3f) + 0.82f;
    m.kind = surface_kind::kDeck;
    boxAB(m, V(x0, top - 0.06f, z0), V(x1, top, z1), 0.4f);
    m.kind = surface_kind::kSteel;
    for (int ix = 0; ix < 2; ++ix) {
        for (int iz = 0; iz < 2; ++iz) {
            const float x = ix == 0 ? x0 + 0.07f : x1 - 0.07f;
            const float z = iz == 0 ? z0 + 0.07f : z1 - 0.07f;
            boxEdges(m, V(x - 0.028f, floorY(z, x), z - 0.028f), V(0.056f, 0.0f, 0.0f),
                     V(0.0f, top - 0.02f - floorY(z, x), 0.0f), V(0.0f, 0.0f, 0.056f), 0.5f);
        }
    }
    // tape machine body + feed reel
    boxEdges(m, V(-3.15f, top, 134.05f), V(0.42f, 0.0f, 0.0f), V(0.0f, 0.26f, 0.0f), V(0.0f, 0.0f, 0.34f), 0.5f);
    const glm::vec3 reel(-2.55f, top + 0.30f, 134.45f);
    geo::cylinder(m, reel + V(0.0f, 0.0f, -0.16f), reel + V(0.0f, 0.0f, 0.16f), 0.15f, 0.15f, 12, 0.45f);
    for (int k = 0; k < 8; ++k) {
        const float a = kPi * 2.0f * (float)k / 8.0f;
        geo::cylinder(m, reel + V(0.0f, 0.0f, -0.17f),
                      reel + V(std::cos(a) * 0.15f, std::sin(a) * 0.15f, -0.17f), 0.012f, 0.012f, 4, 0.45f);
    }
    // telegraph key
    boxAB(m, V(-1.75f, top, 134.20f), V(-1.45f, top + 0.07f, 134.55f), 0.4f);
    // loose paper tape: a strip running off the reel, over the desk and onto the deck
    const std::vector<glm::vec3> tape = {
        reel + V(0.10f, 0.05f, 0.05f),
        V(-2.05f, top + 0.10f, 134.20f),
        V(-1.55f, top + 0.02f, 133.95f),
        V(-1.35f, top - 0.16f, 133.55f),
        V(-1.30f, floorY(133.2f, -1.3f) + 0.03f, 133.10f),
        V(-1.05f, floorY(132.7f, -1.05f) + 0.02f, 132.55f),
        V(-0.55f, floorY(132.2f, -0.55f) + 0.02f, 132.25f),
    };
    m.kind = surface_kind::kDeck;
    for (size_t i = 0; i + 1 < tape.size(); ++i) {
        const glm::vec3 a = tape[i], b = tape[i + 1];
        const glm::vec3 d = b - a;
        const glm::vec3 side = glm::normalize(glm::cross(d, V(0.0f, 1.0f, 0.0f))) * 0.018f;
        const glm::vec3 nrm = glm::normalize(glm::cross(side, d)) * 0.003f;
        boxEdges(m, a - side, d, side * 2.0f, nrm, 0.15f);
    }
    m.kind = surface_kind::kSteel;
    // the operator's chair, collapsed
    // The collapsed chair lies to the side of the slip, not through it.
    const float chairZ = 132.86f, chairX = -3.04f;
    const float fy = floorY(chairZ, chairX);
    for (int k = -1; k <= 1; k += 2) {
        geo::tube(m, {V(chairX + 0.22f * (float)k, fy, chairZ - 0.20f),
                      V(chairX + 0.20f * (float)k, fy + 0.46f, chairZ + 0.14f)}, 0.020f, 4, 0.5f);
    }
    boxEdges(m, V(chairX - 0.24f, fy + 0.44f, chairZ - 0.05f), V(0.48f, 0.0f, 0.0f), V(0.0f, 0.05f, 0.0f),
             V(0.0f, 0.0f, 0.42f), 0.5f);
    boxEdges(m, V(chairX - 0.24f, fy + 0.48f, chairZ + 0.34f), V(0.48f, 0.0f, 0.0f), V(0.0f, 0.52f, 0.0f),
             V(0.0f, 0.0f, 0.05f), 0.5f);
}

// ---------------------------------------------------------------------------
// officers' quarter furniture: bunk, wardrobe, desk, filing cabinets
// ---------------------------------------------------------------------------
void furnishings(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // bunk, port side: frame posts, rails and the wire mattress base
    {
        const float x0 = -3.92f, x1 = -2.55f, z0 = 128.55f, z1 = 130.75f;
        const float fy = floorY(129.6f, -3.2f);
        for (int ix = 0; ix < 2; ++ix) {
            for (int iz = 0; iz < 2; ++iz) {
                const float x = ix == 0 ? x0 + 0.05f : x1 - 0.05f;
                const float z = iz == 0 ? z0 + 0.05f : z1 - 0.05f;
                geo::tube(m, {V(x, fy, z), V(x, fy + 1.05f, z)}, 0.032f, 5, 0.5f);
            }
        }
        for (int ix = 0; ix < 2; ++ix) {
            const float x = ix == 0 ? x0 + 0.05f : x1 - 0.05f;
            geo::tube(m, {V(x, fy + 0.42f, z0 + 0.05f), V(x, fy + 0.42f, z1 - 0.05f)}, 0.030f, 5, 0.5f);
            geo::tube(m, {V(x, fy + 1.00f, z0 + 0.05f), V(x, fy + 1.00f, z1 - 0.05f)}, 0.026f, 5, 0.5f);
        }
        for (int iz = 0; iz < 2; ++iz) {
            const float z = iz == 0 ? z0 + 0.05f : z1 - 0.05f;
            geo::tube(m, {V(x0 + 0.05f, fy + 0.42f, z), V(x1 - 0.05f, fy + 0.42f, z)}, 0.030f, 5, 0.5f);
            geo::tube(m, {V(x0 + 0.05f, fy + 1.00f, z), V(x1 - 0.05f, fy + 1.00f, z)}, 0.026f, 5, 0.5f);
        }
        // wire mesh base, sagging
        m.kind = surface_kind::kSteel;
        for (int k = 0; k < 5; ++k) {
            const float u = (float)k / 4.0f;
            const float x = x0 + 0.06f + (x1 - x0 - 0.12f) * u;
            const float sag = 0.05f * std::sin(u * kPi);
            geo::tube(m, {V(x, fy + 0.40f - sag, z0 + 0.08f), V(x, fy + 0.40f - sag, z1 - 0.08f)}, 0.012f, 4,
                      0.4f);
        }
        for (int k = 0; k < 7; ++k) {
            const float u = (float)k / 6.0f;
            const float z = z0 + 0.08f + (z1 - z0 - 0.16f) * u;
            geo::tube(m, {V(x0 + 0.06f, fy + 0.40f, z), V(x1 - 0.06f, fy + 0.40f, z)}, 0.012f, 4, 0.4f);
        }
    }
    // wardrobe by the forward bulkhead, its door hanging open
    {
        const float x0 = -4.0f, x1 = -3.25f, z0 = 125.95f, z1 = 127.55f;
        const float fy = floorY(126.7f, -3.6f);
        boxEdges(m, V(x0, fy, z0), V(x1 - x0, 0.0f, 0.0f), V(0.0f, 1.55f, 0.0f), V(0.0f, 0.0f, 0.06f), 0.5f);
        boxEdges(m, V(x0, fy, z1 - 0.06f), V(x1 - x0, 0.0f, 0.0f), V(0.0f, 1.55f, 0.0f), V(0.0f, 0.0f, 0.06f), 0.5f);
        boxEdges(m, V(x1 - 0.06f, fy, z0), V(0.06f, 0.0f, 0.0f), V(0.0f, 1.55f, 0.0f), V(0.0f, 0.0f, z1 - z0), 0.5f);
        boxEdges(m, V(x0, fy + 1.49f, z0), V(x1 - x0, 0.0f, 0.0f), V(0.0f, 0.06f, 0.0f), V(0.0f, 0.0f, z1 - z0), 0.5f);
        // hanging door plate
        boxEdges(m, V(x1 - 0.10f, fy + 0.10f, z0 + 0.10f), V(0.05f, 0.0f, 0.0f), V(0.0f, 1.30f, 0.0f),
                 V(0.0f, 0.0f, 1.15f), 0.45f);
        // shelf and a fallen drawer
        boxEdges(m, V(x0 + 0.06f, fy + 0.90f, z0 + 0.06f), V(x1 - x0 - 0.12f, 0.0f, 0.0f), V(0.0f, 0.04f, 0.0f),
                 V(0.0f, 0.0f, z1 - z0 - 0.12f), 0.5f);
        boxEdges(m, V(-2.9f, fy + 0.02f, 128.3f), V(0.55f, 0.10f, 0.0f), V(0.0f, 0.0f, 0.42f),
                 V(0.0f, 0.34f, 0.0f), 0.55f);
    }
    // officer's desk, starboard forward
    {
        const float x0 = 1.05f, x1 = 2.75f, z0 = 126.10f, z1 = 127.20f;
        const float top = floorY(126.6f, 1.9f) + 0.78f;
        m.kind = surface_kind::kDeck;
        boxAB(m, V(x0, top - 0.05f, z0), V(x1, top, z1), 0.4f);
        m.kind = surface_kind::kSteel;
        for (int ix = 0; ix < 2; ++ix) {
            for (int iz = 0; iz < 2; ++iz) {
                const float x = ix == 0 ? x0 + 0.06f : x1 - 0.06f;
                const float z = iz == 0 ? z0 + 0.06f : z1 - 0.06f;
                boxEdges(m, V(x - 0.025f, floorY(z, x), z - 0.025f), V(0.05f, 0.0f, 0.0f),
                         V(0.0f, top - 0.02f - floorY(z, x), 0.0f), V(0.0f, 0.0f, 0.05f), 0.5f);
            }
        }
        // a logbook / papers on the desk
        m.kind = surface_kind::kDeck;
        boxEdges(m, V(1.4f, top + 0.01f, 126.5f), V(0.42f, 0.0f, 0.0f), V(0.0f, 0.03f, 0.0f),
                 V(0.10f, 0.0f, 0.32f), 0.25f);
        m.kind = surface_kind::kSteel;
    }
    // filing cabinets, starboard forward
    for (int k = 0; k < 2; ++k) {
        const float z0 = 127.55f + 1.55f * (float)k;
        const float fy = floorY(z0 + 0.55f, 3.7f);
        boxEdges(m, V(3.30f, fy, z0), V(0.68f, 0.0f, 0.0f), V(0.0f, 1.22f, 0.0f), V(0.0f, 0.0f, 1.35f), 0.5f);
        for (int d = 0; d < 3; ++d) {
            const float y = fy + 0.10f + 0.38f * (float)d;
            boxEdges(m, V(3.24f, y, z0 + 0.08f), V(0.05f, 0.0f, 0.0f), V(0.0f, 0.30f, 0.0f),
                     V(0.0f, 0.0f, 1.19f), 0.45f);
            geo::tube(m, {V(3.16f, y + 0.15f, z0 + 0.67f), V(3.22f, y + 0.15f, z0 + 0.67f)}, 0.016f, 4, 0.4f);
        }
    }
    // conduit runs along the starboard bulkhead + a valve wheel
    for (int k = 0; k < 2; ++k) {
        const float y = floorY(130.0f, 3.9f) + 1.55f + 0.11f * (float)k;
        geo::tube(m, {V(3.92f, y, 125.9f), V(3.92f, y + 0.03f, 130.0f), V(3.92f, y - 0.02f, 134.8f)}, 0.030f, 5,
                  0.5f);
    }
    {
        const glm::vec3 c(-3.9f, floorY(133.0f, -3.9f) + 1.25f, 132.2f);
        geo::ring(m, geo::frameFromY(c, V(1.0f, 0.0f, 0.0f), V(0.0f, 1.0f, 0.0f)), 0.16f, 0.16f, 0.022f, 10, 4,
                  0.45f);
        geo::cylinder(m, c + V(-0.05f, 0.0f, 0.0f), c + V(0.02f, 0.0f, 0.0f), 0.03f, 0.03f, 6, 0.45f);
    }
}

// ---------------------------------------------------------------------------
// debris / silt
// ---------------------------------------------------------------------------
void debris(MeshData& m) {
    geo::Rng rng(777u);
    m.kind = surface_kind::kSteel;
    // fallen ceiling plates
    struct Plate {
        float x, z, sx, sz, yaw, lift;
    };
    const Plate plates[] = {
        {-2.4f, 132.0f, 1.6f, 1.2f, 0.4f, 0.10f}, {1.7f, 131.0f, 1.2f, 1.0f, -0.7f, 0.14f},
        {0.4f, 129.3f, 1.4f, 1.1f, 1.1f, 0.08f},  {2.2f, 126.4f, 1.0f, 0.9f, 2.0f, 0.12f},
    };
    m.kind = surface_kind::kDeck;
    for (const Plate& p : plates) {
        const glm::vec3 o = V(p.x - 0.5f * p.sx * std::cos(p.yaw), floorY(p.z, p.x) + 0.02f,
                              p.z - 0.5f * p.sx * std::sin(p.yaw));
        boxEdges(m, o, V(std::cos(p.yaw) * p.sx, 0.0f, std::sin(p.yaw) * p.sx), V(0.0f, p.lift * p.sz, 0.0f),
                 V(-std::sin(p.yaw) * p.sz, 0.0f, std::cos(p.yaw) * p.sz), 0.45f);
    }
    m.kind = surface_kind::kSteel;
    // hanging cables
    for (int i = 0; i < 5; ++i) {
        const float x = rng.range(-3.6f, 3.6f);
        float z = rng.range(126.2f, 134.6f);
        if (std::abs(x) < kPortalX + 0.3f && z > kPortalZ0 - 0.4f && z < kPortalZ1 + 0.4f) {
            z = kPortalZ1 + 0.6f;   // keep the cables out of the open roof hole
        }
        const float len = rng.range(0.7f, 1.5f);
        if (z>131.6f && x>-2.39f && x<3.45f) z=128.1f;
        std::vector<glm::vec3> path;
        for (int k = 0; k <= 4; ++k) {
            const float t = (float)k / 4.0f;
            path.push_back(V(x + 0.12f * std::sin(t * 5.0f + (float)i), kCeil - 0.02f - len * t, z + 0.10f * t));
        }
        geo::tube(m, path, 0.018f, 3, 0.5f);
    }
    // scattered papers / tape scraps
    for (int i = 0; i < 14; ++i) {
        const float x = rng.range(-3.7f, 3.7f);
        const float z = rng.range(126.1f, 134.7f);
        const float y = floorY(z, x) + 0.01f;
        const float a = rng.range(0.0f, 6.28f);
        const float s = rng.range(0.06f, 0.16f);
        m.kind = (i % 3 == 0) ? surface_kind::kVoid : surface_kind::kDeck;
        flatQuad(m, V(x - std::cos(a) * s, y, z - std::sin(a) * s), V(x + std::cos(a) * s, y, z + std::sin(a) * s),
                 V(x + std::cos(a) * s * 0.4f - std::sin(a) * s, y, z + std::sin(a) * s * 0.4f + std::cos(a) * s),
                 V(x - std::cos(a) * s * 0.6f - std::sin(a) * s, y, z - std::sin(a) * s * 0.6f + std::cos(a) * s),
                 V(0.0f, 1.0f, 0.0f), 0.2f);
    }
    m.kind = surface_kind::kSediment;
    // silt drifts
    const glm::vec3 piles[][2] = {
        {V(-3.4f, floorY(127.0f, -3.4f) + 0.04f, 127.0f), V(0.9f, 0.16f, 0.8f)},
        {V(3.3f, floorY(132.3f, 3.3f) + 0.04f, 132.3f), V(0.8f, 0.14f, 0.9f)},
        {V(-0.8f, floorY(134.5f, -0.8f) + 0.04f, 134.5f), V(1.1f, 0.10f, 0.5f)},
        {V(2.0f, floorY(128.0f, 2.0f) + 0.04f, 128.0f), V(0.7f, 0.12f, 0.7f)},
        {V(-2.2f, floorY(131.9f, -2.2f) + 0.04f, 131.9f), V(0.9f, 0.13f, 0.6f)},
    };
    for (int i = 0; i < 5; ++i) {
        geo::blob(m, piles[i][0], piles[i][1], 0.30f, 300u + (uint32_t)i, 4, 7, 0.3f);
    }
    m.kind = surface_kind::kSteel;
    // ceiling beams (sagging between the bulkheads), a couple broken
    for (int k = 0; k < 3; ++k) {
        const float z = k==2 ? 134.873f : (127.3f + 3.6f * (float)k);
        const float sag = 0.22f;
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 6; ++i) {
            const float u = (float)i / 6.0f;
            path.push_back(V(-kRoomX + 2.0f * kRoomX * u, kCeil - 0.10f - sag * std::sin(u * kPi), z));
        }
        geo::tube(m, path, 0.075f, 5, 0.55f);
    }
    // a bent beam end hanging through the roof opening
    geo::tube(m, {V(1.2f, kCeil - 0.05f, 131.9f), V(0.4f, kCeil - 0.55f, 131.2f),
                  V(0.0f, kCeil - 1.05f, 130.9f)},
              std::vector<float>{0.07f, 0.06f, 0.04f}, 5, 0.55f, false, true);
}

// ---------------------------------------------------------------------------
// bulkhead dressing (dado rails, ribs), the dead hanging lamp and loose furniture
// ---------------------------------------------------------------------------
void wallDressing(MeshData& m) {
    m.kind = surface_kind::kSteel;
    // dado rail + vertical ribs on the longitudinal bulkheads, stopped by the partition
    for (int side = -1; side <= 1; side += 2) {
        const float x = side * (kRoomX - 0.02f);
        const float segs[2][2] = {{kFore + 0.12f, kPartZ - 0.18f}, {kPartZ + 0.18f, kAft - 0.12f}};
        for (int sgi = 0; sgi < 2; ++sgi) {
            const float z0 = segs[sgi][0], z1 = segs[sgi][1];
            boxEdges(m, V(x, 21.95f, z0), V(0.0f, 0.0f, z1 - z0), V(0.0f, 0.10f, 0.0f),
                     V(-side * 0.05f, 0.0f, 0.0f), 0.5f);
            for (float z = z0 + 0.55f; z + 0.10f < z1; z += 1.10f) {
                boxEdges(m, V(x, 21.32f, z), V(0.0f, 0.0f, 0.09f), V(0.0f, 0.64f, 0.0f),
                         V(-side * 0.045f, 0.0f, 0.0f), 0.5f);
            }
        }
    }
    // horizontal molding on the end bulkheads
    for (int end = 0; end < 2; ++end) {
        const float z = end == 0 ? kFore + 0.02f : kAft - 0.02f;
        const float face = end == 0 ? 1.0f : -1.0f;
        boxEdges(m, V(-kRoomX + 0.05f, 21.95f, z), V(2.0f * kRoomX - 0.10f, 0.0f, 0.0f), V(0.0f, 0.10f, 0.0f),
                 V(0.0f, 0.0f, face * 0.05f), 0.5f);
    }
    // dead hanging lamp over the operator's standing spot
    {
        m.kind=surface_kind::kShackle;
        auto mount=V(3.09f,kCeil,133.71f);
        geo::cylinder(m,mount,mount-V(0,.105f,0),.071f,.045f,12,.41f);
        geo::tube(m,{mount,mount-V(.014f,.182f,.01f),mount-V(.044f,.252f,.018f)},.015f,8,.58f);
        auto f=geo::frameFromY(mount-V(.072f,.477f,.017f),V(.146f,1,-.03f),V(1,0,0));
        geo::lathe(m,f,{{.209f,.0f},{.214f,.008f},{.178f,.04f},{.073f,.152f},
                       {.062f,.197f},{.037f,.22f},{.024f,.241f}},26,.55f);
        m.kind=surface_kind::kSteel;
        geo::blob(m,f.o+V(0,.04f,0),V(.038f,.066f,.038f),.04f,41u,7,12,.48f);
        auto rim=f; std::swap(rim.y,rim.z);
        geo::ring(m,rim,.21f,.21f,.009f,25,6,.62f);
    }
    // steel locker and crates filling the forward corner
    boxEdges(m, V(2.95f, floorY(129.4f, 3.4f), 128.95f), V(0.95f, 0.0f, 0.0f), V(0.0f, 1.30f, 0.0f),
             V(0.0f, 0.0f, 0.85f), 0.5f);
    {
        const float fy = floorY(128.4f, 0.3f);
        boxEdges(m, V(-0.45f, fy, 128.05f), V(0.80f, 0.0f, 0.0f), V(0.0f, 0.42f, 0.0f), V(0.0f, 0.0f, 0.62f), 0.55f);
        boxEdges(m, V(-0.20f, fy + 0.42f, 128.20f), V(0.55f, 0.0f, 0.0f), V(0.0f, 0.34f, 0.0f),
                 V(0.0f, 0.0f, 0.42f), 0.6f);
    }
}

}  // namespace

// ===========================================================================
Room build() {
    Room room;
    room.name = "marconi room";
    room.roomId = 5;
    MeshData& m = room.mesh;
    m.vertices.reserve(40000);
    m.indices.reserve(60000);
    m.kind = surface_kind::kSteel;

    buildShell(m);
    buildPartition(m);
    radioBench(m);
    tapeDesk(m);
    furnishings(m);
    wallDressing(m);
    debris(m);

    // portal: the collapsed-roof opening in the ceiling, wound CCW seen from above
    room.portal[0] = glm::vec4(V(-kPortalX, kCeil, kPortalZ0), 1.0f);
    room.portal[1] = glm::vec4(V(-kPortalX, kCeil, kPortalZ1), 1.0f);
    room.portal[2] = glm::vec4(V(kPortalX, kCeil, kPortalZ1), 1.0f);
    room.portal[3] = glm::vec4(V(kPortalX, kCeil, kPortalZ0), 1.0f);
    room.boundsMin = V(-kRoomX - 0.3f, 20.9f, kFore - 0.3f);
    room.boundsMax = V(kRoomX + 0.3f, kCeil + kCeilT + 0.2f, kAft + 0.3f);

    logger::info("interior_marconi: %zu verts, %zu tris, portal %.2f..%.2f x %.2f..%.2f",
                 m.vertices.size(), m.triangles(), -kPortalX, kPortalX, kPortalZ0, kPortalZ1);
    return room;
}

glm::vec3 keyItemPosition() { return coilPos(); }

}  // namespace interior_marconi
