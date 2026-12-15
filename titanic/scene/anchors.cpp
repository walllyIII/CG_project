#include "scene/anchors.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"

#include <cmath>
#include <vector>

// Ground tackle of the forecastle:
//   * the two 7.75 t Hall stockless bower anchors, still housed in their hawse pipes
//     with the flukes lying against the shell plating on either side of the bolster
//   * the cast bolsters (rims) of the hawse pipes
//   * the 15.75 t centre anchor in its well on the forecastle deck, behind the stem
namespace anchors {
namespace {

using namespace hull::shape;

// Hall stockless anchor. Local frame: origin on the crown pin, +Y along the shank toward
// the shackle, +X across the head, +Z out of the surface the anchor lies against.
// Everything is a casting: heavy, rounded, no sharp arrises.
void addStocklessAnchor(MeshData& m, const geo::Frame& f, float k, const glm::vec3& shankEnd, bool shackle, float wear,
                        uint32_t seed) {
    auto P = [&](float x, float y, float z) { return f.point(glm::vec3(x, y, z) * k); };

    // crown: the cross-head the flukes swing on
    geo::loft(m, {P(-0.92f, 0.02f, 0.0f), P(-0.62f, -0.10f, 0.0f), P(-0.25f, -0.17f, 0.0f), P(0.25f, -0.17f, 0.0f),
                  P(0.62f, -0.10f, 0.0f), P(0.92f, 0.02f, 0.0f)},
              {glm::vec2(0.15f, 0.15f) * k, glm::vec2(0.25f, 0.23f) * k, glm::vec2(0.30f, 0.27f) * k,
               glm::vec2(0.30f, 0.27f) * k, glm::vec2(0.25f, 0.23f) * k, glm::vec2(0.15f, 0.15f) * k},
              f.y, 12, wear, true, true, 3.0f);
    // tripping palms: the lumps that make the flukes bite
    for (int side = -1; side <= 1; side += 2) {
        geo::blob(m, P((float)side * 0.56f, -0.20f, 0.20f), glm::vec3(0.17f, 0.21f, 0.15f) * k, 0.18f,
                  seed + (uint32_t)(side + 2), 6, 9, wear + 0.08f);
    }
    // flukes: broad blades rising beside the shank, tapering to the bills
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side;
        geo::loft(m, {P(sx * 0.70f, -0.06f, 0.02f), P(sx * 0.76f, 0.42f, 0.04f), P(sx * 0.79f, 0.92f, 0.03f),
                      P(sx * 0.79f, 1.32f, 0.01f), P(sx * 0.77f, 1.56f, -0.02f), P(sx * 0.76f, 1.66f, -0.03f)},
                  {glm::vec2(0.20f, 0.16f) * k, glm::vec2(0.26f, 0.14f) * k, glm::vec2(0.25f, 0.11f) * k,
                   glm::vec2(0.18f, 0.08f) * k, glm::vec2(0.08f, 0.045f) * k, glm::vec2(0.02f, 0.02f) * k},
                  f.x, 10, wear, false, true, 2.6f);
    }
    // shank
    {
        const glm::vec3 a = P(0.0f, -0.05f, 0.0f);
        const glm::vec3 mid = glm::mix(a, shankEnd, 0.45f);
        geo::loft(m, {a, mid, shankEnd},
                  {glm::vec2(0.20f, 0.17f) * k, glm::vec2(0.165f, 0.14f) * k, glm::vec2(0.13f, 0.11f) * k}, f.x, 10, wear,
                  false, true, 3.5f);
    }
    if (shackle) {
        const glm::vec3 axis = glm::normalize(shankEnd - f.o);
        geo::Frame ringFrame;
        ringFrame.o = shankEnd + axis * (0.20f * k);
        ringFrame.x = axis;
        ringFrame.y = f.z;
        ringFrame.z = glm::cross(ringFrame.x, ringFrame.y);
        geo::ring(m, ringFrame, 0.26f * k, 0.19f * k, 0.06f * k, 14, 6, wear);
    }
}

// Frame on the starboard shell at (s, y): x along the hull, y up the plating,
// z out of the hull. `port` mirrors it across the centreline.
geo::Frame hullFrame(float s, float y, bool port) {
    geo::Frame f;
    f.o = surfacePoint(s, y);
    f.z = surfaceNormal(s, y);
    const glm::vec3 up = glm::normalize(surfacePoint(s, y + 0.3f) - surfacePoint(s, y - 0.3f));
    f.y = glm::normalize(up - f.z * glm::dot(up, f.z));
    f.x = glm::cross(f.y, f.z);
    if (port) {
        f.o.x = -f.o.x;
        f.x.x = -f.x.x;
        f.y.x = -f.y.x;
        f.z.x = -f.z.x;
    }
    return f;
}

void addBowerAnchor(MeshData& m, bool port) {
    const float s = kHawseS;
    const float yMouth = fcTop(s) - kHawseDrop;

    // hawse pipe: cast bolster standing proud of the plating, black throat
    geo::Frame mouth = hullFrame(s, yMouth, port);
    geo::Frame rim = mouth;
    rim.o = mouth.point(glm::vec3(0.0f, 0.0f, 0.06f));
    m.kind = surface_kind::kSteel;
    geo::ring(m, rim, 0.50f, 0.74f, 0.125f, 24, 8, 0.45f);
    geo::Frame throat = mouth;
    throat.o = mouth.point(glm::vec3(0.0f, 0.0f, 0.03f));
    m.kind = surface_kind::kVoid;
    {
        std::vector<glm::vec2> outline;
        for (int i = 0; i < 24; ++i) {
            const float a = geo::kTwoPi * (float)i / 24.0f;
            outline.push_back(glm::vec2(std::cos(a) * 0.50f, std::sin(a) * 0.74f));
        }
        geo::prism(m, throat, outline, 0.02f, 0.0f);
    }

    // The anchor is hove right home: the shank is up the pipe, the crown hangs below the
    // bolster and the flukes lie against the plating on either side of it.
    m.kind = surface_kind::kSteel;
    const float k = 1.22f;
    const float yCrown = yMouth - 1.72f;
    geo::Frame head = hullFrame(s, yCrown, port);
    const glm::vec3 crownPoint = head.point(glm::vec3(0.0f, 0.0f, 0.36f));
    const glm::vec3 pipePoint = mouth.point(glm::vec3(0.0f, 0.42f, -0.30f));        // inside the hull
    geo::Frame f = geo::frameFromY(crownPoint, pipePoint - crownPoint, head.x);
    if (glm::dot(f.z, head.z) < 0.0f) {       // keep +Z pointing out of the hull
        f.x = -f.x;
        f.z = -f.z;
    }
    addStocklessAnchor(m, f, k, pipePoint, false, 0.42f, port ? 71u : 37u);
}

}  // namespace

MeshData build() {
    MeshData m;
    addBowerAnchor(m, false);
    addBowerAnchor(m, true);

    // Centre anchor in its well on the forecastle, crown forward, shank pointing aft.
    m.kind = surface_kind::kSteel;
    const float sCrown = 4.3f;
    const float k = 1.30f;
    geo::Frame f;
    f.o = glm::vec3(0.0f, deckYAt(sCrown, 0.0f) + 0.26f * k, kZ0 + sCrown);
    f.y = glm::vec3(0.0f, 0.0f, 1.0f);
    f.z = glm::vec3(0.0f, 1.0f, 0.0f);
    f.x = glm::cross(f.y, f.z);
    const glm::vec3 shankEnd(0.0f, deckYAt(sCrown + 4.3f, 0.0f) + 0.16f * k, kZ0 + sCrown + 4.3f);
    addStocklessAnchor(m, f, k, shankEnd, true, 0.38f, 5u);
    return m;
}

}  // namespace anchors