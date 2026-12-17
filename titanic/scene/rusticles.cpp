#include "scene/rusticles.hpp"
#include "scene/anchors.hpp"
#include "scene/geo.hpp"
#include "scene/bow_openings.hpp"
#include "scene/hull.hpp"
#include "scene/railings.hpp"
#include "engine/noise.hpp"

#include <cmath>
#include <vector>

// Rusticles: icicle-like growths of iron oxides built by bacteria that are eating the
// wreck. They hang from every edge that water can drip from - the gunwale, the rail
// bars, the lap seams of the plating, porthole rims, the anchors - and, because the
// bow flares, most of them hang clear of the shell and cast shadows on it.
//
// Each strand has uneven nodules and occasional forks. uv.y runs 0 (root) -> 1 (tip) and
// `wear` is a per-strand random number; the surface shader turns those into the
// dark-root / orange-body / ochre-tip colouring.
namespace rusticles {
namespace {

using namespace hull::shape;

constexpr int kSides = 5;

struct Builder {
    MeshData& m;
    geo::Rng rng;
    glm::vec3 current{0.035f, 0.0f, 0.020f};       // every strand leans a little down-current
    int count = 0;

    void strand(const glm::vec3& root, float length, float radius) {
        if (root.z < kZ0+.45f && std::abs(root.x)<.26f) {
            const float dy=root.y-bow_openings::kStemEyeY;
            if (dy>-.28f && dy<.32f) return;
            if (dy>=.32f) length=std::min(length,dy-.30f);
        }
        // never poke into the mud
        const float ground = noise::seabedHeight(root.x, root.z) + 0.04f;
        length = std::min(length, root.y - ground);
        if (length < 0.03f) return;
        radius = std::min(radius, 0.35f * length + 0.006f);

        // The upper bow gets a crumbling mineral skin instead of a smooth
        // cone. Grow misaligned bulbs with occasional short side growth.
        const bool near = root.z < 28.f && root.y > 5.f;
        const int segments = near ? (length>.54f?10:(length>.23f?7:4)) : (length>.55f?4:3);
        const float wear = rng.next();
        const float phase = rng.range(0.f, geo::kTwoPi);
        const float twist = rng.range(0.f, geo::kTwoPi);
        const glm::vec3 wander(rng.signedUnit() * .08f, 0.f, rng.signedUnit() * .08f);
        const uint32_t base = (uint32_t)m.vertices.size();
        const glm::vec3 lateral(std::cos(phase),0.f,std::sin(phase));
        const glm::vec3 across(-lateral.z,0.f,lateral.x);
        auto centreAt=[&](float t){
            return root + glm::vec3(0.f,-length*t,0.f) + (current+wander)*(length*t*t)
                  + radius*t*(lateral*(.53f*std::sin(9.4f*t+phase)) + across*(.44f*std::sin(11.3f*t+twist)));
        };
        float crust = near ? 1.28f+.52f*wear : 1.f;
        for(int k=0;k<segments;++k) {
            float t=k/float(segments);
            const glm::vec3 centre=centreAt(t);
            float b=.68f+.32f*std::cos(phase+10.f*t);
            float bulb=.57f+.68f*geo::hash2(phase+7.f*float(k),twist);
            float r=radius*crust*std::pow(1.f-t,.57f)*(.39f+.61f*b)*bulb;
            if(k==0) r=radius*crust*1.32f;
            if(k==segments-1) r*=.88f;
            for(int a=0;a<kSides;++a) {
                float angle=twist+geo::kTwoPi*float(a)/kSides+.27f*std::sin(phase+t*6.f);
                glm::vec3 dir(std::cos(angle),0.f,std::sin(angle));
                const float rough=geo::hash2(phase+float(k),float(a)+4.f);
                const float knot=geo::hash2(float(a)+1.f,twist+float(k));
                auto v=geo::vertex(centre+dir*r*(.72f+.59f*rough),
                          dir+glm::vec3(0.f,-.16f+.64f*(knot-.5f),0.f),{a/float(kSides),t},
                          clamp01(wear+.44f*(rough-.5f)));
                v.kind=surface_kind::kRusticle;
                m.vertices.push_back(v);
            }
        }
        Vertex tip=geo::vertex(centreAt(1.f),{0,-1,0},{.5f,1.f},wear);
        tip.kind=surface_kind::kRusticle;
        m.vertices.push_back(tip);
        for(int k=0;k+1<segments;++k) for(int a=0;a<kSides;++a) {
            uint32_t i0=base+k*kSides+a,i1=base+k*kSides+(a+1)%kSides;
            m.indices.insert(m.indices.end(),{i0,i1,i1+kSides,i0,i1+kSides,i0+kSides});
        }
        uint32_t tipIndex=base+segments*kSides;
        for(int a=0;a<kSides;++a) {
            uint32_t i=base+(segments-1)*kSides;
            m.indices.insert(m.indices.end(),{i+a,i+(a+1)%kSides,tipIndex});
        }
        if(near && length>.31f && wear>.37f) {
            float t=.20f+.38f*geo::hash1(phase);
            auto a=centreAt(t);
            auto b=a+radius*lateral*1.35f-glm::vec3(0,.068f,0);
            auto c=b+radius*lateral*(.85f+wear*.8f)-glm::vec3(0,length*(.09f+wear*.24f),0);
            geo::tube(m,{a,b,glm::mix(b,c,.52f)+radius*across*.5f,c},
                        {radius*.78f,radius*.71f,radius*.48f,radius*.12f},4,wear,false,true,true);
        }
        ++count;
    }

    // A run of strands along a line of roots. `rootAt(u)` gives the root for u in [0, 1];
    // `density` strands per metre; lengths are clustered: long curtains alternate with
    // nearly bare stretches, like on the real wreck.
    template <typename RootFn>
    void curtain(float runLength, float density, float minLength, float maxLength, float seed, RootFn rootAt,
                 float bare = 0.25f) {
        const int n = std::max(1, (int)(runLength * density));
        for (int i = 0; i < n; ++i) {
            const float u = ((float)i + rng.next()) / (float)n;
            const float cluster = geo::smooth01(0.28f, 0.72f, geo::fbm2(u * runLength * 0.55f + seed, seed * 1.7f, 2));
            const float pick = rng.next();
            if (pick > bare + (1.0f - bare) * cluster) continue;
            const float h = rng.next();
            const float length = minLength + (maxLength - minLength) * h * h * (bare + (1.0f - bare) * cluster);
            const float radius = 0.008f + 0.035f * length * (0.6f + 0.8f * rng.next());
            strand(rootAt(u), length, std::min(radius, 0.05f));
        }
    }
};

// Frame on the shell (see anchors.cpp).
geo::Frame hullFrame(float s, float y, float side) {
    geo::Frame f;
    f.o = surfacePoint(s, y);
    f.z = surfaceNormal(s, y);
    const glm::vec3 up = glm::normalize(surfacePoint(s, y + 0.3f) - surfacePoint(s, y - 0.3f));
    f.y = glm::normalize(up - f.z * glm::dot(up, f.z));
    f.x = glm::cross(f.y, f.z);
    if (side < 0.0f) {
        f.o.x = -f.o.x;
        f.x.x = -f.x.x;
        f.y.x = -f.y.x;
        f.z.x = -f.z.x;
    }
    return f;
}

}  // namespace

MeshData build() {
    MeshData m;
    m.kind = surface_kind::kRusticle;
    m.vertices.reserve(260000);
    m.indices.reserve(900000);
    Builder b{m, geo::Rng(20260912u)};

    for (int sideIndex = 0; sideIndex < 2; ++sideIndex) {
        const float side = sideIndex == 0 ? 1.0f : -1.0f;
        const float seed = side > 0.0f ? 3.0f : 41.0f;

        // --- the gunwale: the great curtain under the forecastle deck edge -------------------
        b.curtain(33.4f, 29.0f, 0.085f, 1.72f, seed, [&](float u) {
            const float s = 0.35f + 33.4f * u;
            const float y = fcTop(s);
            return glm::vec3(side * (halfWidthAt(s, y) - 0.01f), y - 0.05f, kZ0 + s);
        });
        // second, shorter fringe from the lower edge of the sheer strake
        b.curtain(33.4f, 18.0f, 0.06f, 0.63f, seed + 7.0f, [&](float u) {
            const float s = 0.35f + 33.4f * u;
            const float y = fcTop(s) - 0.32f;
            return glm::vec3(side * (halfWidthAt(s, y) - 0.003f), y, kZ0 + s);
        });

        // --- rail bars -------------------------------------------------------------------------
        for (int course = 0; course < railings::kCourses; ++course) {
            const float run = railings::kLastS - railings::kFirstS;
            const bool topRail = course == railings::kCourses - 1;
            b.curtain(run, topRail ? 7.0f : 5.0f, 0.03f, topRail ? 0.42f : 0.26f, seed + 13.0f * (float)(course + 1),
                      [&](float u) {
                          const float s = railings::kFirstS + run * u;
                          if (!railings::present(s, side)) return glm::vec3(0.0f, -1000.0f, 0.0f);
                          return railings::railPoint(s, side, course) - glm::vec3(0.0f, 0.012f, 0.0f);
                      });
        }

        // --- lap seams of the shell plating --------------------------------------------------
        for (int seam = 1; seam <= 5; ++seam) {
            const float run = 78.0f;
            b.curtain(run, 7.0f, 0.05f, 1.35f, seed + 5.0f * (float)seam, [&](float u) {
                const float s = 0.8f + run * u;
                const float top = shellTop(s);
                const float y = top - kStrakeHeight * (float)seam;
                if (bow_openings::inBolster(s, top-y)) return glm::vec3(0,-1000,0);
                if (y > top - 0.15f) return glm::vec3(0.0f, -1000.0f, 0.0f);
                const float w = halfWidthAt(s, y);
                if (w < 0.05f) return glm::vec3(0.0f, -1000.0f, 0.0f);
                const float t=(y-9.55f)/.26f;
                float bulge=.10f*std::exp(-.5f*t*t)*(1.f-smoothstep(18.f,30.f,s));
                return glm::vec3(side * (w + bulge + 0.001f), y, kZ0 + s);
            }, 0.04f);
        }

        // --- portholes: every sidelight weeps ------------------------------------------------
        for (int row = 0; row < kPortholeRows; ++row) {
            for (float s = kPortholeRowStart[row]; s <= std::min(kPortholeRowEnd[row], 80.0f); s += kPortholePitch) {
                if (!bow_openings::isPort(s,row)) continue;
                const float top = shellTop(s);
                const float y = top - kPortholeRowDrop[row];
                if (y > top - 0.4f) continue;
                const int n = 3 + (int)(b.rng.next() * 5.0f);
                for (int i = 0; i < n; ++i) {
                    const float dx = b.rng.signedUnit() * kPortholeRadius * 1.05f;
                    const float dy = -std::sqrt(std::max(0.0f, kPortholeRadius * kPortholeRadius - dx * dx)) - 0.03f;
                    const float ss = s + dx, yy = y + dy;
                    const float h = b.rng.next();
                    b.strand(glm::vec3(side * (halfWidthAt(ss, yy) + 0.02f), yy, kZ0 + ss), 0.10f + 0.75f * h * h,
                             0.010f + 0.016f * b.rng.next());
                }
            }
        }

        // --- bower anchor and hawse pipe ----------------------------------------------------------
        {
            const float yMouth = fcTop(kHawseS) - kHawseDrop;
            const geo::Frame mouth = hullFrame(kHawseS, yMouth, side);
            for (int i = 0; i < 26; ++i) {                         // lower lip of the bolster
                const float a = 3.14159265f * (1.08f + 0.84f * b.rng.next());
                const glm::vec3 root = mouth.point(glm::vec3(std::cos(a) * 0.51f, std::sin(a) * 0.72f, 0.15f));
                const float h = b.rng.next();
                b.strand(root, 0.12f + 0.8f * h * h, 0.012f + 0.02f * b.rng.next());
            }
            const geo::Frame head = anchors::bowerFrame(side < 0);
            for (int i = 0; i < 52; ++i) {                         // crown, palms and fluke edges
                float x=b.rng.signedUnit()*.8f, y=-.37f+.17f*std::abs(x), z=b.rng.range(-.12f,.165f);
                if(i%3==0) {
                    y=b.rng.range(.08f,1.29f);
                    x=(x<0?-1.f:1.f)*(.775f+b.rng.signedUnit()*.17f);
                    z=.125f-.056f*y;
                }
                const glm::vec3 root=head.point(1.22f*glm::vec3(x,y,z));
                const float h = b.rng.next();
                b.strand(root, 0.10f + 0.9f * h * h, 0.012f + 0.022f * b.rng.next());
            }
        }

        // --- under the breakwater stays / deck edge fittings: short stubs along the inner gunwale ---
        b.curtain(30.8f, 3.0f, 0.03f, 0.16f, seed + 77.0f, [&](float u) {
            const float s = 3.0f + 30.8f * u;
            return glm::vec3(side * (deckEdgeHalf(s) + 0.01f), fcTop(s) - 0.02f, kZ0 + s);
        });
    }

    // --- stem head: long strands down the leading edge -------------------------------------
    for (int i = 0; i < 46; ++i) {
        const float t = b.rng.next();
        const float y = kStemHeadY - 0.1f - 3.6f * t * t;
        if (std::abs(y-bow_openings::kStemEyeY)<.39f) continue;
        const float side = b.rng.next() < 0.5f ? -1.0f : 1.0f;
        const float h = b.rng.next();
        b.strand(glm::vec3(side * 0.07f, y, kZ0 + stemS(y) - 0.08f + 0.05f * b.rng.next()), 0.12f + 1.1f * h * h,
                 0.012f + 0.02f * b.rng.next());
    }

    // --- anchor crane jib ---------------------------------------------------------------------
    {
        const glm::vec3 foot(0.0f, deckYAt(10.4f, 0.0f), kZ0 + 10.4f);
        const glm::vec3 a = foot + glm::vec3(-0.25f, 3.25f, -0.45f), c = foot + glm::vec3(-1.55f, 4.0f, -2.6f);
        for (int i = 0; i < 30; ++i) {
            const float t = b.rng.next();
            const float h = b.rng.next();
            const glm::vec3 elbow = foot + glm::vec3(-.85f,3.85f,-1.45f);
            const glm::vec3 root = t < .5f ? glm::mix(a,elbow,t*2.f) : glm::mix(elbow,c,t*2.f-1.f);
            b.strand(root - glm::vec3(0.0f, 0.086f, 0.0f), 0.08f + 0.7f * h * h, 0.010f + 0.015f * b.rng.next());
        }
    }
    return m;
}

}  // namespace rusticles
