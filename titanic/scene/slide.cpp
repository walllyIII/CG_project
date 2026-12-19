#include "scene/slide.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/hull.hpp"
#include "engine/noise.hpp"
#include <array>

namespace slide {
namespace {
using namespace surface_kind;
using namespace wreck_detail;
using wreck_contact::Group;
const vec3 up{0,1,0};

struct FrameRun {
    vec3 toe;
    float yaw,slope,incline;
    int bays;
    vec3 along() const {return {std::sin(yaw),0,std::cos(yaw)};}
    vec3 out() const {return glm::sign(toe.x)*vec3(std::cos(yaw),0,-std::sin(yaw));}
};
// The upper lip belongs to the coaming above the promenade. The
// original A-deck window openings are 2.20 m on centre and 1.55 m clear.
constexpr float pitch=2.20f,jamb=.325f,sill=.62f,head=2.34f;
const FrameRun runs[]={
    {{20.92f,1.51f,132.02f}, .433f,-.217f,.46f,5},
    {{-19.72f,1.05f,96.28f},-.599f,-.32f,.84f,3}
};
float capHeight(int id,float t) {
    const float q=.5f*float(runs[id].bays)*pitch;
    return 2.85f+.86f*geo::smooth01(-q+.2f,-q+2.f,t)*(1.f-geo::smooth01(.61f*q,q,t))
           +.117f*std::sin(t*3.46f)+.124f*std::sin(t*8.26f);
}
} // namespace

vec3 framePoint(int id,float along,float h,float offset) {
    const auto& r=runs[id];
    float kink=geo::smooth01(.3f,1.45f,along);
    float lean=r.incline+.12f*std::sin(along*.81f)-.23f*kink;
    float ripple=.14f*std::cos(along*2.21f)+.09f*std::sin(along*4.56f);
    float drop=r.slope*along-.27f*kink+.035f*std::sin(along*5.1f);
    float ay=std::sin(lean),by=std::cos(lean);
    return r.toe+r.along()*(along+.055f*h)+r.out()*(offset*by-h*ay+ripple)
           +up*(drop+by*h+offset*ay);
}

namespace {
// This single emitter describes the displaced wall and its collision
// pieces. Leave holes between the sills and lintels even in the proxies.
void panel(MeshData* mesh,Group* contacts,int id,geo::Rng& rng) {
    const auto& r=runs[id];
    const float start=-.5f*r.bays*pitch;
    const vec3 out=r.out();
    auto p=[&](float u,float h,float d=0.f){return framePoint(id,u,h,d);};
    auto sheet=[&](float a,float b,float l,float h,bool torn) {
        const int n=std::max(1,int(std::ceil((b-a)/.32f)));
        for(int j=0;j<n;++j) {
            const float s=a+(b-a)*j/n,t=a+(b-a)*(j+1)/n;
            float ha=torn?capHeight(id,s):h,hb=torn?capHeight(id,t):h;
            auto A=p(s,l),B=p(t,l),C=p(t,hb),D=p(s,ha);
            if(contacts) {
                contacts->add(.5f*(A+B),.5f*(D+C),out,.39f,glm::length(B-A)+.11f);
                continue;
            }
            auto& m=*mesh;
            auto a1=p(s,l,-.145f),b1=p(t,l,-.145f),c1=p(t,hb,-.145f),d1=p(s,ha,-.145f);
            m.kind=kPromenade;
            skin(m,A,B,C,D,out,rng.range(.52f,.84f));
            m.kind=kShackle;
            skin(m,a1,b1,c1,d1,-out,rng.range(.41f,.63f));
            m.kind=kSteel;
            skin(m,A,a1,b1,B,-up,.58f);
            skin(m,D,d1,c1,C,up,.69f);
            if(j==0)skin(m,A,D,d1,a1,-r.along(),.7f);
            if(j+1==n)skin(m,B,C,c1,b1,r.along(),.71f);
            if(torn) {
                bar(m,p(s,2.61f,.066f),p(t,2.61f,.066f),.17f,.143f,.56f,up);
                if((j+id)%2==0) {
                    vec3 mid=p(.5f*(s+t),2.61f,.141f);
                    geo::cylinder(m,mid,mid+out*.055f,.047f,.037f,6,.54f);
                }
                if(j==1 || j==5)whiskers(m,rng,p(t,2.49f,.09f),.82f,6);
                if(j>2 && j<6 && s>1.4f) {
                    vec3 d=D+out*.43f+up*.29f;
                    vec3 c=C+out*.69f+up*.11f;
                    skin(m,D,C,c,d,up,.67f);
                    bar(m,d,c,.047f,.083f,.71f,up);
                }
            }
        }
    };
    for(int i=0;i<r.bays;++i) {
        const float a=start+i*pitch,b=a+pitch;
        sheet(a,b,-.59f,sill,false);
        sheet(a,b,head,2.80f,true);
        sheet(a,a+jamb,sill,head,false);
        if(i==r.bays-2) {
            sheet(b-jamb,b,sill,1.22f,false);
            sheet(b-jamb,b,2.06f,head,false);
        } else sheet(b-jamb,b,sill,head,false);
        if(!mesh)continue;
        auto& m=*mesh;
        m.kind=kShackle;
        const float l=a+jamb,h=b-jamb;
        for(float y:{sill,head}) {
            for(float d:{-.145f,.03f}) {
                vec3 mid=p(.5f*(a+b),y,d);
                bar(m,p(l,y,d),mid,.105f,.13f,.48f,up);
                bar(m,mid,p(h,y,d),.105f,.13f,.62f,up);
            }
        }
        for(float s:{l,h}) {
            vec3 q=p(s,1.39f,.05f);
            if(i==r.bays-2 && s==h)q+=out*.56f-r.along()*.27f;
            bar(m,p(s,sill,.045f),q,.115f,.084f,.71f,out);
            bar(m,q,p(s,head,.045f),.115f,.084f,.71f,out);
        }
        m.kind=kSteel;
        auto a1=p(a,.05f,.079f),b1=p(a,2.83f,.079f);
        bar(m,a1,b1,.21f,.087f,.64f,r.along());
        bar(m,a1+out*.056f,b1+out*.056f,.09f,.128f,.59f,r.along());
        for(int k=0;k<6;++k) {
            vec3 c=p(a,.39f+k*.37f,.18f);
            geo::cylinder(m,c,c+out*.041f,.04f,.036f,6,.56f);
        }
        vec3 foot=p(a,2.86f,-.12f),fold=p(a,2.46f,-.78f);
        bar(m,foot,fold,.15f,.23f,.75f,r.along());
        bar(m,fold,p(a,.09f,-1.94f),.19f,.22f,.73f,r.along());
        if(i==0 || i==3) {
            vec3 end=foot+up*1.18f+out*.47f;
            bar(m,foot,end,.14f,.14f,.78f);
            bar(m,end,end+out*.44f-r.along()*.16f,.17f,.095f,.77f);
            whiskers(m,rng,end+out*.41f,.67f,5);
        }
        if(i==1 || i==3) {
            vec3 c=p(a+.32f,2.31f,.21f),d=p(b-.17f,.44f,.19f);
            geo::tube(m,{c,c+out*.123f-up*.63f,.5f*(c+d)+out*.23f-up*.29f,d},.034f,6,.67f);
        }
    }
    if(!mesh)return;
    auto& m=*mesh;
    // Twisted rail and a length of conduit extend past the last post,
    // finally disappearing under the silt.
    m.kind=kRail;
    for(int k=0;k<2;++k) {
        std::vector<vec3> path;
        float h=2.91f+.42f*k;
        for(float t=start-.13f;t<-start+1.8f;t+=.39f) {
            float bend=geo::smooth01(-start-2.f,-start+1.79f,t);
            path.push_back(p(t,h-3.28f*bend,.15f+.33f*std::sin(1.39f*t)+2.58f*bend));
        }
        geo::tube(m,path,k==0?.074f:.047f,7,.73f);
    }
}

vec3 floorAt(float x,float z,float h=0.f) {
    return {x,noise::seabedHeight(x,z)+h,z};
}

// A pipe rack with a torn return elbow. Keep the mouth hollow and the
// ring of fastening studs exposed just above the settled mud.
void manifold(MeshData* mesh,Group* contacts,float x,float z,float angle,float scale) {
    vec3 dir{std::sin(angle),0,std::cos(angle)};
    vec3 side{dir.z,0,-dir.x};
    auto p=[&](float t,float u,float h){
        auto v=scale*(t*dir+u*side);
        return floorAt(x+v.x,z+v.z,h*scale);
    };
    float r=.38f*scale;
    std::vector<vec3> path{p(-4.6f,-.2f,-.43f),p(-3.f,-.11f,.24f),p(-.2f,0,.45f),
        p(.45f,0,.61f),p(.81f,.09f,.92f),p(1.29f,.38f,1.25f),p(1.45f,.86f,1.43f)};
    // Use a fixed pitch for the open bell even if the ground falls away.
    path.push_back(path.back()+scale*(.82f*side+.17f*dir+.24f*up));
    // The torn return is still caught in its crushed angle-iron saddle.
    // Share the load-bearing legs with collision instead of filling this gap.
    const bool exposed=x>22.f;
    auto leg=[&](float sign) {
        vec3 top=path[6]+r*(.69f*sign*dir-.46f*up+.13f*side);
        vec3 heel=p(1.41f+sign*(.59f+.12f*std::cos(z)),1.29f+.19f*sign,-.26f);
        float buckle=std::sin(z*.33f)*.12f;
        heel+=scale*((.26f+buckle)*dir-.17f*side);
        vec3 knee=glm::mix(top,heel,sign>0.f?.66f:.48f)-r*(.34f*side-.18f*sign*dir);
        if(sign>0)knee+=scale*(.22f*dir+.03f*side);
        else knee+=scale*(.16f*dir+.27f*side);
        // An outward-folded foot, half buried and longer on the loaded side.
        auto toe=heel+scale*(sign*.39f*dir+.27f*up+.42f*side);
        auto ankle=glm::mix(knee,heel,.63f);
        if(!contacts) {
            mesh->kind=kAnchor;
            bar(*mesh,ankle,toe,.18f*scale,.068f*scale,.49f,side);
        }
        auto angleIron=[&](vec3 a,vec3 b) {
            if(contacts) { contacts->add(a,b,side,.148f*scale,.17f*scale); return; }
            mesh->kind=kAnchor;
            bar(*mesh,a,b,.17f*scale,.044f*scale,.68f,side);
            vec3 rib=scale*(sign*.065f*dir+.045f*side);
            bar(*mesh,a+rib,b+rib,.044f*scale,.148f*scale,.47f,side);
        };
        angleIron(top,knee);
        angleIron(knee,heel);
        if(!contacts) {
            mesh->kind=kShackle;
            geo::cylinder(*mesh,knee-.11f*scale*side,knee+.12f*scale*side,.054f*scale,.046f*scale,6,.76f);
        }
    };
    leg(1.f);
    leg(-1.f);
    if(contacts) {
        for(size_t i=1;i<path.size();++i)
            contacts->add(path[i-1],path[i],side,r*2.f,r*2.f,.08f);
        return;
    }
    auto& m=*mesh;
    m.kind=kSteel;
    geo::tube(m,path,r,exposed?28:17,.62f,false);
    m.kind=kShackle;
    geo::tube(m,path,r*.82f,exposed?28:17,.45f,false);
    m.kind=kVoid;
    geo::cylinder(m,path[5],path[5]+.035f*side,r*.82f,r*.82f,14,.02f);
    for(int i:{2,7}) {
        auto normal=glm::normalize(path[i]-path[i-1]);
        geo::Frame f=geo::frameFromY(path[i],normal,up);
        std::vector<glm::vec2> profile={{.82f*r,-.12f},{r,-.17f},{1.48f*r,-.12f},
                                       {1.48f*r,0.f},{.84f*r,.01f},{.82f*r,-.12f}};
        m.kind=kAnchor;
        geo::lathe(m,f,profile,exposed?32:20,.64f,false);
        for(int j=0;j<10;++j) {
            float a=geo::kTwoPi*j/10;
            vec3 b=f.o+1.22f*r*(std::cos(a)*f.x+std::sin(a)*f.z);
            m.kind=kShackle;
            geo::cylinder(m,b-.14f*normal,b+.052f*normal,.047f,.046f,6,.73f);
        }
    }
    auto bell=geo::frameFromY(path.back(),path.back()-path[6],up);
    m.kind=kShackle;
    geo::lathe(m,bell,{{.81f*r,0.f},{1.054f*r,.007f},{1.052f*r,.033f},
                      {.964f*r,.051f},{.82f*r,.045f},{.81f*r,0.f}},exposed?36:22,.45f,false);
    geo::Rng grit(uint32_t(z*117.f));
    for(int j=0;j<10;++j) {
        float a=geo::kTwoPi*j/10;
        vec3 radial=std::cos(a)*bell.x+std::sin(a)*bell.z;
        vec3 b=bell.o+1.22f*r*radial;
        m.kind=kSteel;
        if(j%4!=int(z)%4) {
            const float length=grit.range(.044f,.079f)*scale;
            geo::cylinder(m,b,b+length*bell.y,.079f*scale,.068f*scale,6,grit.range(.38f,.91f));
            if(exposed)geo::cylinder(m,b+length*bell.y,b+(length+.044f)*bell.y,.041f,.038f,9,.63f);
        }
        if(glm::dot(radial,up)<-.16f && (exposed || j%2))
            whiskers(m,grit,b+.143f*r*radial,scale*grit.range(.091f,.33f),exposed?4:2,.037f);
    }
    if(exposed) {
        // Two crushed stays still clamp a section of the original lagging.
        auto sleeve=geo::frameFromY(path[6],path.back()-path[5],up);
        for(float h:{-.157f,.011f}) {
            m.kind=kAnchor;
            geo::lathe(m,sleeve,{{.91f*r,h},{1.054f*r,h},{1.065f*r,h+.066f},
                        {.922f*r,h+.077f}},22,.61f,false);
        }
        // A torn gasket and a kinked service line leading away into silt.
        std::vector<vec3> gasket;
        for(int j=0;j<29;++j) {
            float a=.146f+j*.163f;
            float pull=geo::smooth01(18.f,28.f,float(j));
            vec3 radial=std::cos(a)*bell.x+std::sin(a)*bell.z;
            vec3 q=bell.o+radial*(r*1.097f)+bell.y*(.024f+.02f*std::sin(a*4));
            gasket.push_back(q+pull*(.109f*bell.y-.217f*up+.072f*dir));
        }
        m.kind=kScale;
        geo::tube(m,gasket,.013f,6,.54f);
        m.kind=kShackle;
        vec3 lug=path[6]+r*(-.63f*dir-.51f*up);
        geo::tube(m,{lug,lug+scale*(.23f*side-.13f*dir-.13f*up),
                    p(.84f,1.59f,.59f),p(.67f,1.74f,.38f),p(.42f,1.92f,.16f),p(.28f,2.07f,.087f),
                    p(.07f,2.22f,.044f),p(-.06f,2.41f,.042f),
                    p(-.81f,2.78f,.033f),p(-1.26f,2.67f,.042f),p(-1.93f,2.31f,-.14f)},.036f,9,.72f);
    }
    m.kind=kRail;
    geo::tube(m,{path[0],p(-2.94f,.59f,.19f),p(-1.3f,.51f,.39f),
                 p(-.08f,.67f,.45f),p(.62f,.65f,.1f),p(1.84f,.53f,-.16f)},r*.35f,8,.75f);
    for(float t:{-2.72f,-.53f}) {
        m.kind=kAnchor;
        bar(m,p(t,-.73f,-.13f),p(t,.89f,.14f),.16f,.22f,.57f,dir);
        bar(m,p(t,-.5f,-.1f),p(t,-.51f,.71f),.13f,.12f,.74f,dir);
    }
}

// Plates that stopped halfway down the hull. The lower corner curls
// out into a shadow beneath a strip of split riveted skin.
void peel(MeshData& m,float z0,float sign,float y0,float length,geo::Rng& rng) {
    using namespace hull::shape;
    auto at=[&](float t,float f) {
        float z=z0+t*length;
        float y=y0-.24f*t-.13f*std::sin(6.f*t)
              -f*(1.33f+.51f*std::sin(4.2f*t)+.27f*std::sin(13.f*t)+.13f*std::cos(29.f*t));
        float spread=(.38f+.74f*std::sin(3.14f*t))*f*f+.2f*f*std::sin(t*7.12f);
        return vec3(sign*(halfWidthAt(z-kZ0,y)+.028f+spread),y,z);
    };
    vec3 out{sign,0,0};
    for(int i=0;i<23;++i) {
        float s=i/23.f,t=(i+1)/23.f;
        m.kind=kSteel;
        for(int j=0;j<4;++j) {
            float u=j/4.f,v=(j+1)/4.f;
            if((i==6 || i==7 || i==17) && j==3)break;
            skin(m,at(s,u),at(s,v),at(t,v),at(t,u),out,.61f+.08f*j);
        }
        float v=i==6 || i==7 || i==17?.75f:1.f;
        m.kind=kShackle;
        bar(m,at(s,v),at(t,v),.084f,.087f,.77f,out);
        if(i%5==1 || i==22) {
            bar(m,at(t,0),at(t,.56f),.104f,.116f,.68f,out);
            bar(m,at(t,.56f),at(t,v),.099f,.112f,.69f,out);
            whiskers(m,rng,at(t,v)+out*.03f,1.13f,9);
        }
        if(i%2==0) {
            m.kind=kAnchor;
            vec3 a=at(t,.11f)+out*.026f;
            geo::cylinder(m,a,a+out*.057f,.045f,.036f,6,.63f);
        }
    }
    m.kind=kRail;
    geo::tube(m,{at(.08f,.84f),at(.18f,1)+out*.47f-up*.68f,
         at(.36f,1)+out*.57f-up*1.13f,at(.55f,1)+out*.52f-up*1.54f,
         at(.75f,1)+out*.4f-up*.63f,at(.94f,.89f)},.046f,6,.67f);
}

// Fragments are distributed in a narrow fan. Blades straddle the
// terrain instead of standing on a slightly different collision plane.
void scatter(MeshData& m,float x,float z,float angle,float extent,int count,geo::Rng& rng) {
    vec3 along{std::sin(angle),0,std::cos(angle)};
    vec3 across{along.z,0,-along.x};
    for(int i=0;i<count;++i) {
        float u=rng.signedUnit(),v=rng.signedUnit()*(.32f+.18f*u);
        vec3 a=extent*(u*along+v*across);
        float px=x+a.x,pz=z+a.z;
        if(std::abs(px)<14.11f)continue;
        float j=angle+rng.signedUnit()*(.50f+.46f*std::abs(u));
        vec3 dir{std::sin(j),0,std::cos(j)},side{dir.z,0,-dir.x};
        auto at=[&](float d,float s,float y) {
            vec3 shift=d*dir+s*side;
            return floorAt(px+shift.x,pz+shift.z,y);
        };
        float r=rng.range(.046f,.31f)*(1.f-.31f*std::abs(u));
        if(i%6==0) {
            float w=rng.range(.24f,.86f),len=rng.range(.65f,2.04f);
            float angleUp=rng.range(.08f,.63f);
            m.kind=i%4==0?kSteel:kPromenade;
            vec3 l=at(-len,-w,-.19f),h=at(-len*.87f,w,.06f);
            for(int k=0;k<4;++k) {
                float t=(k-1)*.5f*len;
                vec3 a1=at(t,-w*rng.range(.51f,1.11f),k==3?-.12f:angleUp*.4f);
                vec3 b1=at(t+rng.signedUnit()*.18f,w*rng.range(.77f,1.17f),k==3?.02f:angleUp);
                skin(m,l,h,b1,a1,up,.72f);
                bar(m,h,b1,.082f,.066f,.66f,up);
                l=a1;h=b1;
            }
        } else if(i%7==1) {
            m.kind=(i%2==1)?kAnchor:kTimber;
            vec3 mid=at(0,-.14f,1.4f*r);
            bar(m,at(-r*8,0,-.08f),mid,.119f,.17f,.71f,up);
            bar(m,mid,at(r*6,.145f,-.09f),.119f,.17f,.68f,up);
        } else {
            m.kind=(i%5)?kAnchor:kRock;
            geo::blob(m,at(0,0,-.05f*r),r*vec3(1.44f,.93f,1.63f),.64f,rng.nextU32(),3,5,.74f);
        }
    }
}

// Loose bundles are continuous in world space and half-buried at both ends.
void wire(MeshData& m,vec3 a,vec3 b,float radius,uint32_t seed) {
    geo::Rng rng(seed);
    vec3 side=glm::normalize(glm::cross(up,b-a));
    for(int j=0;j<3;++j) {
        std::vector<vec3> path;
        for(int i=0;i<=24;++i) {
            float u=i/24.f;
            vec3 p=glm::mix(a,b,u)+side*(.14f*j+.85f*std::sin(u*8.63f+.29f*j)+.32f*std::sin(u*17.f+.21f*j));
            float h=i==0||i==24?-.16f:radius+.011f*j+.22f*geo::smooth01(.47f,.84f,std::sin(u*21.f+j*.38f));
            path.push_back(floorAt(p.x,p.z,h));
        }
        m.kind=j==0?kSteel:kShackle;
        geo::tube(m,path,radius*rng.range(.68f,1.17f),6,.61f);
    }
}

struct Conduit {float x,z,angle,size;};
constexpr Conduit pipes[]={{24.17f,126.21f,.88f,1.14f},{17.93f,139.26f,.67f,.97f},
                           {-20.1f,100.75f,-.96f,.94f},{-16.8f,130.1f,-.79f,1.31f},
                           {17.82f,77.74f,1.18f,.84f}};
} // namespace

MeshData build() {
    geo::Rng rng(197657u);
    MeshData m;
    for(int i:{0,1})panel(&m,nullptr,i,rng);
    for(auto r:pipes)manifold(&m,nullptr,r.x,r.z,r.angle,r.size);
    peel(m,124.41f,1,8.73f,8.23f,rng);
    peel(m,135.22f,1,6.19f,4.39f,rng);
    peel(m,91.72f,-1,7.27f,5.76f,rng);
    scatter(m,20.11f,128.21f,1.19f,6.6f,68,rng);
    scatter(m,21.37f,135.23f,.91f,8.75f,85,rng);
    scatter(m,29.87f,136.33f,1.17f,6.55f,49,rng);
    scatter(m,17.37f,140.71f,.43f,6.3f,39,rng);
    scatter(m,18.67f,78.45f,1.07f,5.23f,48,rng);
    scatter(m,-20.51f,96.77f,-1.03f,7.13f,71,rng);
    scatter(m,-17.27f,131.52f,-.9f,5.28f,58,rng);
    wire(m,{15,0,125},{29.53f,0,130.12f},.055f,369u);
    wire(m,{17,0,137},{28.3f,0,138.84f},.039f,148u);
    wire(m,{-14.5f,0,94},{-25.3f,0,102.28f},.07f,2377u);
    return m;
}

wreck_contact::Hit contact(vec3 p) {
    static const auto groups=[] {
        std::array<Group,2+std::size(pipes)> g;
        geo::Rng rng(197657u);
        for(int i:{0,1})panel(nullptr,&g[i],i,rng);
        int i=2;
        for(auto r:pipes) {
            manifold(nullptr,&g[i],r.x,r.z,r.angle,r.size);
            ++i;
        }
        return g;
    }();
    wreck_contact::Hit hit;
    for(const auto& g:groups)g.sample(p,hit);
    return hit;
}
} // namespace slide
