#include "scene/deckgear.hpp"
#include "scene/bridge.hpp"
#include "scene/geo.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/well_layout.hpp"
#include "scene/deck_silt.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-B/C weather-deck machinery of the bow piece, baked in world space:
//   * two cargo mouths, the No. 3 coaming torn and deformed by the mast
//   * two damaged derrick pairs, one boom still raised on its
//     rigging, one snapped and lying diagonally over the deck, two gone (wire ends
//     left dangling), winches at the feet and slack wires trailing everywhere
//   * the foremast: stepped at s ~ 39.6, fallen aft, resting on the hatch coamings
//     with its crow's nest still clinging to it near the outer end
//   * well-deck bulwark freeing ports
// The forecastle gear (vents, windlass, capstans, cables...) lives in fittings.cpp,
// anchors.cpp and forecastle.cpp.
namespace deckgear {
namespace {

using namespace hull::shape;

// ---------------------------------------------------------------------------
// deck helpers
// ---------------------------------------------------------------------------
float wellDeckY(float s, float x) { return well::deck(s,x); }
glm::vec3 onWell(float s, float x, float lift = 0.0f) {
    return glm::vec3(x, wellDeckY(s, x) + lift, kZ0 + s);
}
// Athwartship position of the inner face of the well-deck bulwark (same surface the
// hull's sideWallGrid builds), positive to starboard.
float bulwarkFaceX(float s, float y) {
    return std::max(0.006f, halfWidthAt(s, y) - gunwaleThick(s, wellTop(s)));
}

geo::Frame upright(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}
// Frame whose XY plane is horizontal (ring major circle lies flat).
geo::Frame flatFrame(const glm::vec3& origin) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(1.0f, 0.0f, 0.0f);
    f.y = glm::vec3(0.0f, 0.0f, -1.0f);
    f.z = glm::vec3(0.0f, 1.0f, 0.0f);
    return f;
}
void discFacing(MeshData& m, const glm::vec3& centre, const glm::vec3& normal, float radius, int sides, float wear) {
    const glm::vec3 hint = std::abs(normal.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 u = glm::normalize(glm::cross(hint, normal));
    const glm::vec3 v = glm::cross(normal, u);
    for (int i = 0; i < sides; ++i) {
        const float a0 = geo::kTwoPi * (float)i / (float)sides;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)sides;
        geo::triFacing(m, geo::vertex(centre, normal, glm::vec2(0.5f), wear),
                       geo::vertex(centre + (u * std::cos(a0) + v * std::sin(a0)) * radius, normal, glm::vec2(0, 0), wear),
                       geo::vertex(centre + (u * std::cos(a1) + v * std::sin(a1)) * radius, normal, glm::vec2(1, 0), wear),
                       normal);
    }
}

// Slack wire with catenary sag between two points.
void addWire(MeshData& m, const glm::vec3& a, const glm::vec3& b, float sag, float radius, float wear = 0.5f,
             int sides = 5) {
    const glm::vec3 delta = b - a;
    const float hlen = glm::length(glm::vec2(delta.x, delta.z));
    const glm::vec3 sway = hlen > 1e-3f ? glm::normalize(glm::vec3(-delta.z / hlen, 0.0f, delta.x / hlen))
                                        : glm::vec3(1.0f, 0.0f, 0.0f);
    std::vector<glm::vec3> path;
    const int n = 8;
    const float phase = geo::hash1(a.x * 3.7f + a.z * 1.3f) * geo::kTwoPi;
    for (int i = 0; i <= n; ++i) {
        const float t = (float)i / (float)n;
        glm::vec3 p = glm::mix(a, b, t);
        p.y -= sag * 4.0f * t * (1.0f - t);
        p += sway * (std::sin(t * 5.1f + phase) * .14f * t * (1.f-t));
        path.push_back(p);
    }
    geo::tube(m, path, std::vector<float>(path.size(), radius), sides, wear, false, false);
}

// Coiled mooring/halyard wire lying on the deck.
void addCoil(MeshData& m, const glm::vec3& centre, float scale, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    for (int k = 0; k < 3; ++k) {
        const float r = (0.55f - 0.16f * (float)k) * scale;
        geo::Frame f = flatFrame(centre + glm::vec3(rng.range(-0.05f, 0.05f), 0.035f * (float)k, rng.range(-0.05f, 0.05f)));
        geo::ring(m, f, r, r * (0.82f + 0.1f * rng.next()), 0.022f, 14, 4, wear);
    }
}

// Ragged open end of a snapped tube (a handful of torn petals).
void addJaggedEnd(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, const glm::vec3& radialHint, float radius,
                  int teeth, float length, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    glm::vec3 u = radialHint - axis * glm::dot(radialHint, axis);
    u = glm::length(u) > 1e-3f ? glm::normalize(u) : glm::normalize(glm::cross(axis, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 v = glm::cross(axis, u);
    for (int i = 0; i < teeth; ++i) {
        const float a0 = geo::kTwoPi * (float)i / (float)teeth;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)teeth;
        const glm::vec3 p0 = centre + (u * std::cos(a0) + v * std::sin(a0)) * radius;
        const glm::vec3 p1 = centre + (u * std::cos(a1) + v * std::sin(a1)) * radius;
        const glm::vec3 n = glm::normalize(axis * 2.0f + (p0 + p1 - 2.0f * centre) * 0.4f);
        const glm::vec3 tip = centre + axis * (length * rng.range(0.5f, 1.0f)) +
                              (u * std::cos((a0 + a1) * 0.5f) + v * std::sin((a0 + a1) * 0.5f)) * radius * 1.6f;
        geo::triFacing(m, geo::vertex(p0, n, glm::vec2(0.0f), wear), geo::vertex(p1, n, glm::vec2(1.0f, 0.0f), wear),
                       geo::vertex(tip, n, glm::vec2(0.5f, 1.0f), wear), n);
    }
}

// ---------------------------------------------------------------------------
// cargo hatch: coaming + dark trunk + (optionally) a bent/torn side
// ---------------------------------------------------------------------------
void addCoamingSide(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& out, float height,
                    int segments, float warpMid, float leanMid, int skipSegment, bool ribs, float wear) {
    using glm::vec3;
    using namespace wreck_detail;
    const vec3 up(0,1,0);
    const float station=a.z-kZ0;
    const bool contact=std::abs(out.z)>.9f && station<56.f;
    // Retain original tear indices on the aft edge. On the loaded lips
    // include the bearing and both sides of the fold explicitly.
    std::vector<float> knots;
    for(int i=0;i<=segments;++i)knots.push_back(float(i)/segments);
    if(contact) {
        const float center=well::mastX(station);
        for(float dx:{-.78f,-.52f,-.34f,-.19f,0.f,.23f,.42f,.65f,.88f}) {
            float t=(center+dx-a.x)/(b.x-a.x);
            if(t>.001f && t<.999f)knots.push_back(t);
        }
        std::sort(knots.begin(),knots.end());
    }
    auto bottom=[&](float t) {
        vec3 p=glm::mix(a,b,t);
        p.y=wellDeckY(p.z-kZ0,p.x)-.049f;
        return p;
    };
    auto ridge=[&](float t) {
        const vec3 p=bottom(t);
        const float bump=std::sin(kPi*t);
        const float dent=contact?well::notch(station,p.x):0.f;
        float skew=leanMid*bump+(contact?.116f*dent*std::sin(6.1f*(p.x-well::mastX(station))):0.f);
        float rise=height+warpMid*bump*(1.f-dent)-well::crush(station)*dent;
        return p+up*(rise+.049f)+out*skew;
    };
    const vec3 inward=-out*.057f;
    const float saved=m.kind;
    for(size_t j=1;j<knots.size();++j) {
        const int i=int(j)-1;
        if(i==skipSegment)continue;
        vec3 l=bottom(knots[j-1]),r=bottom(knots[j]),e=ridge(knots[j-1]),f=ridge(knots[j]);
        m.kind=surface_kind::kSteel;
        skin(m,l,r,f,e,out,wear);
        m.kind=surface_kind::kShackle;
        skin(m,l+inward,r+inward,f+inward,e+inward,-out,wear);
        // L-section return bent with the web, including the split tips.
        m.kind=surface_kind::kAnchor;
        skin(m,e+inward,f+inward,f-inward,e-inward,up,wear+.1f);
        skin(m,e-inward,f-inward,f-inward-up*.046f,e-inward-up*.046f,out,wear);
        if(i==skipSegment-1)skin(m,r,r+inward,f+inward,f,r-l,wear);
        if(skipSegment>=0 && i==skipSegment+1)skin(m,l,l+inward,e+inward,e,l-r,wear);
    }
    if(ribs) {
        for(int j=1;j<=3;++j) {
            const float t=j*.25f;
            if(int(t*segments)==skipSegment)continue;
            vec3 root=bottom(t)+out*.061f,tip=ridge(t)+out*.038f;
            m.kind=surface_kind::kShackle;
            bar(m,root,tip,.077f,.086f,wear,out);
            const vec3 bolt=glm::mix(root,tip,.77f)+out*.029f;
            geo::cylinder(m,bolt,bolt+out*.048f,.043f,.033f,6,wear+.15f);
            if(j==2 || contact) {
                vec3 k=root+out*.23f;
                const vec3 gusset=glm::normalize(b-a)*.042f;
                vec3 shoulder=glm::mix(root,tip,.68f);
                for(float sign:{-1.f,1.f}) {
                    auto shift=gusset*sign;
                    skin(m,root+shift,k+shift,k+shift+up*.074f,shoulder+shift,shift,wear);
                }
                skin(m,k+gusset+up*.074f,k-gusset+up*.074f,shoulder-gusset,shoulder+gusset,out,wear);
            }
        }
    }
    m.kind=saved;
}

// A riveted collar rests on the plate just outside the coaming.
void addHatchFlange(MeshData& m, float sC, float halfX, float halfS, float width, float wear) {
    const float z0 = kZ0 + sC - halfS, z1 = kZ0 + sC + halfS;
    m.kind = surface_kind::kSteel;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto put = [&](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3) {
        auto lift = [&](glm::vec3 p) {
            p.y = wellDeckY(p.z - kZ0, p.x) + 0.012f;
            return geo::vertex(p, up, glm::vec2(p.x, p.z), wear);
        };
        geo::quadFacing(m, lift(p0), lift(p1), lift(p2), lift(p3), up);
    };
    put(glm::vec3(-halfX, 0.0f, z0), glm::vec3(halfX, 0.0f, z0), glm::vec3(halfX + width, 0.0f, z0 - width),
        glm::vec3(-halfX - width, 0.0f, z0 - width));
    put(glm::vec3(halfX, 0.0f, z1), glm::vec3(-halfX, 0.0f, z1), glm::vec3(-halfX - width, 0.0f, z1 + width),
        glm::vec3(halfX + width, 0.0f, z1 + width));
    put(glm::vec3(halfX, 0.0f, z0), glm::vec3(halfX, 0.0f, z1), glm::vec3(halfX + width, 0.0f, z1 + width),
        glm::vec3(halfX + width, 0.0f, z0 - width));
    put(glm::vec3(-halfX, 0.0f, z1), glm::vec3(-halfX, 0.0f, z0), glm::vec3(-halfX - width, 0.0f, z0 - width),
        glm::vec3(-halfX - width, 0.0f, z1 + width));
    m.kind = surface_kind::kSteel;
}
void addCargoHatch(MeshData& m, float sC, float halfX, float halfS, float height, bool bent, float wear,
                   uint32_t seed) {
    using glm::vec3;
    const float z0 = kZ0 + sC - halfS, z1 = kZ0 + sC + halfS;
    const glm::vec3 A(-halfX, 0.0f, z0), B(halfX, 0.0f, z0), C(halfX, 0.0f, z1), D(-halfX, 0.0f, z1);
    const glm::vec3 outF(0.0f, 0.0f, -1.0f), outS(1.0f, 0.0f, 0.0f), outA(0.0f, 0.0f, 1.0f), outP(-1.0f, 0.0f, 0.0f);
    if (!bent) {
        addCoamingSide(m, A, B, outF, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, B, C, outS, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, C, D, outA, height, 6, 0.03f, 0.0f, -1, true, wear);
        addCoamingSide(m, D, A, outP, height, 6, 0.02f, 0.02f, -1, true, wear);
    } else {
        addCoamingSide(m, A, B, outF, height, 6, 0.02f, 0.0f, -1, true, wear);
        addCoamingSide(m, B, C, outS, height, 6, 0.0f, 0.0f, -1, false, wear);
        addCoamingSide(m, C, D, outA, height, 6, -0.04f, 0.26f, 2, true, wear);
        addCoamingSide(m, D, A, outP, height, 6, -0.20f, -0.16f, -1, true, wear);
        // Torn web: keep the rolled fragment attached along the root.
        // Its edge adjoining segment 1 still follows the inclined ridge.
        const vec3 a=glm::mix(C,D,2.f/6.f),b=glm::mix(C,D,.5f);
        const vec3 p=onWell(sC+halfS,a.x),q=onWell(sC+halfS,b.x);
        const vec3 e=p+vec3(0,height-.0346f,.225f);
        const vec3 f=q+vec3(.075f,.29f,.46f);
        const vec3 g=e+vec3(-.16f,.12f,.52f);
        const vec3 h=f+vec3(-.11f,-.15f,.53f);
        wreck_detail::skin(m,p,q,f,e,outA,wear);
        wreck_detail::skin(m,e,f,h,g,{0,1,0},wear);
        m.kind=surface_kind::kRail;
        geo::tube(m,{e,g,h},.029f,5,.63f);
        m.kind=surface_kind::kSteel;
    }
    addHatchFlange(m,sC,halfX,halfS,.48f,wear+.05f);
    // A short return closes the gap to the ceiling. Both openings drop
    // into the same room, including when seen from beneath the deck.
    const vec3 corners[]={A,B,C,D};
    const float thick=.055f;
    for(int i=0;i<4;++i) {
        auto trim=[&](vec3 p) {
            p.x-=std::copysign(thick,p.x);
            p.z-=std::copysign(thick,p.z-kZ0-sC);
            p.y=wellDeckY(p.z-kZ0,p.x);
            return p;
        };
        vec3 p=trim(corners[i]),q=trim(corners[(i+1)%4]);
        const vec3 up(0,1,0);
        m.kind=surface_kind::kAnchor;
        const auto inside=glm::cross(q-p,up);
        wreck_detail::skin(m,p-up*.124f,q-up*.124f,q+up*.008f,p+up*.008f,inside,.32f);
    }
    m.kind=surface_kind::kSteel;
    geo::Rng rng(seed);
    for(const auto& c:corners) {
        const float station=c.z-kZ0;
        const auto base=onWell(station,c.x,-.078f);
        auto f=upright(base);
        const float h=height+rng.range(.14f,.26f);
        geo::box(m,f,{0,h*.5f,0},{.086f,h*.5f,.086f},wear+.1f);
        m.kind=surface_kind::kShackle;
        geo::box(m,f,{0,h-.023f,0},{.132f,.025f,.116f},.42f);
        vec3 at=f.point({0,h,0});
        geo::cylinder(m,at,at+f.y*.037f,.059f,.045f,6,.73f);
        wreck_detail::whiskers(m,rng,at+vec3(0,-.036f,-.104f),.27f,2,.016f);
        m.kind=surface_kind::kSteel;
    }
}

// Salvage scattered by the implosion. Each transverse row records the
// actual contact height above the local deck, including the No. 3 rim.
struct Fold {
    float x,s,y,width,roll;
};
void cover(MeshData& m,const std::vector<Fold>& folds,uint32_t seed) {
    using glm::vec3;
    using namespace wreck_detail;
    geo::Rng rng(seed);
    const float saved=m.kind;
    const vec3 up(0,1,0);
    const vec3 axis=glm::normalize(vec3(folds.back().x-folds.front().x,0,folds.back().s-folds.front().s));
    const vec3 tangent=glm::normalize(glm::cross(axis,up));
    auto at=[&](int i,float w) {
        auto row=folds[i];
        vec3 p=onWell(row.s,row.x,row.y)+tangent*(row.width*w);
        p.y+=w*row.roll+.016f*std::sin(i*2.1f+w);
        return p;
    };
    for(int i=1;i<int(folds.size());++i) {
        const float age=rng.range(.31f,.73f);
        const vec3 t=up*.045f;
        for(int j=0;j<4;++j) {
            const float w=-1.f+j*.5f;
            const vec3 a=at(i-1,w),b=at(i,w),c=at(i,w+.5f),d=at(i-1,w+.5f);
            m.kind=surface_kind::kSteel;
            skin(m,a,b,c,d,up,age);
            m.kind=surface_kind::kShackle;
            skin(m,a-t,b-t,c-t,d-t,-up,age);
            if(i==1)skin(m,a,d,d-t,a-t,-axis,age);
            if(i+1==int(folds.size()))skin(m,b,c,c-t,b-t,axis,age);
            if(j==0)skin(m,a,b,b-t,a-t,-tangent,age);
            if(j==3)skin(m,d,c,c-t,d-t,tangent,age);
            if((j==0 || j==2) && i+1!=int(folds.size())) {
                bar(m,a,b,.052f,.065f,age,up);
                if(i%2==0)geo::cylinder(m,b+up*.018f,b+up*.056f,.036f,.032f,6,.65f);
            }
        }
        if(i%3==1) {
            m.kind=surface_kind::kRail;
            bar(m,at(i,-1.f)+up*.032f,at(i,1.f)+up*.032f,.045f,.066f,.57f,up);
        }
    }
    auto p=at(1,-.5f);
    m.kind=surface_kind::kShackle;
    geo::tube(m,{p,p+up*.124f,p+axis*.28f+up*.133f,p+axis*.28f-up*.075f},.026f,6,.51f,false);
    m.kind=saved;
}

void fallenBoards(MeshData& m) {
    // The inboard tongue hangs below the starboard coaming. Leave the
    // centre of both cargo openings clear of all wreckage and rigging.
    cover(m,{{1.29f,56.04f,-.82f,.31f,.076f},{1.66f,56.03f,-.13f,.68f,-.037f},
             {2.21f,55.99f,.51f,.73f,.058f},{2.59f,55.96f,.71f,.77f,.021f},
             {2.78f,55.94f,.67f,.7f,.016f},{3.66f,55.88f,.22f,.69f,.057f},
             {4.14f,55.84f,.069f,.63f,-.022f},{4.68f,55.82f,.126f,.42f,.026f}},7823u);
    cover(m,{{3.23f,51.14f,.13f,.177f,-.058f},{3.42f,51.23f,.11f,.54f,.019f},
             {4.09f,51.39f,.075f,.59f,.017f},{4.59f,51.51f,.13f,.62f,.072f},
             {5.42f,51.71f,.075f,.51f,-.019f},{5.94f,51.84f,.174f,.53f,-.119f}},2291u);
    cover(m,{{1.92f,58.37f,.215f,.64f,-.05f},{2.25f,58.42f,.126f,.75f,.049f},
             {3.06f,58.49f,.071f,.74f,.011f},{3.92f,58.62f,.105f,.61f,.038f},
             {4.78f,58.7f,.314f,.46f,.168f},{5.38f,58.79f,.084f,.24f,-.024f}},784u);
    m.kind=surface_kind::kAnchor;
    using wreck_detail::bar;
    bar(m,onWell(48.2f,-3.38f,.115f),onWell(51.45f,-4.08f,.102f),.19f,.18f,.57f,{1,0,0});
    bar(m,onWell(48.21f,-3.38f,.21f),onWell(51.46f,-4.08f,.19f),.32f,.033f,.49f,{1,0,0});
    m.kind=surface_kind::kSteel;
}

// ---------------------------------------------------------------------------
// derricks
// ---------------------------------------------------------------------------
void addKingpost(MeshData& m,const well::Post& post,uint32_t seed,float wear) {
    using glm::vec3;
    using namespace wreck_detail;
    const float saved=m.kind;
    geo::Rng rng(seed);
    const float s=post.s,x=post.x;
    const vec3 up(0,1,0);
    const vec3 base=onWell(s,x,-.054f);
    auto f=upright(base,rng.signedUnit()*.64f);
    m.kind=surface_kind::kAnchor;
    geo::lathe(m,f,{{.536f,0},{.536f,.14f},{.41f,.161f},{.36f,.52f},{.3f,.58f}},18,wear,false);
    for(int i=0;i<10;++i) {
        float a=i*geo::kTwoPi*.1f;
        vec3 out=f.x*std::cos(a)+f.z*std::sin(a);
        const vec3 root=base+out*.467f+up*.137f;
        geo::cylinder(m,root,root+up*.065f,.041f,.038f,6,wear);
        if(i%2==0)
            bar(m,root+up*.04f,base+out*.278f+up*.71f,.085f,.064f,.63f,out);
    }
    m.kind=surface_kind::kShackle;
    std::vector<vec3> path;
    std::vector<float> radii;
    for(int i=0;i<=8;++i) {
        float t=i/8.f;
        path.push_back(post.at(t));
        radii.push_back(.293f-t*(post.snapped?.056f:.137f));
    }
    geo::tube(m,path,radii,16,wear,true,false);
    const vec3 top=path.back(),axis=glm::normalize(top-path[7]);
    for(int j=1;j<=6;j+=2) {
        const auto p=path[j];
        const auto a=glm::normalize(path[j+1]-path[j-1]);
        const float r=radii[j];
        auto ring=geo::frameFromY(p,a,f.x);
        m.kind=surface_kind::kAnchor;
        geo::lathe(m,ring,{{r-.012f,-.087f},{r+.034f,-.062f},{r+.044f,.045f},{r-.009f,.087f}},14,wear,false);
        auto eye=ring;
        eye.o+=ring.x*(r+.023f);
        geo::ring(m,eye,.087f,.106f,.022f,9,4,.67f);
        if(j!=3)whiskers(m,rng,eye.o+eye.x*.078f,.29f,3,.027f);
    }
    if(post.snapped) {
        addJaggedEnd(m,top,axis,f.x,radii.back(),11,.42f,.71f,seed+727);
        m.kind=surface_kind::kLining;
        geo::cylinder(m,top-axis*.35f,top,.205f,.235f,12,.18f,false);
        discFacing(m,top-axis*.29f,axis,.225f,12,.21f);
        vec3 chain=post.at(.625f);
        addWire(m,chain,onWell(s+1.32f,x*1.48f,.013f),.41f,.032f,.42f);
    } else {
        const auto cap=geo::frameFromY(top,axis,f.x);
        m.kind=surface_kind::kAnchor;
        geo::lathe(m,cap,{{.15f,-.17f},{.263f,-.05f},{.276f,.013f},{.139f,.10f},{.035f,.11f}},14,.38f,true);
        for(float sign:{-1.f,1.f})
            geo::box(m,cap,{0,.133f,sign*.072f},{.125f,.168f,.03f},.37f);
        auto sheave=cap;
        sheave.o+=axis*.169f;
        geo::ring(m,sheave,.155f,.155f,.035f,14,5,.61f);
        geo::cylinder(m,sheave.o-cap.z*.15f,sheave.o+cap.z*.15f,.064f,.064f,8,.42f);
        const vec3 lug=sheave.o+axis*.13f;
        const float side=x>0.f?1.f:-1.f;
        const float bs=std::min(kSuperstructureS0-2.f,s+3.f);
        vec3 rim={side*(bulwarkFaceX(bs,wellTop(bs))-.028f),wellTop(bs)+.02f,kZ0+bs};
        auto guy=[&](vec3 p,float sag) {
            m.kind=surface_kind::kAnchor;
            geo::box(m,upright(p),{0,.062f,0},{.158f,.08f,.12f},.48f);
            m.kind=surface_kind::kShackle;
            addWire(m,lug,p+up*.12f,sag,.024f,.59f);
        };
        guy(rim,.27f);
        guy(onWell(s-3.56f,x*.79f),.37f);
        if(x<0.f)guy(onWell(s+3.2f,x*1.38f),.93f);
        whiskers(m,rng,top+cap.x*.21f,.43f,5,.06f);
    }
    m.kind=saved;
}

void addBoom(MeshData& m, const glm::vec3& heel, const glm::vec3& head, float r0, float r1, bool snapped,
             float wear) {
    const glm::vec3 axis = head - heel;
    const float len = glm::length(axis);
    if (len < 0.5f) return;
    const glm::vec3 dir = axis / len;
    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int nodes = 8;
    for (int i = 0; i <= nodes; ++i) {
        const float t = (float)i / (float)nodes;
        glm::vec3 p = heel + dir * (len * t);
        p.y -= .038f * len * t * (1.f-t);            // the tube droops between its supports
        p += glm::vec3(0.0f, 0.0f, std::sin(t*kPi)*.10f);
        path.push_back(p);
        radius.push_back(r0 + (r1 - r0) * t);
    }
    geo::tube(m, path, radius, 10, wear, true, !snapped);
    // heel eye (gooseneck)
    geo::Frame rf;
    rf.o = heel;
    rf.z = dir;
    rf.x = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), dir) + glm::vec3(0.0001f, 0.0f, 0.0f));
    rf.y = glm::cross(rf.z, rf.x);
    geo::ring(m, rf, 0.16f, 0.16f, 0.045f, 12, 4, wear);
    // head sheave block
    geo::Frame bf;
    bf.o = head;
    bf.x = rf.x;
    bf.y = rf.y;
    bf.z = rf.z;
    geo::box(m, bf, glm::vec3(0.0f, 0.0f, -0.10f), glm::vec3(0.11f, 0.14f, 0.07f), wear);
    if (snapped) addJaggedEnd(m, head, dir, glm::vec3(0.0f, 1.0f, 0.0f), r1, 6, 0.55f, wear + 0.2f, 77u);
}

// Late steam cargo winches were compact assemblies. Keep the castings,
// drums, cable and brake in the same local frame with a single scale.
void addWinch(MeshData& m, const glm::vec3& foot, float yawDeg, float k, float wear, uint32_t seed) {
    using namespace wreck_detail;
    using glm::vec3;
    geo::Rng rng(seed);
    const float saved=m.kind;
    const auto f=upright(foot,yawDeg*kDegToRad);
    auto p=[&](float x,float y,float z){return f.point(vec3(x,y,z)*k);};
    auto box=[&](vec3 a,vec3 half){geo::box(m,f,k*a,k*half,wear);};
    auto pin=[&](vec3 start,vec3 axis,float radius,float height,int n=6){
        geo::cylinder(m,start,start+axis*(height*k),radius*k,radius*k,n,wear+.08f);
    };
    auto revolve=[&](vec3 origin,vec3 axis,std::vector<glm::vec2> profile,int n=18) {
        for(auto& a:profile)a*=k;
        geo::lathe(m,geo::frameFromY(origin,axis,f.z),profile,n,wear,false);
    };
    // Twin skids, a webbed cross-bed and through-bolts keep the back
    // half of the engine planted even on the cambered deck.
    m.kind=surface_kind::kShackle;
    box({0,.085f,.273f},{.98f,.083f,1.07f});
    for(float hand:{-1.f,1.f}) {
        box({hand*.87f,.047f,.32f},{.15f,.080f,1.08f});
        box({hand*.87f,.169f,.32f},{.163f,.024f,1.08f});
        for(float z:{-.65f,-.46f,.45f,1.29f})pin(p(hand*.949f,.177f,z),f.y,.048f,.069f);
        // Triangular cheeks and split bearing caps.
        const float x=hand*.68f;
        for(float side:{-1.f,1.f}) {
            float u=x+side*.087f;
            skin(m,p(u,.16f,-.52f),p(u,.16f,.36f),p(u,.80f,.05f),
                 p(u,.80f,-.25f),f.x*side,wear);
        }
        bar(m,p(x,.17f,-.51f),p(x,.82f,-.24f),.19f*k,.068f*k,.67f,f.x);
        bar(m,p(x,.17f,.35f),p(x,.82f,.043f),.19f*k,.068f*k,.54f,f.x);
        box({x,.82f,-.10f},{.135f,.055f,.231f});
        for(float z:{.06f,-.26f})pin(p(x,.86f,z),f.y,.047f,.071f);
    }
    const float y=.715f,z=-.10f;
    m.kind=surface_kind::kAnchor;
    pin(p(-1.057f,y,z),f.x,.10f,2.23f,14);
    for(float hand:{-1.f,1.f}) {
        const float x=hand*.29f;
        m.kind=surface_kind::kAnchor;
        revolve(p(x,y,z),f.x,{{.087f,-.248f},{.432f,-.248f},{.46f,-.23f},{.46f,-.19f},
            {.246f,-.178f},{.246f,.178f},{.46f,.19f},{.46f,.232f},{.418f,.25f},{.087f,.25f}});
        // Helical cable, with a missing section on the exposed drum.
        m.kind=surface_kind::kShackle;
        std::vector<vec3> strand;
        const int turns=hand<0.f?4:7;
        for(int j=0;j<=turns*14;++j) {
            float t=j/14.f,a=t*geo::kTwoPi;
            float r=.267f+rng.signedUnit()*.006f;
            strand.push_back(p(x-.148f+.049f*t,y+r*std::cos(a),z+r*std::sin(a)));
        }
        geo::tube(m,strand,.027f*k,5,.42f,false);
        // Warping head turned on the common shaft.
        m.kind=surface_kind::kRail;
        revolve(p(hand*.858f,y,z),f.x*hand,{{.083f,0},{.23f,.021f},{.22f,.071f},
                {.139f,.116f},{.129f,.267f},{.206f,.317f},{.21f,.356f},{.049f,.362f}},14);
        pin(p(hand*1.171f,y,z),f.x*hand,.063f,.074f);
    }
    // Two horizontal cylinders, piston rods and cranks. Expose the
    // starboard flywheel rather than burying it inside a solid motor.
    m.kind=surface_kind::kShackle;
    box({0,.276f,.995f},{.52f,.121f,.365f});
    pin(p(-.739f,.655f,.865f),f.x,.105f,1.68f,12);
    for(float d:{-.34f,.34f}) {
        m.kind=surface_kind::kAnchor;
        revolve(p(d,.605f,1.31f),-f.z,{{.01f,0},{.244f,.017f},{.244f,.065f},
                {.209f,.078f},{.209f,.41f},{.244f,.435f},{.244f,.50f},{.061f,.532f}},12);
        pin(p(d,.604f,.838f),-f.z,.052f,.473f);
        box({d,.828f,1.055f},{.113f,.056f,.221f});
        for(int j=0;j<6;++j){
            float a=j*geo::kTwoPi/6.f;
            pin(p(d+.192f*std::cos(a),.605f+.192f*std::sin(a),1.285f),f.z,.03f,.049f);
        }
        m.kind=surface_kind::kRail;
        geo::tube(m,{p(d,.81f,1.14f),p(d,.979f,1.14f),p(d,.996f,1.08f),
                    p(d,.996f,.69f),p(d,.94f,.565f),p(d,.28f,.565f)},.044f*k,7,.56f,false);
    }
    const vec3 hub=p(.738f,.674f,.865f);
    geo::Frame wheel;
    wheel.o=hub; wheel.x=-f.z;wheel.y=f.y;wheel.z=f.x;
    geo::ring(m,wheel,.396f*k,.396f*k,.046f*k,22,6,wear);
    for(int j=0;j<7;++j) {
        float a=j*geo::kTwoPi/7.f+.14f;
        if(seed==73u && j==5)continue;
        vec3 out=wheel.x*std::cos(a)+wheel.y*std::sin(a);
        bar(m,hub+.067f*k*out,hub+.397f*k*out,.064f*k,.047f*k,.57f,f.x);
    }
    pin(hub-f.x*.092f*k,f.x,.138f,.194f,10);
    m.kind=surface_kind::kAnchor;
    geo::tube(m,{p(-.54f,.27f,.78f),p(-.56f,.93f,.78f),p(-.52f,1.04f,.79f),
                 p(-.33f,1.08f,.79f),p(.25f,1.08f,.79f),p(.33f,.99f,.79f)},.034f*k,7,.68f,false);
    const vec3 valve=p(-.33f,1.239f,.79f);
    pin(valve-f.y*.17f*k,f.y,.032f,.18f);
    m.kind=surface_kind::kRail;
    auto handle=flatFrame(valve);
    geo::ring(m,handle,.168f*k,.168f*k,.019f*k,16,5,.46f);
    for(int j=0;j<3;++j) {
        const float a=geo::kTwoPi*j/3.f;
        vec3 radius=handle.x*std::cos(a)+handle.y*std::sin(a);
        bar(m,valve,valve+radius*(.17f*k),.025f*k,.026f*k,.43f,f.y);
    }
    whiskers(m,rng,p(-1.193f,y-.14f,z),.23f,4,.063f);
    whiskers(m,rng,hub+f.z*.391f*k,.34f,3,.02f);
    m.kind=saved;
}

// ---------------------------------------------------------------------------
void addCrowsNest(MeshData& m, const glm::vec3& centre, const glm::vec3& mastDir) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 n = glm::normalize(mastDir + glm::vec3(.31f,.25f,-.17f));
    const geo::Frame f = geo::frameFromY(centre, n, up);
    const float wear = 0.55f;
    // 2.2 m diameter platform around the mast
    m.kind = surface_kind::kSteel;
    const std::vector<glm::vec2> plate = {{0.236f, -0.065f}, {1.10f, -0.065f}, {1.10f, 0.06f}, {0.236f, 0.06f}};
    geo::lathe(m, f, plate, 24, wear, false);
    // what is left of the canvas screen: a torn cylindrical band, open on one side
    const float panels[2][2] = {{0.60f, 2.92f}, {3.28f, 5.96f}};
    for (int p = 0; p < 2; ++p) {
        const int seg = 7;
        std::vector<glm::vec3> lo, hi, outw;
        for (int k = 0; k <= seg; ++k) {
            const float t = (float)k / (float)seg;
            const float a = panels[p][0] + (panels[p][1] - panels[p][0]) * t;
            const float topH = 0.58f + 0.035f * std::sin(t * 9.7f + (float)p * 2.1f);
            const glm::vec3 radial(std::cos(a), 0.0f, std::sin(a));
            lo.push_back(f.point(radial * 1.075f));
            hi.push_back(f.point(radial * 1.075f + glm::vec3(0.0f, topH, 0.0f)));
            outw.push_back(f.dir(radial));
        }
        for (int k = 0; k < seg; ++k) {
            geo::quadFacing(m, geo::vertex(lo[(size_t)k], outw[(size_t)k], glm::vec2(0.0f), wear + 0.2f),
                            geo::vertex(lo[(size_t)k + 1], outw[(size_t)k + 1], glm::vec2(1.0f, 0.0f), wear + 0.2f),
                            geo::vertex(hi[(size_t)k + 1], outw[(size_t)k + 1], glm::vec2(1.0f, 1.0f), wear + 0.2f),
                            geo::vertex(hi[(size_t)k], outw[(size_t)k], glm::vec2(0.0f, 1.0f), wear + 0.2f),
                            outw[(size_t)k]);
        }
    }
    // the rim rail, still standing over both screen panels
    for (int arc = 0; arc < 2; ++arc) {
        std::vector<glm::vec3> path;
        const float a0 = arc == 0 ? 0.52f : 3.20f;
        const float a1 = arc == 0 ? 2.98f : 5.98f;
        for (int k = 0; k <= 9; ++k) {
            const float t = (float)k / 9.0f;
            const float a = a0 + (a1 - a0) * t;
            glm::vec3 p = f.point(glm::vec3(std::cos(a) * 1.04f, 0.62f, std::sin(a) * 1.04f));
            p.y -= 0.06f * std::sin(t * kPi);
            path.push_back(p);
        }
        geo::tube(m, path, 0.026f, 5, wear + 0.2f, true);
    }
    // railing stubs in the torn-open side, bent by the fall
    geo::Rng rng(2024u);
    for (int i = 0; i < 6; ++i) {
        const float a = -0.22f + 0.72f * (float)i / 5.0f;
        const glm::vec3 base = f.point(glm::vec3(std::cos(a) * 1.02f, 0.06f, std::sin(a) * 1.02f));
        const float h = rng.range(0.35f, 0.92f);
        const glm::vec3 tip = f.point(glm::vec3(std::cos(a) * (1.02f + rng.signedUnit() * 0.12f), 0.06f + h,
                                                std::sin(a) * (1.02f + rng.signedUnit() * 0.12f)));
        geo::tube(m, {base, glm::mix(base, tip, 0.6f), tip}, 0.030f, 5, wear + 0.2f * rng.next(), true);
    }
    // two diagonal braces from the platform rim down to the mast
    const glm::vec3 mastFoot = centre - mastDir * 0.95f;
    for (int k = -1; k <= 1; k += 2) {
        const glm::vec3 a = f.point(glm::vec3((float)k * 0.86f, -0.05f, 0.0f));
        const glm::vec3 b = mastFoot + f.x * (0.24f * (float)k) + f.y * 0.10f;
        geo::tube(m, {a, glm::mix(a, b, 0.55f) + f.y * 0.05f, b}, 0.026f, 5, wear, true);
    }
    // ladder rungs on the upper side of the mast below the nest
    const glm::vec3 side = glm::normalize(glm::cross(mastDir, up));
    for (int k = 1; k <= 7; ++k) {
        const glm::vec3 p = centre - mastDir * (0.42f * (float)k) + up * 0.23f;
        geo::tube(m, {p - side * 0.25f, p + side * 0.25f}, 0.020f, 5, wear, true);
    }
}

void addForemast(MeshData& m) {
    using glm::vec3;
    using namespace wreck_detail;
    const vec3 up(0,1,0);
    const float sButt=well::kStepS,sTip=well::kTipS;
    auto pointAt=well::axis;
    auto radiusAt=well::radius;
    auto dirAt=[&](float s) {
        return glm::normalize(pointAt(std::min(sTip,s+.12f))-pointAt(std::max(sButt,s-.12f)));
    };
    std::vector<vec3> path;
    std::vector<float> radius;
    // Exact contact stations, plus extra rings at the buckled knee.
    for(float s:well::stations) {
        path.push_back(pointAt(s));
        radius.push_back(radiusAt(s));
    }
    const float saved=m.kind;
    m.kind=surface_kind::kShackle;
    geo::tube(m,path,radius,20,.51f,false,false);
    const vec3 butt=path.front(),tip=path.back(),buttAxis=-dirAt(sButt),tipAxis=dirAt(sTip);
    for(bool base:{false,true}) {
        const auto axis=base?buttAxis:tipAxis;
        const auto p=base?butt:tip;
        const float r=base?radius.front():radius.back();
        m.kind=surface_kind::kLining;
        geo::cylinder(m,p-axis*.28f,p,r*.8f,r*.96f,16,.28f,false);
        discFacing(m,p-axis*.27f,axis,.91f*r,16,.019f);
        m.kind=surface_kind::kAnchor;
    }

    // the mast step: a heavy cast pedestal with the foot wrenched out of it
    {
        const glm::vec3 step = onWell(39.55f, 0.0f, -0.06f);
        geo::lathe(m, upright(step), {{0.92f, 0.0f}, {0.92f, 0.10f}, {0.74f, 0.18f}, {0.66f, 0.32f}, {0.58f, 0.40f},
                                      {0.58f, 0.52f}, {0.46f, 0.58f}},
                   16, 0.6f, false);
        for (int k = 0; k < 6; ++k) {
            const float a = geo::kTwoPi * (float)k / 6.0f + 0.3f;
            const glm::vec3 p = step + glm::vec3(std::cos(a) * 0.80f, 0.10f, std::sin(a) * 0.80f);
            geo::cylinder(m, p, p + glm::vec3(0.0f, 0.14f, 0.0f), 0.075f, 0.060f, 6, 0.7f);
        }
        // torn mast coat / wedges still on the step
        geo::box(m, upright(onWell(39.9f, 0.20f, 0.30f), 0.4f), glm::vec3(0.0f), glm::vec3(0.34f, 0.18f, 0.30f), 0.75f);
        addJaggedEnd(m, butt, buttAxis, glm::vec3(0.0f, 1.0f, 0.0f), radiusAt(sButt), 7, 0.50f, 0.7f, 31u);
    }
    // snapped tip
    addJaggedEnd(m, tip, tipAxis, glm::vec3(0.0f, 1.0f, 0.0f), radiusAt(sTip), 6, 0.45f, 0.65f, 53u);
    // Wrought mast hoops and fasteners at the coupling flanges. The
    // collar cylinders share the local axis with the bent tube.
    geo::Rng rng(9145u);
    for(float s:{40.74f,41.4f,43.6f,45.6f,49.6f,52.2f,54.07f,56.42f,58.6f,60.91f}) {
        const vec3 p=pointAt(s),axis=dirAt(s);
        const float r=radiusAt(s);
        const auto f=geo::frameFromY(p,axis,up);
        const bool wide=s<41.f || (s>49.f && s<50.f) || s>60.f;
        const float half=wide?.12f:.056f;
        m.kind=surface_kind::kAnchor;
        geo::cylinder(m,p-axis*half,p+axis*half,r+.033f,r+.031f,18,.55f,false);
        m.kind=surface_kind::kRail;
        for(float sign:{-1.f,1.f}) {
            const vec3 edge=p+axis*(sign*half);
            geo::cylinder(m,edge-axis*(sign*.021f),edge+axis*(sign*.023f),r+.045f,r+.008f,18,.74f,false);
        }
        if(wide)for(int i=0;i<10;++i) {
            const float a=geo::kTwoPi*i*.1f;
            const vec3 out=f.x*std::cos(a)+f.z*std::sin(a);
            geo::cylinder(m,p+out*(r+.021f),p+out*(r+.071f),.04f,.036f,6,.6f);
        }
        const vec3 eye=p+f.z*(r+.054f);
        geo::box(m,f,{0,0,r+.044f},{.076f,half,.058f},.73f);
        if(s>47.f)whiskers(m,rng,eye,.33f,3,half*.46f);
    }
    // The longitudinal seam and a sprung strip on the upper side of
    // the compression buckle. Keep the strip attached at both ends.
    std::vector<vec3> seam;
    for(auto p:path) {
        float s=p.z-kZ0;
        const auto f=geo::frameFromY(p,dirAt(s),up);
        seam.push_back(p+(f.x*.87f+f.z*.49f)*radiusAt(s));
    }
    m.kind=surface_kind::kRail;
    geo::tube(m,seam,.021f,5,.67f,false);
    for(int j=0;j<3;++j) {
        std::vector<vec3> strip;
        const float angle=-.92f+j*.4f;
        for(int i=0;i<=7;++i) {
            float t=i/7.f,s=53.48f+2.18f*t;
            auto f=geo::frameFromY(pointAt(s),dirAt(s),up);
            vec3 v=std::cos(angle)*f.x+std::sin(angle)*f.z;
            float lift=std::sin(kPi*t)*(.1f+.039f*j);
            strip.push_back(f.o+v*(radiusAt(s)+lift-.021f));
        }
        geo::loft(m,strip,std::vector<glm::vec2>(strip.size(),{.034f,.017f}),{1,0,0},5,.48f,true,true,4.f);
    }
    addCrowsNest(m,pointAt(57.5f),dirAt(57.5f));
    m.kind=surface_kind::kShackle;
    // Tangled stays, both ends tied to real fittings. Keep the descent
    // down the open half of No. 2 clear of the broken running rigging.
    addWire(m,pointAt(55.3f),well::posts[3].at(.25f),.44f,.026f,.6f);
    addWire(m,pointAt(60.91f),well::posts[2].at(.30f),1.28f,.023f,.51f);
    addWire(m,pointAt(60.91f),well::posts[2].at(.32f),1.71f,.018f,.51f);
    addWire(m,pointAt(58.6f),onWell(57.15f,-2.65f,.59f),.49f,.021f,.55f);
    geo::tube(m,{pointAt(49.6f),onWell(49.3f,-2.15f,.41f),onWell(49.1f,-2.75f,.70f),
                 onWell(49.1f,-2.96f,.29f),onWell(49.24f,-3.3f,.03f),
                 onWell(50.8f,-3.88f,.035f),onWell(51.6f,-4.6f,.05f)},.024f,5,.62f,false);
    addCoil(m,onWell(51.6f,-4.6f,.035f),.92f,.59f,91u);
    m.kind=saved;
}

// ---------------------------------------------------------------------------
void addFreeingPort(MeshData& m, float s, float side, float wear) {
    const float y0 = wellFloor(s) + 0.10f;
    const float y1 = wellFloor(s) + 0.54f;
    const float z0 = kZ0 + s - 0.34f;
    const float z1 = kZ0 + s + 0.34f;
    const glm::vec3 inward(-side, 0.0f, 0.0f);
    auto faceX = [&](float z, float y) {
        const float ss = z - kZ0;
        return side * (bulwarkFaceX(ss, y) - 0.02f);
    };
    const float d = 0.085f;      // depth of the recess (pocket protrudes into the deck)
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // pocket side walls
    m.kind = surface_kind::kSteel;
    const float xa0 = faceX(z0, y0), xa1 = faceX(z0, y1), xb0 = faceX(z1, y0), xb1 = faceX(z1, y1);
    const float backSign = side;      // back face sits toward the deck side
    auto back = [&](float x) { return x - side * d; };
    // four walls from the mouth (on the bulwark face) to the recessed back
    geo::quadFacing(m, geo::vertex(glm::vec3(xa0, y0, z0), up, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb0, y0, z1), up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), up, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa0), y0, z0), up, glm::vec2(0.0f, 0.4f), wear), up);
    geo::quadFacing(m, geo::vertex(glm::vec3(xa1, y1, z0), -up, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb1, y1, z1), -up, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), -up, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), -up, glm::vec2(0.0f, 0.4f), wear), -up);
    const glm::vec3 aftN(0.0f, 0.0f, 1.0f), fwdN(0.0f, 0.0f, -1.0f);
    geo::quadFacing(m, geo::vertex(glm::vec3(xa0, y0, z0), aftN, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xa1, y1, z0), aftN, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), aftN, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xa0), y0, z0), aftN, glm::vec2(0.0f, 0.4f), wear), aftN);
    geo::quadFacing(m, geo::vertex(glm::vec3(xb0, y0, z1), fwdN, glm::vec2(0.0f), wear),
                    geo::vertex(glm::vec3(xb1, y1, z1), fwdN, glm::vec2(1.0f, 0.0f), wear),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), fwdN, glm::vec2(1.0f, 0.4f), wear),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), fwdN, glm::vec2(0.0f, 0.4f), wear), fwdN);
    // dark back face
    m.kind = surface_kind::kVoid;
    const glm::vec3 out(-side, 0.0f, 0.0f);
    geo::quadFacing(m, geo::vertex(glm::vec3(back(xa0), y0, z0), out, glm::vec2(0.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xb0), y0, z1), out, glm::vec2(1.0f, 0.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xb1), y1, z1), out, glm::vec2(1.0f, 1.0f), 0.2f),
                    geo::vertex(glm::vec3(back(xa1), y1, z0), out, glm::vec2(0.0f, 1.0f), 0.2f), out);
    m.kind = surface_kind::kSteel;
    // rim strip proud of the plate
    const glm::vec3 rimN = inward;
    const float rimW = 0.05f;
    auto rimQuad = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& e) {
        geo::quadFacing(m, geo::vertex(a, rimN, glm::vec2(0.0f), wear + 0.2f),
                        geo::vertex(b, rimN, glm::vec2(1.0f, 0.0f), wear + 0.2f),
                        geo::vertex(c, rimN, glm::vec2(1.0f, 1.0f), wear + 0.2f),
                        geo::vertex(e, rimN, glm::vec2(0.0f, 1.0f), wear + 0.2f), rimN);
    };
    const float px0 = faceX(z0, y0) - side * 0.015f;
    const float px1 = faceX(z1, y0) - side * 0.015f;
    // bottom and top rim bars
    rimQuad(glm::vec3(px0, y0 - rimW, z0), glm::vec3(px1, y0 - rimW, z1), glm::vec3(px1, y0, z1), glm::vec3(px0, y0, z0));
    rimQuad(glm::vec3(px0, y1, z0), glm::vec3(px1, y1, z1), glm::vec3(px1, y1 + rimW, z1), glm::vec3(px0, y1 + rimW, z0));
}


// Settling follows the cambered plating and stops at the hatch cuts.
// Broader leeward deposits bury fragments and part of the surviving wire.
void gearSilt(MeshData& m) {
    using glm::vec3;
    geo::Rng rng(41783u);
    auto bank=[&](float x,float s,float rx,float rs,float height) {
        auto bed=[](float xx,float ss,float lift) {
            ss=std::min(ss,kSuperstructureS0-.04f);
            for(auto h:well::cargo) {
                if(std::abs(xx)<h.halfX && std::abs(ss-h.center)<h.halfS) {
                    const float dx=h.halfX-std::abs(xx),ds=h.halfS-std::abs(ss-h.center);
                    if(dx<ds)xx=std::copysign(h.halfX,xx);
                    else ss=h.center+std::copysign(h.halfS,ss-h.center);
                }
            }
            return onWell(ss,xx,lift);
        };
        // Continue the underlying plank/silt blend over the submerged
        // toe. A different material at the outer ring makes a hard seam.
        const size_t start=m.vertices.size();
        deck_silt::bank<15,4>(m,rng,x,s,rx,rs,height,bed);
        for(size_t i=start;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            v.kind=surface_kind::kDeck;
            const float lift=v.position.y-well::deck(v.position.z-kZ0,v.position.x);
            const float weight=smoothstep(.013f,.088f,lift);
            v.normal=glm::normalize(glm::mix(vec3(0,1,0),v.normal,weight));
            v.wear=glm::mix(.45f,v.wear,weight);
        }
    };
    for(auto h:well::cargo) {
        for(float hand:{-1.f,1.f}) {
            float x=hand*(h.halfX+.29f);
            bank(x,h.center+.18f,.45f,h.halfS*.94f,rng.range(.114f,.207f));
            bank(x,h.first()-.22f,.85f,.54f,.158f);
            bank(x,h.last()+.13f,.72f,.67f,rng.range(.113f,.25f));
        }
        bank(1.38f,h.last()+.34f,1.61f,.45f,.178f);
        bank(-1.29f,h.first()-.33f,1.46f,.44f,.13f);
    }
    for(float x:{-4.8f,4.8f})for(float s:{43.6f,52.6f}) {
        bank(x+.31f,s+.27f,.74f,1.42f,rng.range(.164f,.29f));
        bank(x-.48f,s-.2f,.49f,.77f,.152f);
    }
    bank(-3.25f,42.31f,1.65f,1.66f,.20f);
    bank(-3.95f,41.67f,.92f,.56f,.17f);
    bank(4.17f,54.15f,1.56f,1.05f,.18f);
    bank(-.4f,39.99f,1.28f,.91f,.204f);
    bank(.18f,42.24f,.93f,2.55f,.17f);
    bank(.55f,45.72f,2.03f,.84f,.192f);
    bank(.45f,52.f,1.99f,.64f,.147f);
    bank(-3.69f,58.54f,.93f,1.08f,.132f);
    bank(4.49f,57.46f,1.56f,.76f,.22f);
    for(int j=0;j<7;++j)bank(-9.1f+j*2.85f,60.58f,rng.range(1.21f,2.36f),
                           rng.range(.54f,1.62f),rng.range(.17f,.40f));
    for(float side:{-1.f,1.f})for(float s=38.f;s<59.f;s+=2.8f)
        bank(side*(bulwarkFaceX(s,wellFloor(s))-.74f),s,.76f,1.86f,rng.range(.19f,.33f));
    // Splintered battens still partly embedded in the drifts. Place
    // them only on the uninterrupted steel beside the hatches.
    const float save=m.kind;
    for(int i=0;i<83;++i) {
        float x=rng.range(5.87f,9.58f)*(i%2?-1.f:1.f);
        float s=rng.range(39.1f,59.07f);
        float span=rng.range(.17f,1.19f);
        const vec3 p=onWell(s,x,rng.range(.006f,.043f));
        const vec3 q=onWell(s+span,x+rng.signedUnit()*.87f,rng.range(.02f,.13f));
        m.kind=i%4?surface_kind::kTimber:surface_kind::kShackle;
        wreck_detail::bar(m,p,q,.059f,rng.range(.068f,.174f),rng.range(.23f,.79f),{0,1,0});
    }
    for(int i=0;i<149;++i) {
        const float s=rng.range(40.2f,59.6f);
        const float x=rng.range(3.f,6.22f)*(i%2?-1.f:1.f);
        const float r=rng.range(.016f,.102f);
        vec3 p=onWell(s,x,.017f);
        m.kind=i%5?surface_kind::kAnchor:surface_kind::kDrift;
        geo::blob(m,p,{r,.36f*r,.83f*r},.56f,rng.nextU32(),4,6,rng.range(.17f,.72f));
    }
    m.kind=save;
}

}  // namespace

// ---------------------------------------------------------------------------
MeshData build() {
    MeshData m;
    m.kind = surface_kind::kSteel;

    for(int i=0;i<2;++i) {
        const auto h=well::cargo[i];
        addCargoHatch(m,h.center,h.halfX,h.halfS,h.height,i==1,i==0?.45f:.5f,7u+4u*i);
    }
    fallenBoards(m);

    // --- cargo derricks ---------------------------------------------------------------
    for(int j=0;j<4;++j)addKingpost(m,well::posts[j],101u+2*j,.43f+.08f*j);
    // One derrick still hangs from the after starboard kingpost. The
    // lower hinge and every pendant start at the same local fittings.
    const auto& post=well::posts[2];
    const glm::vec3 top=post.at(1.f);
    const auto heel=well::boomHeel(),head=well::boomHead();
    addBoom(m,heel,head,.205f,.116f,false,.51f);
    addWire(m,head,top,.34f,.027f,.55f);
    addWire(m,head,top,.47f,.016f,.51f);
    auto fall=head-glm::vec3(.35f,2.84f,.15f);
    addWire(m,head,fall,.0f,.019f,.63f);
    geo::box(m,upright(fall),{0,-.125f,0},{.12f,.163f,.09f},.58f);
    geo::ring(m,upright(fall-glm::vec3(0,.36f,0)),.14f,.172f,.034f,12,4,.68f);
    addWire(m,heel,onWell(53.9f,6.41f,.01f),.24f,.018f,.47f);
    const auto& arm=well::snappedBoom();
    geo::tube(m,std::vector<glm::vec3>(arm.begin(),arm.end()),
              {.19f,.179f,.168f,.155f,.14f,.12f},14,.53f,true,false);
    addJaggedEnd(m,arm.back(),glm::normalize(arm[5]-arm[4]),{1,0,0},.12f,8,.46f,.71f,41u);
    m.kind=surface_kind::kAnchor;
    for(int j:{1,4}) {
        auto dir=glm::normalize(arm[j+1]-arm[j-1]);
        float r=j==1?.21f:.17f;
        geo::cylinder(m,arm[j]-dir*.061f,arm[j]+dir*.061f,r,r,14,.43f,false);
    }
    // Its sheave and running line have slipped to the mud. Loose rope
    // tails rise only where they still bear on a surviving fitting.
    addWire(m,well::posts[1].at(1.f),arm[2],1.1f,.028f,.69f);
    addWire(m,well::posts[0].at(.782f),arm[5],.74f,.023f,.54f);
    addWire(m,post.at(.79f),onWell(49.4f,5.9f,.01f),.75f,.024f,.55f);
    addWire(m,well::posts[3].at(.66f),onWell(54.3f,-7.71f,.013f),.41f,.023f,.68f);
    m.kind=surface_kind::kSteel;

    // winches at the kingpost feet
    addWinch(m, onWell(42.1f, -3.3f, 0.0f), 12.0f, 0.85f, 0.5f, 71u);
    addWinch(m, onWell(54.55f, 4.17f, 0.0f), -93.0f, 0.9f, 0.55f, 73u);
    // slack wires trailing over the deck
    addWire(m,onWell(45.4f,1.f,.021f),onWell(43.f,4.f,.021f),.003f,.022f,.55f);
    addCoil(m, onWell(45.8f, 2.4f, 0.02f), 1.0f, 0.55f, 61u);
    addCoil(m, onWell(58.6f, -3.4f, 0.02f), 0.85f, 0.6f, 67u);

    // --- the foremast ---------------------------------------------------------------
    addForemast(m);
    gearSilt(m);
    bridge::faceFittings(m);

    // --- bulwark freeing ports -------------------------------------------------------
    for (float s = 36.5f; s < 60.0f; s += 3.0f) {
        addFreeingPort(m, s, 1.0f, 0.45f);
        addFreeingPort(m, s, -1.0f, 0.45f);
    }

    logger::info("deckgear: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace deckgear
