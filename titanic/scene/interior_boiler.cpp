#include "scene/interior_boiler.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// W3 interior room 3 - the boiler room under funnel No.2 (v2 M4 / section 8).
//
// The space is a sealed steel box inside the forward superstructure:
//     s 98.7..128.7 (world z 92.7..122.7), x -5..+5, floor y = 6, ceiling y = 18.98
// The boat-deck funnel ellipse (7.4 x 4.9 m at s = 101) is the only opening. It is
// approximated in the ceiling by a 5.4 x 3.3 m rectangular throat that flares up to just
// inside the real funnel ellipse, so the boatdeck skirt drops into it cleanly.
//
// Inside: two rows of single-ended boilers (diameter 4.8 m, 6.1 m long, three furnace
// doors + ash pits each) in three banks, a central grating catwalk at y = 12.3 with
// ladder access to the three firing bays, coal, shovels, hanging/broken steam pipes,
// valves, gauges, cage lamps and the nameplate (W4 pickup) on the aft bulkhead.
namespace interior_boiler {
namespace {

using namespace hull::shape;

constexpr float kXHalf = 5.0f;
constexpr float kYFloor = 6.0f;
constexpr float kYCeil = 18.98f;
constexpr float kSFwd = 98.7f;   // room aft of the grand staircase, per w1-super split
constexpr float kSAft = 128.7f;  // 30 m long boiler casing
constexpr float kPortalS = 101.0f;
constexpr float kPortalHX = 2.7f;         // ceiling hole / portal rectangle
constexpr float kPortalHZ = 1.65f;
constexpr float kThroatTopY = 21.0f;      // just under the boat-deck plate
constexpr float kThroatTopHX = 3.55f;     // tucked inside the 3.7 x 2.45 funnel ellipse
constexpr float kThroatTopHZ = 2.35f;

constexpr float kBoilerR = 2.4f;
constexpr float kBoilerAxisY = 8.8f;
constexpr float kBoilerHalfLen = 3.05f;
constexpr float kBoilerRowX = 2.52f;
const float kBankS[3] = {106.0f, 114.0f, 122.0f};

inline float zAt(float s) { return kZ0 + s; }
inline float zFwd() { return zAt(kSFwd); }
inline float zAft() { return zAt(kSAft); }
inline float zPortal() { return zAt(kPortalS); }

inline Vertex V(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv, float w) {
    return geo::vertex(p, n, uv, w);
}
inline float wearN(float s, float h, uint32_t seed) {
    return clamp01(0.22f + 0.42f * geo::fbm2(s * 0.21f + (float)seed * 3.1f, h * 0.35f, 2));
}

// ---------------------------------------------------------------------------
// primitive helpers
// ---------------------------------------------------------------------------
geo::Frame upright(const glm::vec3& origin, float yaw = 0.0f) {
    geo::Frame f;
    f.o = origin;
    f.x = glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw));
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    return f;
}

void tubeR(MeshData& m, const std::vector<glm::vec3>& path, float radius, int sides, float wear, bool capStart,
           bool capEnd) {
    geo::tube(m, path, std::vector<float>(path.size(), radius), sides, wear, capStart, capEnd);
}
void tubeR(MeshData& m, const std::vector<glm::vec3>& path, float radius, int sides, float wear, bool caps) {
    tubeR(m, path, radius, sides, wear, caps, caps);
}
void tubeR(MeshData& m, const std::vector<glm::vec3>& path, const std::vector<float>& radius, int sides, float wear,
           bool capStart, bool capEnd) {
    geo::tube(m, path, radius, sides, wear, capStart, capEnd);
}

void discFacing(MeshData& m, const glm::vec3& centre, const glm::vec3& normal, float radius, int sides, float wear) {
    const glm::vec3 hint = std::abs(normal.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 u = glm::normalize(glm::cross(hint, normal));
    const glm::vec3 v = glm::cross(normal, u);
    for (int i = 0; i < sides; ++i) {
        const float a0 = geo::kTwoPi * (float)i / (float)sides;
        const float a1 = geo::kTwoPi * (float)(i + 1) / (float)sides;
        geo::triFacing(m, V(centre, normal, glm::vec2(0.5f), wear),
                       V(centre + (u * std::cos(a0) + v * std::sin(a0)) * radius, normal, glm::vec2(0.0f), wear),
                       V(centre + (u * std::cos(a1) + v * std::sin(a1)) * radius, normal, glm::vec2(1.0f, 0.0f), wear),
                       normal);
    }
}

// Inward-facing plate grid (the room shell). n points into the room.
void plateGrid(MeshData& m, const glm::vec3& origin, const glm::vec3& u, float uLen, const glm::vec3& v, float vLen,
               const glm::vec3& n, int nu, int nv, float wearBase, uint32_t seed) {
    geo::Rng rng(seed);
    for (int i = 0; i < nu; ++i) {
        for (int j = 0; j < nv; ++j) {
            const float u0 = uLen * (float)i / (float)nu, u1 = uLen * (float)(i + 1) / (float)nu;
            const float v0 = vLen * (float)j / (float)nv, v1 = vLen * (float)(j + 1) / (float)nv;
            const float w = wearBase + 0.16f * rng.next();
            geo::quadFacing(m, V(origin + u * u0 + v * v0, n, glm::vec2(u0, v0), w),
                            V(origin + u * u1 + v * v0, n, glm::vec2(u1, v0), w),
                            V(origin + u * u1 + v * v1, n, glm::vec2(u1, v1), w),
                            V(origin + u * u0 + v * v1, n, glm::vec2(u0, v1), w), n);
        }
    }
}

// T-section stiffener from a to b, protruding along "inward".
void addTFrame(MeshData& m, const glm::vec3& a, const glm::vec3& b, const glm::vec3& inward, float depth,
               float flange, float wear) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 0.2f) return;
    geo::Frame f;
    f.o = a;
    f.y = d / len;
    glm::vec3 inw = inward - f.y * glm::dot(inward, f.y);
    if (glm::dot(inw, inw) < 1e-6f) return;
    f.z = glm::normalize(inw);
    f.x = glm::cross(f.y, f.z);
    geo::box(m, f, glm::vec3(0.0f, len * 0.5f, depth * 0.5f), glm::vec3(0.045f, len * 0.5f, depth * 0.5f), wear);
    geo::box(m, f, glm::vec3(0.0f, len * 0.5f, depth + 0.018f), glm::vec3(flange * 0.5f, len * 0.5f, 0.018f), wear);
}

void addFlange(MeshData& m, const glm::vec3& c, const glm::vec3& axis, float r, float wear) {
    glm::vec3 a = axis;
    const float len = glm::length(a);
    if (len < 1e-6f) return;
    a /= len;
    geo::Frame f;
    f.o = c;
    f.z = a;
    const glm::vec3 hint = std::abs(a.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    f.x = glm::normalize(glm::cross(hint, a));
    f.y = glm::cross(a, f.x);
    geo::ring(m, f, r, r, 0.035f, 14, 4, wear);
}

void addLadder(MeshData& m, const glm::vec3& foot, const glm::vec3& top, float width, int rungs, float wear) {
    const glm::vec3 axis = top - foot;
    const float len = glm::length(axis);
    if (len < 0.3f) return;
    const glm::vec3 along = axis / len;
    glm::vec3 side = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), along);
    side = glm::length(side) > 1e-3f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
    for (int s = -1; s <= 1; s += 2) {
        std::vector<glm::vec3> path;
        for (int i = 0; i <= 4; ++i) {
            const float t = (float)i / 4.0f;
            path.push_back(glm::mix(foot, top, t) + side * (0.5f * width * (float)s));
        }
        tubeR(m, path, 0.032f, 5, wear, true);
    }
    for (int i = 1; i <= rungs; ++i) {
        const float t = (float)i / (float)(rungs + 1);
        const glm::vec3 c = foot + axis * t;
        tubeR(m, {c - side * (0.5f * width), c + side * (0.5f * width)}, 0.021f, 5, wear, true);
    }
}

// Steam pipe with a couple of flanges.
void addPipe(MeshData& m, const std::vector<glm::vec3>& path, float radius, float wear, bool flanges) {
    const float previous=m.kind;
    m.kind=surface_kind::kShackle;
    tubeR(m, path, radius, 12, wear, false, false);
    if (flanges) {
        for (size_t i = 1; i + 1 < path.size(); i += 2) {
            addFlange(m, path[i], path[i + 1] - path[i - 1], radius * 1.7f, wear);
        }
    }
    m.kind=previous;
}

void addCoalHeap(MeshData& m, const glm::vec3& centre, const glm::vec3& radii, uint32_t seed) {
    m.kind = surface_kind::kRock;
    geo::blob(m, centre, radii, 0.40f, seed, 6, 10, 0.95f);
    m.kind = surface_kind::kSteel;
}

void addAshHeap(MeshData& m, const glm::vec3& centre, float scale, uint32_t seed) {
    m.kind = surface_kind::kRock;
    geo::blob(m, centre, glm::vec3(0.55f, 0.22f, 0.42f) * scale, 0.5f, seed, 5, 8, 0.55f);
    m.kind = surface_kind::kSteel;
}

void addShovel(MeshData& m, const glm::vec3& foot, const glm::vec3& top, float wear) {
    tubeR(m, {foot, glm::mix(foot, top, 0.55f), top}, 0.026f, 6, wear, false, false);
    const glm::vec3 d = glm::normalize(top - foot);
    geo::Frame f;
    f.o = top;
    f.y = d;
    const glm::vec3 hint = std::abs(d.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    f.x = glm::normalize(glm::cross(hint, d));
    f.z = glm::cross(f.x, f.y);
    geo::box(m, f, glm::vec3(0.0f, 0.16f, 0.0f), glm::vec3(0.17f, 0.20f, 0.02f), wear);
}

void addValveWheel(MeshData& m, const glm::vec3& centre, const glm::vec3& axis, float radius, float wear) {
    glm::vec3 a = axis;
    const float l = glm::length(a);
    if (l < 1e-6f) return;
    a /= l;
    geo::cylinder(m, centre, centre + a * 0.30f, 0.045f, 0.04f, 6, wear);
    geo::Frame f;
    f.o = centre + a * 0.34f;
    f.z = a;
    const glm::vec3 hint = std::abs(a.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    f.x = glm::normalize(glm::cross(hint, a));
    f.y = glm::cross(a, f.x);
    const float previous=m.kind;
    m.kind=surface_kind::kSteel;
    geo::ring(m, f, radius, radius, 0.031f, 22, 6, wear);
    for (int i = 0; i < 4; ++i) {
        const float ang = geo::kTwoPi * (float)i / 4.0f;
        tubeR(m, {f.o, f.o + (f.x * std::cos(ang) + f.y * std::sin(ang)) * radius}, 0.018f, 4, wear, false, false);
    }
    m.kind=previous;
}

void addGauge(MeshData& m, const glm::vec3& centre, const glm::vec3& normal, float wear) {
    geo::Frame f;
    f.o = centre;
    f.z = normal;
    const glm::vec3 hint = std::abs(normal.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    f.x = glm::normalize(glm::cross(hint, normal));
    f.y = glm::cross(normal, f.x);
    using namespace surface_kind;
    using Vec=glm::vec3;
    const bool aged=normal.z<0.f && centre.x< -2.f;
    // The cup sits on its mounting spigot. Use actual depth for the raised
    // rim, a chipped enamel sector, the stops, pointer and a bent pipe.
    m.kind=kShackle;
    auto at=[&](float a,float r,float h) {
        return f.point({r*std::cos(a),r*std::sin(a),h});
    };
    geo::cylinder(m,centre-normal*.085f,centre-normal*.024f,.069f,.05f,8,wear);
    geo::cylinder(m,centre-normal*.046f,centre+normal*.012f,.171f,.169f,24,wear);
    m.kind=kBronze;
    geo::ring(m,f,.162f,.162f,.025f,26,6,wear);
    m.kind=kVoid;
    discFacing(m,centre+normal*.013f,normal,.151f,24,.15f);
    m.kind=kEnamel;
    for(int k=0;k<30;++k) {
        auto chip=[&](int i){return (i==23||i==21)?.117f:(i==22?.099f:.146f);};
        if(aged && k>5 && k<10)continue;
        auto point=[&](Vec pos){return geo::vertex(pos,normal,{pos.x,pos.y},.83f);};
        geo::triFacing(m,point(centre+normal*.014f),
                        point(at(geo::kTwoPi*k/30,chip(k),.014f)),
                        point(at(geo::kTwoPi*(k+1)/30,chip(k+1),.014f)),normal);
    }
    m.kind=kVoid;
    for(int i=0;i<=30;++i) {
        if(aged && i>11 && i<19)continue;
        float a=3.916f-.157f*i;
        geo::cylinder(m,at(a,(i%5)?.115f:.092f,.016f),at(a,.13f,.016f),
                      (i%5)?.0017f:.0038f,.0027f,4,.18f);
    }
    m.kind=kShackle;
    float a=aged?.06f:3.64f+.13f*std::sin(centre.x*8.6f);
    geo::cylinder(m,at(a,-.034f,.021f),at(a,.123f,.021f),.009f,.0029f,5,.52f);
    m.kind=kBrass;
    geo::cylinder(m,centre+normal*.014f,centre+normal*.035f,.019f,.011f,6,.72f);
    m.kind=kBronze;
    geo::tube(m,{f.point({0,-.151f,-.019f}),f.point({0,-.24f,-.019f}),
                f.point({.037f,-.29f,-.023f}),f.point({.118f,-.31f,-.031f}),
                f.point({.145f,-.307f,-.12f})},.015f,7,.61f);
    m.kind=kSteel;
}

void addCageLamp(MeshData& m, const glm::vec3& ceilingPoint, float drop, float wear) {
    const glm::vec3 lamp = ceilingPoint - glm::vec3(0.0f, drop, 0.0f);
    tubeR(m, {ceilingPoint, lamp + glm::vec3(0.0f, 0.22f, 0.0f)}, 0.020f, 4, wear, false, false);
    geo::Frame f;
    f.o = lamp;
    f.x = glm::vec3(1.0f, 0.0f, 0.0f);
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(0.0f, 0.0f, 1.0f);
    geo::ring(m, f, 0.17f, 0.17f, 0.020f, 10, 3, wear);
    f.o = lamp + glm::vec3(0.0f, 0.30f, 0.0f);
    geo::ring(m, f, 0.11f, 0.11f, 0.018f, 10, 3, wear);
    for (int i = 0; i < 4; ++i) {
        const float a = geo::kTwoPi * (float)i / 4.0f;
        const glm::vec3 o(std::cos(a) * 0.15f, 0.0f, std::sin(a) * 0.15f);
        tubeR(m, {lamp + o, lamp + o + glm::vec3(0.0f, 0.30f, 0.0f)}, 0.012f, 4, wear, false, false);
    }
    m.kind = surface_kind::kVoid;
    geo::blob(m, lamp + glm::vec3(0.0f, 0.12f, 0.0f), glm::vec3(0.07f, 0.11f, 0.07f), 0.2f, 7u, 4, 6, 0.1f);
    m.kind = surface_kind::kSteel;
}

// ---------------------------------------------------------------------------
// boiler + furnace end
// ---------------------------------------------------------------------------

// Triangulate outwards from the eccentric furnace opening. Each ray
// intersects the circular tube sheet exactly once. The lining recedes
// behind the iron seat so lateral motion reveals the inside of the barrel.
void tubeSheet(MeshData& m,float x,float y,float z,int door,float wear,bool external) {
    using Vec=glm::vec3;
    const Vec normal(0,0,1),centre(x,y,z);
    const Vec opening=centre+Vec(1.25f*door,.30f,0);
    const Vec offset=opening-centre;
    const float radius=kBoilerR+.02f;
    const int slices=external ? 96 : 56;
    const int layers=external ? 4 : 2;
    auto ringPoint=[&](float a,int layer) {
        Vec ray(std::cos(a),std::sin(a),0);
        float b=glm::dot(offset,ray);
        float extent=std::sqrt(b*b+radius*radius-glm::dot(offset,offset))-b;
        Vec corner=opening+ray*Vec(.471f,.532f,0);
        return glm::mix(corner,opening+ray*extent,float(layer)/layers);
    };
    auto at=[&](Vec p,Vec n){return geo::vertex(p,n,{p.x,p.y},wear);};
    for (int i=0;i<slices;++i) {
        float a=geo::kTwoPi*i/slices,b=geo::kTwoPi*(i+1)/slices;
        m.kind=surface_kind::kSteel;
        for(int j=0;j<layers;++j)
            geo::quadFacing(m,at(ringPoint(a,j),normal),at(ringPoint(a,j+1),normal),
                             at(ringPoint(b,j+1),normal),at(ringPoint(b,j),normal),normal);
        m.kind=surface_kind::kShackle;
        Vec p=ringPoint(a,0),q=ringPoint(b,0);
        Vec np=glm::normalize(opening-p),nq=glm::normalize(opening-q);
        geo::quadFacing(m,at(p+.12f*normal,np),at(q+.12f*normal,nq),
                         at(q-1.52f*normal,nq),at(p-1.52f*normal,np),np+nq);
    }
    geo::Frame liner;
    for(int i=0;i<7;++i) {
        liner.o=opening-normal*(.12f+.193f*i);
        geo::ring(m,liner,.464f,.526f,.031f,external?32:23,5,.56f);
    }
    m.kind=surface_kind::kVoid;
    discFacing(m,opening-1.51f*normal,normal,.54f,32,.42f);
    m.kind=surface_kind::kSteel;
}

// Spalled material follows the inner weld on a furnace and the nicks
// around the fasteners. All pendants hang in local -Y under gravity.
void fireboxScale(MeshData& m,const geo::Frame& f,uint32_t seed,bool open) {
    using Vec=glm::vec3;
    geo::Rng rng(seed+427u);
    m.kind=surface_kind::kScale;
    for(int i=0;i<(open?10:6);++i) {
        float phase=(i%3==0?4.43f:5.28f)+rng.range(-.42f,.38f);
        Vec a=f.point({.559f*std::cos(phase),.624f*std::sin(phase),.032f});
        const float h=rng.range(.061f,.226f),r=rng.range(.011f,.034f);
        geo::tube(m,{a,a+Vec(.005f,-h*.27f,.012f),a+Vec(-.01f,-h*.61f,.015f),
                     a+Vec(-.007f,-h,.019f)},{r,r*1.14f,r*.55f,.0028f},5,rng.range(.48f,.87f),false,true,true);
    }
    m.kind=surface_kind::kSteel;
}

void addFurnaceDoor(MeshData& m, const glm::vec3& centre, bool open, float wear, uint32_t seed, bool exposed) {
    geo::Rng rng(seed);
    // A real lip in front of the tube plate, with a recessed dark
    // throat visible only on the open door. None of the grate or coal
    // should protrude through a closed loading door.
    using Vec=glm::vec3;
    const Vec n(0,0,1);
    const float rx=.462f,ry=.526f;
    geo::Frame rim;
    rim.o=centre;
    m.kind=surface_kind::kShackle;
    geo::ring(m,rim,rx+.083f,ry+.083f,.064f,32,7,wear+.1f);
    auto seat=rim; seat.o+=n*.042f;
    geo::ring(m,seat,rx+.012f,ry+.012f,.027f,32,6,wear+.21f);
    for (int i=0;i<12;++i) {
        const float angle=geo::kTwoPi*i/12.f+.14f;
        const auto pin=centre+Vec((rx+.084f)*std::cos(angle),(ry+.084f)*std::sin(angle),.052f);
        geo::cylinder(m,pin,pin+.046f*n,.031f,.028f,6,.51f);
    }
    if(!exposed) fireboxScale(m,rim,seed,open);
    if(open) {
        // Two grate rods buckled away and left a sightline into the flue.
        m.kind=surface_kind::kShackle;
        for (int j=-3;j<=3;++j) {
            const float h=j*.114f;
            const float w=.485f*std::sqrt(1.f-h*h/(ry*ry));
            Vec a=centre+Vec(-w,h,-.045f),b=centre+Vec(w,h,-.045f);
            if(j==0 || j==1) {
                geo::tube(m,{a,a+Vec(.13f,-.017f,0),a+Vec(.19f,-.042f,-.08f)},.021f,7,wear);
                geo::tube(m,{b,b+Vec(-.16f,-.031f,0),b+Vec(-.22f,-.125f,-.046f)},.021f,7,wear);
            } else {
                geo::tube(m,{a,.5f*(a+b)+Vec(0,-.017f-.022f*rng.next(),-.056f),b},.024f,8,wear);
            }
        }
        for(int j=0;j<18;++j) {
            const float x=rng.range(-.275f,.275f), depth=rng.range(-.69f,-.02f);
            geo::blob(m,centre+Vec(x,-.453f+.58f*x*x,depth),
                      Vec(.113f,.079f,.086f),.59f,seed*7u+3u+j,4,6,.38f);
        }
    }
    // The pivot stays fixed on the left of the door, even when
    // the free edge swings out into the firing bay.
    float angle=open ? (exposed ? rng.range(1.36f,1.80f) : rng.range(1.19f,1.48f)) : 0.f;
    const Vec pivot=centre+Vec(-rx-.037f,0,.111f);
    geo::Frame f;
    f.x=Vec(std::cos(angle),0,std::sin(angle));
    f.z=glm::cross(f.x,f.y);
    f.o=pivot+f.x*(rx+.037f);
    std::vector<glm::vec2> outline;
    for(int i=0;i<30;++i) {
        float a=geo::kTwoPi*i/30.f;
        outline.emplace_back(rx*std::cos(a),ry*std::sin(a));
    }
    m.kind=surface_kind::kAnchor;
    geo::prism(m,f,outline,.045f,wear);
    if(open) {
        // Lining, vent and broken locking dogs on the inner door surface.
        auto back=f;
        back.o=f.point({0,0,-.067f});
        m.kind=surface_kind::kShackle;
        geo::ring(m,back,.413f,.47f,.033f,32,6,.47f);
        geo::ring(m,back,.286f,.324f,.018f,24,5,.54f);
        geo::cylinder(m,back.o,back.o-.055f*back.z,.19f,.18f,20,.46f);
        m.kind=surface_kind::kVoid;
        for(int j=-2;j<=2;++j)
            geo::box(m,back,{0,.049f*j,-.057f},{.114f-.011f*j*j,.012f,.006f},.2f);
        m.kind=surface_kind::kAnchor;
        for(int i=0;i<10;++i) {
            float a=geo::kTwoPi*i/10.f;
            Vec p=back.point({.357f*std::cos(a),.413f*std::sin(a),.023f});
            if(i==6 || i==3) continue;
            geo::cylinder(m,p,p-.057f*back.z,.029f,.024f,6,.61f);
        }
        for(float y:{-.16f,.16f})
            geo::box(m,back,{.312f,y,-.024f},{.082f,.024f,.024f},.51f);
    }
    m.kind=surface_kind::kShackle;
    f.o+=f.z*.043f;
    geo::ring(m,f,.398f,.454f,.016f,28,5,wear);
    for(int sign:{-1,1}) {
        float y=.206f*sign;
        const Vec hinge=pivot+Vec(0,y,0);
        const Vec up=Vec(0,.09f,0);
        geo::cylinder(m,hinge-up,hinge+up,.045f,.045f,8,.42f);
        geo::box(m,rim,{-.504f,y,.058f},{.053f,.093f,.059f},wear);
        geo::box(m,f,{-.32f,y,.011f},{.181f,.034f,.023f},.61f);
        for(float x:{-.36f,-.232f}) {
            const auto p=f.point({x,y,.029f});
            geo::cylinder(m,p,p+.026f*f.z,.025f,.022f,6,.53f);
        }
    }
    // A small damper, its slotted face and a handle on the latch.
    auto vent=f;
    vent.o=f.point({.003f,-.036f,.017f});
    geo::cylinder(m,vent.o-.028f*f.z,vent.o+.024f*f.z,.205f,.195f,26,.67f);
    vent.o+=f.z*.023f;
    geo::ring(m,vent,.187f,.187f,.016f,22,6,wear);
    if (!exposed) {
        float turn=2.14f*rng.next();
        vent.x=f.x*std::cos(turn)+f.y*std::sin(turn);
        vent.y=glm::cross(vent.z,vent.x);
    }
    m.kind=surface_kind::kVoid;
    for(int j=-2;j<=2;++j) {
        const float w=.123f-.014f*j*j;
        geo::box(m,vent,{.0f,j*.055f,.004f},{w,.012f,.004f},.51f);
    }
    m.kind=surface_kind::kSteel;
    geo::cylinder(m,vent.o,vent.o+.057f*f.z,.039f,.034f,7,.48f);
    geo::box(m,f,{.377f,.004f,.042f},{.056f,.102f,.044f},.65f);
    const Vec lock=f.point({.376f,0,.053f});
    geo::cylinder(m,lock,lock+.1f*f.z,.039f,.035f,8,.48f);
    if(!exposed && seed%4==0) {
        // Only the sheared root of a broken latch survives.
        geo::tube(m,{lock+.086f*f.z,f.point({.332f,-.016f,.156f})},.022f,7,.73f);
    } else {
        geo::tube(m,{lock+.086f*f.z,f.point({.246f,-.07f,.16f}),f.point({.256f,-.23f,.184f})},.023f,7,.55f);
        geo::cylinder(m,f.point({.247f,-.12f,.166f}),f.point({.257f,-.253f,.185f}),.032f,.034f,7,.67f);
    }
}

void addBoiler(MeshData& m, float xCenter, float sCenter, float wear, uint32_t seed, bool exposed = false) {
    geo::Rng rng(seed);
    const float y0 = kBoilerAxisY;
    const float R = kBoilerR;
    const float zF = zAt(sCenter) + kBoilerHalfLen;     // furnace end (faces aft)
    const float zB = zAt(sCenter) - kBoilerHalfLen;     // dished end (faces forward)

    // shell
    {
        std::vector<glm::vec3> path;
        std::vector<float> radius;
        for (int i = 0; i <= 7; ++i) {
            const float t = (float)i / 7.0f;
            path.push_back(glm::vec3(xCenter, y0, zB + (zF - zB) * t));
            radius.push_back(R);
        }
        tubeR(m, path, radius, 26, wear, false, false);
    }
    // riveted bands
    for (float t : {0.16f, 0.50f, 0.84f}) {
        const float z = zB + (zF - zB) * t;
        geo::Frame f;
        f.o = glm::vec3(xCenter, y0, z);
        f.x = glm::vec3(1.0f, 0.0f, 0.0f);
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        f.z = glm::vec3(0.0f, 0.0f, 1.0f);
        geo::ring(m, f, R + 0.005f, R + 0.005f, 0.045f, 26, 4, wear + 0.1f);
    }
    // front tube plate + rear dished head
    // Keep the exterior survey aligned with its matching collision data.
    const uint32_t stagger=exposed ? 0u : (xCenter<0.f?3u:2u);
    const int openIndex=int((seed+stagger)%3u)-1;
    const auto first=m.vertices.size();
    tubeSheet(m,xCenter,y0,zF+.04f,openIndex,wear,exposed);
    if(!exposed) {
        for (auto i=first;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            if (v.kind!=surface_kind::kSteel) continue;
            v.kind=surface_kind::kFurnace;
            v.uv={v.position.x-xCenter,v.position.y-y0};
        }
    }
    discFacing(m, glm::vec3(xCenter, y0, zB - 0.02f), glm::vec3(0.0f, 0.0f, -1.0f), R * 0.97f, 26, wear);
    addFlange(m, glm::vec3(xCenter, y0, zB + 0.10f), glm::vec3(0.0f, 0.0f, 1.0f), R + 0.06f, wear);
    addFlange(m, glm::vec3(xCenter, y0, zF - 0.10f), glm::vec3(0.0f, 0.0f, 1.0f), R + 0.06f, wear);

    // Bolted end-plates. The end closest to the shaft used to be a
    // flat circular sheet even at arm's length.
    for (float sign:{-1.f,1.f}) {
        if (exposed && sign<0.f) continue; // behind the pressed-in bulkhead
        auto centre=glm::vec3(xCenter,y0,sign<0?zB-.027f:zF+.042f);
        const auto axis=glm::vec3(0,0,sign);
        m.kind=surface_kind::kShackle;
        geo::Frame rim;
        rim.o=centre;
        rim.x={1,0,0}; rim.y={0,1,0}; rim.z={0,0,1};
        geo::ring(m,rim,2.224f,2.224f,.047f,48,5,.46f);
        for(int j=0;j<52;++j) {
            float a=geo::kTwoPi*j/52.f;
            auto pt=centre+glm::vec3(std::cos(a),std::sin(a),0)*2.128f;
            geo::cylinder(m,pt-axis*.02f,pt+axis*.046f,.045f,.036f,6,.44f);
        }
        m.kind=surface_kind::kSteel;
    }
    // three furnace doors (one of them usually hanging open on this boiler)
    for (int d = -1; d <= 1; ++d) {
        const glm::vec3 c(xCenter + 1.25f * (float)d, y0 + 0.30f, zF + 0.10f);
        addFurnaceDoor(m, c, d == openIndex, wear + 0.05f, seed + (uint32_t)(d + 2) * 13u, exposed);
    }
    // ash-pit doors under the furnaces
    for (int d = -1; d <= 1; ++d) {
        geo::Frame f;
        f.o = glm::vec3(xCenter + 1.15f * (float)d, y0 - 1.32f, zF + 0.06f);
        f.x = glm::vec3(1.0f, 0.0f, 0.0f);
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        f.z = glm::vec3(0.0f, 0.0f, 1.0f);
        geo::box(m, f, glm::vec3(0.0f), glm::vec3(0.40f, 0.28f, 0.035f), wear + 0.1f);
        geo::box(m, f, glm::vec3(0.0f, 0.28f, 0.02f), glm::vec3(0.44f, 0.035f, 0.05f), wear + 0.2f);
        m.kind=surface_kind::kShackle;
        for(int j=-1;j<2;++j)
            geo::box(m,f,{0,.12f*j,.043f},{.274f,.023f,.018f},wear);
        geo::tube(m,{f.point({-.125f,0,.045f}),f.point({-.12f,0,.133f}),
                     f.point({.12f,0,.133f}),f.point({.125f,0,.045f})},.021f,7,wear);
        m.kind=surface_kind::kSteel;
    }
    // rear manhole ring + a blow-down elbow
    if (!exposed) {
        geo::Frame f;
        f.o = glm::vec3(xCenter, y0, zB - 0.05f);
        f.x = glm::vec3(1.0f, 0.0f, 0.0f);
        f.y = glm::vec3(0.0f, 1.0f, 0.0f);
        f.z = glm::vec3(0.0f, 0.0f, -1.0f);
        geo::ring(m, f, 0.42f, 0.42f, 0.05f, 14, 4, wear + 0.1f);
        discFacing(m, glm::vec3(xCenter, y0, zB - 0.06f), glm::vec3(0.0f, 0.0f, -1.0f), 0.34f, 14, wear);
        tubeR(m, {glm::vec3(xCenter + 0.9f, y0 - 1.9f, zB + 0.1f), glm::vec3(xCenter + 1.3f, y0 - 2.3f, zB - 0.6f),
                      glm::vec3(xCenter + 1.5f, y0 - 2.55f, zB - 1.2f)},
                  0.075f, 7, wear, false);
    }
    // steam drum along the top
    {
        std::vector<glm::vec3> path = {glm::vec3(xCenter, y0 + R + 0.22f, zB + 0.55f),
                                       glm::vec3(xCenter, y0 + R + 0.22f, zF - 0.55f)};
        tubeR(m, path, 0.36f, 14, wear, false, false);
        discFacing(m, glm::vec3(xCenter, y0 + R + 0.22f, zB + 0.55f), glm::vec3(0.0f, 0.0f, -1.0f), 0.35f, 14, wear);
        discFacing(m, glm::vec3(xCenter, y0 + R + 0.22f, zF - 0.55f), glm::vec3(0.0f, 0.0f, 1.0f), 0.35f, 14, wear);
        addFlange(m, glm::vec3(xCenter, y0 + R + 0.22f, 0.5f * (zB + zF)), glm::vec3(0.0f, 0.0f, 1.0f), 0.42f, wear);
    }
    // superheater tube bundles lying on the shoulders of the shell
    for (int side = -1; side <= 1; side += 2) {
        for (int t = 0; t < 4; ++t) {
            const float x = xCenter + 1.18f * (float)side;
            const float y = y0 + 2.14f + 0.11f * (float)t;
            tubeR(m, {glm::vec3(x, y, zB + 0.45f), glm::vec3(x, y, zF - 0.45f)}, 0.045f, 6, wear + 0.1f, false, false);
        }
        geo::box(m, upright(glm::vec3(xCenter + 1.18f * (float)side, y0 + 2.18f, zB + 0.45f)),
                 glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.10f, 0.14f, 0.10f), wear);
        geo::box(m, upright(glm::vec3(xCenter + 1.18f * (float)side, y0 + 2.18f, zF - 0.45f)),
                 glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.10f, 0.14f, 0.10f), wear);
    }
    // stop valve + handwheel on the drum, gauge on the front plate
    addValveWheel(m, glm::vec3(xCenter, y0 + R + 0.62f, zF - 1.1f), glm::vec3(0.0f, 1.0f, 0.0f), 0.24f,
                  wear + 0.1f);
    addGauge(m, glm::vec3(xCenter + 1.23f, y0 + 1.37f, zF + 0.104f), glm::vec3(0.0f, 0.0f, 1.0f), wear);
    if (exposed) return; // the firing floor has sheared off at the break
    // ash on the floor in front of the ash pits
    addAshHeap(m, glm::vec3(xCenter + rng.range(-1.3f, 1.3f), kYFloor + 0.10f, zF + 0.65f), rng.range(0.7f, 1.1f),
               seed + 91u);
}

// ---------------------------------------------------------------------------
// shell
// ---------------------------------------------------------------------------
void buildShell(MeshData& m) {
    const glm::vec3 zAxis(0.0f, 0.0f, 1.0f);
    const glm::vec3 xAxis(1.0f, 0.0f, 0.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float z0 = zFwd(), z1 = zAft();
    const float height = kYCeil - kYFloor;

    // floor and ceiling
    plateGrid(m, glm::vec3(-kXHalf, kYFloor, z0), xAxis, 2.0f * kXHalf, zAxis, z1 - z0, up, 5, 12, 0.32f, 11u);
    // ceiling around the throat opening
    const float hz = kPortalHZ, hx = kPortalHX;
    const float zp = zPortal();
    plateGrid(m, glm::vec3(-kXHalf, kYCeil, z0), xAxis, 2.0f * kXHalf, zAxis, (zp - hz) - z0, -up, 5, 3, 0.3f, 12u);
    plateGrid(m, glm::vec3(-kXHalf, kYCeil, zp + hz), xAxis, 2.0f * kXHalf, zAxis, z1 - (zp + hz), -up, 5, 5, 0.3f,
              13u);
    plateGrid(m, glm::vec3(-kXHalf, kYCeil, zp - hz), xAxis, kXHalf - hx, zAxis, 2.0f * hz, -up, 2, 2, 0.3f, 14u);
    plateGrid(m, glm::vec3(hx, kYCeil, zp - hz), xAxis, kXHalf - hx, zAxis, 2.0f * hz, -up, 2, 2, 0.3f, 15u);

    // walls
    plateGrid(m, glm::vec3(-kXHalf, kYFloor, z0), zAxis, z1 - z0, up, height, xAxis, 12, 7, 0.30f, 21u);
    plateGrid(m, glm::vec3(kXHalf, kYFloor, z0), zAxis, z1 - z0, up, height, -xAxis, 12, 7, 0.30f, 22u);
    plateGrid(m, glm::vec3(-kXHalf, kYFloor, z0), xAxis, 2.0f * kXHalf, up, height, zAxis, 5, 7, 0.30f, 23u);
    plateGrid(m, glm::vec3(-kXHalf, kYFloor, z1), xAxis, 2.0f * kXHalf, up, height, -zAxis, 5, 7, 0.30f, 24u);

    // wall stiffeners: vertical T-frames + horizontal stringers, all four sides
    for (float z = z0 + 2.0f; z < z1 - 1.0f; z += 2.0f) {
        addTFrame(m, glm::vec3(-kXHalf + 0.04f, kYFloor + 0.04f, z), glm::vec3(-kXHalf + 0.04f, kYCeil - 0.04f, z),
                  xAxis, 0.11f, 0.16f, 0.42f);
        addTFrame(m, glm::vec3(kXHalf - 0.04f, kYFloor + 0.04f, z), glm::vec3(kXHalf - 0.04f, kYCeil - 0.04f, z),
                  -xAxis, 0.11f, 0.16f, 0.42f);
    }
    for (float x = -kXHalf + 2.0f; x < kXHalf - 1.0f; x += 2.0f) {
        addTFrame(m, glm::vec3(x, kYFloor + 0.04f, z0 + 0.04f), glm::vec3(x, kYCeil - 0.04f, z0 + 0.04f), zAxis,
                  0.11f, 0.16f, 0.42f);
        addTFrame(m, glm::vec3(x, kYFloor + 0.04f, z1 - 0.04f), glm::vec3(x, kYCeil - 0.04f, z1 - 0.04f), -zAxis,
                  0.11f, 0.16f, 0.42f);
    }
    for (float y : {8.4f, 11.2f, 14.0f, 16.8f}) {
        addTFrame(m, glm::vec3(-kXHalf + 0.05f, y, z0 + 0.1f), glm::vec3(-kXHalf + 0.05f, y, z1 - 0.1f), xAxis, 0.09f,
                  0.14f, 0.38f);
        addTFrame(m, glm::vec3(kXHalf - 0.05f, y, z0 + 0.1f), glm::vec3(kXHalf - 0.05f, y, z1 - 0.1f), -xAxis, 0.09f,
                  0.14f, 0.38f);
        addTFrame(m, glm::vec3(-kXHalf + 0.1f, y, z0 + 0.05f), glm::vec3(kXHalf - 0.1f, y, z0 + 0.05f), zAxis, 0.09f,
                  0.14f, 0.38f);
        addTFrame(m, glm::vec3(-kXHalf + 0.1f, y, z1 - 0.05f), glm::vec3(kXHalf - 0.1f, y, z1 - 0.05f), -zAxis, 0.09f,
                  0.14f, 0.38f);
    }

    // ceiling: transverse I-beams, longitudinal girders
    for (float z : {93.0f, 97.0f, 100.5f, 104.0f, 107.5f, 111.0f, 114.5f, 118.0f, 121.5f}) {
        geo::box(m, upright(glm::vec3(0.0f, kYCeil - 0.22f, z)), glm::vec3(0.0f), glm::vec3(kXHalf, 0.20f, 0.055f),
                 0.40f);
        geo::box(m, upright(glm::vec3(0.0f, kYCeil - 0.44f, z)), glm::vec3(0.0f), glm::vec3(kXHalf, 0.03f, 0.16f),
                 0.40f);
    }
    for (float x : {-4.0f, 4.0f}) {
        geo::box(m, upright(glm::vec3(x, kYCeil - 0.20f, 0.5f * (z0 + z1))), glm::vec3(0.0f),
                 glm::vec3(0.055f, 0.20f, 0.5f * (z1 - z0)), 0.40f);
    }

    // ceiling pipes and cable runs
    addPipe(m, {glm::vec3(-4.55f, kYCeil - 0.55f, z0 + 1.0f), glm::vec3(-4.55f, kYCeil - 0.55f, z1 - 1.0f)}, 0.10f,
            0.42f, true);
    addPipe(m, {glm::vec3(4.42f, kYCeil - 0.62f, z0 + 1.5f), glm::vec3(4.42f, kYCeil - 0.62f, z1 - 2.0f)}, 0.08f,
            0.44f, true);
    for (int k = 0; k < 2; ++k) {
        const float x = k == 0 ? -2.9f : 2.15f;
        std::vector<glm::vec3> wire;
        for (int i = 0; i <= 10; ++i) {
            const float t = (float)i / 10.0f;
            glm::vec3 p(x + 0.5f * std::sin(t * 4.0f), kYCeil - 0.30f - 0.20f * std::sin(t * kPi),
                        z0 + 1.5f + (z1 - z0 - 3.0f) * t);
            wire.push_back(p);
        }
        tubeR(m, wire, 0.018f, 4, 0.5f, false, false);
    }

    // wall pipes (port / starboard)
    addPipe(m, {glm::vec3(-4.80f, 13.3f, z0 + 1.2f), glm::vec3(-4.80f, 13.3f, z1 - 1.2f)}, 0.095f, 0.40f, true);
    addPipe(m, {glm::vec3(-4.72f, 14.1f, z0 + 1.6f), glm::vec3(-4.72f, 14.1f, z1 - 2.2f)}, 0.060f, 0.44f, false);
    addPipe(m, {glm::vec3(4.80f, 15.0f, z0 + 2.0f), glm::vec3(4.80f, 15.0f, z1 - 1.4f)}, 0.100f, 0.40f, true);

    // two vertical uptake casings flanking the funnel throat
    for (int side = -1; side <= 1; side += 2) {
        const float cx = 3.70f * (float)side;
        const float halfX = 1.00f, halfZ = 1.15f;
        const float yLo = 14.6f;
        const glm::vec3 inward(-(float)side, 0.0f, 0.0f);
        // inner walls
        geo::quadFacing(m, V(glm::vec3(cx, yLo, zp - halfZ), inward, glm::vec2(0.0f), 0.5f),
                        V(glm::vec3(cx, yLo, zp + halfZ), inward, glm::vec2(1.0f, 0.0f), 0.5f),
                        V(glm::vec3(cx, kYCeil, zp + halfZ), inward, glm::vec2(1.0f, 1.0f), 0.5f),
                        V(glm::vec3(cx, kYCeil, zp - halfZ), inward, glm::vec2(0.0f, 1.0f), 0.5f), inward);
        const glm::vec3 inZ(0.0f, 0.0f, -1.0f), inZ2(0.0f, 0.0f, 1.0f);
        geo::quadFacing(m, V(glm::vec3(cx - halfX, yLo, zp - halfZ), inZ2, glm::vec2(0.0f), 0.5f),
                        V(glm::vec3(cx + halfX, yLo, zp - halfZ), inZ2, glm::vec2(1.0f, 0.0f), 0.5f),
                        V(glm::vec3(cx + halfX, kYCeil, zp - halfZ), inZ2, glm::vec2(1.0f, 1.0f), 0.5f),
                        V(glm::vec3(cx - halfX, kYCeil, zp - halfZ), inZ2, glm::vec2(0.0f, 1.0f), 0.5f), inZ2);
        geo::quadFacing(m, V(glm::vec3(cx + halfX, yLo, zp + halfZ), inZ, glm::vec2(0.0f), 0.5f),
                        V(glm::vec3(cx - halfX, yLo, zp + halfZ), inZ, glm::vec2(1.0f, 0.0f), 0.5f),
                        V(glm::vec3(cx - halfX, kYCeil, zp + halfZ), inZ, glm::vec2(1.0f, 1.0f), 0.5f),
                        V(glm::vec3(cx + halfX, kYCeil, zp + halfZ), inZ, glm::vec2(0.0f, 1.0f), 0.5f), inZ);
        m.kind = surface_kind::kVoid;
        geo::quadFacing(m, V(glm::vec3(cx - halfX, kYCeil - 0.02f, zp - halfZ), -up, glm::vec2(0.0f), 0.2f),
                        V(glm::vec3(cx + halfX, kYCeil - 0.02f, zp - halfZ), -up, glm::vec2(1.0f, 0.0f), 0.2f),
                        V(glm::vec3(cx + halfX, kYCeil - 0.02f, zp + halfZ), -up, glm::vec2(1.0f, 1.0f), 0.2f),
                        V(glm::vec3(cx - halfX, kYCeil - 0.02f, zp + halfZ), -up, glm::vec2(0.0f, 1.0f), 0.2f),
                        -up);
        m.kind = surface_kind::kSteel;
        // riveted bands
        for (float y : {15.2f, 16.6f, 18.0f}) {
            geo::box(m, upright(glm::vec3(cx, y, zp - halfZ - 0.03f)), glm::vec3(0.0f),
                     glm::vec3(halfX + 0.04f, 0.05f, 0.04f), 0.5f);
            geo::box(m, upright(glm::vec3(cx, y, zp + halfZ + 0.03f)), glm::vec3(0.0f),
                     glm::vec3(halfX + 0.04f, 0.05f, 0.04f), 0.5f);
        }
    }

    // room ceiling throat: rectangular hole -> ellipse -> flared cone up to the funnel lip
    {
        const int n = 24;
        const glm::vec3 c(0.0f, 0.0f, zp);
        // flush annulus between the rectangular ceiling hole and the elliptical opening
        for (int i = 0; i < n; ++i) {
            const float a0 = geo::kTwoPi * (float)i / (float)n;
            const float a1 = geo::kTwoPi * (float)(i + 1) / (float)n;
            auto rectPt = [&](float a) {
                const float c0 = std::cos(a), s0 = std::sin(a);
                const float tx = std::abs(c0) > 1e-4f ? hx / std::abs(c0) : 1e9f;
                const float tz = std::abs(s0) > 1e-4f ? hz / std::abs(s0) : 1e9f;
                const float t = std::min(tx, tz);
                return glm::vec2(c0 * t, s0 * t);
            };
            const glm::vec2 r0 = rectPt(a0), r1 = rectPt(a1);
            const glm::vec2 e0(hx * std::cos(a0), hz * std::sin(a0));
            const glm::vec2 e1(hx * std::cos(a1), hz * std::sin(a1));
            geo::quadFacing(m,
                            V(glm::vec3(r0.x, kYCeil, zp + r0.y), -up, glm::vec2(r0.x, r0.y), 0.3f),
                            V(glm::vec3(e0.x, kYCeil, zp + e0.y), -up, glm::vec2(e0.x, e0.y), 0.3f),
                            V(glm::vec3(e1.x, kYCeil, zp + e1.y), -up, glm::vec2(e1.x, e1.y), 0.3f),
                            V(glm::vec3(r1.x, kYCeil, zp + r1.y), -up, glm::vec2(r1.x, r1.y), 0.3f), -up);
        }
        // flared throat cone (widens upward to just inside the funnel ellipse)
        for (int i = 0; i < n; ++i) {
            const float a0 = geo::kTwoPi * (float)i / (float)n;
            const float a1 = geo::kTwoPi * (float)(i + 1) / (float)n;
            const glm::vec2 b0(hx * std::cos(a0), hz * std::sin(a0));
            const glm::vec2 b1(hx * std::cos(a1), hz * std::sin(a1));
            const glm::vec2 t0(kThroatTopHX * std::cos(a0), kThroatTopHZ * std::sin(a0));
            const glm::vec2 t1(kThroatTopHX * std::cos(a1), kThroatTopHZ * std::sin(a1));
            const float am = 0.5f * (a0 + a1);
            const glm::vec3 radial(std::cos(am), 0.0f, std::sin(am));
            const glm::vec3 nrm = glm::normalize(-radial + up * ((kThroatTopHX - hx) / (kThroatTopY - kYCeil)));
            geo::quadFacing(m, V(glm::vec3(b0.x, kYCeil, zp + b0.y), nrm, glm::vec2(0.0f), 0.42f),
                            V(glm::vec3(b1.x, kYCeil, zp + b1.y), nrm, glm::vec2(1.0f, 0.0f), 0.42f),
                            V(glm::vec3(t1.x, kThroatTopY, zp + t1.y), nrm, glm::vec2(1.0f, 1.0f), 0.42f),
                            V(glm::vec3(t0.x, kThroatTopY, zp + t0.y), nrm, glm::vec2(0.0f, 1.0f), 0.42f), nrm);
        }
        // heavy riveted lip where the throat meets the deck
        for (int i = 0; i < n; ++i) {
            const float a0 = geo::kTwoPi * (float)i / (float)n;
            const float a1 = geo::kTwoPi * (float)(i + 1) / (float)n;
            const glm::vec2 t0(kThroatTopHX * std::cos(a0), kThroatTopHZ * std::sin(a0));
            const glm::vec2 t1(kThroatTopHX * std::cos(a1), kThroatTopHZ * std::sin(a1));
            const glm::vec2 o0(kThroatTopHX * 1.01f * std::cos(a0), kThroatTopHZ * 1.01f * std::sin(a0));
            const glm::vec2 o1(kThroatTopHX * 1.01f * std::cos(a1), kThroatTopHZ * 1.01f * std::sin(a1));
            const glm::vec3 nrm(0.0f, -1.0f, 0.0f);
            geo::quadFacing(m, V(glm::vec3(t0.x, kThroatTopY + 0.04f, zp + t0.y), nrm, glm::vec2(0.0f), 0.5f),
                            V(glm::vec3(t1.x, kThroatTopY + 0.04f, zp + t1.y), nrm, glm::vec2(1.0f, 0.0f), 0.5f),
                            V(glm::vec3(o1.x, kThroatTopY + 0.04f, zp + o1.y), nrm, glm::vec2(1.0f, 1.0f), 0.5f),
                            V(glm::vec3(o0.x, kThroatTopY + 0.04f, zp + o0.y), nrm, glm::vec2(0.0f, 1.0f), 0.5f), nrm);
        }
    }
}

// ---------------------------------------------------------------------------
// boilers, bases and the catwalk
// ---------------------------------------------------------------------------
void buildBoilers(MeshData& m) {
    // continuous brickwork/bed plate under each row, with cast saddles
    for (int row = -1; row <= 1; row += 2) {
        const float x = kBoilerRowX * (float)row;
        const float zBase0 = zAt(kBankS[0]) - kBoilerHalfLen - 0.10f;
        const float zBase1 = zAt(kBankS[2]) + kBoilerHalfLen + 0.10f;
        geo::box(m, upright(glm::vec3(x, kYFloor + 0.26f, 0.5f * (zBase0 + zBase1))), glm::vec3(0.0f),
                 glm::vec3(2.36f, 0.26f, 0.5f * (zBase1 - zBase0)), 0.45f);
        for (float s : kBankS) {
            geo::box(m, upright(glm::vec3(x, kYFloor + 0.52f, zAt(s) - 1.75f)), glm::vec3(0.0f),
                     glm::vec3(2.10f, 0.14f, 0.55f), 0.55f);
            geo::box(m, upright(glm::vec3(x, kYFloor + 0.52f, zAt(s) + 1.75f)), glm::vec3(0.0f),
                     glm::vec3(2.10f, 0.14f, 0.55f), 0.55f);
        }
    }
    for (int row = -1; row <= 1; row += 2) {
        for (int b = 0; b < 3; ++b) {
            addBoiler(m, kBoilerRowX * (float)row, kBankS[b], 0.40f + 0.10f * (float)((b + row + 3) % 3),
                      41u + (uint32_t)((b + 1) * 7 + (row + 1) * 3));
        }
    }
}

void buildCatwalk(MeshData& m) {
    const float y = 12.30f;
    const float z0 = zAt(99.7f), z1 = zAt(128.0f);
    const float halfX = 1.00f;
    // grating: cross bars + longitudinal bars
    for (float z = z0 + 0.15f; z < z1 - 0.1f; z += 0.34f) {
        geo::box(m, upright(glm::vec3(0.0f, y, z)), glm::vec3(0.0f), glm::vec3(halfX - 0.06f, 0.022f, 0.028f), 0.45f);
    }
    for (float x : {-0.78f, -0.40f, 0.0f, 0.40f, 0.78f}) {
        geo::box(m, upright(glm::vec3(x, y - 0.04f, 0.5f * (z0 + z1))), glm::vec3(0.0f),
                 glm::vec3(0.030f, 0.030f, 0.5f * (z1 - z0)), 0.45f);
    }
    // edge channels + cross supports
    for (int sd = -1; sd <= 1; sd += 2) {
        geo::box(m, upright(glm::vec3((float)sd * (halfX - 0.03f), y - 0.10f, 0.5f * (z0 + z1))), glm::vec3(0.0f),
                 glm::vec3(0.055f, 0.12f, 0.5f * (z1 - z0)), 0.42f);
    }
    for (float z = z0 + 2.4f; z < z1; z += 4.2f) {
        geo::box(m, upright(glm::vec3(0.0f, y - 0.24f, z)), glm::vec3(0.0f), glm::vec3(halfX + 0.06f, 0.055f, 0.05f),
                 0.42f);
        // Suspend the outer lips of the cross beam, not the path itself.
        // Under the funnel throat the span is picked up by the side posts.
        if(std::abs(z-zPortal())<kPortalHZ+.14f) continue;
        for(float side:{-1.f,1.f}) {
            float x=side*1.035f;
            geo::cylinder(m,{x,y-.28f,z},{x,kYCeil-.07f,z},.029f,.026f,8,.46f);
            for(float h:{y-.30f,y+.139f,y+1.04f,kYCeil-.23f})
                geo::cylinder(m,{x,h-.053f,z},{x,h+.053f,z},.056f,.06f,7,.36f);
        }
    }
    // railings: posts + two courses of bar on both sides
    std::vector<float> postZ;
    for (float z = z0 + 0.3f; z <= z1 - 0.2f; z += 2.6f) postZ.push_back(z);
    for (int sd = -1; sd <= 1; sd += 2) {
        const float x = (float)sd * (halfX - 0.02f);
        for (float z : postZ) {
            tubeR(m, {glm::vec3(x, y, z), glm::vec3(x, y + 1.05f, z)}, 0.032f, 5, 0.42f, true);
        }
        for (float h : {0.55f, 1.02f}) {
            std::vector<glm::vec3> rail;
            for (float z = z0 + 0.3f; z <= z1 - 0.2f; z += 1.1f) {
                rail.push_back(glm::vec3(x, y + h - 0.05f * std::sin((z - z0) * 0.35f), z));
            }
            tubeR(m, rail, 0.026f, 5, 0.42f, true);
        }
    }
    // ladders down into the three firing bays (hung just outside the walkway edge)
    const float bayZ[3] = {zAt(110.0f), zAt(118.0f), zAt(126.9f)};
    for (int k = 0; k < 3; ++k) {
        // the aft bay ladder hangs on the port side so it does not hide the nameplate
        const float lx = k == 2 ? -1.14f : 1.14f;
        addLadder(m, glm::vec3(lx, 6.15f, bayZ[k]), glm::vec3(lx, y - 0.05f, bayZ[k]), 0.46f, 17, 0.5f);
        // brackets
        geo::box(m, upright(glm::vec3(lx - 0.04f * (float)(k == 2 ? -1 : 1), y - 0.14f, bayZ[k])), glm::vec3(0.0f),
                 glm::vec3(0.18f, 0.05f, 0.05f), 0.45f);
    }
}

// ---------------------------------------------------------------------------
// steam pipes and loose machinery
// ---------------------------------------------------------------------------
void buildPipes(MeshData& m) {
    // Dog-leg around the funnel opening so the centre of the entry
    // prism remains clear to the grating below.
    addPipe(m, {glm::vec3(-1.73f,16.75f,zAt(99.7f)),glm::vec3(-1.73f,16.75f,zAt(102.9f)),
                glm::vec3(0.0f,16.75f,zAt(104.6f)),glm::vec3(0.0f,16.75f,zAt(128.f))},.22f,.42f,true);
    // risers from every boiler drum up into the header
    for (int row = -1; row <= 1; row += 2) {
        for (float s : kBankS) {
            const glm::vec3 drum(kBoilerRowX * (float)row, kBoilerAxisY + kBoilerR + 0.58f, zAt(s));
            const glm::vec3 bend(drum.x * 0.45f, 16.75f, drum.z);
            addPipe(m, {drum, glm::vec3(drum.x, 13.6f, drum.z), glm::vec3(drum.x * 0.72f, 15.6f, drum.z), bend,
                        glm::vec3(0.0f, 16.75f, drum.z)},
                    0.115f, 0.44f, false);
            addFlange(m, glm::vec3(drum.x, 12.6f, drum.z), glm::vec3(0.0f, 1.0f, 0.0f), 0.20f, 0.5f);
            addValveWheel(m, glm::vec3(drum.x * 0.85f, 14.7f, drum.z), glm::vec3(0.0f, 1.0f, 0.0f), 0.20f, 0.5f);
        }
    }
    // broken / hanging steam pipes
    addPipe(m, {glm::vec3(-3.85f, kYCeil - 0.1f, zAt(100.5f)), glm::vec3(-3.85f, 15.6f, zAt(100.5f)),
               glm::vec3(-3.55f, 14.9f, zAt(101.0f))},
            0.13f, 0.5f, false);
    addFlange(m, glm::vec3(-3.55f, 14.9f, zAt(101.0f)), glm::vec3(0.3f, -0.7f, 0.2f), 0.22f, 0.55f);
    addPipe(m, {glm::vec3(4.05f, kYCeil - 0.1f, zAt(103.5f)), glm::vec3(4.05f, 16.2f, zAt(103.9f)),
               glm::vec3(3.75f, 15.7f, zAt(104.3f))},
            0.10f, 0.5f, false);
    addFlange(m, glm::vec3(3.75f, 15.7f, zAt(104.3f)), glm::vec3(-0.3f, -0.6f, 0.4f), 0.18f, 0.55f);
    addPipe(m, {glm::vec3(-1.15f, kYCeil - 0.1f, zAt(120.0f)), glm::vec3(-1.15f, 14.3f, zAt(120.0f)),
               glm::vec3(-1.45f, 13.9f, zAt(119.8f))},
            0.115f, 0.5f, false);
    addFlange(m, glm::vec3(-1.45f, 13.9f, zAt(119.8f)), glm::vec3(0.3f, -0.5f, 0.2f), 0.20f, 0.55f);
    // a pipe that came down and lies across the middle bank's boilers
    addPipe(m, {glm::vec3(-3.4f, 11.55f, zAt(108.5f)), glm::vec3(-0.9f, 11.35f, zAt(109.5f)),
               glm::vec3(1.6f, 11.25f, zAt(109.1f)), glm::vec3(2.9f, 11.9f, zAt(108.7f))},
            0.11f, 0.55f, false);
    // feed pipes along the walls at firing-floor level
    addPipe(m, {glm::vec3(-4.6f, 7.1f, zAt(100.0f)), glm::vec3(-4.6f, 7.1f, zAt(127.0f))}, 0.07f, 0.42f, true);
    addPipe(m, {glm::vec3(4.6f, 6.9f, zAt(100.0f)), glm::vec3(4.6f, 6.9f, zAt(123.0f))}, 0.07f, 0.42f, true);
    // gauges on the aft bulkhead near the nameplate bay
    addGauge(m, glm::vec3(-1.9f, 8.6f, zAft() - 0.06f), glm::vec3(0.0f, 0.0f, -1.0f), 0.55f);
    addGauge(m, glm::vec3(-2.5f, 8.6f, zAft() - 0.06f), glm::vec3(0.0f, 0.0f, -1.0f), 0.55f);
    // valve stand in the aft bay
    geo::box(m, upright(glm::vec3(-3.6f, 6.55f, zAt(126.3f)), 0.4f), glm::vec3(0.0f), glm::vec3(0.45f, 0.55f, 0.40f),
             0.5f);
    addValveWheel(m, glm::vec3(-3.6f, 7.6f, zAt(126.3f)), glm::vec3(0.0f, 1.0f, 0.0f), 0.26f, 0.5f);
}

// ---------------------------------------------------------------------------
// coal, shovels, lamps, nameplate
// ---------------------------------------------------------------------------
void buildFiringGear(MeshData& m) {
    geo::Rng rng(777u);
    // heaps of coal on the firing floors + a bunker spill in the forward hold space
    addCoalHeap(m, glm::vec3(-4.05f, kYFloor + 0.26f, zAt(110.0f)), glm::vec3(0.85f, 0.42f, 0.70f), 31u);
    addCoalHeap(m, glm::vec3(4.10f, kYFloor + 0.22f, zAt(118.0f)), glm::vec3(0.70f, 0.36f, 0.62f), 32u);
    addCoalHeap(m, glm::vec3(-3.30f, kYFloor + 0.34f, zAt(125.6f)), glm::vec3(1.00f, 0.50f, 0.85f), 33u);
    addCoalHeap(m, glm::vec3(2.90f, kYFloor + 0.22f, zAt(126.4f)), glm::vec3(0.60f, 0.30f, 0.55f), 34u);
    addCoalHeap(m, glm::vec3(-1.0f, kYFloor + 0.40f, zAt(101.1f)), glm::vec3(1.45f, 0.50f, 0.50f), 35u);
    addCoalHeap(m, glm::vec3(1.9f, kYFloor + 0.29f, zAt(101.4f)), glm::vec3(1.05f, 0.36f, 0.45f), 36u);
    addAshHeap(m, glm::vec3(2.3f, kYFloor + 0.12f, zAt(109.9f)), 1.0f, 41u);
    addAshHeap(m, glm::vec3(-2.6f, kYFloor + 0.12f, zAt(117.9f)), 0.9f, 42u);

    // coal shovels
    addShovel(m, glm::vec3(-3.9f, kYFloor + 0.05f, zAt(109.2f)), glm::vec3(-3.6f, kYFloor + 1.55f, zAt(109.9f)), 0.6f);
    addShovel(m, glm::vec3(3.7f, kYFloor + 0.05f, zAt(117.2f)), glm::vec3(3.9f, kYFloor + 1.45f, zAt(117.8f)), 0.6f);
    addShovel(m, glm::vec3(-3.2f, kYFloor + 0.05f, zAt(125.2f)), glm::vec3(-3.5f, kYFloor + 1.5f, zAt(125.7f)), 0.6f);
    addShovel(m, glm::vec3(4.2f, kYFloor + 0.05f, zAt(126.1f)), glm::vec3(4.0f, kYFloor + 1.4f, zAt(126.6f)), 0.6f);

    // coal bucket and a fallen spare grate
    geo::lathe(m, upright(glm::vec3(-4.4f, kYFloor + 0.02f, zAt(118.3f))),
               {{0.22f, 0.0f}, {0.22f, 0.30f}, {0.25f, 0.34f}, {0.21f, 0.36f}, {0.0f, 0.36f}}, 10, 0.6f, true);
    geo::box(m, upright(glm::vec3(0.3f, kYFloor + 0.16f, zAt(110.2f)), 0.5f), glm::vec3(0.0f),
             glm::vec3(0.60f, 0.025f, 0.45f), 0.5f);
    // cage lamps
    addCageLamp(m, glm::vec3(0.0f, kYCeil - 0.30f, zAt(104.0f)), 2.1f, 0.5f);
    addCageLamp(m, glm::vec3(0.0f, kYCeil - 0.30f, zAt(114.0f)), 1.4f, 0.5f);
    addCageLamp(m, glm::vec3(0.0f, kYCeil - 0.30f, zAt(124.5f)), 2.1f, 0.5f);
    // a couple of chains hanging by the throat
    for (int k = 0; k < 2; ++k) {
        const float x = k == 0 ? -3.1f : 3.25f;
        std::vector<glm::vec3> chain;
        for (int i = 0; i <= 6; ++i) {
            const float t = (float)i / 6.0f;
            chain.push_back(glm::vec3(x + 0.06f * std::sin(t * 5.0f + (float)k), kYCeil - 0.2f - 4.6f * t, zAt(99.5f)));
        }
        m.kind = surface_kind::kSteel;
        tubeR(m, chain, 0.035f, 5, 0.6f, false, false);
        geo::box(m, upright(chain.back() + glm::vec3(0.0f, -0.18f, 0.0f)), glm::vec3(0.0f),
                 glm::vec3(0.10f, 0.16f, 0.08f), 0.6f);
    }
    // a fallen plate and a broken ladder piece on the floor
    geo::box(m, upright(glm::vec3(1.2f, kYFloor + 0.05f, zAt(126.0f)), 0.6f), glm::vec3(0.0f),
             glm::vec3(1.1f, 0.02f, 0.7f), 0.45f);
    tubeR(m, {glm::vec3(-0.6f, kYFloor + 0.10f, zAt(109.6f)), glm::vec3(0.5f, kYFloor + 0.08f, zAt(109.9f)),
                  glm::vec3(1.6f, kYFloor + 0.12f, zAt(109.5f))},
              0.035f, 5, 0.6f, false, false);
    (void)rng;
}

void addNameplateMount(MeshData& m) {
    const glm::vec3 c = nameplatePos();
    // local +z points into the room (-Z world), so the plaque stands proud of the bulkhead
    geo::Frame f;
    f.o = c;
    f.x = glm::vec3(1.0f, 0.0f, 0.0f);
    f.y = glm::vec3(0.0f, 1.0f, 0.0f);
    f.z = glm::vec3(0.0f, 0.0f, -1.0f);
    m.kind = surface_kind::kSteel;
    // NOTE: the brass plaque itself is built by scene/artifacts.cpp (W4 pickup) at
    // interior_boiler::nameplatePos(). This file owns only the mount:
    //   * a flange plate on the bulkhead (world z 122.70..122.67),
    //   * four short stand-offs that end exactly on the plaque plane (world z = 122.63),
    //   * the small shelf underneath.
    geo::box(m, f, glm::vec3(0.0f, 0.0f, -0.055f), glm::vec3(0.78f, 0.46f, 0.015f), 0.20f);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            geo::cylinder(m, f.point(glm::vec3(0.52f * (float)sx, 0.30f * (float)sy, -0.045f)),
                          f.point(glm::vec3(0.52f * (float)sx, 0.30f * (float)sy, 0.0f)), 0.036f, 0.036f, 6, 0.45f);
        }
    }
    geo::box(m, f, glm::vec3(0.0f, -0.52f, 0.015f), glm::vec3(0.64f, 0.025f, 0.085f), 0.55f);
}

}  // namespace

void appendExposedBoiler(MeshData& dst, glm::vec3 face, float yaw, float roll, uint32_t seed) {
    MeshData barrel;
    addBoiler(barrel, 0.f, kBankS[0], .47f, seed, true);
    const glm::vec3 origin(0.f, kBoilerAxisY, zAt(kBankS[0]) + kBoilerHalfLen);
    const glm::mat3 axes = glm::mat3(glm::rotate(glm::mat4(1.f), glm::radians(yaw), glm::vec3(0,1,0)) *
                                    glm::rotate(glm::mat4(1.f), glm::radians(roll), glm::vec3(0,0,1)));
    for (Vertex& v : barrel.vertices) {
        glm::vec3 p = v.position - origin;
        // Buckle the shoulders under the collapsed catwalk. The Jacobian's
        // inverse transpose preserves the curvature of the crushed steam drum.
        const float d = std::max(p.y - 1.35f, 0.f);
        p.y -= .085f*d*d;
        p.z -= .17f*d*d;
        glm::vec3 n = v.normal;
        n.y = (n.y + .34f*d*n.z) / (1.f - .17f*d);
        v.position = face + axes*p;
        v.normal = glm::normalize(axes*n);
        if (v.kind == surface_kind::kSteel) {
            v.kind = surface_kind::kFurnace;
            v.uv = glm::vec2(p.x,p.y);
        }
    }
    dst.append(barrel);
}

glm::vec3 nameplatePos() {
    // flat on the aft bulkhead (inner face z = kZ0 + kSAft = 122.7), between the 8.4 m and 11.2 m stringers
    return glm::vec3(1.30f, 9.45f, zAt(kSAft) - 0.07f);
}

Room build() {
    Room room;
    MeshData& m = room.mesh;
    m.kind = surface_kind::kSteel;

    buildShell(m);
    buildBoilers(m);
    m.kind=surface_kind::kShackle;
    buildCatwalk(m);
    m.kind=surface_kind::kSteel;
    buildPipes(m);
    buildFiringGear(m);
    addNameplateMount(m);

    const float zp = zPortal();
    room.portal[0] = glm::vec4(-kPortalHX, kYCeil, zp - kPortalHZ, 1.0f);
    room.portal[1] = glm::vec4(kPortalHX, kYCeil, zp - kPortalHZ, 1.0f);
    room.portal[2] = glm::vec4(kPortalHX, kYCeil, zp + kPortalHZ, 1.0f);
    room.portal[3] = glm::vec4(-kPortalHX, kYCeil, zp + kPortalHZ, 1.0f);
    room.boundsMin = glm::vec3(-kXHalf, kYFloor, zFwd());
    room.boundsMax = glm::vec3(kXHalf, kYCeil, zAft());
    room.name = "BOILER ROOM (funnel No.2)";
    room.roomId = 3;

    logger::info("interior_boiler: %zu verts, %zu tris", m.vertices.size(), m.triangles());
    return room;
}

}  // namespace interior_boiler