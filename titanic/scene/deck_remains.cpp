#include "scene/deck_remains.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/hull.hpp"
#include "scene/deckhouse_layout.hpp"
#include "scene/rift.hpp"
#include <algorithm>
#include <cmath>
#include <array>

namespace deck_remains {
namespace {
using namespace hull::shape;
using namespace surface_kind;
using namespace wreck_detail;
const vec3 up{0,1,0};
const vec3 aft{0,0,1};

float deck(float x,float z) {
    float t=x/boatDeckHalf(z-kZ0);
    return kBoatDeckY + kDeckCamber*(1.f-t*t);
}

// Only the lower casing survives. Two different arcs are gone and the
// edges that remain have buckled into folds, with hoops still attached.
float lip(int id,float a) {
    const float lobe=std::cos(a-(id==0?3.77f:5.36f));
    const float missing=geo::smooth01(-.57f,-.24f,lobe);
    return .10f+missing*std::max(.07f,.88f+1.21f*lobe+.23f*std::sin(5.f*a)
        +.25f*std::cos(9.f*a+id)+.16f*std::cos(19.f*a)+.11f*std::sin(33.f*a));
}
vec3 cuff(int id,float a,float h,float radial=0.f) {
    const float r=radial+h*(.12f*std::cos(6*a+id)+.041f*std::sin(17*a));
    float x=(kFunnelHalfX+.14f+r)*std::cos(a);
    float z=kZ0+kFunnelS[id]+(kFunnelHalfZ+.13f+r)*std::sin(a);
    return {x+.13f*h,deck(x,z)+h,z+.072f*h*h};
}
void casing(MeshData& m,int id,geo::Rng& rng) {
    constexpr int n=68;
    for(int j=0;j<n;++j) {
        float a=geo::kTwoPi*j/n,b=geo::kTwoPi*(j+1)/n;
        float h=lip(id,a),k=lip(id,b);
        if(h<.18f && k<.18f)continue;
        const vec3 out{std::cos(a),0,std::sin(a)};
        m.kind=kPromenade;
        for(int r=0;r<3;++r) {
            float l=r/3.f,u=(r+1)/3.f;
            auto p=[&](float t,float f,float side) {
                return cuff(id,t,-.06f+f*(lip(id,t)+.06f),side);
            };
            float wear=rng.range(.54f,.84f);
            skin(m,p(a,l,0),p(a,u,0),p(b,u,0),p(b,l,0),out,wear);
            m.kind=kShackle;
            skin(m,p(a,l,-.076f),p(a,u,-.076f),p(b,u,-.076f),p(b,l,-.076f),-out,wear*.68f);
            m.kind=kPromenade;
        }
        m.kind=kSteel;
        auto p=cuff(id,a,h),q=cuff(id,b,k);
        bar(m,p,q,.116f,.047f,.73f,out);
        if(j%5==2 && h>.52f) {
            bar(m,cuff(id,a,.03f,.03f),p+out*.04f,.10f,.14f,.82f,out);
            if(j%3==0)bar(m,p,p+out*.42f+up*.28f,.073f,.088f,.76f,out);
        }
        m.kind=kAnchor;
        for(float band:{.28f,1.06f}) {
            if(std::min(h,k)<band+.03f)continue;
            vec3 l=cuff(id,a,band,.06f),r=cuff(id,b,band,.06f);
            bar(m,l,r,.16f,.108f,.61f,up);
            auto mid=.5f*(l+r);
            geo::cylinder(m,mid+out*.036f,mid+out*.092f,.048f,.039f,6,.67f);
        }
        if(j%3==0 && h>.94f)whiskers(m,rng,p+out*.054f,.63f,4);
    }
}

struct Vent {vec3 foot; float size,angle;};
const Vent vents[]={
    {{-6.27f,21.08f,119.84f},1.16f,-1.87f},
    {{ 5.65f,21.08f,101.85f},.84f,-.84f},
    {{-7.83f,21.04f,89.03f},.71f,3.32f}
};

struct Trunk {
    float x,z,width,length,height,collapse,lean;
};
// Offset and unequal so the stairwell, boiler-room access and
// Marconi opening are always usable from the surface.
constexpr Trunk trunks[]={
    { 6.98f,82.28f,3.48f,11.8f,3.18f,.78f, .54f},
    {-6.36f,76.51f,3.35f, 7.4f,2.00f,.58f,-.35f},
    {-5.54f,105.7f,6.08f,12.2f,3.61f,.88f, .57f},
    { 6.51f,115.9f,3.28f,14.5f,3.43f,.76f, .61f},
};
float ceiling(Trunk r,float u,float t) {
    float crush=geo::smooth01(.21f,.94f,t);
    return r.height*(1.f-r.collapse*crush)
        +.13f*std::sin(8.5f*t+2.2f*u)+.20f*std::cos(4.3f*t)
        -.28f*u-.31f*geo::smooth01(.75f,1.f,u);
}
vec3 node(Trunk r,float u,float v,float t) {
    float x=r.x+(u-.5f)*r.width;
    float z=r.z+(t-.5f)*r.length;
    float rise=std::max(.15f,ceiling(r,u,t));
    float bend=r.lean*v*(.57f+.67f*std::sin(t*4.2f)+.25f*std::cos(u*8.f+t));
    return {x+bend,deck(x,z)-.08f+v*rise,z+.36f*v+.23f*std::sin(u*7.f)*v};
}

void trunk(MeshData& m,Trunk r,geo::Rng& rng) {
    const int bays=int(std::round(r.length/1.86f));
    auto pt=[&](float u,float v,float t){return node(r,u,v,t);};
    for(int i=0;i<=bays;++i) {
        float t=float(i)/bays,s=float(i+1)/bays;
        vec3 a=pt(0,1,t),b=pt(.52f,1,t),c=pt(1,1,t);
        m.kind=kSteel;
        bar(m,a,b,.145f,.18f,.82f);
        bar(m,b,c,.145f,.18f,.82f);
        bar(m,a-up*.11f,b-up*.11f,.24f,.056f,.54f);
        bar(m,b-up*.11f,c-up*.11f,.24f,.056f,.54f);
        for(float u:{0.f,1.f}) {
            vec3 out{u==0.f?-1.f:1.f,0,0};
            vec3 base=pt(u,0,t),head=pt(u,1,t);
            m.kind=kAnchor;
            if(i==bays-1 && u>0.f) {
                vec3 mid=pt(u,.62f,t)+out*.49f;
                bar(m,base,mid,.16f,.12f,.52f);
                bar(m,mid,head,.16f,.12f,.66f);
            } else {
                bar(m,base,head,.17f,.15f,.53f);
                bar(m,base+out*.083f,head+out*.083f,.29f,.04f,.72f);
            }
            if(i==bays)continue;
            bar(m,head,pt(u,1,s),.17f,.20f,.64f,up);
            bar(m,pt(u,.10f,t),pt(u,.10f,s),.14f,.16f,.55f,up);
            if(i==0 || i==bays-2)bar(m,pt(u,.1f,t),pt(u,.96f,s),.09f,.10f,.47f,out);
            auto stripe=[&](float lo,float hi,float bump) {
                auto at=[&](float v,float a){return pt(u,v,a)+bump*out;};
                skin(m,at(lo,t),at(hi,t),at(hi,s),at(lo,s),out,rng.range(.44f,.86f));
            };
            m.kind=kPromenade;
            stripe(0,.24f,0);
            stripe(.82f,1.f,-.01f);
            if(i==0 || (i==2 && u==0.f))stripe(.24f,.82f,0);
            else if(i+1<bays && i%3!=2) {
                // Blades tip forward of the frame; missing blades show through.
                m.kind=kShackle;
                for(int j=0;j<7;++j) {
                    float l=.23f+.084f*j;
                    if(rng.next()<.23f)continue;
                    auto slat=[&](float v,float a,float d){return pt(u,v,a)+out*d;};
                    skin(m,slat(l,t,.13f),slat(l+.076f,t,-.09f),slat(l+.076f,s,-.09f),
                         slat(l,s,.13f),glm::normalize(out+up),.54f);
                    bar(m,slat(l,t,.13f),slat(l,s,.13f),.038f,.047f,.76f,up);
                }
            }
            if(i%2==0)whiskers(m,rng,pt(u,.92f,t+.47f/bays)+out*.11f,.85f,7);
        }
        if(i==bays)break;
        // A slumping ridge, missing roof sheets and turned-out knuckles.
        for(int j=0;j<5;++j) {
            if(i>0 && ((j==4 && i%2) || rng.next()<.17f+.29f*t))continue;
            const float l=j*.2f,h=l+.2f;
            auto A=pt(l,1,t)+up*.08f,B=pt(h,1,t)+up*.08f;
            auto C=pt(h,1,s)+up*.08f,D=pt(l,1,s)+up*.08f;
            if((i+j)%5==3)C+=vec3(.18f,.41f,-.28f);
            m.kind=kPromenade;
            skin(m,A,B,C,D,up,rng.range(.38f,.85f));
            m.kind=kSteel;
            bar(m,B,C,.046f,.088f,.74f,up);
        }
    }
    // The uncrushed end plate shields the intake. Split it to follow the roof.
    m.kind=kPromenade;
    for(int j=0;j<6;++j) {
        float a=j/6.f,b=(j+1)/6.f;
        if(j==1 || j==2 || j==4) {
            float cut=j==4?.74f:.22f;
            skin(m,pt(a,0,0),pt(a,cut+.12f,0)-aft*.17f,pt(b,cut,0)-aft*.21f,pt(b,0,0),-aft,.68f);
            if(j!=4) {
                skin(m,pt(a,.72f,0),pt(a,1,0),pt(b,1,0),pt(b,.76f,0),-aft,.64f);
                whiskers(m,rng,pt(b,.75f,0)-aft*.04f,.68f,5);
            }
        } else skin(m,pt(a,0,0),pt(a,1,0),pt(b,1,0),pt(b,0,0),-aft,.56f+.03f*j);
        if(j>0)bar(m,pt(a,0,0),pt(a,1,0),.09f,.06f,.8f);
    }
}

// Two crumpled runs curve down into their foundation. Offset sleeve
// rings and bolts retain a readable sense of scale at close range.
void pipe(MeshData& m,float x,float z,float len,float r,geo::Rng& rng) {
    auto p=[&](float u,float y,float t){
        return vec3(x+u,deck(x+u,z+len*t)+y,z+len*t);
    };
    float s=x<0.f?-1.f:1.f;
    std::vector<vec3> pts={p(0,-.22f,0),p(0,.74f,0),p(0,1.03f,.022f),p(0,1.14f,.063f),
        p(.09f*s,1.14f,.33f),p(s*.31f,.43f,.46f),p(s*.52f,.19f,.65f),
        p(s*.35f,.32f,.93f),p(s*-.34f,1.08f,.97f),p(-.66f*s,1.15f,1.f)};
    m.kind=kSteel;
    geo::tube(m,pts,r,11,.78f,false);
    for(int j:{1,4,6,9}) {
        vec3 n=glm::normalize(pts[j]-pts[j-1]);
        auto f=geo::frameFromY(pts[j],n,{1,0,0});
        m.kind=kAnchor;
        geo::cylinder(m,f.o-.054f*n,f.o+.025f*n,r*1.46f,r*1.46f,13,.57f);
        if(j==9) {
            m.kind=kVoid;
            geo::cylinder(m,f.o+.025f*n,f.o+.028f*n,r*.85f,r*.85f,12,.05f);
        }
        m.kind=kShackle;
        for(int i=0;i<8;++i) {
            float a=geo::kTwoPi*i/8.f;
            vec3 b=f.o+1.21f*r*(f.x*std::cos(a)+f.z*std::sin(a));
            geo::cylinder(m,b-.07f*n,b+.048f*n,.028f,.028f,5,.68f);
        }
        if(j==4)whiskers(m,rng,f.o+f.x*r,.57f,6);
    }
    m.kind=kAnchor;
    for(float t:{.09f,.31f}) {
        bar(m,p(0,-.13f,t),p(.08f*s,1.06f,t),.13f,.19f,.48f);
        bar(m,p(-.31f,.94f,t),p(.31f,.94f,t),.18f,.09f,.61f);
    }
}

// A bent ventilation duct on the empty port side. Its mouth is open:
// flanged rolled lip, dark inner wall, baffles well inside the duct.
void cowl(MeshData& m,vec3 foot,float size,float angle,geo::Rng& rng) {
    const vec3 axis{std::cos(angle),0,std::sin(angle)};
    const vec3 side{axis.z,0,-axis.x};
    auto point=[&](float h,float v) {return foot+size*(h*up+v*axis);};
    const std::vector<vec3> route{point(-.14f,0),point(.61f,.12f),point(1.24f,.24f),
        point(1.61f,.42f),point(1.88f,.75f),point(2.f,1.13f),point(2.f,1.39f)};
    std::vector<float> radii{.51f,.52f,.50f,.53f,.61f,.79f,.94f};
    for(auto& r:radii)r*=size;
    m.kind=kSteel;
    geo::tube(m,route,radii,17,.73f,false,false);
    m.kind=kShackle;
    for(auto& r:radii)r-=.045f*size;
    geo::tube(m,route,radii,17,.32f,false,false);
    auto f=geo::frameFromY(route.back(),up,side);
    m.kind=kAnchor;
    geo::ring(m,f,.92f*size,.92f*size,.056f*size,20,6,.72f);
    m.kind=kVoid;
    geo::cylinder(m,route[3],route[3]+.027f*axis,radii[3],radii[3],16,.1f);
    m.kind=kAnchor;
    for(int j=-2;j<=2;++j) {
        float y=j*.22f*size;
        float w=std::sqrt(.64f*size*size-y*y);
        vec3 p=route.back()+up*y-axis*.24f*size;
        if(j==1)continue;
        bar(m,p-side*w,p+side*w,.093f,.038f,.6f,axis);
    }
    m.kind=kShackle;
    geo::cylinder(m,point(-.21f,0),point(.23f,.02f),.73f*size,.71f*size,15,.67f);
    geo::cylinder(m,point(.73f,.15f),point(.82f,.17f),.59f*size,.59f*size,15,.58f);
    whiskers(m,rng,route.back()-up*.91f*size,.96f*size,9);
}

// The after uptake is not a second entrance. Down inside its skirt
// sit two ducts, a torn cross tie and the remaining access ladder.
// Leave the central boiler-room hatch at z=95 entirely untouched.
void uptake(MeshData& m,geo::Rng& rng) {
    const float z=kFunnelS[2]+kZ0;
    auto p=[&](float x,float y,float v){return vec3(x,y,z+v);};
    auto q=[&](float a,float y,float inset=0.f) {
        return p((3.59f-inset)*std::cos(a),y,(2.39f-inset)*std::sin(a));
    };
    m.kind=kAnchor;
    for(int j=0;j<32;++j) {
        float a=geo::kTwoPi*j/32,b=a+geo::kTwoPi/32;
        bar(m,q(a,20.61f),q(b,20.61f),.127f,.094f,.66f,up);
        if(j%2) {
            vec3 h=q(a,21.18f),l=q(a,19.49f,.15f);
            bar(m,h,l,.16f,.14f,.71f,{std::cos(a),0,std::sin(a)});
            bar(m,h,q(a,20.66f,.43f),.099f,.13f,.62f);
            whiskers(m,rng,q(a,20.56f,.09f),.66f,4);
        }
    }
    for(int k:{-1,1}) {
        const vec3 dir=glm::normalize(vec3(k*.17f,1.f,-.1f));
        auto f=geo::frameFromY(p(k*1.29f,19.32f,-.15f),dir,{1,0,0});
        const float top=k<0?1.14f:.72f;
        m.kind=kShackle;
        geo::lathe(m,f,{{1.08f,0},{.99f,top-.11f},{1.12f,top-.09f},
                         {1.13f,top},{.91f,top},{.96f,0}},22,.61f,false);
        for(int i=0;i<14;++i) {
            float a=i*geo::kTwoPi/14;
            vec3 c=f.point({1.026f*std::cos(a),top,1.026f*std::sin(a)});
            m.kind=kSteel;
            geo::cylinder(m,c,c+dir*.056f,.035f,.034f,6,.74f);
        }
        m.kind=kAnchor;
        for(int j=-2;j<=2;++j) {
            if((j==-1 && k>0) || j==1)continue;
            float half=std::sqrt(.98f-.31f*j*.31f*j);
            bar(m,f.point({half,top-.37f,.31f*j}),f.point({-half,top-.31f,.31f*j}),.075f,.12f,.57f,up);
        }
    }
    vec3 a=p(-3.47f,20.97f,-.53f),b=p(-.53f,20.62f,.33f),c=p(2.94f,20.32f,1.43f);
    m.kind=kAnchor;
    bar(m,a,b,.18f,.22f,.62f,up);
    bar(m,b,c,.18f,.22f,.74f,up);
    m.kind=kSteel;
    bar(m,a+up*.12f,b+up*.12f,.055f,.32f,.72f,up);
    bar(m,b+up*.12f,c+up*.12f,.055f,.32f,.76f,up);
    for(float side:{-.43f,.43f}) {
        geo::tube(m,{p(-.4f+side,19.42f,-1.47f),p(-.4f+side,20.71f,-2.15f),
                    p(-.4f+side,21.4f,-2.37f),p(-.4f+side,21.56f,-2.67f),
                    p(-.4f+side,21.1f,-2.85f)},.062f,8,.79f);
    }
    for(int j=0;j<6;++j) {
        float v=-1.55f-j*.155f;
        geo::cylinder(m,p(-.87f,19.56f+.311f*j,v),p(.074f,19.56f+.32f*j,v),.043f,.042f,7,.68f);
    }
    m.kind=kShackle;
    for(int j=0;j<2;++j) {
        std::vector<vec3> line;
        for(int i=0;i<=18;++i) {
            float t=i/18.f;
            line.push_back(p(-3.33f+6.31f*t,21.39f+.18f*j-.62f*std::sin(3.14f*t),
                        .95f-2.3f*t+.132f*std::cos(6.12f*t+j)+.21f*j));
        }
        geo::tube(m,line,.045f-.012f*j,6,.67f);
    }
}

// A blown-out handrail is buried by the inboard fold. Sparse bent
// tubing leads the eye from the tear to the after uptake.
void foldedRail(MeshData& m,geo::Rng& rng) {
    auto p=[&](float u,float v){
        float x=9.32f-u*4.53f+.45f*v;
        float z=130.72f-u*7.95f+.69f*std::sin(u*6.05f)-.54f*v;
        float h=.11f+.17f*std::sin(u*7.25f)+v*(.19f+.56f*std::abs(std::cos(5.12f*u)));
        return vec3(x,deck(x,z)+h,z);
    };
    m.kind=kShackle;
    for(int j=0;j<7;++j) {
        float u=j/7.f;
        vec3 a=p(u,0),b=p(u,1);
        geo::cylinder(m,a,b,.051f,.045f,7,.61f);
        geo::cylinder(m,a,a+(b-a)*.16f,.127f,.112f,8,.71f);
        if(j==1 || j==4)bar(m,a,p((j+1)/7.f,1),.064f,.062f,.73f);
    }
    for(float v:{.04f,.49f,1.f}) {
        std::vector<vec3> path;
        for(int j=0;j<=23;++j)path.push_back(p(j/23.f,v));
        if(v<.1f) {
            for(size_t j=1;j<path.size();++j)bar(m,path[j-1],path[j],.115f,.17f,.66f,up);
        } else geo::tube(m,path,v<.8f?.034f:.05f,7,.75f);
    }
    m.kind=kSteel;
    for(int j:{0,1,4,5}) {
        auto a=p(j/7.f,.12f),b=p((j+1)/7.f,.11f);
        auto c=b+vec3(.82f,rng.range(-.17f,.25f),.02f);
        auto d=a+vec3(.96f,.12f,.29f);
        skin(m,a,b,c,d,up,.81f);
        bar(m,c,d,.085f,.082f,.76f,up);
    }
}

// Pockets on the lee side, not a uniform shower over the whole deck.
// In the flyover the Marconi side wall passes within a few metres of the lamps.
// Follow the actual openings, leaving their dark backing and the roof portal alone.
void radioTrim(MeshData& m) {
    using namespace superstructure::house;
    geo::Rng rng(398177u);
    for(float side:{1.f,-1.f}) {
        const vec3 out(side,0,0);
        auto p=[side](float station,float h,float offset) {
            const float z=kZ0+kHouseS0+station;
            return vec3(side*(kHouseHalf+offset),deck(kHouseHalf,z)+h,z);
        };
        // A split angle on the roof edge. The last wide bay has a dent
        // where the flange pulls away from its fastening.
        auto edge=[&](float u) {
            return p(u,sideHeight(kHouseS0+u)-.051f,.04f);
        };
        m.kind=kShackle;
        float start=0.f;
        for(float center:kWindows) {
            const float a=center-kWinHalf,b=center+kWinHalf;
            bar(m,edge(start),edge(a),.16f,.106f,.73f,out);
            bar(m,edge(a),edge(b),.16f,.106f,.57f,out);
            start=b;
        }
        const float end=kHouseS1-kHouseS0;
        const vec3 snag=edge((start+end)*.5f);
        bar(m,edge(start),snag+out*.12f-up*.28f,.16f,.106f,.74f,out);
        bar(m,snag,edge(end),.16f,.106f,.71f,out);
        whiskers(m,rng,snag,.64f,6);

        for(int i=0;i<3;++i) {
            const float u=kWindows[i];
            auto w=[&](float t,float h,float depth) {return p(u+t,h,depth);};
            const int damage=side>0.f?i:2-i;
            // The inner frame belongs to the shell. Here an overhanging
            // eyebrow, drainage sill and straps project beyond that frame.
            m.kind=kShackle;
            bar(m,w(-.55f,kWinTop+.048f,.079f),w(.55f,kWinTop+.048f,.079f),
                .17f,.073f,.76f,out);
            const float bend=damage==1?.12f:.013f;
            bar(m,w(-.53f,kWinBottom-.05f,.065f),w(.51f,kWinBottom-.05f-bend,.085f),
                .17f,.081f,.49f,out);
            for(float t:{-.48f,.48f}) {
                bar(m,w(t,kWinBottom,.046f),w(t,kWinTop,.046f),.056f,.068f,.58f,out);
                geo::cylinder(m,w(t,1.52f,.055f),w(t,1.52f,.108f),.04f,.028f,6,.57f);
            }
            m.kind=kPromenade;
            if(damage==0) {
                const auto hinge=w(-.424f,1.35f,.04f),tip=w(.37f,1.23f,.20f);
                bar(m,hinge,tip,.048f,.051f,.57f,out);
                bar(m,tip,w(.33f,.84f,.15f),.051f,.047f,.71f,out);
                bar(m,w(.01f,kWinTop,.07f),w(-.04f,1.29f,.123f),.056f,.045f,.64f,out);
                whiskers(m,rng,tip,.25f,3,.028f);
            } else if(damage==1) {
                bar(m,w(-.03f,kWinTop,.07f),w(.16f,1.06f,.15f),.05f,.051f,.66f,out);
            }
            whiskers(m,rng,w(damage==1?.37f:-.30f,kWinTop+.015f,.108f),
                     damage==2?.64f:.35f,damage==2?7:4);
            whiskers(m,rng,w(.27f,kWinBottom-.06f-.77f*bend,.115f),.33f,5);
        }

        // Loose service line sagging between clips below the sills.
        m.kind=kAnchor;
        std::vector<vec3> line;
        for(float u:{.24f,3.25f,5.82f,9.46f}) {
            const vec3 clip=p(u,.585f,.087f);
            if(!line.empty()) {
                auto a=line.back();
                const float sag=u>9.f?.49f:(side>0.f?.26f:.15f);
                for(int j=1;j<9;++j) {
                    const float t=j/9.f;
                    line.push_back(glm::mix(a,clip,t)+4.f*t*(1.f-t)*(.046f*out-sag*up));
                }
            }
            line.push_back(clip);
            bar(m,p(u,.50f,.045f),p(u,.67f,.045f),.134f,.086f,.81f,out);
            bar(m,p(u,.09f,.024f),p(u,1.96f,.024f),.054f,.082f,.66f,out);
        }
        geo::tube(m,line,.033f,6,.71f);
        m.kind=kSteel;
        bar(m,p(0,.083f,.038f),p(5.82f,.083f,.038f),.118f,.145f,.74f,out);
        bar(m,p(5.82f,.083f,.038f),p(8.96f,.04f,.15f),.118f,.145f,.72f,out);
        bar(m,p(.045f,.05f,.029f),edge(.045f),.111f,.146f,.52f,out);
        whiskers(m,rng,edge(.066f),.68f,6,.059f);
    }
}

void pocket(MeshData& m,float x,float z,float scale,geo::Rng& rng) {
    auto at=[&](float u,float t,float h) {
        return vec3(x+u,deck(x+u,z+t)+h,z+t);
    };
    // A shallow, lobed skirt intersects the deck at zero height.
    // World-space slopes are applied to these normals by rift::settle.
    m.kind=kDrift;
    float seed=rng.range(0.f,128.f);
    auto drift=[&](float u,float v) {
        float f=geo::fbm2(u*2.17f+seed,v*3.62f-seed,3)-.5f;
        float g=geo::fbm2(u*5.57f,v*11.2f+seed,2)-.5f;
        float a=u+.28f*std::sin(3.f*v+seed)+.29f*f;
        float q=std::max(0.f,1.f-a*a-1.04f*v*v+.65f*f+.33f*g);
        return at(1.27f*u*scale,3.1f*v*scale,scale*(.226f*q*q+.046f*g)-.034f);
    };
    auto vert=[&](int j,int k) {
        float u=j/4.f-1.25f,v=k/8.f-1.f;
        auto dx=drift(u+.036f,v)-drift(u-.036f,v);
        auto dz=drift(u,v+.025f)-drift(u,v-.025f);
        return geo::vertex(drift(u,v),glm::normalize(glm::cross(dz,dx)),{u,v},.57f);
    };
    for(int j=0;j<10;++j)for(int k=0;k<16;++k) {
        auto a=vert(j,k),b=vert(j+1,k),c=vert(j+1,k+1),d=vert(j,k+1);
        geo::quadFacing(m,a,b,c,d,up);
    }
    for(int j=0;j<18;++j) {
        float u=scale*rng.signedUnit()*1.25f,t=scale*rng.signedUnit()*2.38f;
        float r=rng.range(.043f,.135f)*scale;
        m.kind=(j%4)?kAnchor:kSteel;
        geo::blob(m,at(u,t,.018f),vec3(r*1.48f,r*.61f,r*1.4f),.56f,rng.nextU32(),3,5,.51f);
    }
    for(int j=0;j<5;++j) {
        float u=scale*rng.signedUnit()*.81f,t=scale*rng.signedUnit()*1.62f;
        m.kind=(j%3)?kTimber:kPromenade;
        auto a=at(u,t-.77f*scale,rng.range(-.065f,.089f));
        auto b=at(u+rng.signedUnit()*1.12f,t+scale*rng.range(.67f,1.76f),rng.range(.01f,.215f));
        float depth=rng.range(.053f,.102f),width=rng.range(.12f,.38f);
        if(m.kind==kTimber) {
            auto f=geo::frameFromY(.5f*(a+b),b-a,up);
            auto along=f.y,across=f.z;
            bar(m,a,b,depth,width,.45f,up);
            // End grain splinters are rooted in a common tilted plank.
            for(int k=0;k<4;++k) {
                vec3 off=(.125f+.25f*k-.5f)*width*across;
                vec3 c=(j%2==1?b:a)+off;
                vec3 q=c+along*((j%2==1?1.f:-1.f)*rng.range(.05f,.47f));
                bar(m,c,q,depth*.84f,width*.24f,.32f,f.x);
            }
            m.kind=kShackle;
            vec3 head=glm::mix(a,b,.26f)+up*.45f*depth;
            geo::cylinder(m,head-up*.05f,head+up*.024f,.027f,.028f,5,.7f);
        } else {
            auto mid=glm::mix(a,b,.53f)+up*.21f;
            bar(m,a,mid,depth,width,.77f,up);
            bar(m,mid,b,depth,width*.89f,.54f,up);
        }
    }
}
} // namespace

void append(MeshData& m) {
    geo::Rng rng(457249u);
    float saved=m.kind;
    for(int id:{0,2})casing(m,id,rng);
    for(auto r:trunks)trunk(m,r,rng);
    for(auto r:vents)cowl(m,r.foot,r.size,r.angle,rng);
    pipe(m,-6.42f,120.8f,12.3f,.25f,rng);
    pipe(m,4.22f,102.1f,13.3f,.22f,rng);
    pipe(m,3.48f,103.4f,11.1f,.144f,rng);
    pipe(m,-5.09f,83.6f,8.8f,.19f,rng);
    pipe(m,9.22f,78.3f,10.5f,.13f,rng);
    for(auto a:{vec3(5,68,1),vec3(-5,69,.8f),vec3(8.53f,76,1.1f),
                vec3(6,88,1),vec3(-7,86,1.2f),vec3(-5,96,.62f),
                vec3(-1,102,.87f),vec3(-6,112,1.28f),vec3(4,105,1.f),
                vec3(8,111,1.3f),vec3(8,121,1.15f),vec3(3.91f,122,.76f),
                vec3(-5.97f,125,1.15f),vec3(6.51f,129,.83f),vec3(8.13f,126.58f,.97f),vec3(4.82f,123.63f,.94f),vec3(-8,135,1.f)})
        pocket(m,a.x,a.y,a.z,rng);
    uptake(m,rng);
    foldedRail(m,rng);
    radioTrim(m);
    m.kind=saved;
}

float top(float x,float z) {
    if(z<66.f || z>124.f || std::abs(x)>10.f)return -1.e9f;
    float y=-1.e9f;
    for(auto r:trunks) {
        float u=(x-r.x)/r.width+.5f,t=(z-r.z)/r.length+.5f;
        if(t<-.008f || t>1.04f || u<std::min(0.f,r.lean/r.width)-.04f ||
           u>1.04f+std::max(0.f,r.lean/r.width)) continue;
        y=std::max(y,deck(x,z)+.15f+std::max(.1f,ceiling(r,clamp01(u),clamp01(t))));
    }
    for(auto r:vents) {
        const auto a=r.foot+1.05f*r.size*vec3(std::cos(r.angle),0,std::sin(r.angle));
        const float d=std::hypot(x-a.x,z-a.z);
        if(d<r.size*1.37f)y=std::max(y,a.y+r.size*2.94f);
    }
    for(int id:{0,2}) {
        float dx=x/(kFunnelHalfX+.14f),dz=(z-kZ0-kFunnelS[id])/(kFunnelHalfZ+.13f);
        if(dx*dx+dz*dz>1.40f)continue;
        y=std::max(y,deck(x,z)+lip(id,std::atan2(dz,dx))+.12f);
    }
    return y<0.f?y:rift::height(y,x,z);
}
// Fit short, inclined sections rather than blocking a whole wrecked
// trunk up to the height of its tallest post. The centres follow the
// same camber, lean and sag as the rendered roof.
wreck_contact::Hit contact(glm::vec3 p) {
    using wreck_contact::Group;
    static const auto groups=[] {
        std::array<Group,9> g;
        int i=0;
        auto settled=[](vec3 v){ v.y=rift::height(v.y,v.x,v.z); return v; };
        for(Trunk r:trunks) {
            for(int j=0;j<10;++j)for(int k=0;k<3;++k) {
                float t=(j+.5f)/10.f,u=(k+.5f)/3.f;
                auto a=settled(node(r,u,0,t)),b=settled(node(r,u,1,t)+.16f*up);
                g[i].add(a,b,{1,0,0},r.width/3.f+.16f,r.length*.1f+.17f,.06f);
            }
            ++i;
        }
        for(int id:{0,2}) {
            for(int j=0;j<24;++j) {
                float a=geo::kTwoPi*j/24.f;
                vec3 out{std::cos(a),0,std::sin(a)};
                g[i].add(cuff(id,a,-.035f),cuff(id,a,lip(id,a)+.1f),out,.41f,.94f);
            }
            ++i;
        }
        for(auto r:vents) {
            const auto pos=r.foot;
            auto d=vec3(std::cos(r.angle),0,std::sin(r.angle));
            auto a=settled(pos+r.size*(.36f*d+up*1.72f));
            auto b=settled(pos+r.size*(1.42f*d+up*2.f));
            g[i].add(settled(pos-.13f*up),a,d,1.22f*r.size,1.31f*r.size);
            g[i].add(a,b,up,1.79f*r.size,1.61f*r.size);
            ++i;
        }
        return g;
    }();
    wreck_contact::Hit best;
    for(const auto& g:groups)g.sample(p,best);
    return best;
}
} // namespace deck_remains
