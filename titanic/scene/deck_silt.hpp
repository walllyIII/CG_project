#pragma once
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include <algorithm>
#include <cmath>

namespace deck_silt {
using glm::vec3;
// Windrows behind heavy fittings, in metres. Sample the actual camber even
// at the edge of a drift. The last ring is buried to avoid a visible skirt.
template<int n=22,int rings=5,class Bed>
void bank(MeshData& m,geo::Rng& rng,float x,float s,float rx,float rs,float height,Bed bed) {
    static_assert(n>=3 && rings>=2);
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
            float h=height*(.65f+.68f*crust)*(1.f-hull::shape::smoothstep(.06f,1.f,t))-.014f;
            vec3 norm=glm::normalize(vec3(u*height/rx*2.0f+rng.signedUnit()*.08f,1,
                                          v*height/rs*2.0f+rng.signedUnit()*.11f));
            auto vtx=geo::vertex(bed(xx,ss,h),norm,{xx,ss},crust);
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

} // namespace deck_silt
