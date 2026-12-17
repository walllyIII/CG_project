#include "scene/bow_gear.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"
#include <algorithm>
#include <cmath>

namespace bow_gear {
namespace {
using namespace hull::shape;
using glm::vec3;
using glm::vec2;
using geo::Frame;
const vec3 up(0,1,0), X(1,0,0), Z(0,0,1);
const float steel = surface_kind::kSteel, cast = surface_kind::kShackle;
vec3 on(float s,float x,float lift=0.f) {
    return {x,deckYAt(s,x)+lift,kZ0+s};
}
Frame base(vec3 p,float angle=0) {
    return {p,{std::cos(angle),0,-std::sin(angle)},up,{std::sin(angle),0,std::cos(angle)}};
}
void beam(MeshData& m,vec3 a,vec3 b,float halfWidth,float halfDepth,float wear,vec3 hint=up) {
    Frame f=geo::frameFromY(.5f*(a+b),b-a,hint);
    geo::box(m,f,{}, {halfWidth,.5f*glm::length(b-a),halfDepth},wear);
}
void pin(MeshData& m,vec3 p,vec3 axis,float r,float h,float wear=.52f,int n=6) {
    geo::cylinder(m,p-axis*.006f,p+axis*h,r,r*.94f,n,wear);
}
void handwheel(MeshData& m,vec3 p,vec3 axle,float r,float spin) {
    Frame f=geo::frameFromY(p,axle,X);
    std::swap(f.y,f.z);
    geo::ring(m,f,r,r*.99f,.022f,28,6,.68f);
    geo::ring(m,f,r*.31f,r*.31f,.018f,16,5,.49f);
    pin(m,p-axle*.065f,axle,r*.165f,.12f,.4f,10);
    pin(m,p+axle*.055f,axle,.029f,.035f);
    for(int i=0;i<5;++i) {
        float a=spin+geo::kTwoPi*i/5.f;
        vec3 u=f.x*std::cos(a)+f.y*std::sin(a);
        geo::cylinder(m,p-axle*.03f,p+u*r,.022f,.014f,6,.58f);
        if(i==2) pin(m,p+u*r,axle,.025f,.092f);
    }
}
void studs(MeshData& m,const Frame& f,float radius,float y,int n,float size,float seed) {
    for(int i=0;i<n;++i) {
        float t=geo::kTwoPi*(i+.5f)/n;
        if(geo::hash2(float(i),seed)<.065f) continue;
        pin(m,f.point({std::cos(t)*radius,y,std::sin(t)*radius}),f.y,size,size*.87f);
    }
}
// A single stud-link has parallel cheeks, semicircular ends and a cross stud.
// Its orientation is transported around each wheel so alternate links mesh.
void link(MeshData& m,vec3 p,vec3 tangent,vec3 across,float wear) {
    vec3 a=glm::normalize(tangent);
    vec3 b=glm::normalize(across-a*glm::dot(across,a));
    std::vector<vec3> loop;
    for(int k=0;k<2;++k) for(int i=0;i<=7;++i) {
        float t=geo::kTwoPi*(.5f*k-.25f+float(i)/14.f);
        loop.push_back(p+a*((k==0?.101f:-.101f)+.111f*std::cos(t))+b*(.111f*std::sin(t)));
    }
    loop.push_back(loop.front());
    geo::tube(m,loop,.048f,7,wear,false);
    geo::cylinder(m,p-b*.105f,p+b*.105f,.033f,.037f,6,wear);
}
void layCable(MeshData& m,const std::vector<vec3>& path,float hand) {
    geo::Rng rng(hand>0?832:458);
    std::vector<float> distances{0.f};
    for(size_t i=1;i<path.size();++i) distances.push_back(distances.back()+glm::length(path[i]-path[i-1]));
    auto at=[&](float d) {
        d=glm::clamp(d,0.f,distances.back()-.0001f);
        size_t i=std::upper_bound(distances.begin(),distances.end(),d)-distances.begin();
        return glm::mix(path[i-1],path[i],(d-distances[i-1])/(distances[i]-distances[i-1]));
    };
    const int n=(int)std::round(distances.back()/.331f);
    for(int i=0;i<=n;++i) {
        float u=distances.back()*i/n;
        vec3 p=at(u),t=glm::normalize(at(u+.104f)-at(u-.104f));
        vec3 b=std::abs(t.y)<.85f ? glm::normalize(glm::cross(up,t)) : X;
        if(i%2) b=glm::cross(t,b);
        b+=up*rng.range(-.21f,.21f)+X*rng.range(-.08f,.08f);
        if(i%2==0 && p.z>kZ0+8.5f && p.z<kZ0+13.45f) p.y-=.05f;
        link(m,p,t,b,rng.range(.25f,.67f));
    }
}

float cableX(float s,float side) {return side*(1.72f+.56f*smoothstep(7.35f,14.75f,s));}
void cableHolder(MeshData& m,float side) {
    // Twin vertical shafts, not a single generic roller. Cable comes up the
    // hawse, climbs to the pocket wheel, wraps it and drops to the chain locker.
    const float cx=side*1.61f, station=15.75f;
    Frame f=base(on(station,cx,-.02f));
    auto P=[&](float x,float y,float z){return f.point({x*side,y,z});};
    m.kind=cast;
    geo::box(m,f,{0,.056f,0},{.961f,.085f,1.1f},.51f);
    for(float k:{-1.f,1.f}) {
        for(int j=0;j<6;++j) pin(m,P(k*.89f,.14f,-.99f+j*.39f),up,.044f,.046f);
        beam(m,P(k*.92f,.154f,-1.03f),P(k*.92f,.154f,1.03f),.054f,.038f,.33f);
    }
    geo::lathe(m,f,{{.855f,.13f},{.855f,.19f},{.789f,.21f},{.731f,.275f},{.718f,.315f},
                {.81f,.329f},{.82f,.375f},{.72f,.408f},{.515f,.43f},{.512f,.736f},
                {.775f,.748f},{.816f,.785f},{.81f,.847f},{.704f,.861f},{.693f,.906f},
                {.639f,.92f},{.63f,.945f},{.32f,.945f},{.284f,1.02f},{.245f,1.03f},
                {.245f,1.136f},{.18f,1.18f},{.065f,1.18f}},40,.47f);
    studs(m,f,.556f,.943f,18,.035f,4.f);
    studs(m,f,.192f,1.173f,8,.023f,7.f);
    pin(m,P(0,1.174f,0),up,.092f,.058f,.68f);
    m.kind=steel;
    for(int i=0;i<12;++i) {
        float a=geo::kTwoPi*i/12.f;
        vec3 radial(std::cos(a),0,std::sin(a));
        Frame g=base(f.o+radial*.555f,-a);
        geo::box(m,g,{0,.567f,0},{.091f,.16f,.072f},.66f);
        vec3 u=f.o+up*.96f;
        if(i%2==0) beam(m,u+radial*.24f,u+radial*.50f,.047f,.038f,.48f);
    }
    // Band brake round the barrel, jaws and long mechanical screw.
    std::vector<vec3> arc;
    for(int i=0;i<=24;++i) {
        float a=geo::kTwoPi*(.12f+.76f*i/24.f);
        arc.push_back(P(-.786f*std::cos(a),.872f,.786f*std::sin(a)));
    }
    geo::loft(m,arc,std::vector<vec2>(arc.size(),vec2(.063f,.028f)),up,6,.68f,true,true,3.f);
    for(int k:{-1,1}) {
        vec3 a=P(-.81f,.785f,k*.53f), b=P(-.81f,.795f,.12f*k);
        beam(m,k<0?arc.back():arc.front(),a,.053f,.059f,.49f);
        beam(m,a,b,.073f,.049f,.48f);
        pin(m,a,up,.045f,.108f);
        geo::cylinder(m,a,P(-.81f,.16f,k*.91f),.058f,.081f,8,.49f);
    }
    geo::cylinder(m,P(-.81f,.82f,.46f),P(-.81f,.88f,-1.04f),.039f,.043f,9,.52f);
    handwheel(m,P(-.81f,.887f,-1.07f),glm::normalize(vec3(.11f*side,.24f,-1.f)),.285f,side*.53f);

    std::vector<vec3> path;
    for(auto v:std::vector<vec2>{{7.17f,-.55f},{7.22f,-.156f},{7.37f,.146f},{7.69f,.32f},{8.05f,.307f}})
        path.push_back(on(v.x,cableX(v.x,side),v.y));
    for(int i=0;i<=28;++i) {
        float s=8.33f+i*(15.75f-8.33f)/28.f;
        float x=cableX(s,side);
        float lift=.175f+.367f*smoothstep(12.72f,15.52f,s);
        path.push_back(on(s,x,lift));
    }
    for(int i=1;i<=18;++i) {
        float a=geo::kTwoPi*i/36.f;
        path.push_back(P(.67f*std::cos(a),.57f,.67f*std::sin(a)));
    }
    path.push_back(P(-.67f,.54f,-.28f));
    path.push_back(P(-.635f,.39f,-.56f));
    path.push_back(P(-.632f,.204f,-.63f));
    m.kind=cast;layCable(m,path,side);

    // The links sit in two raised, riveted channels that follow deck camber.
    for(int k:{-1,1}) {
        for(int j=0;j<11;++j) {
            auto point=[&](float t) {
                float s=8.07f+.575f*t;
                float x=cableX(s,side)+.229f*k;
                return on(s,x,.042f+.065f*smoothstep(12.7f,14.9f,s));
            };
            auto a=point(float(j)), b=point(float(j+1));
            beam(m,a,b,.07f,.036f,.33f);
            pin(m,(a+b)*.5f+.062f*up,up,.026f,.027f,.41f);
        }
    }
    // Guillotine stoppers and pivots, one still pinned shut, one lifted.
    for(float s:{9.14f,12.32f}) {
        float x=cableX(s,side);
        auto p=on(s,x);
        for(int k:{-1,1}) {
            Frame g=base(p+.318f*k*X);
            geo::box(m,g,{0,.129f,0},{.096f,.15f,.37f},.59f);
            geo::box(m,g,{0,.34f,0},{.076f,.136f,.14f},.44f);
            geo::cylinder(m,g.o+vec3(-.1f,.392f,0),g.o+vec3(.1f,.392f,0),.095f,.095f,12,.58f);
            for(float t:{-.27f,.27f}) pin(m,g.o+vec3(0,.276f,t),up,.034f,.046f);
        }
        vec3 a=p+vec3(-.32f,.407f,0), b=p+vec3(.32f,.407f,0);
        if(side<0 && s>10.f) b+=vec3(-.19f,.425f,0);
        beam(m,a,b,.046f,.106f,.71f);
        geo::cylinder(m,b,b+vec3(.10f,.14f,.34f),.031f,.025f,7,.34f);
    }
}
void crane(MeshData& m) {
    const vec3 o=on(10.4f,0);
    const Frame f=base(o);
    m.kind=cast;
    geo::lathe(m,f,{{.61f,-.05f},{.61f,.066f},{.50f,.086f},{.435f,.25f},{.414f,.29f},
             {.455f,.31f},{.453f,.40f},{.314f,.43f},{.303f,.71f},{.24f,.74f},{.235f,.82f}},28,.49f);
    studs(m,f,.53f,.069f,14,.038f,78.f);
    for(int i=0;i<6;++i) {
        float a=i*geo::kTwoPi/6;
        vec3 d={std::sin(a),0,std::cos(a)};
        beam(m,o+up*.104f+.505f*d,o+up*.62f+.264f*d,.047f,.037f,.49f);
    }
    // Sheave block carried between two cheek plates, still attached to
    // the bent jib. The driving cable runs on the outside to a hand winch.
    auto tip=o+vec3(-1.55f,4.f,-2.6f);
    auto cross=glm::normalize(vec3(.86f,0,-.51f));
    for(int k:{-1,1}) {
        auto a=tip+cross*(k*.128f);
        beam(m,a+vec3(.246f,-.065f,.412f),a,.125f,.029f,.51f);
        pin(m,a,cross*float(k),.072f,.057f);
    }
    geo::cylinder(m,tip-cross*.12f,tip+cross*.12f,.185f,.185f,16,.41f);
    auto spindle=o+vec3(.04f,1.12f,.36f);
    geo::cylinder(m,spindle-X*.33f,spindle+X*.33f,.131f,.131f,16,.72f);
    for(int k:{-1,1}) {
        pin(m,spindle+X*(k*.19f),float(k)*X,.209f,.046f);
        beam(m,o+vec3(.19f*k,.51f,.10f),spindle+X*(.19f*k),.061f,.044f,.61f);
    }
    handwheel(m,spindle+X*.396f,X,.224f,1.23f);
    geo::tube(m,{spindle+Z*.116f,o+vec3(.0f,2.38f,.15f),o+vec3(-.311f,3.59f,-.53f),
                 o+vec3(-.83f,4.06f,-1.34f),tip+up*.168f},.019f,6,.58f);
    vec3 block=tip-up*1.455f;
    geo::cylinder(m,block-.114f*cross,block+.114f*cross,.142f,.142f,12,.51f);
    for(int i:{-1,1}) {
        vec3 a=tip+cross*(.092f*i);
        geo::cylinder(m,a,block+.092f*i*cross,.015f,.015f,5,.35f);
    }
    geo::tube(m,{block,block+vec3(0,-.24f,0),block+vec3(.067f,-.304f,0),
                 block+vec3(.15f,-.293f,0),block+vec3(.18f,-.192f,0)},
                 {.036f,.042f,.039f,.023f,.006f},8,.54f,true,true);
}
void fairlead(MeshData& m,float s,float side) {
    float half=deckEdgeHalf(s);
    vec3 p=on(s,side*(half-.54f));
    float angle=side*std::atan((deckEdgeHalf(s+.3f)-deckEdgeHalf(s-.3f))/.6f);
    auto f=base(p,angle);
    m.kind=cast;
    geo::box(m,f,{0,.063f,0},{.364f,.094f,.809f},.39f);
    for(int k:{-1,1}) {
        Frame b=f;b.o=f.point({0,0,.396f*k});
        geo::lathe(m,b,{{.264f,.145f},{.27f,.21f},{.20f,.25f},{.173f,.32f},
                        {.17f,.52f},{.24f,.58f},{.24f,.63f},{.088f,.65f}},20,.59f);
        pin(m,b.o+up*.648f,up,.07f,.055f);
        for(float x:{-.29f,.29f}) pin(m,b.o+X*x+up*.156f,up,.039f,.026f);
    }
}
} // namespace

MeshData build() {
    MeshData m;
    for(float side:{-1.f,1.f}) {
        cableHolder(m,side);
        fairlead(m,8.32f,side);
        fairlead(m,14.5f,side);
        fairlead(m,22.85f,side);
    }
    crane(m);
    logger::info("bow: twin wildcats, stud-link cables, stoppers, davit and fairleads (%zu tris)",m.triangles());
    return m;
}
} // namespace bow_gear
