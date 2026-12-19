#pragma once
#include "scene/geo.hpp"
#include <algorithm>
#include <cmath>

// Small groups of oriented boxes fitted to the load-bearing members.
// Same sign convention as collision::hullSd (positive inside).
namespace wreck_contact {
using glm::vec3;
struct Hit {
    float inside=-1.e9f;
    vec3 normal{0,1,0};
    void merge(float d,vec3 n) {
        if(d>inside){inside=d; normal=n;}
    }
};
struct Box {
    geo::Frame frame;
    vec3 half;
};
struct Group {
    std::vector<Box> boxes;
    vec3 lo{1.e8f},hi{-1.e8f};
    void add(vec3 a,vec3 b,vec3 hint,float width,float depth,float extra=.015f) {
        auto f=geo::frameFromY(.5f*(a+b),b-a,hint);
        vec3 h{width*.5f,glm::length(b-a)*.5f+extra,depth*.5f};
        boxes.push_back({f,h});
        const auto e=glm::abs(f.x)*h.x+glm::abs(f.y)*h.y+glm::abs(f.z)*h.z;
        lo=glm::min(lo,f.o-e);
        hi=glm::max(hi,f.o+e);
    }
    void sample(vec3 p,Hit& hit) const {
        // Keep a conservative bound even from far away so a ray march
        // cannot overstep an isolated object.
        auto d=glm::max(lo-p,p-hi);
        float outside=std::max({d.x,d.y,d.z});
        if(outside>1.3f) {
            hit.merge(-outside,{0,1,0});
            return;
        }
        for(const auto& box:boxes) {
            const auto& f=box.frame;
            vec3 a=p-f.o;
            vec3 q{glm::dot(a,f.x),glm::dot(a,f.y),glm::dot(a,f.z)};
            vec3 r=box.half-glm::abs(q);
            if(r.x<=r.y && r.x<=r.z)hit.merge(r.x,q.x<0.f?-f.x:f.x);
            else if(r.z<=r.y)hit.merge(r.z,q.z<0.f?-f.z:f.z);
            else hit.merge(r.y,q.y<0.f?-f.y:f.y);
        }
    }
};
} // namespace wreck_contact
