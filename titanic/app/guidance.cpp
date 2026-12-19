#include "app/guidance.hpp"
#include "app/gameplay.hpp"
#include "scene/case_layout.hpp"
#include "scene/well_layout.hpp"
#include <cmath>

namespace {
using V=glm::vec3;
enum class Zone { Sea, Hold, Stairs, Boilers, Wireless, Cabin, Break };
// Use the same cross section for entry, descent and leaving. The
// midpoint lies on the intact web, never in the clear vertical shaft.
const well::Opening& cargoMouth(V eye) {
    const auto& h=well::cargo;
    return std::abs(eye.z-hull::shape::kZ0-h[0].center) <
           std::abs(eye.z-hull::shape::kZ0-h[1].center) ? h[0] : h[1];
}
Zone zone(V p) {
    const float x=std::abs(p.x);
    if(x<5.9f && p.z>33.8f && p.z<54.2f && p.y<10.8f) {
        const auto& h=cargoMouth(p);
        const float s=p.z-hull::shape::kZ0;
        if(p.y<8.58f || (x<h.inner() && s>h.sill() && s<h.lintel()))return Zone::Hold;
    }
    if(x<7.4f && p.z>73.5f && p.z<92.7f && p.y<22.5f) return Zone::Stairs;
    if(x<5.1f && p.z>92.7f && p.z<122.8f && p.y<20.2f) return Zone::Boilers;
    if(x<4.4f && p.z>125.4f && p.z<135.4f && p.y<23.6f) return Zone::Wireless;
    if(p.x>6.2f && p.x<14.3f && std::abs(p.z-manifest::centerZ)<3.95f &&
       p.y>14.f && p.y<17.2f) return Zone::Cabin;
    if(p.z>144.f && p.y<16.7f && x<14.9f) return Zone::Break;
    return Zone::Sea;
}
Bearing opening(Zone z,V eye) {
    using namespace manifest;
    switch(z){
    case Zone::Hold: {
        const auto& h=cargoMouth(eye);
        return {well::point(h.center,0,-.10f),&h==well::cargo?"CARGO 2":"CARGO 3"};
    }
    case Zone::Stairs:return {stairsHatch,"STAIRWELL"};
    case Zone::Boilers:return {boilerHatch,"FUNNEL HATCH"};
    case Zone::Wireless:return {radioHatch,"RADIO HATCH"};
    case Zone::Cabin:return {breach+V(0,.68f,0),"B-64 BREACH"};
    case Zone::Break:return {{1.1f,6.91f,149.15f},"BOILER FACE"};
    default:return {};
    }
}
float flat(V p) {return std::hypot(p.x,p.z);}
}

Bearing diveBearing(const Gameplay& game,bool side,V p,V tender,bool refit) {
    using namespace manifest;
    Bearing target;
    Zone goal=Zone::Sea;
    if(refit) target={tender,"ARGONAUT"};
    else if(side) {
        const auto t=game.trail().next();
        switch(t){
        case Target::Tag:goal=Zone::Break;target={tag,"BOILER TAG"};break;
        case Target::Key:goal=Zone::Cabin;target={key,"WASHSTAND"};break;
        case Target::Tape:goal=Zone::Wireless;target={tape,"RECORDER"};break;
        case Target::Safe:goal=Zone::Hold;target={lock,"SAFE"};break;
        case Target::Jewel:goal=Zone::Hold;target={pendant,"PENDANT"};break;
        case Target::Tender:target={tender,"ARGONAUT"};break;
        default:return {};
        }
    } else {
        if(game.complete()) return {};
        int i=0;
        while (i<game.total() && game.collectedAt(i))++i;
        if(i>=4 || i>=game.total()) target={tender,"ARGONAUT"};
        else {
            constexpr Zone z[]={Zone::Stairs,Zone::Boilers,Zone::Wireless,Zone::Sea};
            constexpr const char* names[]={"BELL","NAMEPLATE","RADIO COIL","COMPASS"};
            goal=z[i];
            target={game.item(i).position,names[i]};
        }
    }

    Zone here=zone(p);
    // Clear the rim with the *feet*, not just with the helmet, before
    // asking the pilot to turn away. Approach from above stays centred.
    for(Zone shaft:{Zone::Hold,Zone::Stairs,Zone::Boilers,Zone::Wireless}) {
        const V hole=opening(shaft,p).position;
        const float ceiling=shaft==Zone::Boilers?24.45f:hole.y+2.65f;
        if(shaft!=goal && p.y>hole.y && p.y<ceiling && flat(hole-p)<1.0f)here=shaft;
    }
    const V pier{16.35f,16.32f,centerZ};
    const V bend{16.35f,16.14f,151.7f};
    // When coming from the bow the tag is behind the lip of an upper
    // boiler plate. Stay outside its footprint until at the viewing depth.
    if(goal==Zone::Break && p.z>144.f && (here==Zone::Break || p.z>=149.f)
            && (std::abs(p.y-6.91f)>1.04f || std::abs(p.x)>4.f)) {
        if(p.z<148.8f)return {{p.x,p.y,150.7f},"CLEAR BOILERS"};
        return {{1.1f,6.91f,150.7f},"BOILER LEVEL"};
    }
    if (here!=Zone::Sea && here!=goal) {
        if(here==Zone::Cabin) return {pier,"EXIT B-64"};
        if(here==Zone::Break) {
            if(p.z<150.3f) return {{p.x,p.y,152.f},"BACK OUT"};
            return {bend,"CLEAR THE BREAK"};
        }
        const V hole=opening(here,p).position;
        if(here==Zone::Hold && p.y<2.55f && p.z>46.6f && p.x>.9f)
            return {{2.86f,3.11f,50.1f},"ABOVE THE CAR"};
        if(here==Zone::Wireless && p.z>131.7f && std::abs(p.x)>.62f)
            return {{0,22.84f,132.13f},"RADIO AISLE"};
        if(flat(hole-p)>1.0f) return {{hole.x,p.y,hole.z},"BELOW HATCH"};
        const float height=here==Zone::Boilers?25.22f:hole.y+3.24f;
        return {{hole.x,height,hole.z},"SPACE  ASCEND"};
    }
    if(here==goal && here!=Zone::Sea) {
        if(goal==Zone::Cabin && p.x>11.4f)return {{10.54f,16.32f,centerZ},"ENTER B-64"};
        if(goal==Zone::Hold && p.y>3.2f)
            return {{0,2.65f,opening(goal,p).position.z},"CTRL  DESCEND"};
        if(goal==Zone::Hold && p.z<45.65f && p.x<2.3f) return {{2.9f,1.8f,45.f},"PASS THE CAR"};
        if(goal==Zone::Hold && (p.z<49.25f || p.x<2.32f)) return {{2.96f,1.5f,50.1f},"STARBOARD AISLE"};
        if(goal==Zone::Wireless && p.z<131.5f) return {{0,22.86f,132.23f},"RADIO AISLE"};
        if(goal==Zone::Boilers && p.y>12.75f) return {{0,11.5f,95},"CTRL  DESCEND"};
        if(goal==Zone::Stairs && p.y>20.2f) return {{0,18.7f,84},"CTRL  DESCEND"};
        return target;
    }
    if(goal==Zone::Cabin){
        if(p.z>147.f && p.x<15.6f)return {bend,"STARBOARD"};
        if(p.x<=14.3f && (std::abs(p.z-centerZ)>2.f || p.y>17.2f || p.y<14.f))return {{16.35f,std::max(p.y,26.7f),p.z},"CLEAR RAILS"};
        if(p.x>14.3f && (std::abs(p.z-centerZ)>.86f || std::abs(p.y-pier.y)>.33f))
            return {pier,"STARBOARD  B DECK"};
        return opening(goal,p);
    }
    if(goal==Zone::Break){
        if(p.z<149.f && p.y<24.95f)
            return {{p.x,26.75f,p.z},"SPACE  CLEAR HULL"};
        if(p.z<149.f) return {{0,26.75f,152.f},"ABOVE THE BREAK"};
        return opening(goal,p);
    }
    if(goal==Zone::Sea && flat(target.position-p)<16.f){
        if(p.z<135.7f && p.z>128.f && target.position.z>136.f)
            return {{-2.98f,26.6f,136.75f},"ABOVE RADIO ROOM"};
        return target;
    }
    Bearing mouth=goal==Zone::Sea ? target : opening(goal,p);
    if(flat(mouth.position-p)>1.1f){
        if(p.y<24.95f && (std::abs(p.x)>14.2f || p.z<0.f || p.z>146.f))
            return {{p.x,26.75f,p.z},"SPACE  CLEAR HULL"};
        return {{mouth.position.x,std::max(p.y,25.8f),mouth.position.z},mouth.label};
    }
    if(goal==Zone::Sea) return target;
    return {{mouth.position.x,mouth.position.y-1.f,mouth.position.z},"CTRL  DESCEND"};
}
