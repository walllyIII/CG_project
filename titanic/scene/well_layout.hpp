#pragma once

#include "scene/hull.hpp"
#include <algorithm>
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
} // namespace well
