#include "scene/deckgear.hpp"
#include "scene/geo.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/well_layout.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// M1-B/C weather-deck machinery of the bow piece, baked in world space:
//   * well deck: No. 2 / No. 3 cargo hatches blown open (coamings, dark trunks, the
//     No. 3 coaming bent and torn, hatch covers fallen on the deck)
//   * two cargo-derrick pairs: eight-metre kingposts, one boom still raised on its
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
void addKingpost(MeshData& m, float s, float x, float height, uint32_t seed, float wear) {
    geo::Rng rng(seed);
    const glm::vec3 base = onWell(s, x, -0.05f);
    const geo::Frame f = upright(base, rng.range(-0.7f, 0.7f));
    geo::lathe(m, f, {{0.52f, 0.0f}, {0.52f, 0.10f}, {0.38f, 0.16f}, {0.36f, 0.52f}, {0.30f, 0.58f}}, 14, wear, false);

    const float leanX = rng.range(-0.10f, 0.10f), leanZ = rng.range(-0.09f, 0.09f);
    std::vector<glm::vec3> path;
    std::vector<float> radius;
    const int nodes = 7;
    for (int i = 0; i <= nodes; ++i) {
        const float t = (float)i / (float)nodes;
        glm::vec3 p = base + glm::vec3(0.0f, 0.42f + (height - 0.42f) * t, 0.0f);
        p += f.x * (leanX * t * t) + f.z * (leanZ * t * t);
        path.push_back(p);
        radius.push_back(0.285f - 0.140f * t);
    }
    geo::tube(m, path, radius, 12, wear, true, true);
    const glm::vec3 top = path.back();
    const glm::vec3 axis = glm::normalize(top - path[(size_t)nodes - 1]);
    // head casting
    geo::lathe(m, geo::frameFromY(top - axis * 0.05f, axis, f.x), {{0.20f, 0.0f}, {0.23f, 0.05f}, {0.13f, 0.10f}, {0.0f, 0.11f}},
               10, wear, true);
    // collars
    for (int k = 0; k < 3; ++k) {
        const float t = 0.16f + 0.28f * (float)k;
        const glm::vec3 p = base + glm::vec3(0.0f, 0.42f + (height - 0.42f) * t, 0.0f) + f.x * (leanX * t * t) +
                            f.z * (leanZ * t * t);
        const glm::vec3 a = glm::normalize((path.back() - path[0]));
        geo::Frame rf = geo::frameFromY(p, a, f.x);
        geo::ring(m, rf, radius[(size_t)std::min(nodes, (int)(t * (float)nodes))] + 0.02f,
                  radius[(size_t)std::min(nodes, (int)(t * (float)nodes))] + 0.02f, 0.035f, 12, 4, wear);
    }
    // sheave block at the masthead
    geo::Frame sf;
    sf.o = top + f.y * 0.16f;
    sf.x = f.x;
    sf.y = f.y;
    sf.z = f.z;
    geo::box(m, sf, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.14f, 0.12f, 0.09f), wear);
    geo::Frame rf = sf;
    rf.o = top + f.y * 0.16f;
    geo::ring(m, rf, 0.15f, 0.15f, 0.035f, 12, 4, wear);

    // standing rigging: two stays down to the deck, one guy to the bulwark
    addWire(m, top + f.y * 0.10f, onWell(s - 3.8f, x * 0.45f, 0.08f), 0.30f, 0.020f, wear + 0.1f);
    addWire(m, top + f.y * 0.10f, onWell(s + 3.6f, x * 0.80f, 0.08f), 0.26f, 0.020f, wear + 0.1f);
    const float sideSign = x >= 0.0f ? 1.0f : -1.0f;
    const float bs = std::min(kSuperstructureS0 - 2.0f, s + 3.0f);
    addWire(m, top + f.y * 0.10f,
            glm::vec3(sideSign * (bulwarkFaceX(bs, wellTop(bs)) - 0.10f), wellTop(bs) + 0.06f, kZ0 + bs), 0.22f, 0.018f,
            wear + 0.1f);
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
        p.y -= 0.10f * len * 0.10f * t * t;            // the tube droops between its supports
        p += glm::vec3(0.0f, 0.0f, std::sin(t * 2.6f) * 0.10f);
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

void addWinch(MeshData& m, const glm::vec3& foot, float yawDeg, float scale, float wear, uint32_t seed) {
    geo::Rng rng(seed);
    const geo::Frame f = upright(foot, yawDeg * kDegToRad);
    const float k = scale;
    // bedplate
    geo::box(m, f, glm::vec3(0.0f, 0.09f * k, 0.0f), glm::vec3(1.28f * k, 0.09f * k, 0.62f * k), wear);
    // two drums on a common shaft (axis = local X)
    const glm::vec3 shaftDir = f.x;
    for (int d = -1; d <= 1; d += 2) {
        const glm::vec3 o = f.point(glm::vec3((float)d * 0.28f * k, 0.62f * k, 0.0f));
        geo::Frame df = geo::frameFromY(o - shaftDir * (0.26f * k), shaftDir, f.z);
        geo::lathe(m, df,
                   {{0.10f, 0.0f},   {0.42f, 0.02f}, {0.46f, 0.055f}, {0.46f, 0.085f}, {0.38f, 0.105f},
                    {0.38f, 0.40f},  {0.46f, 0.42f}, {0.46f, 0.45f},  {0.10f, 0.47f}},
                   12, wear, true);
        (void)rng;
    }
    geo::cylinder(m, f.point(glm::vec3(-0.66f * k, 0.62f * k, 0.0f)), f.point(glm::vec3(0.66f * k, 0.62f * k, 0.0f)),
                  0.075f * k, 0.075f * k, 6, wear);
    // bearing pedestals
    for (int d = -1; d <= 1; d += 2) {
        geo::box(m, f, glm::vec3((float)d * 0.74f * k, 0.40f * k, 0.0f),
                 glm::vec3(0.085f * k, 0.31f * k, 0.26f * k), wear);
    }
    // steam engine block at the aft end, flywheel and a couple of pipes
    geo::box(m, f, glm::vec3(0.0f, 0.44f * k, 1.02f * k), glm::vec3(0.62f * k, 0.36f * k, 0.36f * k), wear);
    geo::box(m, f, glm::vec3(0.0f, 0.80f * k, 0.96f * k), glm::vec3(0.30f * k, 0.10f * k, 0.26f * k),
             wear + 0.1f);
    {
        geo::Frame wf;
        wf.o = f.point(glm::vec3(0.0f, 0.72f * k, 1.34f * k));
        wf.x = f.z;
        wf.y = f.y;
        wf.z = f.x;             // normal along the drum axis -> wheel faces out along local X
        geo::ring(m, wf, 0.38f * k, 0.38f * k, 0.055f * k, 16, 5, wear + 0.15f);
    }
    geo::cylinder(m, f.point(glm::vec3(0.0f, 0.62f * k, 0.75f * k)),
                  f.point(glm::vec3(0.0f, 0.62f * k, 0.20f * k)), 0.055f * k, 0.055f * k, 6, wear);
    // warping head
    geo::lathe(m, upright(f.point(glm::vec3(0.0f, 0.18f * k, -0.72f * k)), yawDeg * kDegToRad),
               {{0.26f * k, 0.0f}, {0.26f * k, 0.06f * k}, {0.17f * k, 0.16f * k}, {0.15f * k, 0.34f * k},
                {0.22f * k, 0.42f * k}, {0.22f * k, 0.50f * k}, {0.0f, 0.52f * k}},
               10, wear + 0.05f, true);
    (void)rng;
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
    for(float s:{sButt,40.74f,41.4f,42.5f,43.6f,44.8f,45.8f,46.75f,47.9f,48.9f,50.f,51.05f,
                 51.7f,52.24f,53.25f,53.95f,54.24f,54.54f,55.7f,56.7f,57.5f,58.6f,59.7f,
                 well::kSeatS,60.37f,61.15f,sTip}) {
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
    addWire(m,pointAt(55.3f),onWell(52.6f,-4.8f,1.1f),.44f,.026f,.6f);
    addWire(m,pointAt(60.91f),onWell(52.6f,4.8f,2.6f),1.28f,.023f,.51f);
    addWire(m,pointAt(60.91f),onWell(52.6f,4.8f,2.72f),1.71f,.018f,.51f);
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
    addKingpost(m, 43.6f, 4.8f, 8.0f, 101u, 0.5f);
    addKingpost(m, 43.6f, -4.8f, 8.0f, 103u, 0.62f);
    addKingpost(m, 52.6f, 4.8f, 8.0f, 107u, 0.48f);
    addKingpost(m, 52.6f, -4.8f, 8.0f, 109u, 0.58f);

    // one boom still raised on its rigging (aft pair, starboard)
    {
        const glm::vec3 top = onWell(52.6f, 4.8f, 7.95f);
        const glm::vec3 heel = onWell(53.2f, 4.95f, 1.12f);
        const glm::vec3 dir = glm::normalize(glm::vec3(0.42f, 0.74f, 0.52f));
        const glm::vec3 head = heel + dir * 8.0f;
        addBoom(m, heel, head, 0.20f, 0.115f, false, 0.45f);
        // topping lift from the boom head back to the masthead
        addWire(m, head, top, 0.22f, 0.018f, 0.5f);
        // cargo fall hanging from the head with its block
        addWire(m, head, head - glm::vec3(0.35f, 2.6f, 0.15f), 0.0f, 0.016f, 0.5f);
        geo::box(m, upright(head - glm::vec3(0.35f, 2.75f, 0.15f)), glm::vec3(0.0f), glm::vec3(0.13f, 0.18f, 0.09f), 0.55f);
        // the boom's topping-lift pendant lying slack on the deck
        addWire(m, heel + glm::vec3(0.4f, 0.1f, 0.6f), onWell(53.9f, 6.4f, 0.05f), 0.10f, 0.016f, 0.5f);
    }
    // one boom snapped and lying diagonally across the deck (fore pair, port)
    {
        const glm::vec3 heel = onWell(44.3f, -4.55f, 0.30f);
        glm::vec3 head = onWell(47.05f, 1.9f, 0.35f);
        head.y = wellDeckY(47.05f, 1.9f) + 0.95f;          // the broken end is propped on the hatch coaming
        const std::vector<glm::vec3> path = {heel,
                                             glm::mix(heel, head, 0.45f) + glm::vec3(0.0f, 0.16f, 0.0f),
                                             glm::mix(heel, head, 0.80f) + glm::vec3(0.0f, 0.12f, 0.0f),
                                             head};
        geo::tube(m, path, {0.19f, 0.17f, 0.14f, 0.12f}, 10, 0.55f, true, false);
        addJaggedEnd(m, head, glm::normalize(head - path[2]), glm::vec3(1.0f, 0.0f, 0.0f), 0.12f, 6, 0.5f, 0.7f, 41u);
        // the piece that broke off is lying near the kingpost
        geo::Frame bf = upright(onWell(42.6f, -3.4f, 0.16f), -0.7f);
        geo::box(m, bf, glm::vec3(0.0f), glm::vec3(1.30f, 0.16f, 0.14f), 0.5f);
        geo::cylinder(m, onWell(42.2f, -2.7f, 0.15f), onWell(41.0f, -2.1f, 0.15f), 0.12f, 0.09f, 8, 0.6f);
    }
    // the two missing booms leave their wire ends dangling
    {
        const glm::vec3 topA = onWell(43.6f, 4.8f, 7.95f);
        addWire(m, topA + glm::vec3(0.0f, 0.10f, 0.0f), topA - glm::vec3(0.35f, 4.2f, 0.6f), 0.0f, 0.018f, 0.6f);
        geo::Frame sf = flatFrame(topA - glm::vec3(0.35f, 4.35f, 0.6f));
        geo::ring(m, sf, 0.13f, 0.13f, 0.035f, 10, 4, 0.6f);
        const glm::vec3 topB = onWell(52.6f, -4.8f, 7.95f);
        addWire(m, topB + glm::vec3(0.0f, 0.08f, 0.0f), topB - glm::vec3(-0.9f, 3.0f, 0.6f), 0.0f, 0.018f, 0.6f);
        addWire(m, topB + glm::vec3(0.0f, 0.06f, 0.0f), topB - glm::vec3(1.1f, 2.2f, -0.5f), 0.0f, 0.016f, 0.6f);
    }
    // winches at the kingpost feet
    addWinch(m, onWell(42.1f, -3.3f, 0.0f), 12.0f, 0.85f, 0.5f, 71u);
    addWinch(m, onWell(54.3f, 3.9f, 0.0f), -96.0f, 0.9f, 0.55f, 73u);
    // slack wires trailing over the deck
    addWire(m, onWell(43.6f, 4.8f, 7.6f), onWell(41.4f, 2.6f, 0.05f), 0.55f, 0.020f, 0.55f);
    addWire(m, onWell(52.6f, 4.8f, 6.6f), onWell(49.4f, 5.9f, 0.05f), 0.70f, 0.020f, 0.55f);
    addWire(m, onWell(45.4f, 1.0f, 0.05f), onWell(43.0f, 4.0f, 0.05f), 0.06f, 0.022f, 0.55f);
    addCoil(m, onWell(45.8f, 2.4f, 0.02f), 1.0f, 0.55f, 61u);
    addCoil(m, onWell(58.6f, -3.4f, 0.02f), 0.85f, 0.6f, 67u);

    // --- the foremast ---------------------------------------------------------------
    addForemast(m);

    // --- bulwark freeing ports -------------------------------------------------------
    for (float s = 36.5f; s < 60.0f; s += 3.0f) {
        addFreeingPort(m, s, 1.0f, 0.45f);
        addFreeingPort(m, s, -1.0f, 0.45f);
    }

    logger::info("deckgear: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return m;
}

}  // namespace deckgear
