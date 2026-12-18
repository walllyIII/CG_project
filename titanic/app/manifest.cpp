#include "app/manifest.hpp"
#include "scene/case_collision.hpp"
#include "scene/collision.hpp"
#include <algorithm>

namespace manifest {
Target Trail::find(const Camera& cam) const {
    if(m_jewel) return Target::None;
    const auto canReach=[&](Target t, float radius) {
        const V delta=anchor(t)-cam.position;
        const float d=glm::length(delta);
        if(d<.001f || d>radius) return false;
        const V dir=delta/d;
        if(glm::dot(dir,cam.forward()) < (t==Target::Tag ? .9f : .81f)) return false;
        return collision::raycast(cam.position,dir,d-.075f,nullptr)<=0;
    };
    if(!m_tag && cam.position.z>tag.z && canReach(Target::Tag,4.f))
        return Target::Tag;
    if(!m_key && canReach(Target::Key,2.32f)) return Target::Key;
    if(!m_tape && canReach(Target::Tape,2.32f)) return Target::Tape;
    if(glm::dot(cam.position-lock,safeFront)>.12f) {
        if(m_swing>=1.f) {
            if(canReach(Target::Jewel,2.4f)) return Target::Jewel;
        } else if(canReach(Target::Safe,2.55f)) return Target::Safe;
    }
    return Target::None;
}

const char* Trail::update(float dt,const Camera& cam,bool use,bool atTender,bool clean) {
    if(m_unlocked && m_swing<1.f){
        m_swing=std::min(1.f,m_swing+std::max(0.f,dt)/swingSeconds);
        setDoorContact(m_swing);
    }
    m_clean=clean;
    m_focus=find(cam);
    if(m_pad && m_focus!=Target::Safe) press(Cancel);
    if(atTender && returning()){
        m_delivered=true;
        return "PENDANT SECURED AT ARGONAUT  /  B-64 COMPLETE";
    }
    if(!use || m_pad) return nullptr;
    switch(m_focus) {
    case Target::Tag:
        m_tag=true;
        return "STAMPED TAG  /  B-64  /  STARBOARD SIDE";
    case Target::Key:
        m_key=true;
        m_focus=Target::None;
        return "BRASS KEY RECOVERED  /  B-64";
    case Target::Tape:
        m_tape=true;
        return "TAPE COPIED TO DIVE LOG  /  J";
    case Target::Safe:
        m_seen=true;
        if(m_unlocked) return "STAND CLEAR OF THE DOOR";
        if(!m_clean) return "SILT ON THE LOCK  /  HOLD RMB";
        if(!m_key) return "OUTER LOCK  /  KEY FROM B-64 REQUIRED";
        m_outer=true;
        if(!m_tape) return "INNER LOCK  /  CHECK THE MARCONI RECORDER";
        m_pad=true;
        m_rejected=false;
        m_digits.clear();
        return "OUTER LOCK RELEASED";
    case Target::Jewel:
        m_jewel=true;
        m_focus=Target::None;
        return "PENDANT IN BASKET  /  RENDEZVOUS WITH ARGONAUT";
    default:return nullptr;
    }
}

void Trail::press(int key) {
    if(!m_pad) return;
    if(key==Cancel){
        m_pad=false;
        m_rejected=false;
        m_digits.clear();
    } else if(key==Erase){
        if(!m_digits.empty()) m_digits.pop_back();
        m_rejected=false;
    } else if(key==Accept && m_digits.size()==3){
        m_unlocked=m_digits==code;
        m_rejected=!m_unlocked;
        m_digits.clear();
        m_pad=!m_unlocked;
    } else if(key>=0 && key<=9 && m_digits.size()<3){
        m_rejected=false;
        m_digits+=static_cast<char>('0'+key);
    }
}

const char* Trail::prompt() const {
    if(m_pad) return nullptr;
    if(m_unlocked && m_swing<1.f && m_focus==Target::Safe) return "UNLOCKED  /  STAND CLEAR";
    switch(m_focus) {
    case Target::Tag: return "E   READ BRASS TAG";
    case Target::Key: return "E   TAKE CABIN KEY";
    case Target::Tape:return "E   COPY TELEGRAPH TAPE";
    case Target::Safe:
        if(!m_clean) return "HOLD RMB   CLEAR THE LOCK";
        if(!m_key) return "E   INSPECT KEYHOLE";
        if(!m_outer) return "E   TURN BRASS KEY";
        if(!m_tape) return "CODE ON MARCONI TAPE";
        return "E   OPEN COMBINATION LOCK";
    case Target::Jewel:return "E   TAKE GARNET PENDANT";
    default:return nullptr;
    }
}
Target Trail::next() const {
    if(m_delivered) return Target::None;
    if(m_jewel) return Target::Tender;
    if(m_unlocked) return Target::Jewel;
    if(!m_tag && !m_key && !m_tape && !m_seen) return Target::Tag;
    if(!m_key) return Target::Key;
    if(!m_tape) return Target::Tape;
    return Target::Safe;
}
const char* Trail::objective() const {
    switch(next()) {
    case Target::Tag: return "B-64   /   READ THE TAG ON THE BROKEN BOILER";
    case Target::Key: return "B-64   /   SEARCH THE STARBOARD CABIN";
    case Target::Tape:return "B-64   /   FIND THE TAPE IN THE MARCONI ROOM";
    case Target::Safe:return "B-64   /   OPEN THE SAFE IN THE FORWARD HOLD";
    case Target::Jewel:return m_swing<1.f?"B-64   /   STAND CLEAR":"B-64   /   RETRIEVE THE PENDANT";
    case Target::Tender:return "B-64   /   RETURN TO ARGONAUT";
    default: return "B-64   /   PENDANT DELIVERED";
    }
}
std::array<std::string,5> Trail::log() const {
    return {{m_tag?"01   BOILER TAG        B-64, STARBOARD":"01   BOILER TAG        UNREAD",
        m_key?"02   BRASS KEY         RECOVERED":"02   BRASS KEY         CABIN B-64",
        m_tape?std::string("03   MARCONI TAPE      ")+code:"03   MARCONI TAPE      NOT COPIED",
        m_unlocked?"04   FORWARD SAFE      UNLOCKED":m_outer?"04   FORWARD SAFE      CODE REQUIRED":
            m_clean?"04   FORWARD SAFE      LOCK EXPOSED":m_seen?"04   FORWARD SAFE      BURIED":"04   FORWARD SAFE      UNCHECKED",
        m_delivered?"05   PENDANT           DELIVERED":m_jewel?"05   PENDANT           IN BASKET":"05   PENDANT           IN SAFE"}};
}
} // namespace manifest
