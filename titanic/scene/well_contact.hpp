#pragma once
#include "scene/bridge_layout.hpp"
#include "scene/wreck_contact.hpp"
#include <iterator>

// Contact proxies for major steelwork only. Keep them independent of
// the carved cargo void: the mast and raised lips still exist inside
// the two entrance prisms. Fine stays and flakes don't snag a diver.
namespace well {
inline wreck_contact::Hit contact(vec3 p) {
    wreck_contact::Hit hit;
    if(p.z<29.f || p.z>59.f || p.y<6.1f || p.y>22.6f || std::abs(p.x)>13.f)return hit;
    using Group=wreck_contact::Group;
    static const auto bodies=[] {
        const vec3 up(0,1,0),side(1,0,0);
        std::array<Group,16> g;
        int i=0;
        for(auto h:cargo) {
            auto& rim=g[i++];
            const float x=h.halfX;
            const float s=h.center;
            // A solid return between the deck and the underside of
            // its beams. The rest of the cargo hold remains open.
            for(float sign:{-1.f,1.f}) {
                rim.add(point(h.first(),x*sign,.22f),point(h.last(),x*sign,.22f),up,.89f,.14f);
                const float edge=s+h.halfS*sign;
                rim.add(point(edge,-x,.21f),point(edge,x,.21f),up,.86f,.14f);
                rim.add(point(h.first(),sign*3.99f,-.063f),point(h.last(),sign*3.99f,-.063f),
                        up,.16f,2.f*(3.99f-x));
            }
        }
        // Hull collision uses large portal margins. Stop a camera just
        // under intact plating reaching the other side through that margin.
        auto& web=g[2];
        auto slab=[&](float s,float t) {
            web.add(point(s,0,-.075f),point(t,0,-.075f),up,.16f,11.24f,.001f);
        };
        slab(40.f,cargo[0].first());
        slab(cargo[0].last(),cargo[1].first());
        slab(cargo[1].last(),60.f);
        for(size_t j=1;j<std::size(stations);++j) {
            float a=stations[j-1],b=stations[j];
            const float size=radius(a)+radius(b)+.028f;
            g[a<51.f?3:4].add(axis(a),axis(b),side,size,size);
        }
        g[4].add(axis(57.37f),axis(57.96f),side,1.94f,1.93f);
        auto& line=snappedBoom();
        for(size_t j=1;j<line.size();++j)g[3].add(line[j-1],line[j],up,.346f,.346f);
        g[5].add(boomHeel(),boomHead(),up,.44f,.44f);
        for(int j=0;j<4;++j) {
            auto post=posts[j];
            for(int k=0;k<4;++k) {
                const float width=.61f-.063f*k;
                g[6+j].add(post.at(k*.25f),post.at((k+1)*.25f),side,width,width);
            }
        }
        g[7].add(point(42.18f,-4.19f,.53f),point(42.18f,-2.39f,.53f),up,1.07f,1.39f);
        g[8].add(point(53.70f,3.86f,.56f),point(55.45f,3.86f,.56f),up,1.16f,1.62f);
        g[8].add(point(56.04f,1.29f,-.81f),point(55.95f,2.62f,.69f),{0,0,1},1.25f,.145f);
        // The main hull starts at the nominal bulkhead. Trace the three
        // lips and the bent brow forward of it too. Split port/starboard
        // so short probes into the hold reject those groups immediately.
        constexpr int bays=26;
        for(int tier=0;tier<3;++tier) {
            const float h=bridge::widthAtFront(tier);
            const float step=h*2.f/bays;
            for(int j=0;j<bays;++j) {
                auto& lip=g[10+2*tier+(j>=bays/2)];
                const float x=(j+.5f)*step-h;
                const auto p=bridge::edge(x,tier,h);
                const auto drop=.105f*up;
                lip.add(p-drop,bridge::crease(p,tier)-drop,side,step+.08f,.285f);
                if(tier==2) {
                    const auto knee=bridge::brow(p,h);
                    lip.add(p,knee,side,step+.08f,.195f);
                    lip.add(knee,bridge::crown(x,h),side,step+.08f,.176f);
                }
            }
        }
        return g;
    }();
    for(auto& group:bodies)group.sample(p,hit);
    return hit;
}

// Short range probes for the lamp rig and the player's interaction ray.
// The bound is conservative on either side of the circuit, so a ray
// starting outside the well cannot jump past the narrow spars.
inline float ray(vec3 origin,vec3 dir,float limit,vec3& normal) {
    float beginT=.001f,endT=limit;
    const vec3 low(-12.f,6.4f,30.f),high(12.f,22.f,58.f);
    for(int k=0;k<3;++k) {
        if(std::abs(dir[k])<1.e-6f) {
            if(origin[k]<low[k] || origin[k]>high[k])return 0.f;
        } else {
            float a=(low[k]-origin[k])/dir[k],b=(high[k]-origin[k])/dir[k];
            beginT=std::max(beginT,std::min(a,b));
            endT=std::min(endT,std::max(a,b));
        }
    }
    for(int i=0;i<144 && beginT<=endT;++i) {
        auto at=contact(origin+beginT*dir);
        if(at.inside>=-.003f) {normal=at.normal;return beginT;}
        beginT+=std::max(.007f,-at.inside*.97f);
    }
    return 0.f;
}
} // namespace well
