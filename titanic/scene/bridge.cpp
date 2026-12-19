#include "scene/bridge.hpp"
#include "scene/well_layout.hpp"
#include "scene/wreck_detail.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bridge {
namespace {
using namespace hull::shape;
using namespace wreck_detail;
const vec3 up(0,1,0), bow(0,0,-1);
constexpr float front=kZ0+kSuperstructureS0;
constexpr float depth=2.85f;

// The B and A deck fronts have lost alternate window piers. Their
// cantilevers fail by different amounts, easing to zero where they join
// the existing side walls. A separate crease runs through the mast seat.
float dent(float x,float center,float span) {
    return 1.f-smoothstep(0.f,span,std::abs(x-center));
}

vec3 edge(float x,int tier,float half) {
    const float hit=dent(x,well::mastX(well::kSeatS),1.6f);
    const float span=smoothstep(0.f,2.4f,half-std::abs(x));
    const float seam=.035f*std::sin(4.19f*x)+.062f*std::cos(1.6f*x);
    float y,z;
    if(tier==0) {
        y=kCDeckY+span*(.077f+seam-.21f*dent(x,5.1f,4.8f));
        z=front-span*(.43f+.41f*dent(x,4.35f,3.9f)-seam);
        y=glm::mix(y,well::kSeatY,hit);
        z=glm::mix(z,well::kSeatS+kZ0,hit);
    } else if(tier==1) {
        const float fold=dent(x,-2.68f,5.9f)+.35f*dent(x,6.9f,2.5f);
        y=kBDeckY-span*(1.15f*fold+.086f+seam);
        z=front-span*(.38f+.88f*fold+.54f*dent(x,3.67f,3.8f)+seam);
    } else {
        const float tear=dent(x,-3.81f,4.86f)+.74f*dent(x,4.8f,3.4f);
        y=kPromenadeDeckY-span*(.42f+1.46f*tear-seam);
        z=front-span*(1.05f+.42f*tear+.42f*dent(x,1.2f,4.9f)+seam*1.78f);
    }
    return {x,y,z};
}

vec3 rear(float x,int tier) {
    return {x,tier==0?kCDeckY:(tier==1?kBDeckY:kPromenadeDeckY),front+depth};
}

// Downturned fascia at the top. It returns to the fixed edge of the
// cambered boat deck so light cannot enter from above the wheelhouse.
vec3 crown(float x,float half) {
    float f=x/half;
    return {x,kBoatDeckY+kDeckCamber*(1.f-f*f),front};
}

void cantilever(MeshData& m,float half,int tier,const std::vector<float>& xs) {
    geo::Rng rng(5844u+tier);
    auto lip=[&](float x){return edge(x,tier,half);};
    auto fold=[&](float x) {
        vec3 a=lip(x);
        vec3 b=rear(x,tier);
        // A hinge slightly aft of the projecting flange.
        vec3 knee=glm::mix(a,b,.42f);
        knee.y=glm::mix(a.y,b.y,.73f);
        return knee;
    };
    auto sole=[&](vec3 p){return p-up*(.21f+.045f*std::cos(p.x*2.f+tier));};
    for(size_t i=1;i<xs.size();++i) {
        const float l=xs[i-1],r=xs[i];
        const vec3 a=lip(l),b=lip(r),c=fold(l),d=fold(r),e=rear(l,tier),f=rear(r,tier);
        const float wear=rng.range(.28f,.74f);
        m.kind=surface_kind::kDeck;
        skin(m,a,b,d,c,up,wear);
        skin(m,c,d,f,e,up,wear);
        m.kind=surface_kind::kShackle;
        skin(m,sole(a),sole(b),sole(d),sole(c),-up,wear);
        skin(m,sole(c),sole(d),sole(f),sole(e),-up,wear);
        m.kind=surface_kind::kPromenade;
        skin(m,a,b,sole(b),sole(a),bow,wear);
        if(tier<2) {
            // A back wall and a deep reveal, never a black rectangle
            // painted across the opening. The floor continues behind it.
            m.kind=surface_kind::kLining;
            skin(m,e,f,rear(r,tier+1),rear(l,tier+1),bow,.18f+wear*.39f);
        } else {
            const vec3 ca=crown(l,half),cb=crown(r,half);
            vec3 bentA=glm::mix(a,ca,.38f)+bow*.23f;
            vec3 bentB=glm::mix(b,cb,.38f)+bow*.23f;
            m.kind=surface_kind::kPromenade;
            skin(m,a,b,bentB,bentA,bow,wear);
            skin(m,bentA,bentB,cb,ca,bow,wear);
        }
        if(i%4!=1 || tier==0) {
            m.kind=surface_kind::kRail;
            bar(m,sole(a)+bow*.033f,sole(b)+bow*.033f,.072f,.071f,.48f);
        }
        if((int(i)+2*tier)%5==1)whiskers(m,rng,sole(a),rng.range(.23f,.91f),3,.051f);
        if((int(i)+tier)%3==2 && tier>0) {
            // Exposed, partly detached stringers seen against the undersides.
            m.kind=surface_kind::kShackle;
            bar(m,sole(c),sole(a)-up*rng.range(.04f,.42f),.087f,.107f,.54f,{1,0,0});
            bar(m,sole(c),sole(e),.094f,.13f,.49f,{1,0,0});
        }
    }
}

void webbing(MeshData& m,int tier,float bottom,float top) {
    geo::Rng rng(1173u+tier);
    constexpr int bays=10;
    const float h=std::min(top,bottom);
    auto lip=[&](float x){return edge(x,tier,bottom);};
    auto roof=[&](float x){return edge(x,tier+1,top);};
    auto sill=[&](float x){
        return glm::mix(lip(x),rear(x,tier),.107f);
    };
    auto lintel=[&](float x){
        return glm::mix(roof(x),rear(x,tier+1),.16f)-up*.121f;
    };
    for(int j=0;j<=bays;++j) {
        const float x=glm::mix(-h,h,j/float(bays));
        const bool jamb=j==0 || j==bays;
        const vec3 a=sill(x);
        const vec3 b=lintel(x+(jamb?0.f:rng.signedUnit()*.47f));
        m.kind=surface_kind::kShackle;
        const vec3 bend=glm::mix(a,b,.45f)+vec3(.23f*rng.signedUnit(),.02f,rng.range(-.41f,.11f));
        const bool broken=(tier==0?(j==3||j==4||j==6):(j==2||j==4||j==7||j==8));
        if(!broken) {
            geo::loft(m,{a,bend,b},{{.102f,.079f},{.084f,.071f},{.099f,.081f}},bow,6,.62f,true,true,5.f);
            const vec3 inner=glm::mix(lip(x),rear(x,tier),.65f);
            bar(m,inner,bend,.082f,.078f,.4f,{1,0,0});
        } else {
            vec3 tail=glm::mix(b,bend,rng.range(.18f,.79f))+vec3(rng.signedUnit()*.48f,0,.037f);
            bar(m,b,tail,.106f,.083f,.78f);
            bar(m,a,glm::mix(a,bend,.37f)+vec3(-.31f,-.055f,-.22f),.103f,.08f,.49f);
            whiskers(m,rng,tail,.29f,2,.033f);
        }
        if(jamb) {
            const float sign=j==0?-1.f:1.f;
            m.kind=surface_kind::kPromenade;
            skin(m,lip(sign*bottom),rear(x,tier),rear(x,tier+1),roof(sign*top),{sign,0,0},.48f);
        }
        if(j==bays)break;
        const float next=glm::mix(-h,h,(j+1)/float(bays));
        const vec3 e=sill(next);
        // Short flaps, broad surviving bulwarks at the ends, a gap at
        // the fallen mast, and a wrinkled curtain of metal to starboard.
        if(j!=4 && !(tier==1 && (j==7 || j==8))) {
            float rise=(tier?.61f:.86f)*((j<=1||j>=8)?1.23f:.69f);
            const vec3 c=a+up*rise+bow*.08f;
            const vec3 d=e+up*(rise*rng.range(.39f,1.18f))+bow*rng.range(.05f,.41f);
            const vec3 q=glm::mix(a,e,.54f);
            const vec3 v=glm::mix(c,d,.59f)+bow*.19f-up*.14f;
            m.kind=surface_kind::kPromenade;
            skin(m,a,q,v,c,bow,.46f);
            skin(m,q,e,d,v,bow,.54f);
            m.kind=surface_kind::kRail;
            bar(m,c,v,.053f,.066f,.51f);
            if(j%3!=0)bar(m,v,d,.053f,.066f,.63f);
            if((j+tier)%3==1) {
                const vec3 z=glm::mix(c,v,.43f);
                bar(m,z,glm::mix(lintel(x),lintel(next),.34f),.054f,.054f,.74f);
            }
        }
        if(j==5 || j==(tier?2:8)) {
            const vec3 q=roof(x)-up*.099f, v=roof(next)-up*.118f;
            const vec3 c=q+vec3(.25f,-.87f,.049f);
            const vec3 d=v+vec3(.072f,-.53f,-.29f);
            const vec3 tongue=glm::mix(c,d,.52f)+vec3(.09f,-.72f,-.26f);
            m.kind=surface_kind::kPromenade;
            skin(m,q,v,d,c,bow,.58f);
            skin(m,c,glm::mix(c,d,.77f),tongue,tongue+vec3(-.28f,.16f,-.2f),bow,.72f);
            whiskers(m,rng,tongue,.4f,2,.031f);
        }
    }
}

void cable(MeshData& m,vec3 a,vec3 b,float dip,float size) {
    std::vector<vec3> path;
    for(int i=0;i<=14;++i) {
        float t=i/14.f;
        path.push_back(glm::mix(a,b,t)+4.f*t*(1.f-t)*(bow*.21f-up*dip));
    }
    m.kind=surface_kind::kShackle;
    geo::tube(m,path,size,5,.46f,false);
}
} // namespace

void forward(MeshData& m,float cHalf,float bHalf,float aHalf) {
    const float save=m.kind;
    const float halves[]={cHalf,bHalf,aHalf};
    for(int tier=0;tier<3;++tier) {
        float h=halves[tier];
        std::vector<float> xs;
        for(int j=0;j<=26;++j)xs.push_back(glm::mix(-h,h,j/26.f));
        if(tier==0) {
            // Sample the exact point of contact instead of interpolating
            // a long triangle under the weight of the spar.
            xs.push_back(well::mastX(well::kSeatS));
            std::sort(xs.begin(),xs.end());
        }
        cantilever(m,h,tier,xs);
        if(tier<2)webbing(m,tier,h,halves[tier+1]);
    }
    cable(m,edge(-8.7f,2,aHalf),edge(-3.1f,2,aHalf),1.12f,.026f);
    cable(m,edge(-3.1f,2,aHalf),edge(2.8f,1,bHalf),1.38f,.033f);
    cable(m,edge(3.9f,2,aHalf),edge(9.f,2,aHalf),1.83f,.024f);
    cable(m,edge(4.1f,2,aHalf),edge(9.f,2,aHalf),1.51f,.019f);
    cable(m,edge(-7.7f,1,bHalf),edge(-3.86f,0,cHalf),.81f,.027f);
    cable(m,edge(4.5f,0,cHalf),edge(9.4f,1,bHalf),1.13f,.022f);
    m.kind=save;
}
} // namespace bridge
