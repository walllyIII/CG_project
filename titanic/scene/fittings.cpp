#include "scene/fittings.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"

#include <cmath>
#include <vector>

// Forecastle deck furniture, laid out after the builder's plans of the Olympic class
// (stations are metres aft of the stem head):
//    4- 8  centre anchor well (anchor itself: anchors.cpp)
//    7-15  the two bower cables: hawse pipes -> cable holders
//   10     anchor crane on the centreline
//   15.6   cable holders (wildcats), 20.5 capstans
//   11-35  mooring bitts along both sides
//   24-28  V-shaped breakwater
//   29-33  No. 1 hatch: coaming and the open trunk below it (the cover is gone)
//   39.5   foremast step; the mast itself fell aft across the well deck
//   49, 55 hatches No. 2 and 3 on the well deck
namespace fittings {
namespace {

using namespace hull::shape;

glm::vec3 onDeck(float s, float x, float lift = 0.0f) { return glm::vec3(x, deckYAt(s, x) + lift, kZ0 + s); }

geo::Frame upright(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

// Stud-link cable lying on the deck along `path`, links alternately flat and on edge.
void addCable(MeshData& m, const std::vector<glm::vec3>& path, uint32_t seed) {
    const float length = 0.50f, width = 0.31f, bar = 0.047f, pitch = 0.37f;
    geo::Rng rng(seed);
    float carried = 0.0f;
    int index = 0;
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const glm::vec3 segment = path[i + 1] - path[i];
        const float segmentLength = glm::length(segment);
        const glm::vec3 along = segment / std::max(segmentLength, 1e-5f);
        float at = pitch - carried;
        while (at <= segmentLength) {
            const bool flat = (index % 2) == 0;
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            glm::vec3 side = flat ? glm::normalize(glm::cross(up, along)) : up;
            // every link has settled a little differently
            side = glm::normalize(side + glm::vec3(rng.signedUnit(), rng.signedUnit(), rng.signedUnit()) * 0.16f);
            glm::vec3 centre = path[i] + along * at;
            centre.y += flat ? bar : 0.5f * width - 0.02f;
            geo::chainLink(m, centre, along + glm::vec3(0.0f, rng.signedUnit() * 0.06f, 0.0f), side, length, width, bar,
                           0.35f + 0.3f * rng.next());
            ++index;
            at += pitch;
        }
        carried = segmentLength - (at - pitch);
    }
}

void addBitts(MeshData& m, float s, float x) {
    const float yaw = std::atan2(deckEdgeHalf(s + 0.5f) - deckEdgeHalf(s - 0.5f), 1.0f) * (x > 0.0f ? 1.0f : -1.0f);
    geo::Frame f = upright(onDeck(s, x), yaw);
    geo::box(m, f, glm::vec3(0.0f, 0.045f, 0.0f), glm::vec3(0.30f, 0.045f, 0.78f), 0.35f);
    const std::vector<glm::vec2> post = {{0.19f, 0.0f}, {0.185f, 0.52f}, {0.25f, 0.56f}, {0.25f, 0.64f}, {0.12f, 0.68f}, {0.0f, 0.69f}};
    for (int k = -1; k <= 1; k += 2) {
        geo::Frame p = f;
        p.o = f.point(glm::vec3(0.0f, 0.09f, 0.42f * (float)k));
        geo::lathe(m, p, post, 12, 0.30f, false);
    }
}

}  // namespace

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;

    // --- bower cables: deck hawse castings -> cable holders ---------------------------
    for (int side = -1; side <= 1; side += 2) {
        const float sx = (float)side;
        // deck end of the hawse pipe: a raised oval casting with a black throat
        geo::Frame casting = upright(onDeck(7.2f, sx * 1.72f, 0.05f));
        geo::Frame rim;
        rim.o = casting.o;
        rim.x = casting.x;
        rim.y = casting.z;
        rim.z = casting.y;
        geo::ring(m, rim, 0.46f, 0.62f, 0.10f, 16, 6, 0.4f);
        m.kind = surface_kind::kVoid;
        {
            std::vector<glm::vec2> outline;
            for (int i = 0; i < 16; ++i) {
                const float a = geo::kTwoPi * (float)i / 16.0f;
                outline.push_back(glm::vec2(std::cos(a) * 0.46f, std::sin(a) * 0.62f));
            }
            geo::Frame throat = rim;
            throat.o = rim.o + glm::vec3(0.0f, -0.02f, 0.0f);
            geo::prism(m, throat, outline, 0.015f, 0.0f);
        }
        m.kind = surface_kind::kSteel;

        std::vector<glm::vec3> path;
        const int steps = 14;
        for (int i = 0; i <= steps; ++i) {
            const float t = (float)i / (float)steps;
            const float s = 7.45f + (15.05f - 7.45f) * t;
            const float x = sx * (1.72f - 0.14f * t + 0.10f * std::sin(t * 5.0f + (float)side));
            path.push_back(onDeck(s, x));
        }
        addCable(m, path, side > 0 ? 11u : 23u);

        // cable holder (wildcat): a squat, deeply waisted drum
        const std::vector<glm::vec2> holder = {{0.80f, 0.0f},  {0.80f, 0.10f}, {0.56f, 0.20f}, {0.50f, 0.46f}, {0.62f, 0.60f},
                                               {0.84f, 0.66f}, {0.84f, 0.78f}, {0.34f, 0.84f}, {0.30f, 1.02f}, {0.0f, 1.05f}};
        geo::lathe(m, upright(onDeck(15.75f, sx * 1.58f, -0.02f)), holder, 20, 0.36f, false);

        // capstans further aft and outboard
        const std::vector<glm::vec2> capstan = {{0.52f, 0.0f},  {0.52f, 0.08f}, {0.36f, 0.20f}, {0.27f, 0.56f}, {0.36f, 0.88f},
                                                {0.47f, 0.96f}, {0.47f, 1.05f}, {0.20f, 1.10f}, {0.0f, 1.12f}};
        geo::lathe(m, upright(onDeck(20.6f, sx * 3.35f, -0.02f)), capstan, 16, 0.32f, false);

        // mooring bitts
        const float bittStations[4] = {11.2f, 18.6f, 26.6f, 36.0f};
        for (float s : bittStations) addBitts(m, s, sx * (deckEdgeHalf(s) - 0.85f));

        // breakwater: one wing of the V
        {
            const glm::vec3 apex = onDeck(23.8f, 0.0f);
            const glm::vec3 end = onDeck(27.8f, sx * 6.9f);
            const glm::vec3 along = glm::normalize(glm::vec3(end.x - apex.x, 0.0f, end.z - apex.z));
            geo::Frame f;
            f.o = 0.5f * (apex + end);
            f.x = along;
            f.y = glm::vec3(0.0f, 1.0f, 0.0f);
            f.z = glm::cross(f.x, f.y);
            const float half = 0.5f * glm::length(glm::vec2(end.x - apex.x, end.z - apex.z));
            geo::box(m, f, glm::vec3(0.0f, 0.36f, 0.0f), glm::vec3(half, 0.46f, 0.022f), 0.45f);
            // stays behind the plate
            for (int k = 0; k < 5; ++k) {
                const float u = -0.8f + 0.4f * (float)k;
                const glm::vec3 top = f.point(glm::vec3(u * half, 0.78f, 0.0f));
                glm::vec3 foot = f.point(glm::vec3(u * half, 0.0f, 0.0f)) + glm::vec3(0.0f, 0.0f, 0.75f);
                foot.y = deckYAt(foot.z - kZ0, foot.x);
                geo::cylinder(m, top, foot, 0.035f, 0.035f, 5, 0.5f);
            }
        }
    }

    // --- centreline: third capstan and the anchor crane ---------------------------------
    {
        const std::vector<glm::vec2> capstan = {{0.48f, 0.0f}, {0.48f, 0.08f}, {0.33f, 0.20f}, {0.25f, 0.55f}, {0.34f, 0.84f},
                                                {0.44f, 0.92f}, {0.44f, 1.0f}, {0.18f, 1.05f}, {0.0f, 1.07f}};
        geo::lathe(m, upright(onDeck(12.9f, 0.0f, -0.02f)), capstan, 16, 0.34f, false);

        const glm::vec3 foot = onDeck(10.4f, 0.0f);
        geo::lathe(m, upright(foot), {{0.50f, 0.0f}, {0.50f, 0.12f}, {0.30f, 0.30f}, {0.28f, 0.60f}}, 14, 0.4f, false);
        // The jib has slewed to port and droops: the crane was never stowed after the collision.
        std::vector<glm::vec3> path = {foot + glm::vec3(0.0f, 0.5f, 0.0f), foot + glm::vec3(0.0f, 2.2f, 0.0f),
                                       foot + glm::vec3(-0.25f, 3.25f, -0.45f), foot + glm::vec3(-0.85f, 3.85f, -1.45f),
                                       foot + glm::vec3(-1.55f, 4.0f, -2.6f)};
        geo::tube(m, path, {0.21f, 0.19f, 0.16f, 0.13f, 0.11f}, 10, 0.4f, true, true);
        // hook block hanging from the jib head
        geo::cylinder(m, path.back(), path.back() + glm::vec3(0.0f, -1.3f, 0.0f), 0.018f, 0.018f, 5, 0.6f);
        geo::blob(m, path.back() + glm::vec3(0.0f, -1.45f, 0.0f), glm::vec3(0.13f, 0.20f, 0.10f), 0.25f, 5u, 6, 8, 0.6f);
    }

    // --- No. 1 hatch: coaming and open trunk -----------------------------------------------
    {
        const float s0 = kHatchS0, s1 = kHatchS1, half = kHatchHalf;
        const float sMid = 0.5f * (s0 + s1);
        const float deckTop = deckYAt(sMid, 0.0f);
        const float deckLow = deckYAt(sMid, half);
        const float coamingTop = deckTop + 0.78f;
        const float thick = 0.07f;
        geo::Frame f = upright(glm::vec3(0.0f, 0.0f, kZ0 + sMid));
        const float midY = 0.5f * (coamingTop + deckLow - 0.1f), halfY = 0.5f * (coamingTop - deckLow + 0.1f);
        const float halfLength = 0.5f * (s1 - s0);
        geo::box(m, f, glm::vec3(half + thick, midY, 0.0f), glm::vec3(thick, halfY, halfLength + 2.0f * thick), 0.35f);
        geo::box(m, f, glm::vec3(-half - thick, midY, 0.0f), glm::vec3(thick, halfY, halfLength + 2.0f * thick), 0.35f);
        geo::box(m, f, glm::vec3(0.0f, midY, halfLength + thick), glm::vec3(half, halfY, thick), 0.35f);
        geo::box(m, f, glm::vec3(0.0f, midY, -halfLength - thick), glm::vec3(half, halfY, thick), 0.35f);

        // trunk walls (seen from inside) and the silted-up bottom
        const float bottom = deckTop - 8.5f;
        const glm::vec3 corner[4] = {glm::vec3(-half, 0.0f, kZ0 + s0), glm::vec3(half, 0.0f, kZ0 + s0),
                                     glm::vec3(half, 0.0f, kZ0 + s1), glm::vec3(-half, 0.0f, kZ0 + s1)};
        const glm::vec3 centre(0.0f, 0.0f, kZ0 + sMid);
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 a = corner[k], b = corner[(k + 1) % 4];
            const glm::vec3 inward = glm::normalize(centre - 0.5f * (a + b));
            const int bands = 4;
            for (int band = 0; band < bands; ++band) {
                const float y0 = coamingTop - 0.4f - (coamingTop - 0.4f - bottom) * (float)band / (float)bands;
                const float y1 = coamingTop - 0.4f - (coamingTop - 0.4f - bottom) * (float)(band + 1) / (float)bands;
                geo::quadFacing(m, geo::vertex(glm::vec3(a.x, y0, a.z), inward, glm::vec2(0.0f, y0), 0.3f),
                                geo::vertex(glm::vec3(b.x, y0, b.z), inward, glm::vec2(1.0f, y0), 0.3f),
                                geo::vertex(glm::vec3(b.x, y1, b.z), inward, glm::vec2(1.0f, y1), 0.3f),
                                geo::vertex(glm::vec3(a.x, y1, a.z), inward, glm::vec2(0.0f, y1), 0.3f), inward);
            }
        }
        m.kind = surface_kind::kDeck;
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        geo::quadFacing(m, geo::vertex(glm::vec3(-half, bottom, kZ0 + s0), up, glm::vec2(0.0f), 0.2f),
                        geo::vertex(glm::vec3(half, bottom, kZ0 + s0), up, glm::vec2(1.0f, 0.0f), 0.2f),
                        geo::vertex(glm::vec3(half, bottom, kZ0 + s1), up, glm::vec2(1.0f, 1.0f), 0.2f),
                        geo::vertex(glm::vec3(-half, bottom, kZ0 + s1), up, glm::vec2(0.0f, 1.0f), 0.2f), up);
        m.kind = surface_kind::kSteel;
    }

    // NOTE: the fallen foremast and the well-deck cargo hatches live in
    // scene/deckgear.cpp (M1-C), and the forecastle vents/winches in scene/forecastle.cpp.
    return m;
}

}  // namespace fittings
