#include "scene/landing.hpp"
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
        const bool snapped=j==3 || j==n-2;
        vec3 fin=snapped?glm::mix(bolt,end,rng.range(.18f,.65f)):end;
        stroke(m,{bolt,glm::mix(bolt,fin,.53f)+front*rng.range(-.043f,.016f),fin},
               j==0?.056f:.023f,kShackle,.66f);
        const auto base=geo::frameFromY(bolt,up,across);
        m.kind=j%3?kBronze:kShackle;
        geo::lathe(m,base,{{.069f,-.019f},{.063f,.046f},{.048f,.071f},{.045f,.136f},
                   {.058f,.167f},{.035f,.202f}},8,.6f);
        if(j>0 && !snapped && j!=n) {
            for(float sign:{-1.f,1.f}) {
                std::vector<vec3> scroll{bolt+.204f*up};
                for(int k=0;k<17;++k) {
                    float a=k*.419f;
                    float w=1.f-.037f*k;
                    float dx=sign*(.115f+.111f*w*std::sin(a-1.21f));
                    float bend=j==4?.031f*k:.013f*std::sin(a);
                    scroll.push_back(bolt+vec3(dx,.58f-.336f*w*std::cos(a),bend*.31f));
                }
                stroke(m,scroll,.014f,j==2 || sign<0?kShackle:kBronze,.63f,5);
                stroke(m,{bolt+.174f*up,scroll[1],scroll[2]},.012f,kShackle,.56f,4);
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
    stroke(m,top,.055f,kTimber,.68f,8);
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
