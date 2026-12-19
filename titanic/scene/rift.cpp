#include "scene/rift.hpp"
#include "scene/oxide.hpp"
#include "scene/promenade.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/hull.hpp"
#include <algorithm>
#include <cmath>

namespace rift {
using namespace hull::shape;
using namespace surface_kind;
using glm::vec3;
namespace {
float pulse(float v,float rise,float peak,float shoulder,float end) {
    return geo::smooth01(rise,peak,v)*(1.f-geo::smooth01(shoulder,end,v));
}
float weight(float y) {
    return geo::smooth01(10.8f,21.f,y);
}
}

// The intact centre line resists the failure of the outboard framing.
// Along one flank the break spreads forward, on the other the section
// beside the after uptake gives way. The very end rolls down to port.
float sag(float x,float z) {
    if(z<=57.f || z>=155.f)return 0.f;
    const float u=std::abs(x);
    const float edge=geo::smooth01(6.3f,12.3f,u);
    float drop=0.f;
    if(edge>0.f) {
        const float l=z+.31f*(12.1f-std::min(u,12.1f));
        if(x>0.f) {
            drop=.58f*pulse(l,58.f,64.f,65.f,69.f)
                +1.88f*pulse(l,65.f,74.7f,79.1f,88.7f)
                +.76f*pulse(l,83.f,96.1f,100.4f,110.f)
                +3.83f*pulse(l,120.f,127.5f,130.4f,141.2f)
                +1.61f*geo::smooth01(133.f,144.f,l);
        } else {
            drop=1.16f*pulse(l,57.f,66.f,67.3f,76.f)
                +2.87f*pulse(l,81.f,93.5f,96.4f,106.3f)
                +1.94f*pulse(l,105.f,117.6f,121.2f,134.f)
                +3.28f*geo::smooth01(124.f,141.f,l);
        }
        // A few hard kinks along failing frame lines sit inside the
        // much wider, slowly varying depression. No per-vertex jitter.
        const float fold=.050f*std::sin(l*1.28f+x*.33f)+.047f*std::sin(l*.54f-x*.27f);
        drop*=edge*(1.f+fold);
    }
    drop+=1.73f*geo::smooth01(139.1f,145.f,z)*(1.f-.48f*edge);
    return drop*(1.f-geo::smooth01(149.f,155.f,z));
}

float height(float y,float x,float z) {
    return y-weight(y)*sag(x,z);
}

void settle(MeshData& mesh) {
    // F(x,y,z) = (x, y - w(y)*d(x,z), z). Transport the normal by
    // det(J) * inverse(transpose(J)), exploiting the unchanged X/Z.
    // The positive vertical derivative is checked in bow_survey.
    for(auto& v:mesh.vertices) {
        auto& p=v.position;
        if(p.y<=10.8f || p.z<=57.f || p.z>=155.f)continue;
        float drop=sag(p.x,p.z);
        if(drop<=0.f)continue;
        const float e=.02f, w=weight(p.y);
        const float dx=w*(sag(p.x+e,p.z)-sag(p.x-e,p.z))/(2.f*e);
        const float dz=w*(sag(p.x,p.z+e)-sag(p.x,p.z-e))/(2.f*e);
        const float sy=1.f-drop*(weight(p.y+e)-weight(p.y-e))/(2.f*e);
        const auto n=v.normal;
        v.normal=glm::normalize(vec3(sy*n.x+dx*n.y,n.y,sy*n.z+dz*n.y));
        p.y-=w*drop;
    }
}

using namespace wreck_detail;

// The torn margin is sampled by both the roof skin and the bent lip.
// Abrupt folds at the ends expose several transverse channels below it.
float edgeInset(float side,float s) {
    const Opening g=opening(side);
    float t=(s-g.first)/(g.last-g.first);
    if(t<=0.f || t>=1.f)return 0.f;
    float rib=std::sin(17.3f*t+.37f*side);
    float shred=.29f+.43f*rib+.106f*std::sin(6.37f*s)+.19f*std::cos(2.14f*s);
    return (1.7f+shred)*pulse(t,0.f,.085f,.875f,1.f)
          +.32f*pulse(t,.18f,.35f,.45f,.59f);
}
float edgeWidth(float side,float s) {
    return boatDeckHalf(s)-edgeInset(side,s);
}

void cutEdge(MeshData& m,const std::vector<float>& rows,float side,MeshData* crust) {
    auto g=opening(side);
    const vec3 up(0,1,0),out(side,0,0);
    auto at=[&](float s,float down,float inset=0.f) {
        const float x=edgeWidth(side,s)-inset;
        const float u=x/boatDeckHalf(s);
        return vec3(side*x,21.f+.22f*(1.f-u*u)-down,s+kZ0);
    };
    float saved=m.kind;
    geo::Rng rng(side>0?94861u:12472u), crustRng(side>0?3758u:3982u);
    for(size_t i=0;i+1<rows.size();++i) {
        float a=rows[i],b=rows[i+1],s=.5f*(a+b);
        if(s<g.first || s>g.last) continue;
        m.kind=kAnchor;
        // The exposed vertical web meets the underside of the deck.
        auto across=at(b,0)-at(a,0);
        auto normal=side*glm::normalize(glm::cross(up,across));
        skin(m,at(a,0),at(b,0),at(b,1.34f),at(a,1.34f),normal,.47f);
        m.kind=kPromenade;
        skin(m,at(a,0),at(b,0),at(b,.22f,-.08f),at(a,.22f,-.08f),normal,.74f);
        bar(m,at(a,.23f),at(b,.23f),.085f,.14f,.43f,up);
        if(i%3!=0)oxide::margin(crust,crustRng,at(a,1.32f),at(b,1.32f),out,.097f,1.04f);
        if(i%2) {
            bar(m,at(a,.91f,.01f),at(a,.12f,-.09f),.085f,.11f,.57f);
            whiskers(m,rng,at(a,.22f,-.09f),.58f,4);
        }
        const float wide=side>0.f?1.f:.83f;
        float open=std::min(edgeInset(side,s)/1.5f,1.f);
        // A few wide sheared sheets remain attached at the root. Bend
        // adjacent strips together rather than randomising every strip.
        float rel=(s-g.first)/(g.last-g.first);
        int plate=rel<.19f?0:rel<.37f?1:rel<.53f?2:rel<.79f?3:4;
        if(plate!=1 && open>.08f) {
            constexpr float reaches[5]={.75f,0.f,1.26f,1.59f,.56f};
            constexpr float pitch[5]={.83f,0.f,-.59f,.53f,-.21f};
            auto bend=[&](float station) {
                float fraction=(station-g.first)/(g.last-g.first);
                float lift=pitch[plate]+.24f*std::cos(15.f*fraction)+.13f*std::sin(station*3.8f);
                float q=wide*reaches[plate]*(.84f+.22f*std::sin(18.f*fraction)
                    +.114f*std::cos(station*5.3f)+.055f*std::cos(station*11.67f));
                return (out-up*lift)*q;
            };
            vec3 a0=at(a,.072f),b0=at(b,.072f);
            vec3 a1=a0+bend(a),b1=b0+bend(b);
            if(rng.next()<.09f)a1-=.34f*out;
            skin(m,a0,b0,b1,a1,up,.77f);
            skin(m,a0-up*.048f,b0-up*.048f,b1-up*.048f,a1-up*.048f,-up,.51f);
            skin(m,a1,b1,b1-up*.048f,a1-up*.048f,out,.68f);
            oxide::margin(crust,crustRng,a1,b1,out,.111f,1.44f,true);
            if(i%7==1) {
                oxide::seam(crust,crustRng,a0,a1,up,.062f);
                oxide::seam(crust,crustRng,a0-.048f*up,a1-.048f*up,-up,.056f);
            }
            if(i%6==0)bar(m,a0-.08f*up,a1-.08f*up,.104f,.14f,.69f);
        }
    }
    m.kind=saved;
}

// A truncated A-deck corridor, closed inboard and at both ends. The
// black backing is several metres behind the ruptured frames. This is
// a crushed structural bay, distinct from the accessible B-64 portal.
void gallery(MeshData& m,Opening gap,MeshData* crust) {
    const float side=gap.side,lo=gap.first,hi=gap.last;
    const int bays=side>0.f?5:3;
    auto at=[&](float s,float y,float depth=0.f) {
        return vec3(side*(aDeckHalf(s)-depth),y,kZ0+s);
    };
    const vec3 out(side,0,0),up(0,1,0),aft(0,0,1);
    float saved=m.kind;
    geo::Rng rng(side>0.f?65841u:9675u), crustRng(side>0.f?4821u:5592u);
    auto bent=[&](vec3 p) {return promenade::bend(p,side);};
    constexpr float floor=16.985f,top=19.83f,back=3.24f;
    for(int i=0;i<bays*5;++i) {
        float a=lo+(hi-lo)*i/(5*bays), b=lo+(hi-lo)*(i+1)/(5*bays);
        m.kind=kShackle;
        skin(m,at(a,floor,back),at(b,floor,back),at(b,top,back),at(a,top,back),out,.29f);
        // The remaining overhang stays open between the transverse beams.
        const float lip0=std::max(0.f,edgeInset(side,a)-.21f);
        const float lip1=std::max(0.f,edgeInset(side,b)-.21f);
        skin(m,at(a,top,lip0),at(b,top,lip1),at(b,top,back),at(a,top,back),-up,.39f);
        m.kind=kDeck;
        skin(m,at(a,floor,-.04f),at(b,floor,-.04f),at(b,floor,back),at(a,floor,back),up,.52f);
        m.kind=kPromenade;
        float edge=.04f+rng.range(.02f,.33f);
        if(i%7!=1)skin(m,at(a,floor),at(b,floor),at(b,floor+edge*.7f,-.1f),
                         at(a,floor+edge,-.03f),out,.58f);
        const float torn=.19f+.09f*std::sin(std::sqrt(std::abs(a-lo))*3.f)+rng.range(.03f,.13f);
        skin(m,at(a,top),at(b,top),at(b,top-torn*.7f,-.18f),at(a,top-torn,-.08f),out,.74f);
        const vec3 l=bent(at(a,top-torn,-.08f)), r=bent(at(b,top-torn*.7f,-.18f));
        oxide::margin(crust,crustRng,l,r,out,.13f,1.66f,true);
        if(i%4!=2) oxide::margin(crust,crustRng,bent(at(a,floor)),bent(at(b,floor)),out,.088f,.78f);
        if(i%3==0) oxide::seam(crust,crustRng,bent(at(a,floor,.16f)),bent(at(a,floor,1.7f)),up,.072f);
    }
    for(float s:{lo,hi}) {
        m.kind=kSteel;
        skin(m,at(s,floor),at(s,top),at(s,top,back),at(s,floor,back),s==lo?aft:-aft,.58f);
    }
    // Cross beams continue into shadow. Some retain a knee; others
    // have lost their middle section, leaving splintered stubs.
    for(int j=0;j<=bays;++j) {
        const float s=lo+2.2f*j;
        m.kind=kAnchor;
        bar(m,at(s,floor,back-.07f),at(s,top,back-.09f),.12f,.16f,.51f);
        bar(m,at(s,top-.13f,back),at(s,top-.13f,-.33f),.14f,.22f,.44f);
        bar(m,at(s,top-.26f,back),at(s,top-.26f,-.39f),.26f,.06f,.72f);
        // Two upper chords, one split and twisted out of plane.
        float curl=j==1?-1.12f:j==3?1.45f:rng.range(-.65f,1.05f);
        auto root=at(s,20.83f,3.05f), elbow=at(s,20.81f,.68f);
        auto tip=at(s+.23f*curl,20.78f+curl,-rng.range(.2f,1.25f));
        bar(m,root,elbow,.13f,.21f,.53f);
        bar(m,root+up*.093f,elbow+up*.093f,.24f,.047f,.81f);
        bar(m,elbow,tip,.13f,.2f,.74f);
        bar(m,elbow+up*.10f,tip+up*.10f,.22f,.041f,.73f);
        bar(m,elbow,at(s,19.59f,.15f),.12f,.19f,.42f);
        if(j%2==0)bar(m,elbow,at(s,19.6f,1.83f),.12f,.12f,.61f);
        else whiskers(m,rng,tip,.75f,4);
        const auto foot=at(s,16.96f,.07f),head=at(s,19.76f,.06f);
        const float lean=rng.signedUnit()*.67f;
        const auto kink=at(s+lean,18.25f,rng.range(-.72f,.22f));
        m.kind=kSteel;
        if(j==0 || j==bays)bar(m,foot,head,.23f,.20f,.48f);
        else if(j%2) {
            bar(m,foot,kink,.14f,.16f,.78f);
            bar(m,kink,head,.14f,.16f,.67f);
            bar(m,kink+out*.09f,head+out*.09f,.26f,.042f,.87f);
            bar(m,glm::mix(kink,head,.42f),at(s,top-.17f,.99f),.08f,.14f,.71f);
        } else {
            bar(m,foot,glm::mix(foot,kink,.38f),.17f,.14f,.75f);
            bar(m,head,glm::mix(head,kink,.38f),.13f,.18f,.73f);
        }
        oxide::margin(crust,crustRng,bent(at(s,top-.26f,-.38f)),bent(at(s,top-.26f,.22f)),out,.114f,1.03f);
        oxide::seam(crust,crustRng,bent(head+out*.068f),bent(glm::mix(head,j==0 || j==bays?foot:kink,.35f)+out*.068f),out,.087f);
        oxide::seam(crust,crustRng,bent(foot+out*.065f),bent(glm::mix(foot,j==0 || j==bays?head:kink,.35f)+out*.065f),out,.083f);
        oxide::seam(crust,crustRng,bent(elbow+up*.096f),bent(tip+up*.096f),up,.098f);
    }
    // Split and twisted pipes cross the sill, with a fallen section
    // of walkway still wedged inside one bay. Behind it, ribs recede
    // under the intact deck. Leave the other bays open to the light.
    for(int j=0;j<bays;++j) {
        float s=lo+2.2f*j;
        m.kind=kShackle;
        for(int k=0;k<3;++k) {
            float d=.91f+.94f*k;
            bar(m,at(s,17.04f,d),at(s+2.2f,17.04f,d),.14f,.13f,.54f,up);
        }
        if(j==0 || j==3) {
            vec3 a=at(s+.18f,19.39f,2.84f),b=at(s+2.23f,18.7f,2.79f);
            vec3 c=at(s+1.59f,17.19f,.48f),d=at(s-.18f,17.55f,.24f);
            m.kind=kSteel;
            skin(m,a,b,c,d,out+up,.72f);
            for(int n=0;n<4;++n) {
                float f=n/3.f;
                bar(m,glm::mix(a,b,f)+out*.08f,glm::mix(d,c,f)+out*.07f,.11f,.12f,.75f);
            }
            whiskers(m,rng,d+.04f*out,.43f,6);
        }
        if(j==2) {
            m.kind=kAnchor;
            bar(m,at(s+.07f,17.15f,1.51f),at(s+1.64f,19.4f,.28f),.24f,.17f,.76f);
            auto a=at(s+.09f,19.22f,.19f),b=at(s+.71f,17.42f,1.70f);
            geo::tube(m,{a,at(s-.56f,18.39f,-.32f),at(s-.39f,17.61f,-.13f),b},.072f,7,.63f);
        }
        for(int i=0;i<5;++i) {
            float u=s+rng.range(.13f,2.12f);
            float d=rng.range(.31f,2.26f);
            float w=rng.range(.047f,.165f);
            m.kind=i%3==0?kDrift:kAnchor;
            geo::blob(m,at(u,17.f,d),vec3(w*1.41f,w,w*1.85f),.46f,rng.nextU32(),3,5,.52f);
        }
    }
    m.kind=kSteel;
    for(int i=0;i<2;++i) {
        const float anchor=lo+.18f+(i==1?2.4f:0.f);
        const float end=hi-.44f-.63f*i;
        std::vector<vec3> pipe;
        for(int n=0;n<=28;++n) {
            float u=n/28.f,f=4.f*u*(1.f-u);
            pipe.push_back(at(anchor+(end-anchor)*u,19.55f-(i?1.18f:3.06f)*f,
                              (.24f-.91f*f)*(i?1.4f:1.f)));
        }
        geo::tube(m,pipe,i?.038f:.074f,7,i?.54f:.27f);
        for(int n:{1,9,23})geo::cylinder(m,pipe[n],pipe[n]+.18f*glm::normalize(pipe[n+1]-pipe[n]),
                                             .098f,.098f,8,.74f);
    }
    m.kind=saved;
}

// Relieved scuttle surrounds on the surviving C-deck belt. The openings
// and barrels belong to the wall. Trim is a separate batch so its lower
// edge can be followed by the same displacement as the plate.
void appendPortTrim(MeshData& mesh,MeshData* crust) {
    MeshData trim;
    geo::Rng rng(94283u), crustRng(93813u);
    vec3 up{0,1,0};
    for(float side:{-1.f,1.f})for(int row=0;row<2;++row) {
        float y=row?13.1f:11.9f;
        int i=0;
        for(float s=kSuperstructureS0+2.2f+row*1.1f;s<kBreakS-1.2f;s+=2.2f,++i) {
            auto gap=opening(side);
            if(s<gap.first-4.4f || s>gap.last+4.4f)continue;
            geo::Frame f;
            f.o={side*(superHalf(s)+.027f),y,kZ0+s};
            f.x={0,0,-side};
            f.y=up;
            f.z={side,0,0};
            bool lost=(i+row*3)%7==0;
            oxide::scuttle(crust,crustRng,f,lost);
            trim.kind=kAnchor;
            if(!lost) {
                geo::ring(trim,f,.252f,.252f,.049f,14,5,.84f);
                for(int j=0;j<6;++j) {
                    float a=geo::kTwoPi*j/6.f;
                    vec3 p=f.point({.265f*std::cos(a),.265f*std::sin(a),.04f});
                    geo::cylinder(trim,p,p+f.z*.045f,.032f,.029f,5,.59f);
                }
            }
            // Only part of the eyebrows survived. Ends point down,
            // shedding rust and sediment in narrow curtains.
            if((i+row)%4) {
                std::vector<vec3> path;
                for(int j=0;j<=9;++j) {
                    float a=-.18f+3.52f*j/9;
                    path.push_back(f.point({.355f*std::cos(a),.34f*std::sin(a),.09f}));
                }
                trim.kind=kSteel;
                geo::tube(trim,path,.042f,5,.78f);
                for(int j:{0,9}) {
                    if(rng.next()<.45f)continue;
                    float scale=rng.range(.19f,.86f);
                    auto root=glm::mix(path[j],path[j?8:1],rng.next()*.83f);
                    const vec3 to=glm::mix(root,path[j?8:1],.58f);
                    oxide::margin(crust,crustRng,root,to,f.z,.074f,scale*1.39f);
                }
            }
            if((i+row*2)%5==2 && !lost) {
                vec3 hinge=f.point({.26f,0,.04f});
                geo::Frame cover=f;
                float tilt=rng.range(.78f,1.81f);
                cover.x=f.x*std::cos(tilt)-f.z*std::sin(tilt);
                cover.z=glm::cross(cover.x,cover.y);
                cover.o=hinge-cover.x*.214f-up*.028f;
                trim.kind=kShackle;
                geo::cylinder(trim,cover.o-.025f*cover.z,cover.o+.022f*cover.z,.211f,.214f,12,.64f);
                trim.kind=kSteel;
                geo::ring(trim,cover,.19f,.19f,.034f,12,5,.54f);
                bar(trim,hinge-up*.139f,hinge+up*.136f,.085f,.099f,.62f);
                whiskers(trim,rng,cover.o-up*.2f,.52f,4,.061f);
            }
        }
    }
    settle(trim);
    mesh.append(trim);
}
} // namespace rift
