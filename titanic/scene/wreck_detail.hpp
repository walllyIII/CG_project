#pragma once
#include "scene/geo.hpp"

// Small structural details shared by standing and displaced pieces of the wreck.
namespace wreck_detail {
using glm::vec3;
inline void bar(MeshData& m,vec3 a,vec3 b,float width,float depth,float wear,vec3 cross={0,0,1}) {
    const auto f=geo::frameFromY(.5f*(a+b),b-a,cross);
    geo::box(m,f,{},vec3(width*.5f,glm::length(b-a)*.5f,depth*.5f),wear);
}
inline void skin(MeshData& m,vec3 a,vec3 b,vec3 c,vec3 d,vec3 facing,float wear) {
    const vec3 sum=glm::cross(b-a,c-a)+glm::cross(c-a,d-a);
    auto n=glm::normalize(glm::dot(sum,sum)>1.e-10f?sum:facing);
    if(glm::dot(n,facing)<0.f)n=-n;
    geo::quadFacing(m,geo::vertex(a,n,{0,0},wear),geo::vertex(b,n,{0,1},wear),
                    geo::vertex(c,n,{1,1},wear),geo::vertex(d,n,{1,0},wear),n);
}
inline void whiskers(MeshData& m,geo::Rng& rng,vec3 p,float size,int count,float span=.087f) {
    float saved=m.kind;
    m.kind=surface_kind::kRusticle;
    for(int i=0;i<count;++i){
        const float reach=rng.range(.14f,1.f)*size;
        const float r=rng.range(.016f,.043f)*(size+.28f);
        auto root=p+vec3(rng.signedUnit()*.039f,.016f,rng.signedUnit()*span);
        vec3 mid=root+vec3(.025f*rng.signedUnit(),-.44f*reach,.045f*rng.signedUnit());
        vec3 tip=root+vec3(.056f*rng.signedUnit(),-reach,.045f*rng.signedUnit());
        geo::tube(m,{root,mid,tip},{r,r*.78f,.004f},5,rng.range(.18f,.83f),false,true,true);
    }
    m.kind=saved;
}
} // namespace wreck_detail
