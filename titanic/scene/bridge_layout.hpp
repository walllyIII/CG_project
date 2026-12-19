#pragma once
#include "scene/well_layout.hpp"

namespace bridge {
using namespace hull::shape;
using glm::vec3;
constexpr float front=kZ0+kSuperstructureS0;
constexpr float depth=2.85f;

// The B and A deck fronts have lost alternate window piers. Their
// cantilevers fail by different amounts, easing to zero where they join
// the existing side walls. A separate crease runs through the mast seat.
inline float dent(float x,float center,float span) {
    return 1.f-smoothstep(0.f,span,std::abs(x-center));
}

inline vec3 edge(float x,int tier,float half) {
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

inline vec3 rear(float x,int tier) {
    return {x,tier==0?kCDeckY:(tier==1?kBDeckY:kPromenadeDeckY),front+depth};
}

// Downturned fascia at the top. It returns to the fixed edge of the
// cambered boat deck so light cannot enter from above the wheelhouse.
inline vec3 crown(float x,float half) {
    float f=x/half;
    return {x,kBoatDeckY+kDeckCamber*(1.f-f*f),front};
}

inline float widthAtFront(int tier) {
    return tier==2 ? aDeckHalf(kSuperstructureS0) :
        superHalf(kSuperstructureS0) - (tier==1 ? .15f : 0.f);
}
inline vec3 crease(vec3 lip,int tier) {
    const vec3 end=rear(lip.x,tier);
    vec3 knee=glm::mix(lip,end,.42f);
    knee.y=glm::mix(lip.y,end.y,.73f);
    return knee;
}
inline vec3 brow(vec3 lip,float half) {
    return glm::mix(lip,crown(lip.x,half),.38f)+vec3(0,0,-.23f);
}
} // namespace bridge
