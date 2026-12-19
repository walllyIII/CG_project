#include "scene/oxide.hpp"
#include "scene/rift.hpp"
#include "scene/wreck_detail.hpp"

#include <algorithm>
#include <cmath>

namespace oxide {
namespace {
using glm::vec3;
using geo::Rng;
const vec3 up{0,1,0};

vec3 settled(vec3 p) {
    p.y=rift::height(p.y,p.x,p.z);
    return p;
}

uint32_t emit(MeshData& m, vec3 p, vec3 n, float u, float v, float age) {
    auto a=geo::vertex(p,n,{u,v},age);
    a.kind=surface_kind::kScale;
    m.vertices.push_back(a);
    return uint32_t(m.vertices.size()-1);
}

void link(MeshData& m,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    const auto& v=m.vertices;
    const auto n=glm::cross(v[b].position-v[a].position,v[c].position-v[a].position);
    if(glm::dot(n,v[a].normal+v[b].normal+v[c].normal)<0.f) std::swap(b,d);
    m.indices.insert(m.indices.end(),{a,b,c,a,c,d});
}

// Crenellated sheets grow over the edge in patches, shedding fragments.
// The two sides bite back into the steel. The crown has its own ridge.
void scale(MeshData& m, Rng& rng, vec3 a, vec3 b, vec3 n, float width, int slices, float age) {
    if(glm::length(b-a)<.003f) return;
    const vec3 axis=glm::normalize(b-a);
    const vec3 tangent=glm::cross(n,axis);
    if(glm::dot(tangent,tangent)<.0001f) return;
    const vec3 v=glm::normalize(tangent);
    n=glm::cross(axis,v);
    const float skew=.43f*rng.signedUnit();
    float phase=rng.next()*geo::kTwoPi;
    for(int i=0;i<=slices;++i) {
        const float t=float(i)/slices;
        float neck=(.36f+.43f*std::sin(t*3.14f))*(1.f+.26f*std::sin(12.f*t+phase)+.15f*rng.signedUnit());
        const auto centre=glm::mix(a,b,t)+v*width*(skew*std::sin(t*4.73f)+.16f*rng.signedUnit());
        for(int j=0;j<5;++j) {
            float theta=1.88f*(j*.5f-1.f);
            float r=neck*width*rng.range(.66f,1.38f);
            vec3 normal=n*std::cos(theta)+v*std::sin(theta);
            auto p=centre+v*(std::sin(theta)*r*1.22f)+n*(std::cos(theta)*r*.78f)
                         +axis*(.19f*width*rng.signedUnit());
            const auto k=emit(m,p,normal+axis*.37f*rng.signedUnit(),t,.17f+.38f*std::cos(theta),age);
            if(i && j) link(m,k-6,k-5,k,k-1);
        }
    }
}

// A porous pendant has a spreading root, a bent neck and several swollen
// lobes. The shortest growths are blunt. A few spines split as they fall.
void pendant(MeshData& m,Rng& rng,vec3 root,vec3 front,float span,float r,float wear,bool branch) {
    constexpr int sides=5;
    const int rings=branch?4:std::clamp(int(4.f+span*5.6f),5,10);
    vec3 side=glm::cross(front,up);
    float phase=rng.range(0.f,geo::kTwoPi);
    float flutes[sides];
    for(float& f:flutes) f=rng.range(.73f,1.31f);
    vec3 axis=front*rng.range(.24f,1.24f)+side*rng.signedUnit();
    vec3 tip{},fork{};
    const bool blunt=rng.next()<.43f;
    for(int j=0;j<rings;++j) {
        float t=float(j)/(rings-1);
        vec3 centre=root-up*(t*span)+axis*(t*r)
                         +side*(std::sin(t*7.34f+phase)-std::sin(phase))*(r*.33f)
                         +front*(r*std::sin(t*3.14f)*.59f);
        if(j==rings/2) fork=centre;
        tip=centre;
        float radius=(j==0?1.54f:(1.06f-.65f*t)*rng.range(.59f,1.28f))*
                     (.94f+.16f*std::sin(13.f*t+phase));
        if(j==rings-1) radius=blunt?.32f:.10f;
        for(int k=0;k<sides;++k) {
            float u=float(k)/sides;
            float a=phase+geo::kTwoPi*u+.68f*t;
            vec3 dir=front*std::cos(a)+side*std::sin(a);
            auto p=centre+dir*(r*radius*flutes[k]*rng.range(.71f,1.27f))
                +up*(rng.signedUnit()*std::min(.21f*r,.21f*span/rings));
            emit(m,p,dir+up*(.46f*rng.signedUnit()-.25f*t),u,t,wear);
        }
        if(j) {
            const auto k=uint32_t(m.vertices.size()-sides);
            for(int i=0;i<sides;++i) {
                auto a=k+i, b=k+(i+1)%sides;
                link(m,a-sides,b-sides,b,a);
            }
        }
    }
    const uint32_t end=emit(m,tip-up*(r*(blunt?.19f:.56f)),-up,.5f,1.f,wear);
    for(uint32_t i=0;i<sides;++i) {
        const auto a=end-sides+i,b=end-sides+(i+1)%sides;
        const auto d=glm::cross(m.vertices[a].position-m.vertices[end].position,
                                m.vertices[b].position-m.vertices[end].position);
        if(d.y<0.f)m.indices.insert(m.indices.end(),{a,b,end});
        else m.indices.insert(m.indices.end(),{b,a,end});
    }
    if(!branch && span>.44f && rng.next()<.47f)
        pendant(m,rng,fork+side*(r*.57f),side,span*rng.range(.28f,.68f),r*.57f,wear*.83f,true);
}

// Severed plies still share a continuous root. The creases and bare
// edges cast their own shadows instead of painting black cracks on top.
void peel(MeshData& m,Rng& rng,vec3 a,vec3 b,vec3 out,float length) {
    auto d=b-a;
    vec3 tip=out*rng.range(-.24f,.40f)-up*rng.range(.37f,.98f);
    const auto fold=length*tip;
    const auto prev=m.kind;
    m.kind=surface_kind::kShackle;
    auto p=a+.27f*fold+out*.052f, q=b+.16f*fold+out*.064f;
    auto edge=p+.67f*fold+.29f*d, end=q+.47f*fold+.08f*d;
    wreck_detail::skin(m,a,b,q,p,out,.77f);
    m.kind=surface_kind::kSteel;
    wreck_detail::skin(m,p,q,end,edge,out,.82f);
    if(rng.next()<.68f) {
        auto torn=glm::mix(p,q,.61f)+fold*rng.range(.67f,1.12f)-out*.037f;
        wreck_detail::skin(m,p,glm::mix(p,q,.5f),torn,edge,out,.66f);
    }
    m.kind=prev;
}

} // namespace

void margin(MeshData* batch,Rng& rng,vec3 a,vec3 b,vec3 out,float width,float reach,bool torn) {
    if(!batch) return;
    auto& m=*batch;
    a=settled(a);b=settled(b);
    if(glm::length(a-b)<.016f) return;
    float scaleAge=rng.range(.23f,.86f);
    const float w=width*rng.range(.44f,.96f);
    float zone=geo::vnoise2(a.z*1.24f+a.x*.47f,a.y*.42f);
    if(torn && rng.next()<.49f) peel(m,rng,a,b,out,.19f+reach*rng.range(.07f,.64f));
    if(zone>.41f || rng.next()<.22f) scale(m,rng,a,b,out,w,4,scaleAge);
    if(zone<.30f && rng.next()<.77f) return;
    const vec3 side=glm::cross(out,up);
    int count=(zone>.58f ? 4:2)+(rng.next()<.55f?1:0);
    float centre=rng.range(.18f,.82f);
    for(int i=0;i<count;++i) {
        float t=std::clamp(centre+rng.signedUnit()*.43f,.035f,.965f);
        auto root=glm::mix(a,b,t)+out*(.28f*w);
        float length=reach*(.33f+.74f*zone)*rng.range(.11f,1.13f)*(i==0?1.f:.86f);
        float r=w*rng.range(.19f,.49f);
        pendant(m,rng,root+up*r*.32f,out,length,std::min(r,.27f*length),rng.range(.25f,1.f),false);
        if(i==0) scale(m,rng,root-side*w,root+side*w,out,.87f*w,5,scaleAge*.79f);
    }
}

void seam(MeshData* batch,Rng& rng,vec3 low,vec3 high,vec3 out,float width) {
    if(!batch) return;
    vec3 a=settled(low),b=settled(high);
    int count=std::clamp(int(glm::length(b-a)/.079f),3,18);
    scale(*batch,rng,a,b,out,width,count,rng.range(.24f,.78f));
}

void scuttle(MeshData* batch,Rng& rng,const geo::Frame& f,bool lost) {
    if(!batch) return;
    const float start=rng.range(.15f,2.47f);
    int n=lost?5:(rng.next()<.53f?9:14);
    const float step=geo::kTwoPi/18.f;
    auto at=[&](float a) {
        float r=(lost?.264f:.266f)+.009f*std::sin(5.f*a);
        return f.point({r*std::cos(a),r*std::sin(a),lost?-.018f:.031f});
    };
    float w=rng.range(.027f,.056f);
    for(int j=0;j<n;++j) {
        auto a=at(start+j*step),b=at(start+(j+1)*step);
        if(rng.next()<.24f) continue;
        if(a.y<f.o.y-.021f && rng.next()<.29f)
            margin(batch,rng,a,b,f.z,w,rng.range(.13f,.47f));
        else scale(*batch,rng,settled(a),settled(b),f.z,w,2,rng.range(.23f,.91f));
    }
    // Skin pulling away below the lower joint with leached scale on
    // either side. The stream runs from the rim towards the next lap.
    if(rng.next()<.63f) {
        float x=rng.signedUnit()*.16f;
        auto p=f.point({x,-.246f,-.015f});
        auto q=p-up*rng.range(.19f,.83f)+f.x*(.044f*rng.signedUnit());
        seam(batch,rng,p,q,f.z,rng.range(.036f,.072f));
        if(!lost) seam(batch,rng,p+.083f*f.x,glm::mix(p,q,.63f)+.067f*f.x,f.z,.038f);
    }
}
} // namespace oxide
