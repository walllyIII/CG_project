#include "scene/debris.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/noise.hpp"

#include <cmath>
#include <vector>

// What lies on the mud around the bow:
//   * clods and slabs of sediment thrown up when the bow ploughed in
//   * ice-rafted boulders and cobbles (the abyssal plain is littered with them)
//   * coal from the bunkers, in drifts
//   * torn shell plating and the fallen port rail section
//   * the cover of the No. 1 hatch, blown off on impact, ahead of the bow
namespace debris {
namespace {

using namespace hull::shape;

float ground(float x, float z) { return noise::seabedHeight(x, z); }

// Distance from the hull side at the mud line (negative inside the plan outline).
float hullClearance(float x, float z) {
    const float s = z - kZ0;
    const float sc = std::max(0.0f, std::min(kLength, s));
    const float half = halfWidthAt(sc, ground(x, z) + 0.3f);
    const float dx = std::abs(x) - half;
    const float dz = s < 0.0f ? -s : (s > kLength ? s - kLength : 0.0f);
    if (dz > 0.0f) return std::sqrt(std::max(dx, 0.0f) * std::max(dx, 0.0f) + dz * dz);
    return dx;
}

geo::Frame groundFrame(float x, float z, float yaw, float tiltX, float tiltZ, float lift) {
    const float e = 0.4f;
    const glm::vec3 n = glm::normalize(glm::vec3(ground(x - e, z) - ground(x + e, z), 2.0f * e, ground(x, z - e) - ground(x, z + e)) +
                                       glm::vec3(tiltX, 0.0f, tiltZ));
    geo::Frame f = geo::frameFromY(glm::vec3(x, ground(x, z) + lift, z), n, glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw)));
    return f;
}

}  // namespace

MeshData build() {
    MeshData m;
    m.vertices.reserve(140000);
    m.indices.reserve(420000);
    geo::Rng rng(19120415u);

    // --- sediment clods along the hull: the lip of the furrow the bow dug --------------------
    m.kind = surface_kind::kSediment;
    for (int i = 0; i < 260; ++i) {
        const float s = rng.range(-5.0f, 70.0f);
        const float side = rng.next() < 0.5f ? -1.0f : 1.0f;
        const float z = kZ0 + s;
        const float sc = std::max(0.0f, s);
        // start from the hull side and step outward until we are outside the plating
        float x = side * (halfWidthAt(sc, 5.0f) + rng.range(-0.3f, 0.3f));
        const float out = std::pow(rng.next(), 2.2f) * 7.0f;
        x += side * out;
        const float size = (0.12f + 0.75f * std::pow(rng.next(), 3.0f)) * (1.0f - 0.08f * out);
        if (size < 0.08f) continue;
        const glm::vec3 radii(size * rng.range(0.9f, 1.7f), size * rng.range(0.25f, 0.5f), size * rng.range(0.9f, 1.7f));
        const glm::vec3 centre(x, ground(x, z) + radii.y * rng.range(-0.68f,-0.12f), z);
        const bool big = size > 0.45f;
        size_t from=m.vertices.size();
        geo::blob(m, centre, radii, 0.55f, rng.nextU32(), big ? 9 : 6, big ? 14 : 9, 0.0f);
        // The crust broke and settled *on* the strike ridge. Bend these
        // clods to its slope, without stretching solid boulders below.
        if(s<37.f) {
            const float g=ground(x,z);
            for(size_t j=from;j<m.vertices.size();++j) {
                Vertex& v=m.vertices[j];
                float local=ground(v.position.x,v.position.z);
                v.position.y+=.94f*(local-g)-.022f;
                float dx=(ground(v.position.x+.08f,v.position.z)-local)/.08f;
                float dz=(ground(v.position.x,v.position.z+.08f)-local)/.08f;
                v.normal=glm::normalize(v.normal-.94f*v.normal.y*glm::vec3(dx,0,dz));
            }
        }
    }

    // Lenses of granular spoil and small fragments of plating. Clusters
    // follow the foot of the wreck instead of covering the entire plain.
    {
        geo::Rng spoil(0xA851Du);
        for(int j=0;j<64;++j) {
            const float sign=spoil.next()<.55f?1.f:-1.f;
            float station=spoil.range(-3.f,26.f);
            float z0=kZ0+station;
            float x0=sign*(halfWidthAt(std::max(0.f,station),5.4f)+spoil.range(.34f,6.2f));
            for(int i=0;i<15;++i) {
                float x=x0+spoil.signedUnit()*1.41f, z=z0+spoil.signedUnit()*1.17f;
                float t=spoil.next();
                float r=.041f+.22f*t*t*t;
                float h=ground(x,z);
                if(hullClearance(x,z)<.08f) continue;
                m.kind=(i%13==0) ? surface_kind::kShackle :
                       (i%5==0 ? surface_kind::kRock : surface_kind::kSediment);
                const glm::vec3 rad(r*spoil.range(.6f,1.3f),r*spoil.range(.24f,.68f),r*spoil.range(.6f,1.8f));
                const glm::vec3 centre(x,h-rad.y*.22f-.011f,z);
                size_t first=m.vertices.size();
                uint32_t key=spoil.nextU32();
                geo::blob(m,centre,rad,.58f,key,4,6,spoil.next());
                float ax=(ground(x+.15f,z)-ground(x-.15f,z))/.30f;
                float az=(ground(x,z+.15f)-ground(x,z-.15f))/.30f;
                for(size_t k=first;k<m.vertices.size();++k) {
                    auto& q=m.vertices[k];
                    q.position.y+=ax*(q.position.x-x)+az*(q.position.z-z);
                    q.normal=glm::normalize(q.normal-q.normal.y*glm::vec3(ax,0,az));
                }
            }
        }
    }

    // --- boulders, cobbles ---------------------------------------------------------------------
    m.kind = surface_kind::kRock;
    for (int i = 0; i < 520; ++i) {
        // denser near the wreck, thinning out to 80 m
        const float radius = 4.0f + 76.0f * std::pow(rng.next(), 1.6f);
        const float angle = rng.range(0.0f, geo::kTwoPi);
        const float x = radius * std::cos(angle), z = 14.0f + radius * std::sin(angle);
        if (hullClearance(x, z) < 0.6f) continue;
        const float h = rng.next();
        const float size = 0.05f + 0.42f * h * h * h + (rng.next() < 0.03f ? rng.range(0.5f, 1.1f) : 0.0f);
        const glm::vec3 radii(size * rng.range(0.8f, 1.4f), size * rng.range(0.5f, 0.9f), size * rng.range(0.8f, 1.4f));
        const glm::vec3 centre(x, ground(x, z) + radii.y * rng.range(-0.42f, 0.08f), z);
        const bool big = size > 0.35f;
        geo::blob(m, centre, radii, 0.24f, rng.nextU32(), big ? 8 : 5, big ? 12 : 7, 0.25f * rng.next());
    }

    // --- coal: drifts of small black lumps ------------------------------------------------------
    for (int drift = 0; drift < 22; ++drift) {
        const float radius = 6.0f + 40.0f * rng.next();
        const float angle = rng.range(0.0f, geo::kTwoPi);
        const float cx = radius * std::cos(angle), cz = 10.0f + radius * std::sin(angle);
        const int lumps = 14 + (int)(rng.next() * 30.0f);
        for (int i = 0; i < lumps; ++i) {
            const float x = cx + rng.signedUnit() * rng.next() * 2.4f, z = cz + rng.signedUnit() * rng.next() * 2.4f;
            if (hullClearance(x, z) < 0.4f) continue;
            const float size = 0.035f + 0.10f * rng.next() * rng.next();
            const glm::vec3 radii(size * rng.range(0.8f, 1.5f), size * rng.range(0.6f, 1.0f), size * rng.range(0.8f, 1.5f));
            geo::blob(m, glm::vec3(x, ground(x, z) + radii.y * 0.4f, z), radii, 0.35f, rng.nextU32(), 4, 6, 1.0f);
        }
    }

    // --- torn shell plating --------------------------------------------------------------------
    m.kind = surface_kind::kSteel;
    for (int i = 0; i < 46; ++i) {
        const float s = rng.range(-12.0f, 90.0f);
        const float side = rng.next() < 0.5f ? -1.0f : 1.0f;
        const float z = kZ0 + s;
        const float x = side * (halfWidthAt(std::max(0.0f, std::min(kLength, s)), 5.0f) + 1.5f + 16.0f * std::pow(rng.next(), 1.8f));
        if (hullClearance(x, z) < 1.0f) continue;
        const float length = rng.range(0.5f, 2.6f), width = rng.range(0.3f, 1.4f);
        const geo::Frame f = groundFrame(x, z, rng.range(0.0f, geo::kTwoPi), rng.signedUnit() * 0.35f, rng.signedUnit() * 0.35f,
                                         rng.range(-.090f, -.012f));
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(0.5f * length, 0.012f, 0.5f * width), 0.2f + 0.6f * rng.next());
        if (rng.next() < 0.5f) {       // a frame or stiffener still riveted to it
            geo::box(m, f, glm::vec3(0.0f, 0.06f, rng.signedUnit() * 0.3f * width), glm::vec3(0.5f * length, 0.06f, 0.02f),
                     0.3f + 0.5f * rng.next());
        }
    }

    // --- the fallen port rail section: 4.5 m of rail lying on its side under the gap ----------
    {
        const float sMid = 0.5f * (kRailGapS0 + kRailGapS1);
        const float z = kZ0 + sMid;
        const float x = -(halfWidthAt(sMid, 5.5f) + 2.7f);
        geo::Frame f = groundFrame(x, z, 1.25f, 0.0f, 0.0f, 0.05f);
        // frame: x along the rail, z across the (fallen) height of the rail, y = up out of the mud
        const float half = 0.5f * (kRailGapS1 - kRailGapS0);
        const float heights[4] = {0.27f, 0.53f, 0.79f, 1.07f};
        for (int course = 0; course < 4; ++course) {
            std::vector<glm::vec3> path;
            for (int k = 0; k <= 8; ++k) {
                const float u = -1.0f + 0.25f * (float)k;
                path.push_back(f.point(glm::vec3(u * half, 0.03f + 0.05f * std::sin(u * 2.3f + (float)course), heights[course] - 0.55f)));
            }
            geo::tube(m, path, course == 3 ? 0.026f : 0.017f, 5, 0.6f, true);
        }
        for (int k = 0; k < 4; ++k) {
            const float u = -1.0f + 2.0f * (float)k / 3.0f;
            geo::cylinder(m, f.point(glm::vec3(u * half, 0.03f, -0.58f)), f.point(glm::vec3(u * half, 0.06f, 0.54f)), 0.027f, 0.027f,
                          6, 0.6f);
        }
    }

    // --- No. 1 hatch cover, 20 m ahead of the stem, edge-down in the mud ----------------------
    {
        const float x = 8.5f, z = -27.0f;
        geo::Frame f = groundFrame(x, z, 0.5f, 0.28f, -0.10f, 0.30f);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(2.35f, 0.05f, 2.25f), 0.35f);
        for (int k = -2; k <= 2; ++k) {     // stiffening beams
            geo::box(m, f, glm::vec3(0.9f * (float)k, 0.10f, 0.0f), glm::vec3(0.05f, 0.09f, 2.25f), 0.45f);
        }
        geo::box(m, f, glm::vec3(0.0f, 0.10f, 2.2f), glm::vec3(2.35f, 0.10f, 0.05f), 0.45f);
        geo::box(m, f, glm::vec3(0.0f, 0.10f, -2.2f), glm::vec3(2.35f, 0.10f, 0.05f), 0.45f);
    }

    return m;
}

}  // namespace debris
