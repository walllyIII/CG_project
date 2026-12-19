#include "scene/landing.hpp"
#include "scene/oxide.hpp"
#include "scene/geo.hpp"
#include <cmath>
#include <cstring>

namespace landing {
namespace {
using namespace surface_kind;
using glm::vec3;
using glm::vec2;
using geo::Frame;
const vec3 up(0,1,0),across(1,0,0),front(0,0,1);

void stroke(MeshData& m,const std::vector<vec3>& path,float r,float kind,float age=.56f,int n=6) {
    m.kind=kind;
    geo::tube(m,path,r,n,age);
}
void arc(MeshData& m,const vec3& centre,float a,float end,float r,float tube,float kind,int n=26) {
    std::vector<vec3> path;
    for(int j=0;j<=n;++j) {
        float t=glm::mix(a,end,j/float(n));
        path.push_back(centre+vec3(std::sin(t),std::cos(t),0)*r);
    }
    stroke(m,path,tube,kind,.53f);
}
void plate(MeshData& m,vec3 p,vec3 size,float kind,float age=.55f,float tilt=0) {
    m.kind=kind;
    const auto f=geo::frameFromY(p,{-std::sin(tilt),std::cos(tilt),0},across);
    geo::box(m,f,{},size,age);
}
void shroud(MeshData& m,vec3 p,float length,geo::Rng& rng) {
    m.kind=kRusticle;
    const float r=.011f+length*.046f;
    const auto v=length*up;
    geo::tube(m,{p,p-.26f*v+front*.021f,p-.65f*v+front*.013f,p-v+across*rng.range(-.032f,.023f)},
              {r*1.56f,r*1.03f,r*.61f,.002f},5,.61f,false,true,true);
}

void movement(MeshData& m,vec3 o) {
    // Minute track and radial Roman numerals on the surviving porcelain
    // sectors. Model the missing wedge so the brass behind it is exposed.
    auto at=[&](float angle,float r,float z=0.f){return o+vec3(r*std::sin(angle),r*std::cos(angle),z);};
    geo::Rng rng(31843u);
    m.kind=kShackle;
    geo::cylinder(m,o-.146f*front,o-.027f*front,.528f,.524f,56,.58f);
    for(float r:{.462f,.496f,.537f}) {
        auto p=o+front*(r>.53f?-.055f:.012f);
        arc(m,p,0,geo::kTwoPi,r,r>.47f?.026f:.011f,r>.53f?kShackle:kBronze,60);
    }
    arc(m,o+front*.019f,-1.64f,1.74f,.513f,.009f,kBrass);
    arc(m,o+front*.018f,3.2f,4.19f,.513f,.009f,kBrass,12);

    auto cog=[&](vec3 p,float r,int n) {
        arc(m,p,0,geo::kTwoPi,r,.011f,kBronze,24);
        m.kind=kBrass;
        geo::cylinder(m,p-.023f*front,p+.008f*front,.018f,.019f,8,.63f);
        for(int j=0;j<n;++j) {
            float a=j*geo::kTwoPi/n;
            const vec3 d(std::sin(a),std::cos(a),0);
            plate(m,p+d*(r+.013f),{.006f,.012f,.008f},kBronze,.57f,-a);
            if(j%4==0) stroke(m,{p,p+d*r},.008f,kBronze,.55f,4);
        }
    };
    cog(o+vec3(.312f,-.172f,-.013f),.084f,16);
    cog(o+vec3(.187f,-.304f,-.014f),.061f,12);

    constexpr int n=84;
    float radius[n+1];
    for(int j=0;j<n;++j) {
        float cut=glm::clamp(1.45f-std::abs(float(j)-30.f)*.18f,0.f,1.f);
        radius[j]=.474f-cut*rng.range(.249f,.313f)-(j==56 || j==57?.078f:0.f);
    }
    radius[n]=radius[0];
    for(int j=0;j<n;++j) {
        const float a=geo::kTwoPi*j/n,b=geo::kTwoPi*(j+1)/n;
        auto vertex=[](vec3 v){return geo::vertex(v,front,{v.x,v.y},.743f);};
        m.kind=kEnamel;
        auto r=at(a,radius[j]),s=at(b,radius[j+1]);
        geo::triFacing(m,vertex(o),vertex(r),vertex(s),front);
        if(radius[j]<.47f || radius[j+1]<.47f) {
            const auto d=glm::normalize(r+s-2.f*o);
            m.kind=kSteel;
            auto v=[&](vec3 p){return geo::vertex(p,d,{p.x,p.y},.63f);};
            geo::quadFacing(m,v(r),v(s),v(s-.016f*front),v(r-.016f*front),d);
        }
    }
    for(int j=0;j<60;++j) {
        if((j>=17 && j<=26) || j==40 || j==41)continue;
        float a=j*geo::kTwoPi/60;
        auto arm=at(a,.425f,.004f);
        plate(m,arm,{j%5?.0035f:.007f,j%5?.01f:.018f,.004f},kVoid,.28f,-a);
    }
    const char* names[]={"XII","I","II","III","IV","V","VI","VII","VIII","IX","X","XI"};
    for(int j=0;j<12;++j) {
        if(j==4 || j==5) continue;
        float a=j*geo::kTwoPi/12;
        auto pos=at(a,.345f,.004f);
        vec3 right(std::cos(a),-std::sin(a),0), high(std::sin(a),std::cos(a),0);
        float x=-.023f*float(std::strlen(names[j])-1);
        for(auto p=names[j];*p;++p,x+=.046f) {
            auto point=[&](float u,float v){return pos+right*(x+u)+high*v;};
            if(*p=='I') {
                stroke(m,{point(0,-.053f),point(0,.053f)},.0077f,kVoid,.21f,4);
                for(float h:{-.052f,.052f})
                    stroke(m,{point(-.016f,h),point(.016f,h)},.0039f,kVoid,.21f,4);
            } else {
                float gap=*p=='X'?-.018f:0.f;
                for(float sign:{-1.f,1.f})
                    stroke(m,{point(sign*.018f,.054f),point(sign*gap,-.054f)},
                           sign<0?.008f:.0051f,kVoid,.24f,4);
            }
        }
    }
    // Fine fractures and two tarnished openwork hands fixed in the spindle.
    for(int k:{7,22,37,58,71}) {
        float a=k*geo::kTwoPi/n;
        float r=radius[k];
        stroke(m,{at(a,r,.001f),at(a+.035f,r*.83f,.001f),at(a-.026f,r*.75f,.001f),
                  at(a+.092f,r*.61f,.001f)},.0019f,kShackle,.52f,4);
    }
    for(float a:{1.07f,5.326f}) {
        float r=a<2.f?.41f:.281f,z=a<2.f?.056f:.027f;
        auto hub=at(a,0,z);
        auto tip=at(a,r,z);
        const vec3 side=vec3(std::cos(a),-std::sin(a),0);
        stroke(m,{at(a,-.085f,z),at(a,.53f*r,z)},.013f,kShackle);
        for(float s:{-1.f,1.f})
            stroke(m,{at(a,.48f*r,z),at(a,.62f*r,z)+.031f*s*side,
                      at(a,.70f*r,z)+.029f*s*side,at(a,.78f*r,z),tip},.008f,kVoid);
        stroke(m,{hub,at(a,-.087f,z)},.008f,kBronze);
    }
    m.kind=kBronze;
    geo::cylinder(m,o-.01f*front,o+.083f*front,.043f,.03f,16,.51f);
    m.kind=kBrass;
    geo::cylinder(m,o+.081f*front,o+.096f*front,.021f,.019f,12,.29f);
}
} // namespace

void fascia(MeshData& m,vec3 o) {
    // A broken escutcheon over the forward edge of the well. The backing
    // reaches through the edge of the old steel cove, above the first flight.
    geo::Rng rng(1381u);
    plate(m,o-vec3(0,.01f,.167f),{.593f,.632f,.097f},kTimber,.73f);
    plate(m,o-vec3(0,.557f,.147f),{1.473f,.098f,.112f},kTimber,.62f);
    plate(m,o-vec3(.117f,.647f,.095f),{1.546f,.026f,.093f},kShackle,.68f);
    plate(m,o-vec3(.06f,.577f,.019f),{1.327f,.013f,.021f},kBrass,.71f);
    for(float s:{-1.f,1.f}) {
        auto at=[&](float x,float y,float z){return o+vec3(x*s,y,z);};
        plate(m,at(.743f,-.09f,-.181f),{.153f,.467f,.097f},kTimber,.38f,.09f*s);
        plate(m,at(1.017f,-.277f,-.18f),{.273f,.215f,.073f},kTimber,.7f);
        plate(m,at(.703f,.389f,-.156f),{.287f,.106f,.119f},kTimber,.52f,-s*.46f);
        plate(m,at(1.245f,-.42f,-.13f),{.213f,.191f,.073f},kTimber,.73f);
        for(float x:{.643f,1.366f}) {
            const vec3 p=at(x,-.48f,-.056f);
            const float h=x<1.f?.892f:.26f;
            m.kind=kBronze;
            geo::lathe(m,geo::frameFromY(p,up,across),{{.044f,0},{.067f,.044f},
                        {.041f,.08f},{.033f,h-.09f},{.056f,h-.066f},{.046f,h}},8,.58f);
        }
        for(int k=0;k<2;++k) {
            std::vector<vec3> vine;
            float y=k?.162f:-.308f;
            for(int j=0;j<=26;++j) {
                float a=j*.27f;
                float r=.245f*(1.f-j/31.f);
                vine.push_back(at(.829f+.233f*k+r*std::sin(a),y-.93f*r*std::cos(a),-.029f));
            }
            vine.insert(vine.begin(),at(.651f+.22f*k,y-.154f,-.048f));
            stroke(m,vine,.022f,kBronze,.71f);
            for(int j=3;j<=19;j+=4) {
                if(rng.next()<.24f) continue;
                auto p=vine[j];
                auto u=glm::normalize(vine[j+1]-vine[j-1]);
                auto v=glm::cross(u,front);
                geo::Frame f{p,u,v,glm::cross(u,v)};
                m.kind=kBrass;
                geo::prism(m,f,{{-.041f,0},{.046f,.069f},{.108f,.074f},{.048f,.013f}},.012f,.63f);
            }
        }
        for(int j=0;j<5;++j) {
            auto p=at(.6f+.176f*j,-.629f,.002f);
            m.kind=kBronze;
            geo::cylinder(m,p-.093f*front,p+.016f*front,.016f,.012f,7,.5f);
        }
    }
    for(int j=0;j<9;++j)
        plate(m,o+vec3(-.493f+.113f*j,.517f,-.061f),
              {.036f,rng.range(.073f,.114f),.043f},kTimber,.6f);
    movement(m,o);
    // A split veneer and tracks left by plated ribs. Interrupt the outline
    // where the starboard fillet has fallen away.
    for(float s:{-1.f,1.f}) {
        for(int i=0;i<6;++i) {
            if(s>0 && i>=2 && i<=4) continue;
            auto foot=o+vec3(s*(.76f+i*.097f),-.52f,-.074f);
            float h=.26f+.13f*rng.next();
            stroke(m,{foot,foot+vec3(.046f*s,h,0)},.021f,kTimber,.8f,5);
        }
        stroke(m,{o+vec3(.21f*s,.61f,-.041f),o+vec3(.53f*s,.575f,-.036f),
                  o+vec3(.983f*s,.32f,-.051f)},.022f,kBronze,.74f);
        for(float x:{.53f,.76f,.93f}) {
            vec3 p=o+vec3(x*s,.571f-.6f*(x-.53f),-.035f);
            shroud(m,p,rng.range(.057f,.177f),rng);
        }
    }
    // Conduit ripped away at the screws. The free end hangs in the water.
    stroke(m,{o+vec3(1.34f,-.44f,-.03f),o+vec3(1.48f,-.81f,.05f),
              o+vec3(1.45f,-1.14f,.09f),o+vec3(1.43f,-1.37f,.21f)},.013f,kShackle);
    for(float s:{-1.f,1.f})
        stroke(m,{o+vec3(1.43f,-1.37f,.21f),o+vec3(1.43f+.02f*s,-1.41f,.22f),
                  o+vec3(1.43f+.032f*s,-1.49f+.034f*s,.223f)},.003f,kBronze);
    for(float x:{-1.46f,-1.18f,-.537f,.159f,.483f,1.33f}) {
        float length=rng.range(.087f,.43f);
        for(int j=0;j<5;++j)
            shroud(m,o+vec3(x+.049f*j,-.635f,-.043f),length*rng.range(.28f,1.32f),rng);
    }
}

namespace {
// Turned newel with a square plinth, rebated side panels and the brass
// ferrule left by the lost finial. The tilt follows the top of this run.
void newel(MeshData& m,vec3 foot,vec3 head,bool split) {
    const auto axis=geo::frameFromY(foot,head-foot,across);
    const float h=glm::length(head-foot);
    const float width=split?.093f:.109f;
    auto block=[&](float y,float height,float w,float kind) {
        m.kind=kind;
        geo::box(m,axis,{0,y,0},{w,.5f*height,w},.72f);
    };
    block(.063f,.154f,width*1.12f,kTimber);
    block(.154f,.055f,width*1.21f,kShackle);
    block(.24f,.141f,width*.98f,kTimber);
    m.kind=kTimber;
    geo::lathe(m,axis,{{width,.291f},{width,.326f},{width*.65f,.36f},
           {width*.81f,.411f},{width*.83f,.477f},{width*.62f,.573f},
           {width*.54f,h-.275f},{width*.77f,h-.191f},{width*.81f,h-.163f}},10,.68f);
    block(h-.127f,.119f,width*.84f,kTimber);
    block(h-.085f,.046f,width,kShackle);
    block(h,.145f,width*1.02f,kTimber);
    block(h+.091f,.052f,width*1.2f,kTimber);
    for(float y:{.339f,h-.18f,h+.075f}) {
        m.kind=kBronze;
        geo::cylinder(m,axis.point({0,y,0}),axis.point({0,y+.031f,0}),.093f,.091f,10,.77f);
    }
    for(int j=0;j<8;++j) {
        float a=geo::kTwoPi*.125f*j;
        const vec3 r(std::cos(a),0,std::sin(a));
        if(split && j>2)continue;
        stroke(m,{axis.point(.078f*r+.415f*up),axis.point(.058f*r+.59f*up),
                  axis.point(.057f*r+(h-.27f)*up)},.009f,kTimber,.78f,4);
    }
    m.kind=split?kShackle:kBronze;
    geo::lathe(m,axis,{{.089f,h+.107f},{.094f,h+.129f},{.061f,h+.153f},{.052f,h+.169f}},10,.58f);
    if(!split) {
        m.kind=kTimber;
        geo::lathe(m,axis,{{.047f,h+.14f},{.081f,h+.198f},{.088f,h+.247f},
                         {.069f,h+.286f},{.035f,h+.311f},{.012f,h+.317f}},12,.75f);
    } else {
        m.kind=kShackle;
        geo::cylinder(m,axis.point({0,h+.169f,0}),axis.point({.041f,h+.242f,.025f}),.014f,.011f,6,.73f);
    }
}

// Shallow wrought strips set into a sloping two-tread panel. Interpolate
// the four mounting points so the panel follows the buckled handrail.
void tracery(MeshData& m,vec3 a,vec3 b,vec3 c,vec3 d,int damage) {
    auto point=[&](float u,float v,float lift=0.f) {
        const float loss=damage==2?.18f:(damage==1?-.083f:.012f);
        auto p=glm::mix(glm::mix(a,b,u),glm::mix(c,d,u),v);
        float bow=std::sin(3.14159f*u);
        return p+front*(lift+loss*bow*std::sin(3.14159f*v));
    };
    auto band=[&](const std::vector<vec3>& path,float w,float kind) {
        m.kind=kind;
        std::vector<vec2> half(path.size(),{w,.011f});
        geo::loft(m,path,half,front,6,.69f,true,true,3.1f);
    };
    for(float y:{.08f,.93f}) {
        if(damage==2 && y>.5f)continue;
        band({point(0,y),point(.32f,y),point(.7f,y),point(1,y)},.016f,kShackle);
    }
    geo::Rng rng(2481u+541u*damage);
    oxide::margin(&m,rng,point(0,.08f),point(.5f,.08f),front,.045f,.211f);
    if(damage!=2)
        oxide::margin(&m,rng,point(.52f,.93f),point(.96f,.93f),front,.059f,.239f);
    const float u0=damage==2?.37f:.5f;
    auto center=point(u0,.516f);
    for(float sign:{-1.f,1.f}) {
        float u=sign>0?1.f:0.f;
        for(float dir:{-1.f,1.f}) {
            if(damage==2 && (dir>0 || sign>0))continue;
            if(damage==1 && (dir<0 && sign<0))continue;
            // Opposing S curls, fastened to the perimeter rails.
            std::vector<vec3> curl{point(u,.505f+dir*.097f),
                                  point(.5f+sign*.371f,.51f+dir*.051f)};
            for(int k=0;k<=17;++k) {
                float t=k/17.f;
                float angle=-1.66f-6.68f*t;
                float radius=.219f*(1.f-t*.84f);
                float x=.5f+sign*(.272f+radius*std::cos(angle));
                float y=.508f+dir*(.266f+radius*.87f*std::sin(angle));
                curl.push_back(point(x,y,.015f*std::sin(angle)));
            }
            band(curl,.017f,kShackle);
            m.kind=kBronze;
            geo::cylinder(m,curl.back()-front*.016f,curl.back()+front*.028f,.024f,.019f,7,.79f);
        }
        auto q=point(u,.5f);
        if(damage==2 && sign>0) {
            band({q,q+vec3(-.054f,-.119f,.136f),q+vec3(-.17f,-.34f,.252f)},.014f,kShackle);
            continue;
        }
        band({q,point(.5f+.31f*sign,.5f),center},.017f,kShackle);
        if(damage!=2)
            band({point(.5f,.51f+sign*.428f),point(.5f+sign*.06f,.51f+sign*.33f),
                   point(.5f,.51f+sign*.223f),center},.013f,kRail);
    }
    // A weathered eight-petal rosette and pierced central boss. Missing
    // leaves expose the iron ring and its fasteners on a damaged panel.
    for(int k=0;k<8;++k) {
        if((damage==2 && k!=4 && k!=5) || (damage==1 && k>4))continue;
        const float theta=k*.78539816f;
        auto leaf=[&](float u,float v,float off) {
            float x=u*std::cos(theta)+v*std::sin(theta);
            float y=v*std::cos(theta)-u*std::sin(theta);
            return point(u0+x,.516f+y+(.18f*x),off);
        };
        band({leaf(0,.024f,.021f),leaf(-.033f,.086f,.026f),leaf(-.042f,.132f,.033f),
              leaf(0,.181f,.04f),leaf(.042f,.132f,.031f),leaf(.033f,.086f,.016f),
              leaf(0,.024f,.021f)},.009f,kBronze);
    }
    m.kind=kBronze;
    geo::lathe(m,geo::frameFromY(center,front,across),{{.039f,-.026f},{.041f,.024f},
                  {.064f,.033f},{.057f,.049f},{.035f,.05f},{.014f,.074f}},10,.78f);
}
} // namespace

void rails(MeshData& m,vec3 p,float run,float rise,int steps,unsigned seed) {
    geo::Rng rng(seed);
    const float railOffset=1.8f;
    auto at=[&](float u,float h=0.f){return p+vec3(u*run,h-rise*u,0);};
    auto step=[&](int i,float t,float h=0.f){return p+vec3((i+t)*run,h-rise*(i+1),0);};
    // Only the exposed half of the staircase has retained its brass returns.
    const int n=steps-1;
    std::vector<vec3> top;
    for(int j=0;j<=n;++j) {
        float t=j+.23f;
        vec3 bolt=step(j,.23f)+railOffset*front;
        vec3 end=at(t,.921f)+railOffset*front;
        if(j==n)end+=vec3(.114f,-.271f,.144f);
        if(j==3 || j==6)end+=vec3(-.044f,-.105f,.147f);
        top.push_back(end);
        if(j==0 || j==n-1) {
            newel(m,bolt,end,j!=0);
        } else {
            const bool snapped=(j%2)!=0 && j!=n;
            vec3 fin=snapped?glm::mix(bolt,end,rng.range(.08f,.24f)):end;
            if(snapped)fin+=vec3(-.037f,.014f,.044f);
            stroke(m,{bolt,glm::mix(bolt,fin,.53f)+front*rng.range(-.012f,.009f),fin},
                   snapped?.016f:.024f,kShackle,.66f);
            const auto base=geo::frameFromY(bolt,up,across);
            m.kind=j%3?kBronze:kShackle;
            geo::lathe(m,base,{{.069f,-.019f},{.063f,.046f},{.048f,.071f},
                       {.046f,.115f},{.039f,.132f}},8,.74f);
            if(!snapped) {
                m.kind=kBronze;
                geo::cylinder(m,end-.124f*up,end-.043f*up,.043f,.047f,7,.69f);
            }
        }
        // Brass lip, exposed tacks, an occasional splinter and iron drips.
        const auto a=step(j,.995f,.003f);
        if(j!=n-1 && j!=2) {
            stroke(m,{a-.052f*front,a+.74f*front-up*.008f,a+1.88f*front},.016f,kBronze,.71f);
            for(float dz:{.073f,.514f,1.327f,1.771f}) {
                auto b=a+front*dz;
                m.kind=kBrass;
                geo::cylinder(m,b-.014f*up,b+.012f*up,.018f,.014f,6,.59f);
            }
        }
        if(j%3!=0) {
            float length=rng.range(.062f,.288f);
            for(int k=0;k<5;++k) shroud(m,a+front*(1.712f+k*.038f)-up*.053f,
                                                   length*rng.range(.31f,1.29f),rng);
        }
    }
    // Preserve only a stub on the wall side, well clear of the dial.
    const auto farA=step(0,.19f);
    const auto farB=step(4,.18f);
    const auto endA=farA+up*1.06f, endB=farB+up*.873f+front*.116f;
    newel(m,farA,endA,true);
    stroke(m,{endA,at(2.4f,.903f),endB,endB+vec3(.18f,-.21f,.19f)},.052f,kTimber,.58f,8);
    stroke(m,{farB,endB},.039f,kShackle,.66f);
    for(int j=0;j+2<=n;j+=2) {
        auto a=step(j,.23f)+railOffset*front;
        auto b=step(j+2,.23f)+railOffset*front;
        tracery(m,a+up*.16f,b+up*.16f,top[j]-up*.034f,top[j+2]-up*.034f,
                j==0?1:(j==2?0:(j==4?1:2)));
        if(j>0) {
            // Along the actual lower member. Include the bend so the
            // root of each short drip is visibly attached.
            const auto o=glm::mix(a+up*.16f,b+up*.16f,.32f);
            const auto q=glm::mix(o,glm::mix(top[j],top[j+2],.32f)-up*.034f,.08f);
            const float loss=j==6?.18f:(j==2?.012f:-.083f);
            const auto root=q+front*loss*std::sin(.32f*3.14159f)*std::sin(.08f*3.14159f);
            for(int k=-1;k<=1;++k)
                shroud(m,root+vec3(.021f*k,-.008f*k,0),rng.range(.061f,.154f),rng);
        }
    }
    // Keep a sliver of the veneer turned back under the loose handrail.
    stroke(m,top,.058f,kTimber,.68f,9);
    for(int j:{0,2,3,5,6,8})
        oxide::margin(&m,rng,top[j]-up*.037f,top[j+1]-up*.037f,front,.061f,.149f);
    std::vector<vec3> underside;
    for(size_t k=0;k<top.size();++k) {
        vec3 anchor=top[k]+front*.028f-up*.049f;
        if(k==6)anchor+=vec3(-.064f,-.21f,.078f);
        underside.push_back(anchor);
    }
    stroke(m,underside,.019f,kShackle,.82f,5);
    auto a=top.back();
    stroke(m,{a,a+vec3(run*.51f,-.18f,.09f),a+vec3(run*.78f,-.463f,.15f)},.032f,kShackle);
    // Steel straps tie the hanging fragment to both stringers.
    for(float z:{.119f,1.683f}) {
        vec3 b=at(float(steps),-.095f)+front*z;
        stroke(m,{b,b+vec3(.413f,-.402f,0),b+vec3(.914f,-.947f,.016f),
                  b+vec3(1.42f,-1.437f,.029f),b+vec3(1.81f,-1.873f,.034f)},.038f,kShackle,.7f);
    }
}

void pendant(MeshData& m,vec3 hook,float length) {
    // Clouded prisms and the small surviving sockets. The hook tilts
    // with the chandelier, while each loose glass drop hangs vertically.
    auto start=hook-up*length;
    stroke(m,{hook,start},.005f,kShackle,.61f,5);
    geo::chainLink(m,start-.015f*up,up,across,.039f,.026f,.004f,.57f);
    m.kind=kEnamel;
    geo::lathe(m,geo::frameFromY(start-.166f*up,up,across),
              {{.001f,0},{.025f,.052f},{.018f,.11f},{.008f,.123f},{.013f,.138f}},6,.936f);
}

} // namespace landing
