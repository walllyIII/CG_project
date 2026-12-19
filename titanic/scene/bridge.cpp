#include "scene/bridge.hpp"
#include "scene/bridge_layout.hpp"
#include "scene/oxide.hpp"
#include "scene/wreck_detail.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bridge {
namespace {
using namespace hull::shape;
using namespace wreck_detail;
const vec3 up(0,1,0), bow(0,0,-1);
void cantilever(MeshData& m,float half,int tier,const std::vector<float>& xs) {
    geo::Rng rng(5844u+tier);
    auto lip=[&](float x){return edge(x,tier,half);};
    auto fold=[&](float x){return crease(lip(x),tier);};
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
            vec3 bentA=brow(a,half);
            vec3 bentB=brow(b,half);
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

// Modelling in strips leaves a genuinely torn lower edge even at
// grazing angles. The top row stays nailed to the old window header.
void tornSkirt(MeshData& m,vec3 left,vec3 right,int variant) {
    geo::Rng rng(1161u+variant*23u);
    const float length[]={1.42f,.67f,.42f,1.01f};
    int steps=variant==2?6:11;
    vec3 last{},lastFold{},lastHem{};
    for(int j=0;j<=steps;++j) {
        float u=j/float(steps);
        const auto start=glm::mix(left,right,u);
        float down=length[variant]*((variant%2==0?u:1.f-u)*.76f+.24f);
        if(variant==0)down+=.31f*dent(u,.76f,.13f);
        if(variant==1)down+=.45f*dent(u,.21f,.19f);
        if(variant==2)down+=.11f*dent(u,.61f,.27f);
        float flake=std::max(.09f,down+rng.signedUnit()*.182f);
        const float bowing=std::sin(u*6.283f+variant*1.2f);
        const auto crease=start+vec3(.082f*bowing,-down*.55f,-.138f+bowing*.11f);
        const auto hem=start+vec3((variant%2?-.24f:.16f)*down,-flake,
                                  -.32f*down-.19f*bowing-.083f*rng.signedUnit());
        if(j) {
            m.kind=surface_kind::kAnchor;
            skin(m,last,start,crease,lastFold,bow,.39f);
            if((j+variant)%6!=3) {
                m.kind=surface_kind::kSteel;
                skin(m,lastFold,crease,hem,lastHem,bow,.67f);
                if(j%3==0)whiskers(m,rng,hem,rng.range(.14f,.52f),2,.018f);
            }
            if(j==1 || j==steps)bar(m,start,crease,.053f,.042f,.58f);
        }
        last=start;lastFold=crease;lastHem=hem;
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
        const int pendant=tier?3:6;
        if(j==pendant || j==(tier?8:1)) {
            const vec3 q=roof(x)-up*.073f,v=roof(next)-up*.072f;
            const float t=tier?.29f:.07f;
            tornSkirt(m,glm::mix(q,v,t),glm::mix(q,v,j==pendant?.91f:.59f),
                      tier*2+(j==pendant?0:1));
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
// Trace the exposed ends of two transverse passageways. Each surviving
// knee bears under a floor crease. The torn bulkhead beside it stands
// clear of the back plate, so its silhouette moves against the next rib.
void passage(MeshData& m,int tier,float h,float next) {
    geo::Rng rng(30318u+331u*tier);
    const auto left=vec3(1,0,0);
    auto frame=[&](float x,bool above,float depth) {
        const int level=tier+(above?1:0);
        const auto lip=edge(x,level,above?next:h);
        return glm::mix(crease(lip,level),rear(x,level),depth)-(above?.215f:0.f)*up;
    };
    for(int i=-5;i<=5;++i) {
        if(i==(tier?-3:2))continue;
        const float x=(i+.13f)*std::min(h,next)/5.6f;
        const float a=x+rng.range(-.14f,.11f);
        const float b=x+rng.range(-.18f,.14f);
        vec3 foot=frame(a,false,.938f),top=frame(b,true,.945f);
        const vec3 crown=frame(b,true,.017f);
        const auto brace=glm::mix(top,foot,rng.range(.18f,.41f));
        m.kind=surface_kind::kShackle;
        bar(m,foot,top,.238f,.094f,.6f);
        bar(m,top,crown,.097f,.16f,.51f,left);
        if((i+tier)%3!=0) {
            auto heel=frame(b,true,.56f);
            bar(m,brace,heel,.068f,.102f,.48f,left);
            m.kind=surface_kind::kRail;
            bar(m,foot+bow*.118f,top+bow*.118f,.034f,.17f,.73f);
        }
        if((tier==1 && (i==1||i==-2||i==4)) || (tier==0 && (i==-3||i==0||i==3))) {
            // Remnants of a thin partition. Each fresh edge turns a
            // different way at the fold. Keep a dark opening behind it.
            auto fix=frame(a,false,.36f),end=frame(b,true,.38f);
            auto bend=glm::mix(fix,end,rng.range(.21f,.64f))+left*rng.range(-.4f,.18f)+bow*.36f;
            auto drop=glm::mix(top,foot,.36f);
            const vec3 peel=glm::mix(crown,end,.37f)+bow*.16f+left*.37f-up*.21f;
            m.kind=surface_kind::kLining;
            skin(m,foot,fix,bend,drop,left,.68f);
            skin(m,drop,bend,end,top,left,.43f);
            m.kind=surface_kind::kSteel;
            skin(m,end,bend,glm::mix(bend,peel,.64f)+left*.16f,peel,bow,.61f);
            bar(m,bend,fix,.063f,.083f,.72f,left);
            m.kind=surface_kind::kRail;
            bar(m,fix,foot,.068f,.076f,.55f,left);
        }
    }
    for(float sign:{-1.f,1.f}) {
        const float x=sign*(tier?1.38f:2.7f);
        const auto knee=frame(x,true,.083f)-up*.064f;
        const auto q=frame(x+sign*2.f,true,.078f)-up*.068f;
        const auto end=knee+left*sign*.78f-up*(tier?.7f:1.02f)+bow*.64f;
        m.kind=surface_kind::kRail;
        geo::tube(m,{q,knee,glm::mix(knee,end,.7f)-left*sign*.31f,end},.059f,7,.79f);
        m.kind=surface_kind::kShackle;
        for(auto p:{knee,q})bar(m,p-up*.07f,p+up*.14f,.15f,.062f,.56f);
        cable(m,knee,q,tier?.67f:.32f,.026f);
    }
}

// Weather-tight access hoods, drain pipes and the remaining eyebrows
// over the deadlights. Their silhouette is visible in raking ROV light.
void lowerWorks(MeshData& m, float cHalf) {
    geo::Rng rng(701251u);
    for(int j=-3;j<=3;++j) {
        const vec3 o(j*2.5f,12.55f,front-.047f);
        auto at=[&](float angle,float r,float d) {
            return o+vec3(r*std::cos(angle),r*std::sin(angle),-d);
        };
        m.kind=surface_kind::kAnchor;
        if(j!=-2) {
            std::vector<vec3> hoop;
            const int end=j==2?12:16;
            for(int k=0;k<=end;++k)hoop.push_back(at(k*geo::kTwoPi/16.f,.243f,0.f));
            geo::tube(m,hoop,.035f,5,.65f,false);
        }
        if(j!=1 && j!=-3) {
            const float roll=rng.signedUnit()*.43f;
            m.kind=surface_kind::kRail;
            for(int k=0;k<9;++k) {
                float a=.13f+roll+.319f*k,b=a+.319f;
                skin(m,at(a,.35f,-.057f),at(b,.35f,-.057f),
                     at(b,.32f,.136f),at(a,.32f,.136f),up,.63f);
            }
            whiskers(m,rng,at(roll+.23f,.32f,.118f),.34f,3,.042f);
        }
        for(int k=0;k<6;++k) {
            auto p=at(k*geo::kTwoPi/6.f,.292f,-.027f);
            geo::cylinder(m,p,p+bow*.046f,.037f,.027f,5,.52f,false);
        }
    }
    for(float hand:{-1.f,1.f}) {
        float x=hand*5.5f;
        vec3 a(x-.98f,9.f,front-.037f),b(x+.98f,9.f,front-.037f);
        vec3 c=a+up*1.02f,d=b+up*1.02f;
        m.kind=surface_kind::kAnchor;
        bar(m,a,c,.11f,.12f,.46f);
        bar(m,b,d,.11f,.12f,.57f);
        bar(m,c,d,.14f,.14f,.69f);
        const vec3 out=bow*.52f-up*.18f;
        m.kind=surface_kind::kPromenade;
        skin(m,c,d,d+out,c+out+up*(hand*.13f),up,.63f);
        // One entrance has lost its door. The other leaf is jammed
        // diagonally open, resting on the silt at the bottom hinge.
        if(hand<0.f) {
            const vec3 edge=b+vec3(-1.09f,.07f,-1.f);
            const vec3 tip=edge+vec3(.09f,.91f,-.08f);
            skin(m,b,edge,tip,d,bow,.4f);
            bar(m,edge,tip,.064f,.072f,.42f);
            bar(m,d,tip,.064f,.093f,.57f);
            bar(m,b,tip,.049f,.038f,.68f);
        }
        whiskers(m,rng,c+out,.54f,4,.056f);
        // Riser and a partially detached steam return crossing the wall.
        m.kind=surface_kind::kShackle;
        vec3 foot(hand*8.27f,8.91f,front-.21f);
        auto p=foot+up*1.93f;
        auto end=vec3(hand*.74f,p.y+rng.range(-.17f,.13f),front-.33f);
        geo::tube(m,{foot,p-up*.16f,p-vec3(hand*.16f,0,0),
                     glm::mix(p,end,.44f)+bow*.09f-up*.086f,
                     glm::mix(p,end,.78f)-up*.23f+bow*.18f,end},.089f,9,.36f,false);
        for(int i=0;i<4;++i) {
            const auto root=foot+up*(.16f+.48f*i);
            bar(m,root,root-bow*.235f,.103f,.10f,.62f,up);
            geo::cylinder(m,root,root+up*.079f,.134f,.134f,9,.57f);
        }
        for(int i=1;i<=3;++i) {
            const vec3 q=glm::mix(p,end,i==1?.44f:.78f);
            const vec3 start=q-(i==1?.086f:.23f)*up+(i==1?.09f:.18f)*bow;
            if(i==3 && hand>0.f) {
                geo::tube(m,{end,end+bow*.17f-up*.13f,end+bow*.32f-up*.88f,
                          end+vec3(-.21f,-1.18f,-.68f)},.067f,7,.75f,false);
            } else if(i<3) {
                bar(m,start,{start.x,start.y,front},.092f,.117f,.39f,{1,0,0});
                geo::cylinder(m,start-vec3(.049f,0,0),start+vec3(.051f,0,0),.159f,.148f,9,.37f);
                whiskers(m,rng,start-up*.124f,.44f,3,.04f);
            }
        }
        for(float offset:{2.2f,6.9f,9.3f}) {
            auto root=edge(hand*offset,0,cHalf);
            vec3 low(root.x,root.y-.97f,front);
            vec3 back=low+up*.75f;
            vec3 point=root-up*.21f;
            m.kind=surface_kind::kAnchor;
            skin(m,low,back,point,point-up*.1f,{hand,0,0},.59f);
            bar(m,low,point,.135f,.095f,.55f,{1,0,0});
            whiskers(m,rng,point,.72f,4,.09f);
        }
    }
}

} // namespace

// These small exterior pieces are batched with the deck fittings. Sample
// the same folded strips as forward() so washers and clips follow the
// actual plate, including the hard crease at the top of each bend.
void faceFittings(MeshData& m) {
    const float save=m.kind;
    const float half=aDeckHalf(kSuperstructureS0);
    geo::Rng rng(87441u);
    auto row=[&](int j,int level) {
        float x=glm::mix(-half,half,j/26.f);
        vec3 root=edge(x,2,half);
        vec3 sky=crown(x,half);
        if(!level)return root;
        return level==1?brow(root,half):sky;
    };
    for(int j=0;j<26;++j) {
        auto lo=row(j,0),hi=row(j+1,0),fold=row(j,1),next=row(j+1,1);
        auto heel=lo-up*(.21f+.045f*std::cos(lo.x*2.f+2.f));
        auto toe=hi-up*(.21f+.045f*std::cos(hi.x*2.f+2.f));
        // Torn wire conduit. Missing/peeled straps expose the wall
        // behind it. The edge angles double as the outer plate lap.
        if((j>1 && j<11) || (j>12 && j<23)) {
            m.kind=surface_kind::kShackle;
            vec3 a=fold+bow*.058f, b=next+bow*.058f;
            if(j==10 || j==22) b+=bow*.243f-up*.362f;
            if(j==13) a+=bow*.113f-up*.63f;
            bar(m,a,b,.078f,.060f,.65f);
            if(j%3)bar(m,fold+up*.126f,fold-up*.095f+bow*.096f,.039f,.097f,.65f);
        }
        if(j%3==1 || j==23) {
            m.kind=surface_kind::kAnchor;
            bar(m,lo,fold,.054f,.118f,.57f);
            bar(m,fold,row(j,2),.054f,.118f,.57f);
            for(int k=0;k<5;++k) {
                const auto pos=k<2 ? glm::mix(lo,fold,.21f+.41f*k):
                               glm::mix(fold,row(j,2),.18f+.323f*(k-2));
                geo::cylinder(m,pos+bow*.021f,pos+bow*.066f,.038f,.028f,6,.61f,false);
            }
        }
        // Grow irregular, porous collars and pendants over the plate
        // edge. Leave bare steel between long colonies under damaged laps.
        if(j%4!=0 || j==12) {
            const float fall=(j==4 || j==10 || j==12 || j==21)?1.25f:.61f;
            oxide::margin(&m,rng,heel,toe,bow,.16f,fall,j%3==0);
            if(j==10 || j==21 || j==7 || j==16)
                oxide::margin(&m,rng,lo,hi,bow,.13f,.87f);
        }
        if(j%3==1 || j==23) {
            oxide::seam(&m,rng,lo+bow*.06f,fold+bow*.06f,bow,.073f);
            if(j>11)oxide::margin(&m,rng,fold,next,bow,.077f,.56f);
        }
    }
    // Short lengths of the rolled rail remain on the parapet. A
    // leaning stanchion has drawn its neighbour towards the gap.
    for(int run:{1,15,21}) {
        std::vector<vec3> top,mid;
        for(int j=0;j<=(run==1?4:3);++j) {
            vec3 root=row(run+j,2);
            float height=(run==15?.52f:.88f);
            float loss=run==21 ? (1.f-j/3.f) : j/(run==1?4.f:3.f);
            float pitch=loss*loss;
            auto tip=root+vec3(.39f*pitch,height*(1.f-.86f*pitch),-.072f-.60f*pitch);
            auto knee=glm::mix(root,tip,.47f)-bow*(pitch*.104f);
            m.kind=surface_kind::kShackle;
            if(j!=2 || run!=1) {
                geo::tube(m,{root,knee,tip},.036f,6,.64f,false);
                geo::cylinder(m,root,glm::mix(root,knee,.39f),.069f,.056f,6,.68f);
            }
            top.push_back(tip);
            mid.push_back(knee);
        }
        m.kind=surface_kind::kRail;
        geo::tube(m,top,.036f,6,.61f,true);
        if(run!=15)geo::tube(m,mid,.023f,5,.46f,true);
    }
    m.kind=save;
}

void forward(MeshData& m) {
    const float cHalf=widthAtFront(0), bHalf=widthAtFront(1), aHalf=widthAtFront(2);
    const float save=m.kind;
    lowerWorks(m,cHalf);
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
        if(tier<2) {
            webbing(m,tier,h,halves[tier+1]);
            passage(m,tier,h,halves[tier+1]);
        }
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
