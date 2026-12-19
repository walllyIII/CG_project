#include "scene/wireless.hpp"
#include "scene/wreck_detail.hpp"
#include <algorithm>
#include <cmath>

namespace wireless {
namespace {
using namespace surface_kind;
using glm::vec3;
using geo::Frame;
using geo::Rng;
const vec3 up(0,1,0),front(0,0,-1),across(1,0,0);

void plate(MeshData& m,vec3 p,vec3 half,float kind,float wear=.56f,float yaw=0.f) {
    m.kind=kind;
    const auto frame=geo::frameFromY(p,up,{std::cos(yaw),0,std::sin(yaw)});
    geo::box(m,frame,{},half,wear);
}
void pin(MeshData& m,vec3 p,vec3 dir,float r,float kind,float wear=.57f,int sides=9) {
    m.kind=kind;
    geo::cylinder(m,p,p+dir,r,.96f*r,sides,wear);
}
void ring(MeshData& m,vec3 p,float radius,float wire,float kind,float wear=.57f,int n=40) {
    Frame f; f.o=p;
    m.kind=kind;
    geo::ring(m,f,radius,radius,wire,n,6,wear);
}
void cord(MeshData& m,std::vector<vec3> path,float r,float kind,float wear=.47f,int n=7) {
    m.kind=kind;
    geo::tube(m,path,r,n,wear);
}

// Cracked enamel scales, curved zero stops and thumb screws, with
// exposed dark backing on the dial whose porcelain has fallen away.
void instrument(MeshData& m,vec3 face,int id,Rng& rng) {
    const auto at=[&](float x,float y,float depth) {return face+vec3(x,y,-depth);};
    const auto point=[&](float angle,float r,float depth) {
        return at(r*std::cos(angle),r*std::sin(angle),depth);
    };
    ring(m,at(0,0,.017f),.109f,.0047f,kShackle,.67f);
    ring(m,at(0,0,.026f),.086f,.0026f,kBrass,.58f);
    const vec3 centre=at(0,0,.024f);
    if(id!=1) {
        constexpr int steps=42;
        for(int j=0;j<steps;++j) {
            const float a=geo::kTwoPi*j/steps,b=geo::kTwoPi*(j+1)/steps;
            const float r=(id==2 && j>=6 && j<13)?.055f+rng.range(.0f,.021f):.085f;
            const float t=(id==2 && j>=5 && j<12)?.062f+rng.range(.0f,.023f):.085f;
            m.kind=kEnamel;
            auto v=[&](vec3 p){return geo::vertex(p,front,{p.x,p.y},.862f);};
            geo::triFacing(m,v(centre),v(point(a,r,.024f)),v(point(b,t,.024f)),front);
        }
        for(int k=0;k<3;++k) {
            float a=(id==0?3.62f:1.57f)+.6f*k;
            auto root=point(a,.076f,.02445f);
            cord(m,{root,point(a+.06f,.052f,.02445f),point(a-.1f,.036f,.02445f),
                    point(a+.15f,.028f,.02445f)},.00088f,kShackle,.61f,4);
        }
    }
    for(int k=0;k<3;++k)pin(m,point(3.49f+.98f*k,.056f,.024f),front*.0033f,.0031f,kBronze);
    // A protected curved scale just inside the raised ticks.
    std::vector<vec3> stops;
    for(int k=0;k<=24;++k)stops.push_back(point(.36f+2.43f*k/24.f,.059f,.025f));
    cord(m,stops,.0012f,id==1?kBrass:kShackle,.58f,4);
    plate(m,at(0,-.036f,.026f),{.022f,.0042f,.001f},id==1?kEnamel:kShackle,.82f);
    vec3 knob=at(0,-.173f,.029f);
    ring(m,knob,.055f,.004f,kBronze,.56f,23);
    for(int j=0;j<9;++j) {
        const float a=.23f+.32f*j;
        auto u=vec3(std::cos(a),std::sin(a),0);
        cord(m,{knob+u*.058f,knob+u*(j%2?.062f:.069f)},.0018f,kEnamel,.85f,4);
    }
    vec3 mark=glm::normalize(vec3(id==2?-.35f:id==1?.83f:.33f,1,0));
    cord(m,{knob+.04f*front+.014f*mark,knob+.04f*front+.033f*mark},.0031f,kEnamel,.72f);
    for(float s:{-1.f,1.f}) {
        vec3 p=at(s*.113f,-.098f,.004f);
        pin(m,p,front*.014f,.009f,kBronze);
        cord(m,{p+front*.014f-across*.006f,p+front*.014f+across*.006f},.0014f,kShackle,.62f,4);
    }
}

// Coil isn't duplicated here. The empty jaw and the loose insulating sleeves
// should remain on the desk when the explorer removes the winding assembly.
void contactSet(MeshData& m,vec3 p) {
    for(float s:{-1.f,1.f}) {
        auto f=geo::frameFromY(p+across*(s*.044f),up,across);
        m.kind=kEnamel;
        geo::lathe(m,f,{{.026f,0},{.029f,.009f},{.018f,.019f},{.013f,.046f},
                        {.028f,.048f},{.027f,.057f},{.013f,.061f},{.015f,.073f}},12,.79f);
        pin(m,f.o+up*.069f,up*.029f,.009f,kBrass,.46f);
        pin(m,f.o+up*.084f,front*.033f,.006f,kBronze);
    }
}

void ledger(MeshData& m,vec3 p,float yaw,Rng& rng) {
    const vec3 x{std::cos(yaw),0,std::sin(yaw)},z=glm::cross(x,up);
    auto q=[&](float a,float b,float c){return p+a*x+b*up+c*z;};
    plate(m,p+up*.003f,{.185f,.008f,.119f},kTimber,.68f,yaw);
    for(int k=0;k<4;++k) {
        plate(m,q(rng.signedUnit()*.005f,.013f+.0063f*k,0),{.18f,.0034f,.114f},
              kLinen,.76f,yaw+rng.signedUnit()*.03f);
    }
    for(float s:{-1.f,1.f}) {
        auto a=q(-.011f,.023f,-.11f),b=q(-.009f,.018f,.11f);
        for(int j=1;j<=9;++j) {
            float t=j/9.f, bend=.025f*std::sin(geo::kTwoPi*.67f*t);
            auto c=q(.18f*t*s,.047f+bend+.018f*t,.11f);
            auto d=q(.18f*t*s,.046f+bend+.023f*t,-.11f);
            m.kind=kLinen;
            wreck_detail::skin(m,a,b,c,d,up,.69f);
            a=d;b=c;
        }
    }
    cord(m,{q(0,.036f,-.12f),q(0,.031f,0),q(.001f,.038f,.118f)},.005f,kShackle);
    for(int i=0;i<13;++i) {
        float u=rng.range(-.085f,.085f);
        auto v=[&](float t) {
            return q(.18f*t,.047f+.025f*std::sin(geo::kTwoPi*.67f*t)+.021f*t,u);
        };
        cord(m,{v(.34f),v(.45f),v(.56f),v(.67f),v(.81f)},.0014f,kShackle,.74f,4);
    }
}

void morse(MeshData& m,vec3 p) {
    plate(m,p+up*.016f,{.109f,.017f,.158f},kTimber,.54f);
    plate(m,p+up*.035f,{.089f,.004f,.136f},kBronze,.66f);
    for(float s:{-1.f,1.f}) {
        auto b=p+.051f*s*across+.03f*up;
        pin(m,b,up*.093f,.015f,kBronze);
        pin(m,b-.084f*front,up*.041f,.011f,kBrass);
        pin(m,b+.099f*front,up*.024f,.009f,kBrass);
        pin(m,b+up*.071f,s*.02f*across,.015f,kBrass);
    }
    auto hub=p+.101f*up;
    pin(m,hub-.062f*across,.124f*across,.011f,kShackle);
    auto tip=hub+.129f*front-up*.017f;
    cord(m,{hub-.113f*front+.015f*up,hub,tip},.012f,kBronze);
    pin(m,tip,up*.035f,.012f,kBrass);
    pin(m,tip+up*.026f,up*.022f,.038f,kShackle,.57f,18);
    pin(m,tip+up*.048f,up*.006f,.019f,kBronze);
    vec3 screw=hub-.087f*front;
    pin(m,screw-.061f*up,.108f*up,.008f,kBrass);
    pin(m,screw+.041f*up,.012f*up,.021f,kBronze,.48f,12);
}

// Lose the crisp model-shop edge on the desk. Broken veneer, scattered
// oxide fragments and peaked silt drifts collect under the equipment.
void debris(MeshData& m,int seed,float top,float x0,float x1,float z0) {
    Rng rng(seed);
    for(int k=0;k<16;++k) {
        const float x=glm::mix(x0,x1,rng.next());
        if(x<0 && x> -2.16f)continue; // service code stays readable
        float extent=rng.range(.028f,.131f);
        vec3 origin{x,top-.0035f,z0+rng.range(.027f,.145f)};
        m.kind=kDrift;
        geo::blob(m,origin,{extent,.012f+extent*.051f,extent*.55f},.41f,rng.nextU32(),3,7,.78f);
        for(int i=0;i<6;++i) {
            float r=rng.range(.004f,.017f);
            vec3 d{rng.signedUnit()*.16f,r*.19f,rng.signedUnit()*.033f};
            d.z=std::max(d.z,z0-origin.z+.016f);
            if(origin.x+d.x<x0 || origin.x+d.x>x1)continue;
            m.kind=i%4?kAnchor:kBronze;
            geo::blob(m,origin+d,{r,.74f*r,1.3f*r},.41f,rng.nextU32(),3,5,.82f);
        }
        if(k%3) {
            m.kind=kTimber;
            vec3 edge{x,top-rng.range(.01f,.058f),z0-.001f};
            wreck_detail::skin(m,edge,edge+vec3(.069f,-.005f,0),
                edge+vec3(.121f,-.027f,-.011f),edge+vec3(.081f,-.041f,-.023f),front,.68f);
        }
    }
}
void phones(MeshData& m,vec3 post) {
    // A spring-steel headset caught by one side on a bent peg.
    pin(m,post,.099f*front,.017f,kBronze);
    const vec3 mid=post+front*.067f-up*.183f;
    for(int j:{-1,1}) {
        std::vector<vec3> band;
        for(int k=0;k<=23;++k) {
            float a=glm::mix(-.08f,3.29f,k/23.f);
            band.push_back(mid+vec3(.141f*std::cos(a),.174f*std::sin(a),.017f*j+.035f*std::cos(a)));
        }
        cord(m,band,.0064f,kShackle,.62f);
    }
    cord(m,{mid+vec3(-.088f,.135f,-.021f),mid+vec3(-.043f,.163f,-.018f),
            mid+vec3(.024f,.166f,.005f),mid+vec3(.086f,.135f,.011f)},.017f,kTimber);
    for(float s:{-1.f,1.f}) {
        auto p=mid+vec3(.143f*s,-.065f,.033f*s);
        auto n=glm::normalize(vec3(.82f*s,-.17f,-.82f));
        pin(m,p,.082f*up,.007f,kBronze);
        pin(m,p-.035f*n,.069f*n,.072f,kShackle,.56f,22);
        pin(m,p+.032f*n,.012f*n,.058f,kBronze,.52f,22);
        pin(m,p+.044f*n,.006f*n,.045f,kAnchor,.6f,19);
        auto f=geo::frameFromY(p,n,up);
        for(int j=0;j<7;++j) {
            float a=geo::kTwoPi*j/7;
            pin(m,f.point({.024f*std::sin(a),.050f,.024f*std::cos(a)}),n*.0018f,.003f,kVoid,.24f,6);
        }
        cord(m,{p-.061f*up,p+vec3(.024f*s,-.141f,-.011f),mid+vec3(.134f,-.319f,.012f*s),
                mid+vec3(.316f,-.374f,.032f*s),post+vec3(.417f,-.23f,.025f)},.005f,kRail);
    }
}
} // namespace

void transmitter(MeshData& m,float top) {
    Rng rng(1733791u);
    for(int i=0;i<3;++i)instrument(m,{.437f+.363f*i,top+.302f,134.069f},i,rng);
    for(float h:{.088f,.453f}) {
        plate(m,{.81f,top+h,134.066f},{.568f,.0032f,.017f},kBronze);
        for(int j=0;j<13;++j) {
            if(j==2 || j==8)continue;
            pin(m,{.275f+j*.089f,top+h,134.048f},front*.007f,.0049f,kBrass,.59f,6);
        }
    }
    for(float x:{.624f,.982f}) {
        plate(m,{x,top+.263f,134.061f},{.005f,.177f,.011f},kShackle);
        pin(m,{x,top+.184f,134.049f},front*.021f,.012f,kBronze);
        pin(m,{x,top+.184f,134.028f},front*.022f,.006f,kBrass);
    }
    // Porcelain output posts, plug terminals and an earthy braid routed
    // to a wall casing. No lead is fixed to the removable coil.
    contactSet(m,{1.55f,top,134.65f});
    for(int i=0;i<3;++i) {
        float x=1.473f+.058f*i;
        pin(m,{x,top+.058f,134.61f},up*.066f,.013f,kBronze);
        cord(m,{{x,top+.122f,134.61f},{x+.02f,top+.21f,134.71f},{x+.06f,top+.262f,134.96f},
                {x+.19f,top+.57f,134.993f},{2.21f+.065f*i,top+.614f,134.986f}},.009f,kRail);
    }
    plate(m,{2.30f,top+.61f,134.979f},{.218f,.092f,.054f},kShackle);
    for(int i=0;i<5;++i) {
        vec3 p{2.151f+.073f*i,top+.621f,134.923f};
        pin(m,p,front*.033f,.024f,kEnamel,.69f);
        pin(m,p+.032f*front,.015f*front,.011f,kBronze);
    }
    for(int i=0;i<3;++i) {
        float x=2.49f+i*.021f;
        cord(m,{{x,top+.568f,134.97f},{x+.33f,top+.47f+.08f*i,134.992f},
              {3.06f,top+.51f+.06f*i,134.952f},{3.48f,top+.68f+.021f*i,134.976f},
              {3.96f,top+.68f+.021f*i,134.98f}},.009f,kShackle);
    }
    plate(m,{3.97f,top+.67f,134.944f},{.067f,.092f,.081f},kSteel);
    morse(m,{1.71f,top+.002f,134.223f});
    ledger(m,{2.934f,top+.003f,134.264f},-.22f,rng);
    plate(m,{2.991f,top+.128f,134.657f},{.21f,.128f,.108f},kTimber,.89f);
    for(int i=0;i<7;++i)pin(m,{2.83f+.047f*i,top+.16f,134.547f},front*.035f,.015f,kBrass,.67f);
    plate(m,{2.989f,top+.08f,134.537f},{.155f,.027f,.011f},kShackle);
    for(int k=0;k<4;++k) {
        float s=1.536f+.0087f*k;
        vec3 p{s,top-.522f,134.3f+.009f*k};
        plate(m,p+up*(.017f+.031f*k),{.262f,.016f,.142f},kLinen,.71f,rng.signedUnit()*.22f);
    }
    for(float x:{.207f,3.17f}) {
        plate(m,{x,top-.31f,134.053f},{.056f,.238f,.024f},kTimber);
        for(float y:{.108f,.47f})pin(m,{x,top-y,134.029f},front*.013f,.017f,kBronze);
    }
    for(int j=0;j<6;++j) {
        const auto o=vec3(2.37f+.112f*j,top-.516f,134.24f);
        const auto f=geo::frameFromY(o,up,across);
        m.kind=kEnamel;
        geo::lathe(m,f,{{.046f,0},{.046f,.147f},{.03f,.158f},{.029f,.173f}},11,.64f);
        pin(m,o+up*.169f,up*.035f,.021f,kBronze);
        pin(m,o+up*.204f,up*.016f,.013f,kShackle);
    }
    plate(m,{2.65f,top-.397f,134.14f},{.373f,.015f,.018f},kShackle);
    for(float x:{2.301f,2.993f})plate(m,{x,top-.462f,134.14f},{.015f,.077f,.018f},kBronze);
    for(float h:{.012f,.052f})plate(m,{1.664f,top-h,133.978f},{1.602f,.0032f,.003f},kBronze,.68f);
    debris(m,51212,top,.105f,3.23f,133.987f);
    // Strands caught on the underside of the overhead beam.
    auto from=vec3(.21f,23.07f,133.43f);
    for(int i=0;i<5;++i) {
        float span=.17f+i*.34f;
        vec3 anchor=from+span*across+.093f*i*front;
        pin(m,anchor+.06f*up,-.102f*up,.019f,kShackle);
        cord(m,{anchor,anchor+vec3(.16f,-.055f,.064f),anchor+vec3(.29f,-.089f,.31f),
                anchor+vec3(.45f,-.122f,.46f),anchor+vec3(.67f,-.15f,.77f),
                vec3(1.78f+.12f*i,22.896f,135.01f)},.0092f,kRail);
        wreck_detail::whiskers(m,rng,anchor,.25f,3);
    }
}

void recorder(MeshData& m,float top) {
    Rng rng(7599213u);
    // Keep the code and its camera ray unobstructed at the near edge.
    plate(m,{-2.72f,top+.019f,134.34f},{.465f,.027f,.245f},kTimber);
    m.kind=kBronze;
    const vec3 reel{-2.55f,top+.30f,134.45f};
    for(float z:{-.176f,.178f}) {
        auto p=reel+vec3(0,0,z);
        ring(m,p,.154f,.014f,kBronze);
        ring(m,p,.039f,.009f,kBrass);
        pin(m,p+front*.027f,-front*.055f,.026f,kShackle);
        wreck_detail::bar(m,p-.019f*front,p-.298f*up-.172f*across,.036f,.03f,.46f,front);
        for(int k=0;k<8;++k) {
            float a=geo::kTwoPi*k/8.f;
            pin(m,p+vec3(.14f*std::cos(a),.14f*std::sin(a),-.002f),front*.012f,.011f,kBrass,.55f,6);
        }
    }
    for(int j=0;j<3;++j) {
        auto p=vec3(-3.086f+.136f*j,top+.135f,134.034f);
        pin(m,p,-front*.034f,.06f,kBronze,.51f,18);
        pin(m,p+front*.022f,-front*.033f,.041f,kShackle);
        pin(m,p+front*.031f,-front*.021f,.015f,kBrass);
    }
    plate(m,{-2.931f,top+.269f,134.196f},{.224f,.012f,.194f},kBronze);
    for(int j=0;j<4;++j)
        pin(m,{-3.10f+.104f*j,top+.266f,134.133f},up*.087f,.026f,kAnchor,.61f);
    ledger(m,{-2.594f,top+.009f,133.792f},-.12f,rng);
    morse(m,{-1.571f,top+.002f,134.31f});
    vec3 mounted{-.438f,top+.628f,134.971f};
    plate(m,mounted,{.521f,.146f,.09f},kTimber,.41f);
    phones(m,mounted+front*.09f);
    for(float s:{-1.f,1.f}) {
        vec3 t{-.81f,top+.743f,134.87f};
        cord(m,{t,t+vec3(-.31f,-.084f,.014f),t+vec3(-.643f,-.174f,.014f),
                t+vec3(-1.39f,-.29f,.04f),reel+vec3(.09f,.154f,.16f*s)},.009f,kShackle);
    }
    for(int j=0;j<5;++j) {
        float x=-.297f+.069f*j;
        pin(m,{x,top+.68f,134.889f},front*.043f,.024f,kBrass);
    }
    debris(m,175,top,-3.48f,-1.11f,133.554f);
}
} // namespace wireless
