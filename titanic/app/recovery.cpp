#include "app/app.hpp"
#include "scene/ads_gear.hpp"

namespace {
using V=glm::vec3;

// Grasp points are measured on the actual meshes in their rest pose.
// Keep larger salvage items by the edge, away from their centre of mass.
V contact(int slot,manifest::Target clue,const Gameplay& game) {
    if(clue==manifest::Target::Key)
        return manifest::key+V(.013f,.012f,-.044f);
    if(clue==manifest::Target::Jewel)
        return manifest::jewelLoop;
    constexpr V point[]={{-.107f,.056f,-.185f},{-.603f,.121f,-.174f},
                         {-.221f,.066f,-.054f},{-.144f,.066f,-.224f}};
    return game.item(slot).position+point[slot];
}
}

// The gameplay event is committed once, independently of frame rate.
// Draw the original mesh until the fingers close, then keep it attached
// to the gripper as it transfers below the lower edge of the visor.
void App::appendRecovery(const glm::mat4& gear,FrameInput& frame) {
    using namespace manifest;
    const auto& a=m_lift;
    const float t=a.age;
    const bool small=a.clue==Target::Key || a.clue==Target::Jewel;
    if(t>=Lift::end || (!small && (a.item<0 || a.item>=4))) {
        m_scene.appendArm(gear,ads_gear::reach(ads_gear::parked,0.f));
        return;
    }
    const V point=contact(a.item,a.clue,m_gameplay);
    const V eye=V(gear[3]);
    const V socket=V(glm::inverse(gear)*glm::vec4(point,1));
    const float extend=glm::smoothstep(0.f,.42f,t);
    const float grip=glm::smoothstep(.39f,.56f,t)*(1.f-glm::smoothstep(1.77f,1.91f,t));
    const float pull=glm::smoothstep(.54f,.93f,t);
    const float lower=glm::smoothstep(1.46f,1.86f,t);
    const float reset=glm::smoothstep(1.86f,Lift::end,t);
    const V park=ads_gear::parked;
    // Pull level out of the open safe before lowering anything. Lift the
    // key clear of the dish along world Y before retracting the wrist.
    V initial=point;
    if(a.clue==Target::Key)initial+=up*.119f;
    else if(a.clue==Target::Jewel)initial+=safeFront*.226f;
    else initial+=glm::normalize(eye-point)*.215f;
    const bool gem=a.clue==Target::Jewel;
    const V carry=small?(gem?V(-.004f,.118f,-1.142f):V(.125f,.070f,-1.075f)):V(.341f,.035f,-1.354f);
    const V near=V(glm::inverse(gear)*glm::vec4(initial,1));
    V tip=glm::mix(park,socket,extend);
    tip=glm::mix(tip,near,glm::smoothstep(.52f,.71f,t));
    tip=glm::mix(tip,carry,glm::smoothstep(.63f,.98f,t));
    tip=glm::mix(tip,small?V(.3f,-1.06f,-.83f):V(.34f,-1.92f,-1.32f),lower);
    tip=glm::mix(tip,park,reset);
    m_scene.appendArm(gear,ads_gear::reach(tip,grip));
    // The reticle sees the empty shelf behind the withdrawn find.
    // Pull focus to the claw, and let the close-work lamp gain settle.
    float hold=glm::smoothstep(.50f,.65f,t)*(1.f-glm::smoothstep(1.46f,1.81f,t));
    if(hold>0.f) {
        float z=std::max(.4f,-tip.z);
        if(frame.dofFocusOverride<=0.f) {
            const float before=m_renderer.centerRangeMeters();
            frame.dofFocusOverride=glm::mix(before>.05f?before:z,z,hold);
        }
        if(m_params.lampAuto) {
            const float dim=small?(gem?.19f:.36f):.72f;
            frame.lampDim*=glm::mix(1.f,dim,pull*hold);
        }
    }
    if(t<1.86f) {
        const V next=t<.52f?point:V(gear*glm::vec4(tip,1.f));
        const float angle=pull*(gem?.175f:small?.31f:.14f);
        const auto model=glm::translate(glm::mat4(1.f),next)*
            glm::rotate(glm::mat4(1.f),angle,V(gear[0]))*
            glm::translate(glm::mat4(1.f),-point);
        m_scene.appendRecovered(a.item,a.clue,model);
    }
}
