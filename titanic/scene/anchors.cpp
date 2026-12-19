#include "scene/anchors.hpp"
#include "scene/oxide.hpp"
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
    m.kind=surface_kind::kAnchor;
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
                  f.x, 16, wear, false, true, 2.95f);
        // Raised casting rib dying into the point of the fluke.
        geo::loft(m, {P(.702f*sx,-.035f,.147f),P(.746f*sx,.35f,.18f),
                      P(.805f*sx,.92f,.124f),P(.765f*sx,1.54f,.012f)},
                  {glm::vec2(.092f,.076f)*k,glm::vec2(.08f,.055f)*k,
                   glm::vec2(.061f,.041f)*k,glm::vec2(.028f,.032f)*k},f.x,10,.66f,false,true);
        // The sheltered inner arris retains more scale than the exposed
        // cutting edge. Follow the ridge as the casting tapers into the tip.
        if(!shackle) {
            geo::Rng rust(seed+uint32_t(133+side));
            auto rib=[&](float t) {
                return P(sx*(.654f+.107f*t),.046f+t*1.31f,.203f-.139f*t+.047f*std::sin(t*4.19f));
            };
            for(int j=0;j<8;++j) {
                if(rust.next()>.77f) continue;
                float a=j*.115f, b=a+rust.range(.064f,.184f);
                oxide::seam(&m,rust,rib(a),rib(b),f.z,rust.range(.038f,.093f));
                if(j%3==0) oxide::margin(&m,rust,rib(a),rib(a)+f.x*sx*.078f,
                                        f.z,.061f,rust.range(.19f,.68f));
            }
            oxide::margin(&m,rust,P(.54f*sx,-.29f,.28f),P(.67f*sx,-.26f,.264f),f.z,.082f,.77f);
        }
        geo::Rng rng(seed+uint32_t(3+side));
        for(int j=0;j<52;++j) {
            float t=rng.next(), r=rng.range(.008f,.032f);
            float u=.70f+.12f*t+rng.signedUnit()*.137f;
            auto pos=P(sx*u,.015f+t*1.28f,.162f-.095f*t+.044f*std::sin(3.14f*t));
            geo::blob(m,pos,glm::vec3(.92f,1.58f,.77f)*r*k,.5f,rng.nextU32(),4,6,.87f);
        }
    }
    // shank
    {
        const glm::vec3 a = P(0.0f, -0.05f, 0.0f);
        const glm::vec3 mid = glm::mix(a, shankEnd, 0.68f) + f.z*(shackle ? 0.f : .205f);
        const glm::vec3 top=shankEnd-(shackle ? glm::vec3(0) : f.z*.59f)+f.y*(shackle?0.f:.32f);
        if(!shackle) {
            geo::loft(m,{a,mid,shankEnd,top},
                      {glm::vec2(.205f,.172f)*k,glm::vec2(.171f,.147f)*k,
                       glm::vec2(.14f,.122f)*k,glm::vec2(.134f,.11f)*k},f.x,16,wear,false,false,4.6f);
        } else geo::loft(m, {a, mid, shankEnd},
                  {glm::vec2(0.20f, 0.17f) * k, glm::vec2(0.165f, 0.14f) * k, glm::vec2(0.13f, 0.11f) * k}, f.x, 10, wear,
                  false, true, 3.5f);
    }
    // Patchy oxide around the crown seam. The masses follow the casting
    // rather than a uniform ring. The shank is kept clear of the sleeve.
    geo::Rng scale(seed+109u);
    for(int j=0;j<160;++j) {
        float x=scale.range(-.87f,.87f);
        float l=.57f+.36f*std::cos(x*11.f)+.23f*std::sin(x*31.f);
        if(scale.next()>l) continue;
        float h=std::abs(x);
        float y=-.388f+.242f*h*h+scale.signedUnit()*.058f;
        float z=.127f+.042f*std::cos(x*4.f)+.032f*scale.signedUnit();
        auto q=P(x,y,z);
        float r=scale.range(.016f,.060f)*k;
        geo::blob(m,q,{r,r*1.17f,r*.88f},.55f,scale.nextU32(),4,6,.8f);
        if(!shackle && scale.next()>.6f && l>.56f) {
            float d=.05f+scale.next()*.23f;
            glm::vec3 down(0,-d,0);
            geo::tube(m,{q,q+.55f*down+f.z*.022f,q+down+f.x*.018f},
                      {r*.62f,r*.44f,r*.07f},6,.73f,false,true,true);
        }
    }
    m.kind=surface_kind::kShackle;
    geo::cylinder(m,P(0,-.09f,.15f),P(0,-.09f,.292f),.188f*k,.187f*k,28,.60f);
    geo::cylinder(m,P(0,-.09f,.285f),P(0,-.09f,.326f),.136f*k,.115f*k,22,.74f);
    geo::cylinder(m,P(0,-.09f,.32f),P(0,-.09f,.345f),.046f*k,.045f*k,6,.33f);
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

}  // namespace

geo::Frame bowerFrame(bool port) {
    const float s = kHawseS;
    const float yMouth = fcTop(s) - kHawseDrop;

    // The shell cut and curved inward sleeve live in bow_openings.cpp.
    geo::Frame mouth = hullFrame(s, yMouth, port);
    mouth.o.x += port ? -.096f : .096f;

    // The anchor is hove right home: the shank is up the pipe, the crown hangs below the
    // bolster and the flukes lie against the plating on either side of it.
    const float yCrown = yMouth - 1.72f;
    geo::Frame head = hullFrame(s, yCrown, port);
    const glm::vec3 crownPoint = head.point(glm::vec3(0.0f, 0.0f, 0.485f));
    const glm::vec3 pipePoint = mouth.point(glm::vec3(0.0f, 0.18f, -0.155f));        // inside the hull
    geo::Frame f = geo::frameFromY(crownPoint, pipePoint - crownPoint, head.x);
    if (glm::dot(f.z, head.z) < 0.0f) {       // keep +Z pointing out of the hull
        f.x = -f.x;
        f.z = -f.z;
    }
    return f;
}

namespace {
void addBowerAnchor(MeshData& m, bool port) {
    m.kind=surface_kind::kSteel;
    auto f=bowerFrame(port);
    auto mouth=hullFrame(kHawseS,fcTop(kHawseS)-kHawseDrop,port);
    mouth.o.x += port ? -.096f : .096f;
    addStocklessAnchor(m,f,1.22f,mouth.point({0,.18f,-.155f}),false,.51f,port?71u:37u);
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
    f.o = glm::vec3(0.0f, deckYAt(sCrown, 0.0f) + 0.26f * k - .206f, kZ0 + sCrown);
    f.y = glm::vec3(0.0f, 0.0f, 1.0f);
    f.z = glm::vec3(0.0f, 1.0f, 0.0f);
    f.x = glm::cross(f.y, f.z);
    const glm::vec3 shankEnd(0.0f, deckYAt(sCrown + 4.3f, 0.0f) + 0.22f * k, kZ0 + sCrown + 4.3f);
    addStocklessAnchor(m, f, k, shankEnd, true, 0.54f, 5u);
    return m;
}

}  // namespace anchors