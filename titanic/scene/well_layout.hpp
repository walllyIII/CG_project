#pragma once

#include "scene/hull.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// Dimensions shared by the coamings, fallen foremast and torn forward edge
// of the superstructure. Stations are measured aft of the stem, in metres.
namespace well {
using glm::vec3;
using namespace hull::shape;

constexpr float kStepS = 40.1f;
constexpr float kTipS = 61.97f;
constexpr float kSeatS = kSuperstructureS0-.88f;
constexpr float kSeatY = kCDeckY-.137f;
struct Opening {
    float center, halfX, halfS, height;
    constexpr float first() const {return center-halfS;}
    constexpr float last() const {return center+halfS;}
    constexpr float inner() const {return halfX-.055f;}
    constexpr float sill() const {return first()+.055f;}
    constexpr float lintel() const {return last()-.055f;}
};
inline constexpr Opening cargo[]={{48.9f,2.75f,2.15f,.62f},{55.2f,2.65f,1.95f,.60f}};
constexpr float kLips[] = {cargo[0].first(), cargo[0].last(), cargo[1].first()};

inline float deck(float s,float x) {
    const float half = std::max(.05f,halfWidthAt(s,wellFloor(s))-.16f);
    const float u = clamp01(std::abs(x)/half);
    return wellFloor(s)+.18f*(1.f-u*u);
}
inline float mastX(float s) {
    // The mast rolled to port. The starboard half of No. 2 remains clear.
    const float roll=smoothstep(kStepS,47.9f,s);
    return .66f-1.79f*roll-.79f*smoothstep(49.6f,60.3f,s)+.087f*std::sin(.57f*s);
}
inline float radius(float s) {
    return .446f-.252f*clamp01((s-kStepS)/(kTipS-kStepS));
}
inline float notch(float s,float x) {
    return 1.f-smoothstep(.055f,.93f,std::abs(x-mastX(s)));
}
inline float crush(float s) {
    if(s<48.f)return .231f;
    return s<52.f?.302f:.176f;
}
inline vec3 seat(float s) {
    const float x=mastX(s);
    const float y=s==kSeatS?kSeatY:deck(s,x)+cargo[s<52.f?0:1].height-crush(s);
    return {x,y,kZ0+s};
}
inline vec3 axis(float s) {
    // One explicit knot per bearing point. Between bearings the damaged
    // tube bows down. A plastic hinge folds up just beyond the third seat.
    const float left=deck(kStepS,mastX(kStepS))+radius(kStepS);
    const float lower=seat(kLips[2]).y+radius(kLips[2]);
    const float upper=kSeatY+radius(kSeatS);
    const float knee=54.24f;
    float y=left;
    if(s>=kSeatS) y=upper+.28f*(s-kSeatS);
    else if(s>=knee) {
        const float t=(s-knee)/(kSeatS-knee);
        y=glm::mix(lower+.21f,upper,t)-.11f*std::sin(t*3.14159265f);
    } else {
        float prevS=kStepS;
        for(float lip:kLips) {
            const float end=seat(lip).y+radius(lip);
            if(s<=lip) {
                const float t=clamp01((s-prevS)/(lip-prevS));
                const float sag=lip<48.f?.063f:(lip<52.f?.176f:.041f);
                y=glm::mix(y,end,t)-sag*std::sin(t*3.14159265f);
                break;
            }
            prevS=lip;
            y=end;
        }
        if(s>kLips[2])y+=.21f*(s-kLips[2])/(knee-kLips[2]);
    }
    return {mastX(s),y,kZ0+s};
}

// Use the exact same piecewise-linear centre lines for the drawn metal,
// range finder and the ROV/suit contact solver. The slack stays and
// short strands of growth are intentionally not solid obstacles.
inline constexpr float stations[]={kStepS,40.74f,41.4f,42.5f,43.6f,44.8f,45.8f,kLips[0],47.9f,
    48.9f,50.f,kLips[1],51.7f,52.24f,kLips[2],53.95f,54.24f,54.54f,55.7f,56.7f,
    57.5f,58.6f,59.7f,kSeatS,60.37f,61.15f,kTipS};

inline vec3 point(float s,float x,float lift) {
    return {x,deck(s,x)+lift,s+kZ0};
}

struct Post {
    float s,x,height,dx,dz;
    bool snapped;
    vec3 at(float t)const {
        return point(s,x,.37f+(height-.42f)*t)+t*t*vec3(dx,0,dz);
    }
};
inline constexpr Post posts[]={
    {43.6f, 4.8f,3.38f, .65f,-.28f,true},
    {43.6f,-4.8f,6.66f,-1.43f, .82f,false},
    {52.6f, 4.8f,7.83f, .31f,-.42f,false},
    {52.6f,-4.8f,3.15f,-.88f,-.73f,true}
};
inline vec3 boomHeel() {return posts[2].at(.11f)+vec3(.147f,-.025f,.172f);}
inline vec3 boomHead() {return boomHeel()+vec3(4.21f,3.04f,5.48f);}

inline const std::array<vec3,6>& snappedBoom() {
    // A broken cargo boom rests across the mast barrel before its
    // fractured outer end comes down on the lip, short of the opening.
    static const auto line=[] {
        const vec3 bearing=axis(45.68f)+vec3(0,radius(45.68f)+.155f,0);
        return std::array<vec3,6>{point(44.04f,-4.78f,.185f),
              point(44.71f,-3.35f,.58f),bearing-vec3(.69f,.084f,.253f),bearing,
              point(46.39f,.94f,.885f),point(46.86f,2.1f,.743f)};
    }();
    return line;
}
} // namespace well
