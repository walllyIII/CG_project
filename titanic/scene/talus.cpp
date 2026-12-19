#include "scene/talus.hpp"
#include "engine/noise.hpp"
#include "scene/geo.hpp"
#include "scene/wreck_detail.hpp"

#include <algorithm>
#include <cmath>

namespace talus {
namespace {
using namespace surface_kind;
using V=glm::vec3;
using geo::Rng;
const V up(0,1,0);
float bed(float x,float z) { return noise::seabedHeight(x,z); }

void splat(Field& f,V p,float radius,float strength,float tail) {
    const float gx=(p.x-minX)*density-.5f, gz=(p.z-minZ)*density-.5f;
    const float inner=radius*density, reach=inner*(1.62f+tail);
    const int xl=std::max(0,int(gx-reach)),xh=std::min(width-1,int(gx+reach+1.f));
    const int zl=std::max(0,int(gz-reach)),zh=std::min(height-1,int(gz+reach+1.f));
    for(int z=zl;z<=zh;++z) for(int x=xl;x<=xh;++x) {
        const float dx=(x-gx)/inner,dz=(z-gz)/inner;
        float core=std::max(0.f,1.f-dx*dx-dz*dz);
        float along=(p.x>0?dx:-dx)*.86f+dz*.51f;
        float across=dz*.86f-(p.x>0?dx:-dx)*.51f;
        along=(along-tail*.37f)/(1.36f+.57f*tail);
        float plume=std::max(0.f,1.f-along*along-.64f*across*across);
        auto* q=f.pixels.data()+2*(z*width+x);
        q[0]=std::max(q[0],uint8_t(255*strength*core*core));
        q[1]=std::max(q[1],uint8_t(255*strength*plume));
    }
}

// Record the bottom-most scattered plate vertices. Never project the
// hull or the roofs directly onto the seafloor beneath the ship.
void contact(Field& field,const MeshData& displaced) {
    for(auto& v:displaced.vertices) {
        auto p=v.position;
        if(std::abs(p.x)<13.65f || p.y>5.5f || v.kind==kVoid || v.kind==kRusticle)continue;
        const float depth=p.y-bed(p.x,p.z);
        if(depth>.62f || depth<-.82f)continue;
        float t=1.f-geo::smooth01(.015f,.62f,std::abs(depth));
        if(t<.03f)continue;
        float r=v.kind==kRail?.16f:v.kind==kRock?.22f:.31f;
        splat(field,p,r,t,v.kind==kRock?.51f:1.82f);
    }
}

// Coarse, low rings of mud, elliptical in plan with a single broken
// crest. The outer edge cuts below the terrain, including on slopes.
// Kind 9 means the jet and walking depress them with the underlying bed.
void windrow(Field& field,V p,V axis,float length,float breadth,float rise,Rng& rng) {
    MeshData& m=field.rubble;
    const V side=glm::cross(up,axis);
    const float phi=rng.range(0,geo::kTwoPi);
    constexpr int n=14;
    auto base=uint32_t(m.vertices.size());
    auto vertex=[&](V at,V normal,float h,float age) {
        at.y=bed(at.x,at.z)+h;
        auto v=geo::vertex(at,normal,{at.x,at.z},age);
        v.kind=kSeabed;
        m.vertices.push_back(v);
    };
    vertex(p,up,rise,.89f);
    for(int j=1;j<=3;++j)for(int k=0;k<n;++k) {
        float a=geo::kTwoPi*k/n;
        float x=std::cos(a),z=std::sin(a);
        float skew=1.f+.13f*std::sin(3.f*a+phi)+.068f*std::cos(a*5.f-phi);
        float t=j==1?.40f:(j==2?.75f:1.f);
        float r=skew*t;
        V h=axis*(x*length*r)+side*(z*breadth*r);
        float d=j==3?-.097f:rise*(1.f-t*t)*(.78f+.17f*std::sin(a*5.f-phi)+.17f*rng.signedUnit());
        float e=.084f;
        auto q=p+h;
        V normal{bed(q.x-e,q.z)-bed(q.x+e,q.z),e*2.f,bed(q.x,q.z-e)-bed(q.x,q.z+e)};
        normal+=e*3.2f*rise*(axis*x/length+side*z/breadth)*t;
        vertex(q,normal,d,1.f-t*.71f);
    }
    for(int k=0;k<n;++k) {
        uint32_t a=base+1+k,b=base+1+(k+1)%n;
        m.indices.insert(m.indices.end(),{base,a,b});
        for(int j=1;j<=2;++j) {
            m.indices.insert(m.indices.end(),{a,a+n,b,b,a+n,b+n});
            a+=n;b+=n;
        }
    }
    splat(field,p,.19f+breadth*.61f,.81f,1.37f);
}

// A partly buried shard. The point that catches the light is separate
// from the low edge, to keep centimetre-scale rubble from hovering.
void flake(MeshData& m,V p,V u,float r,Rng& rng) {
    V v=glm::cross(up,u);
    const float tilt=rng.range(-.32f,.5f);
    auto local=[&](float x,float y,float z) {
        auto q=p+r*(x*u+z*v);
        q.y=bed(q.x,q.z)+r*(y+tilt*z);
        return q;
    };
    V a=local(-1.f,-.33f,-.38f),b=local(-.59f,.01f,.57f),c=local(.79f,.32f,.22f);
    V d=local(rng.range(.57f,1.26f),rng.range(.19f,.74f),-.28f);
    m.kind=rng.next()<.58f?kAnchor:kScale;
    wreck_detail::skin(m,a,b,c,d,up,rng.range(.34f,.97f));
    wreck_detail::skin(m,c,d,d-up*r*.17f,c-up*r*.17f,u,.66f);
    wreck_detail::skin(m,a,d,d-up*.21f*r,a-up*.23f*r,-v,.66f);
}

void pocket(Field& field,V origin,V dir,float spread,int count,Rng& rng) {
    const V side=glm::cross(up,dir);
    auto& m=field.rubble;
    for(int i=0;i<count;++i) {
        const float t=rng.signedUnit();
        V p=origin+spread*(t*dir+rng.signedUnit()*(.28f+.21f*t)*side);
        if(std::abs(p.x)<13.85f || std::abs(p.x)>38.f)continue;
        const float h=bed(p.x,p.z);
        float r=rng.range(.034f,.18f)*(1.f-.53f*std::abs(t));
        if(i%7==0) r*=1.31f;
        if(i%4==0) {
            m.kind=i%12?kRock:kShackle;
            const auto seed=rng.nextU32();
            geo::blob(m,{p.x,h-.16f*r,p.z},r*V(1.41f,.78f,.91f),.51f,seed,3,5,rng.range(.4f,.87f));
        } else {
            V angle=glm::normalize(dir+side*rng.signedUnit()*1.57f);
            flake(m,p,angle,r,rng);
        }
        splat(field,p,.082f+1.49f*r,.81f,1.76f);
    }
}

void fieldOfRust(Field& f,float x,float z,float heading,float reach,int n,Rng& rng) {
    V start{x,0,z};
    V forward{std::sin(heading),0,std::cos(heading)},across=glm::cross(up,forward);
    for(int i=0;i<n;++i) {
        V p=start+forward*rng.signedUnit()*reach+across*rng.signedUnit()*reach*.58f;
        if(std::abs(p.x)<14.3f || std::abs(p.x)>36.8f) continue;
        float extent=rng.range(.67f,2.66f);
        pocket(f,p,glm::normalize(forward+across*rng.range(-.73f,.73f)),extent,9+i%21,rng);
        if(i%3==0) {
            float w=rng.range(.29f,.81f);
            windrow(f,p,forward,extent*.57f,w,rng.range(.066f,.209f),rng);
        }
    }
}
} // namespace

Field build(const MeshData& displaced) {
    Field f;
    f.pixels.resize(size_t(width)*height*2);
    contact(f,displaced);
    geo::Rng rng(7281482u);
    // Mud pushed against the broken rack and under the surviving struts.
    const V rack(.77074f,0,.63715f);
    windrow(f,{26.42f,0,126.03f},rack,.99f,.61f,.24f,rng);
    pocket(f,{26.62f,0,125.83f},rack,1.81f,56,rng);
    // Localised downhill fans, not uniform speckling across open water.
    fieldOfRust(f,23.54f,131.19f,1.16f,9.48f,48,rng);
    fieldOfRust(f,20.2f,138.73f,.71f,6.18f,18,rng);
    fieldOfRust(f,19.87f,78.44f,.92f,5.73f,14,rng);
    fieldOfRust(f,-21.35f,97.32f,-.91f,7.53f,33,rng);
    fieldOfRust(f,-19.12f,131.42f,-1.16f,6.04f,15,rng);
    for(auto& v:f.rubble.vertices)
        if(v.kind!=kSeabed)v.kind+=loose;
    return f;
}
} // namespace talus
