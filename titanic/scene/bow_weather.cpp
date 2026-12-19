#include "scene/bow_weather.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace bow_weather {
namespace {
using glm::vec2;
using glm::vec3;
using namespace hull::shape;
using geo::Frame;
const vec3 up(0,1,0);
vec3 on(float x,float s,float lift=0) {
    return {x, deckYAt(s,x)+lift, s+kZ0};
}

// Windrows behind heavy fittings, in metres. Sample the actual camber even
// at the edge of a drift. The last ring is buried to avoid a visible skirt.
void drift(MeshData& m,geo::Rng& rng,float x,float s,float rx,float rs,float height) {
    constexpr int n=22, rings=5;
    const float seed=rng.range(0,120), lean=rng.signedUnit()*.23f;
    const float skew=rng.signedUnit()*.18f;
    uint32_t first=uint32_t(m.vertices.size());
    for(int j=0;j<=rings;++j) {
        float t=float(j)/rings;
        for(int i=0;i<(j?n:1);++i) {
            float a=geo::kTwoPi*i/n;
            float r=t*(.86f+.17f*std::sin(3*a+seed)+.11f*std::cos(5*a-seed)+.12f*rng.next());
            float u=std::cos(a)*r, v=std::sin(a)*r;
            float xx=x+rx*(u+skew*v), ss=s+rs*(v+lean*u);
            float crust=geo::fbm2(xx*6.7f+seed,ss*6.7f,3);
            float h=height*(.65f+.68f*crust)*(1.f-smoothstep(.06f,1.f,t))-.014f;
            float edge=deckEdgeHalf(ss);
            xx=std::max(-edge,std::min(edge,xx));
            if(std::abs(xx)>edge-.018f) h=std::min(h,.055f);
            vec3 norm=glm::normalize(vec3(u*height/rx*2.0f+rng.signedUnit()*.08f,1,
                                          v*height/rs*2.0f+rng.signedUnit()*.11f));
            auto vtx=geo::vertex(on(xx,ss,h),norm,{xx,ss},crust);
            vtx.kind=surface_kind::kDrift;
            m.vertices.push_back(vtx);
        }
        if(!j) continue;
        for(int i=0;i<n;++i) {
            uint32_t ring=first+1+(j-1)*n, a=ring+i, b=ring+(i+1)%n;
            if(j==1) m.indices.insert(m.indices.end(),{first,b,a});
            else m.indices.insert(m.indices.end(),{a-n,b-n,a,b-n,b,a});
        }
    }
}

// Bits of planking ending in ragged splinters. Three different longitudinal
// strips stagger the broken end. The middle has sagged against the deck.
void boards(MeshData& m,geo::Rng& rng,float x,float s,int count,float angle,float length) {
    m.kind=surface_kind::kTimber;
    for(int k=0;k<count;++k) {
        float a=angle+.064f*rng.signedUnit();
        float base=x+.151f*(k-.5f*(count-1));
        float start=s+rng.signedUnit()*.37f;
        float len=length*rng.range(.5f,1.09f);
        float rise=rng.range(.010f,.056f);
        float tilt=rng.signedUnit()*.28f;
        float wear=rng.range(.32f,.84f);
        auto p=[&](float u,float t) {
            return on(base+len*t*std::sin(a)+u*std::cos(a),start+len*t*std::cos(a)-u*std::sin(a),
                      .016f+u*tilt+rise*(1.f-t)*(1.f-t));
        };
        for(int j=0;j<3;++j) {
            float u=.044f*(j-1);
            std::vector<vec3> path={p(u,rng.range(-.08f,.042f)),p(u,.36f),p(u,.74f),p(u,rng.range(.85f,1.14f))};
            geo::loft(m,path,{{.021f,.012f},{.022f,.023f},{.022f,.023f},{.019f,.009f}},
                      {std::cos(a),0,-std::sin(a)},6,wear,true,true,5);
        }
        if(k%3==0) {
            m.kind=surface_kind::kShackle;
            auto origin=p(0,.23f);
            geo::cylinder(m,origin,origin+up*.036f,.011f,.009f,6,.54f);
            m.kind=surface_kind::kTimber;
        }
    }
}

// A stranded wire hawser left in bights beside the starboard windlass.
// Offsets follow arc length, so the lay has the same pitch through a bend.
void hawser(MeshData& m) {
    std::vector<vec3> path;
    auto add=[&](float x,float s,float h) { path.push_back(on(x,s,h)); };
    float x0=deckEdgeHalf(11.2f)-.85f;
    for(int i=0;i<=55;++i) {
        float t=i/55.f,a=geo::kTwoPi*(1.98f*t+.14f);
        add(x0+.155f+.235f*std::cos(a),11.59f+.23f*std::sin(a),.39f-.174f*t);
    }
    add(x0+.17f,12.04f,.156f); add(4.24f,12.59f,.075f);
    for(int i=0;i<=138;++i) {
        float t=i/138.f, a=geo::kTwoPi*(2.89f*t-.22f);
        float r=1.08f-.32f*t;
        add(3.87f+.86f*r*std::cos(a)+.035f*std::sin(3*a),13.76f+1.04f*r*std::sin(a),
            .047f+.012f*std::sin(3*a+2.f)+.031f*smoothstep(.68f,.92f,t));
    }
    add(3.18f,13.05f,.104f);add(3.09f,13.51f,.126f);
    add(3.04f,14.37f,.051f);add(3.37f,15.18f,.035f);add(3.7f,15.87f,.049f);
    add(3.64f,16.49f,.042f);add(3.53f,16.72f,.043f);
    std::vector<vec3> resampled;
    for(size_t j=1;j<path.size();++j) {
        int steps=1+int(glm::length(path[j]-path[j-1])/.029f);
        for(int k=0;k<steps;++k) resampled.push_back(glm::mix(path[j-1],path[j],float(k)/steps));
    }
    resampled.push_back(path.back());
    m.kind=surface_kind::kShackle;
    for(int k=0;k<3;++k) {
        float length=0;
        std::vector<vec3> rope;
        for(size_t j=0;j<resampled.size();++j) {
            if(j) length+=glm::length(resampled[j]-resampled[j-1]);
            vec3 fwd=glm::normalize(resampled[std::min(j+1,resampled.size()-1)]-resampled[j?j-1:j]);
            vec3 across=glm::normalize(glm::cross(fwd,up));
            float a=geo::kTwoPi*(k/3.f+length/.25f);
            float r=.019f+.032f*smoothstep(float(resampled.size())-10.f,float(resampled.size()),float(j));
            rope.push_back(resampled[j]+r*(across*std::cos(a)+glm::cross(across,fwd)*std::sin(a)));
        }
        geo::tube(m,rope,.0195f,6,.42f+.09f*k);
    }
}

void capstan(MeshData& m,const vec3& origin,bool small) {
    Frame f;
    f.o=origin;
    float top=small?1.04f:1.09f;
    m.kind=surface_kind::kShackle;
    geo::lathe(m,f,{{.23f,top-.05f},{.23f,top+.005f},{.167f,top+.03f},{.092f,top+.03f},
                    {.086f,top+.067f},{.060f,top+.081f}},32,.46f);
    for(int j=0;j<12;++j) {
        float a=geo::kTwoPi*j/12.f;
        vec3 d(std::cos(a),0,std::sin(a));
        vec3 foot=f.o+d*(small?.417f:.46f);
        geo::cylinder(m,foot,foot+up*.108f,.03f,.029f,6,.61f);
        vec3 h=f.o+d*(small?.29f:.316f);
        geo::cylinder(m,h+up*(top-.04f),h+up*(top+.014f),.024f,.023f,6,.57f);
        if(j%2==1) {
            m.kind=surface_kind::kSteel;
            float factor=small?.91f:1.f;
            geo::loft(m,{f.o+.355f*factor*d+up*.197f,f.o+.272f*factor*d+up*.54f,
                         f.o+.356f*factor*d+up*(top-.223f)},
                      {{.058f,.065f},{.045f,.052f},{.057f,.061f}},d,8,.52f,true,true,3.1f);
            m.kind=surface_kind::kShackle;
        }
    }
}

// Lumps of iron oxide along the exposed rims. Grow in patches rather than
// an even fringe, and start every pendant inside the supporting metal.
void crust(MeshData& m,geo::Rng& rng,vec3 o,float r,float z,int n,float scale) {
    m.kind=surface_kind::kSteel;
    float phase=rng.range(0,6);
    for(int j=0;j<n;++j) {
        float a=geo::kTwoPi*(j+rng.next())/n;
        float l=.46f+.32f*std::cos(3*a+phase)+.28f*std::sin(7*a);
        if(rng.next()>.07f+l*.68f) continue;
        vec3 d(std::cos(a),0,std::sin(a));
        float width=rng.range(.007f,.033f)*scale;
        vec3 p=o+d*r+up*(z-.25f*width);
        geo::blob(m,p,vec3(width*.81f,width,width)*1.18f,.63f,rng.nextU32(),4,6,.68f);
        if(l>.31f && rng.next()<.59f) {
            vec3 tip=p+d*width-up*(width*(1.9f+5.3f*l*rng.next()));
            geo::tube(m,{p,p+.76f*width*d-up*width,glm::mix(p,tip,.7f)+width*.55f*d,tip},
                      {width*.84f,width*.73f,width*.47f,width*.11f},5,.69f,false,true,true);
        }
    }
}
} // namespace

MeshData build() {
    MeshData m;
    geo::Rng rng(121708u);
    for(float side:{1.f,-1.f}) {
        auto machine=on(side*1.61f,15.75f,-.02f);
        crust(m,rng,machine,.811f,.81f,116,1.25f);
        crust(m,rng,machine,.80f,.367f,90,.74f);
        auto outer=on(side*3.35f,20.6f,-.02f);
        capstan(m,outer,false);
        crust(m,rng,outer,.467f,.974f,72,1.21f);
        drift(m,rng,side*1.46f,16.63f,1.47f,.89f,.225f);
        drift(m,rng,side*2.54f,15.4f,.60f,1.70f,.17f);
        drift(m,rng,side*1.7f,14.71f,1.12f,.65f,.139f);
        drift(m,rng,side*.73f,15.2f,.52f,1.62f,.15f);
        drift(m,rng,side*2.88f,20.66f,.88f,1.1f,.245f);
        for(float s:{8.55f,10.54f,12.29f,13.76f}) {
            float x=1.72f+.56f*smoothstep(7.35f,14.75f,s);
            drift(m,rng,side*(x+.303f),s,.487f,.92f,rng.range(.068f,.148f));
            drift(m,rng,side*(x-.24f),s+.27f,.452f,.96f,rng.range(.063f,.113f));
        }
        for(int i=0;i<15;++i) {
            float s=5.25f+1.82f*i+rng.signedUnit()*.32f;
            drift(m,rng,side*(deckEdgeHalf(s)-.68f),s,rng.range(.65f,1.16f),rng.range(.9f,2.04f),rng.range(.14f,.34f));
        }
        for(int i=0;i<6;++i) {
            float x=i*1.09f;
            drift(m,rng,side*x,23.68f+.57f*x,.96f,1.1f,rng.range(.112f,.282f));
        }
    }
    for(auto p:std::array<vec2,6>{{{.40f,12.76f},{-.31f,10.66f},{3.15f,17.16f},
                                   {-3.98f,17.46f},{-.63f,4.5f},{.72f,5.83f}}})
        drift(m,rng,p.x,p.y,.83f,1.31f,.169f);
    auto center=on(0,12.9f,-.02f);
    capstan(m,center,true);
    crust(m,rng,center,.438f,.945f,82,1.2f);
    boards(m,rng,1.12f,10.7f,4,-.06f,2.9f);
    boards(m,rng,-1.13f,8.87f,3,-.09f,2.31f);
    boards(m,rng,-3.34f,10.2f,4,.05f,1.93f);
    boards(m,rng,4.49f,15.84f,3,-.17f,2.85f);
    boards(m,rng,.41f,17.85f,6,.28f,3.09f);
    boards(m,rng,-1.47f,19.76f,5,.16f,2.86f);
    boards(m,rng,3.20f,22.43f,5,.31f,2.73f);
    hawser(m);
    logger::info("bow: cambered silt, splinters, wire rope and oxide crust (%zu tris)",m.triangles());
    return m;
}
} // namespace bow_weather
