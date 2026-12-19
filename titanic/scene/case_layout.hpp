#pragma once
#include "engine/math.hpp"
#include <array>

// Shared world-space registration of the B-64 trail. This is a fictional
// stateroom in our playable section, not a survey of the historical cabin.
namespace manifest {
using V = glm::vec3;
constexpr float floorY=14.18f;
constexpr float deckhead=16.93f;
constexpr float innerX=6.42f;
constexpr float shellX=12.56f;
constexpr float centerZ=115.30f;
constexpr float cutHalf=2.10f;
constexpr float halfLength=3.83f;
constexpr float halfMouth=1.68f;
inline constexpr V breach{shellX,15.64f,centerZ};
inline constexpr V tag{.32f,6.51f,145.83f};
inline constexpr V key{7.28f,15.266f,114.82f};
inline constexpr V tape{-1.83f,22.166f,133.745f};
inline constexpr V safeOrigin{4.04f,-1.235f,52.57f};
inline constexpr V safeFront{-.469472f,0.f,-.882948f};
inline constexpr V safeRight{-.882948f,0.f,.469472f};
inline constexpr V up{0.f,1.f,0.f};
inline const V lock=safeOrigin+safeFront*.58f+up*.06f;
inline const V pendant=safeOrigin+safeFront*.315f-up*.135f;
inline const V jewelAxis=glm::normalize(safeFront+.266f*up);
inline const V jewelLoop=pendant+up*.053f+glm::cross(jewelAxis,safeRight)*.155f;
inline const V hinge=safeOrigin+safeFront*.535f-safeRight*.492f;
constexpr char code[]="472";
constexpr float swingSeconds=1.85f;
inline float doorTurn(float t) {return -glm::radians(105.f)*glm::smoothstep(.16f,1.f,t);}
inline glm::mat4 pivot(V axis,V point,float angle) {
    return glm::translate(glm::mat4(1.f),point)*glm::rotate(glm::mat4(1.f),angle,axis)
        *glm::translate(glm::mat4(1.f),-point);
}
inline glm::mat4 doorModel(float t) {return pivot(up,hinge,doorTurn(t));}
inline glm::mat4 wheelModel(float t) {
    return doorModel(t)*pivot(safeFront,lock,glm::radians(86.f)*glm::smoothstep(0.f,.21f,t));
}
inline V dialLocal(int i) {return {(i-1)*.115f-.035f,-.271f,.598f};}
inline glm::mat4 dialModel(float open,int i,float digit) {
    const V local=dialLocal(i);
    const V center=safeOrigin+safeRight*local.x+up*local.y+safeFront*local.z;
    return doorModel(open)*pivot(safeFront,center,-glm::radians(36.f)*digit);
}
inline const V keyhole=safeOrigin+safeRight*.275f-up*.255f+safeFront*.602f;
inline const V keyAxis=glm::normalize(V(.29f,0,-1.f));
inline glm::mat4 keyModel(float open,float turned) {
    return doorModel(open)*pivot(safeFront,keyhole,-glm::radians(90.f)*turned);
}
// The plate, the hand and the lock all use the same vertex positions
// at rest. This rigid transform brings the key's shank onto the keyway.
inline glm::mat4 insertModel(float open,float turned) {
    static const glm::mat4 seat=[] {
        const glm::mat3 rest{keyAxis,glm::cross(up,keyAxis),up};
        const glm::mat3 mounted{-safeFront,up,safeRight};
        const auto rotate=glm::mat4(mounted*glm::transpose(rest));
        return glm::translate(glm::mat4(1.f),keyhole+.061f*safeFront)*rotate*
               glm::translate(glm::mat4(1.f),-key);
    }();
    return keyModel(open,turned)*seat;
}
struct LockPose {
    std::array<float,3> dial{};
    bool inserted=false;
    float turned=0.f;
};
enum class Target { None, Tag, Key, Tape, Safe, Jewel, Tender };
inline V anchor(Target t) {
    switch(t){
    case Target::Tag:return tag;
    case Target::Key:return key;
    case Target::Tape:return tape;
    case Target::Safe:return lock;
    case Target::Jewel:return pendant;
    default:return V(0);
    }
}
inline constexpr V cargoHatch{0,8.98f,42.9f};
inline constexpr V radioHatch{0,23.1f,130.8f};
inline constexpr V stairsHatch{0,21.19f,84};
inline constexpr V boilerHatch{0,18.98f,95};
} // namespace manifest
