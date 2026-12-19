// Geometry and collision checks. This test runs without creating an OpenGL
// context. The undisturbed seabed below is the CPU heightfield before digging.
#include "scene/anchors.hpp"
#include "scene/ads_gear.hpp"
#include "scene/argonaut.hpp"
#include "scene/artifacts.hpp"
#include "scene/superstructure.hpp"
#include "scene/deckgear.hpp"
#include "scene/well_layout.hpp"
#include "scene/well_contact.hpp"
#include "scene/boatdeck.hpp"
#include "scene/deckhouse_layout.hpp"
#include "scene/interior_b64.hpp"
#include "scene/case_collision.hpp"
#include "scene/case_props.hpp"
#include "app/manifest.hpp"
#include "app/ads.hpp"
#include "scene/bow_openings.hpp"
#include "scene/bow_gear.hpp"
#include "scene/bow_weather.hpp"
#include "scene/collision.hpp"
#include "scene/deformation.hpp"
#include "scene/hull.hpp"
#include "scene/slide.hpp"
#include "scene/talus.hpp"
#include "scene/railings.hpp"
#include "scene/rusticles.hpp"
#include "scene/interior_boiler.hpp"
#include "scene/interior_cargo.hpp"
#include "scene/interior_marconi.hpp"
#include "scene/interior_stairs.hpp"
#include "scene/wreckbreak.hpp"
#include "scene/plates.hpp"
#include "scene/break_plant.hpp"
#include "scene/hulltrim.hpp"
#include "app/rov.hpp"
#include "app/views.hpp"
#include "engine/noise.hpp"
#include "engine/work_lamps.hpp"
#include <cstdio>
#include <cmath>
#include <stdexcept>
#include <string>

float deformation::heightAt(float x,float z) { return noise::seabedHeight(x,z); }

namespace {
using namespace hull::shape;
using glm::vec3;
void require(bool ok,const std::string& label) {
    if (!ok) throw std::runtime_error(label);
}
bool finite(vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
void geometry(const MeshData& m,const char* label) {
    require(!m.indices.empty() && m.indices.size()%3==0,label);
    for(auto i:m.indices) if(i>=m.vertices.size()) throw std::runtime_error(std::string(label)+" index");
    for(auto& v:m.vertices) {
        if(!finite(v.position) || !finite(v.normal) || !std::isfinite(v.wear) ||
           !std::isfinite(v.uv.x) || !std::isfinite(v.uv.y) ||
           glm::length(v.normal)<.5f || glm::length(v.normal)>1.5f)
            throw std::runtime_error(std::string(label)+" invalid vertex");
    }
    std::printf("PASS %s: %zu triangles\n",label,m.triangles());
}

// Ray / two-sided triangles. Test the steel skin separately from the
// intentional dark throat, hinges and anchor in front of the aperture.
bool hit(const MeshData& m,float material,vec3 origin,vec3 dir,float nearT,float farT) {
    for(size_t i=0;i<m.indices.size();i+=3) {
        auto& a=m.vertices[m.indices[i]];
        if(material>=0.f && a.kind!=material) continue;
        vec3 e1=m.vertices[m.indices[i+1]].position-a.position;
        vec3 e2=m.vertices[m.indices[i+2]].position-a.position;
        vec3 c=glm::cross(dir,e2), s=origin-a.position;
        float det=glm::dot(e1,c);
        if(std::abs(det)<1e-9f) continue;
        float u=glm::dot(s,c)/det;
        vec3 q=glm::cross(s,e1);
        float v=glm::dot(dir,q)/det;
        float t=glm::dot(e2,q)/det;
        if(u>=-1e-5f && v>=-1e-5f && u+v<=1.00001f && t>=nearT && t<=farT) return true;
    }
    return false;
}
void apertures(const MeshData& m) {
    vec3 axis={0,bow_openings::kStemEyeY,kZ0-2.f};
    for(vec3 offset:{vec3(0),vec3(.13f,0,0),vec3(-.13f,0,0),vec3(0,.15f,0),vec3(0,-.15f,0)})
        require(!hit(m,-1,axis+offset,{0,0,1},0,2.66f),"blocked stem cable eye");
    for(float hand:{-1.f,1.f})
        require(hit(m,surface_kind::kShackle,axis+vec3(hand*.265f,0,0),{0,0,1},0,2.4f),
                "missing rolled lip on cable eye");
    vec3 well={.63f,14,kZ0+bow_openings::kCradleS};
    require(!hit(m,surface_kind::kDeck,well,{0,-1,0},0,4),"blocked centre anchor pocket");
    require(hit(m,surface_kind::kDeck,well+vec3(1.04f,0,0),{0,-1,0},0,4),"anchor pocket boundary missing");
    std::printf("PASS stem cable eye and centre anchor pocket\n");
    int ports=0;
    for(float hand:{-1.f,1.f}) {
        vec3 from={18*hand,fcTop(kHawseS)-kHawseDrop,kZ0+kHawseS}, dir={-hand,0,0};
        require(!hit(m,surface_kind::kHull,from,dir,0,18),"blocked hawse");
        require(hit(m,surface_kind::kHull,from+vec3(0,1.16f,0),dir,0,18),"hawse surround missing");
        vec3 eye={1.72f*hand,14.f,kZ0+7.2f};
        require(!hit(m,surface_kind::kDeck,eye,{0,-1,0},0,4),"blocked deck well");
        require(hit(m,surface_kind::kDeck,eye+vec3(.80f*hand,0,0),{0,-1,0},0,4),"well surround missing");
        for(int row=0;row<kPortholeRows;++row) {
            for(int j=0;;++j) {
                float s=kPortholeRowStart[row]+j*kPortholePitch;
                if(s>=33.65f) break;
                if(!bow_openings::isPort(s,row)) continue;
                vec3 p={18*hand,fcTop(s)-kPortholeRowDrop[row],kZ0+s};
                require(!hit(m,surface_kind::kHull,p,dir,0,18),"occluded port at station "+std::to_string(s));
                require(hit(m,surface_kind::kHull,p+vec3(0,.38f,0),dir,0,18),"missing plate at "+std::to_string(s));
                ++ports;
            }
        }
    }
    require(ports==38,"sidelight count changed");
    std::printf("PASS 2 hawse pipes, 2 chain wells, %d sidelights with adjacent steel\n",ports);
}
// Follow the exported starboard shot across its entire motion. The
// pressure suit has its own independent traversal/clearance test.
void checkPromenade(const MeshData& shell, const Room& room) {
    require(nextTourShot(kPromenadeShot)==kPromenadeShot,"promenade must loop separately");
    require(shell.triangles()<140000,"side detail exceeded the superstructure budget");
    for(int tier=0;tier<3;++tier) {
        const float h=bridge::widthAtFront(tier);
        for(float x:{-3.5f,-.5f,4.5f}) {
            const auto lip=bridge::edge(x*h/13,tier,h);
            glm::vec3 normal;
            const auto probe=lip+vec3(0,-.095f,-2.f);
            const float at=well::ray(probe,{0,0,1},3.f,normal);
            require(at>1.74f && at<2.09f,"ROV range missed a cantilever");
            require(hit(shell,surface_kind::kPromenade,probe,{0,0,1},1.87f,2.13f),
                    "missing drawn fascia under bridge range probe");
            if(tier==2) require(collision::insideHull(bridge::brow(lip,h)),
                                "ROV can cross the folded wheelhouse brow");
        }
    }
    int bent[2]={}, linings[2]={};
    for(const auto& v:shell.vertices) {
        const auto p=v.position;
        // Behind the two B-deck windows that border the breach the
        // usable room extends right out to the inner wall lining.
        if(p.y>manifest::floorY+.05f && p.y<manifest::deckhead-.05f &&
           std::abs(p.z-manifest::centerZ)<manifest::halfLength-.08f &&
           p.x>manifest::innerX)
            require(p.x>=manifest::shellX-.20f,"window geometry protrudes into B-64");
        if(v.kind==surface_kind::kLining && p.z>63.f) {
            ++linings[p.x>0?0:1];
            require(p.y>17.f || p.x<0.f || std::abs(p.z-manifest::centerZ)>manifest::halfLength-.08f,
                    "recess was cut into the accessible stateroom");
        }
        if(v.kind!=surface_kind::kPromenade)continue;
        if(p.y>17.5f && p.y<19.4f && std::abs(p.x)<aDeckHalf(p.z-kZ0)-.14f)
            ++bent[p.x>0?0:1];
    }
    require(linings[0]>300 && linings[1]>300,"sealed recesses missing from a flank");
    require(bent[0]>300 && bent[1]>300,"missing recessed structure on one flank");
    auto prev=promenadeTourPose(0.f);
    float arc=0.f;
    bool crossed=false;
    // A set of short straight segments probes thin jambs and props as
    // well as the coarse collision volume used during regular play.
    constexpr int samples=240;
    for(int i=1;i<=samples;++i) {
        const auto p=promenadeTourPose(float(i)/samples);
        const vec3 move=p.position-prev.position;
        const float d=glm::length(move);
        require(d>1e-4f && d<.37f && finite(p.position),"abrupt promenade travel");
        require(std::abs(p.yawDeg-prev.yawDeg)<5.f &&
                std::abs(p.pitchDeg-prev.pitchDeg)<5.f,"abrupt promenade aim");
        require(!hit(shell,-1,prev.position,move/d,0,d),"side skin blocks approach");
        require(!hit(room.mesh,-1,prev.position,move/d,0,d),"room blocks approach");
        if(p.position.x>=14.f)require(!insideSolid(p.position,.7f),"survey too close to hull");
        if(p.position.x<=manifest::shellX && prev.position.x>manifest::shellX) {
            require(std::abs(p.position.z-manifest::centerZ)<.6f &&
                    p.position.y<manifest::deckhead-.65f &&
                    p.position.y>manifest::floorY+.65f,"missed B-64 opening");
            crossed=true;
        }
        arc+=d;
        prev=p;
    }
    float floor;
    require(crossed && collision::roomFloorAt(prev.position,floor),"promenade must enter B-64");
    std::printf("PASS starboard survey: %.2f m in %d s, entry through B-64\n",arc,kPromenadeSeconds);
}

void checkRelic(const MeshData& shell, const MeshData& trim, const MeshData& oxide, const Room& room) {
    require(nextTourShot(kRelicShot)==kRelicShot && rovOnly(kRelicShot),"relic loop");
    auto prev=fixedView(kRelicShot);
    constexpr int samples=360;
    float travel=0.f, maxTurn=0.f, checkFloor=0.f, maxJump=0.f;
    int entries=0;
    for(int i=1;i<=samples;++i) {
        const auto pose=relicTourPose(float(i)/samples);
        auto move=pose.position-prev.position;
        const float d=glm::length(move);
        require(finite(pose.position) && std::isfinite(pose.pitchDeg) && std::isfinite(pose.yawDeg) &&
                d>1.e-5f && d<.245f,"abrupt B-64 tracking");
        float turn=std::hypot(std::remainder(pose.yawDeg-prev.yawDeg,360.f),pose.pitchDeg-prev.pitchDeg);
        maxTurn=std::max(maxTurn,turn);
        for(auto part:{&shell,&trim,&oxide,&room.mesh})
            require(!hit(*part,-1,prev.position,move/d,0,d),"B-64 camera intersects wreck");
        if(prev.position.x>=manifest::shellX && pose.position.x<manifest::shellX) {
            ++entries;
            require(std::abs(pose.position.z-manifest::centerZ)<.45f &&
                    pose.position.y>manifest::floorY+.7f &&
                    pose.position.y<manifest::deckhead-.7f,"B-64 camera misses portal");
        }
        Rov rov;
        rov.setPose(pose.position,pose.yawDeg,pose.pitchDeg);
        rov.update(1.f/60.f,PilotInput{});
        float jump=glm::length(rov.state().position-pose.position);
        if(jump>.01f && jump>maxJump)
            std::fprintf(stderr,"handoff %d (%.2f %.2f %.2f) moved %.4f\n",
                         i,pose.position.x,pose.position.y,pose.position.z,jump);
        maxJump=std::max(maxJump,jump);
        travel+=d;
        prev=pose;
    }
    require(travel>22.f && entries==1 && collision::roomFloorAt(prev.position,checkFloor),"relic end");
    const auto target=manifest::key-prev.position;
    float range=glm::length(target);
    require(range>.85f && range<1.38f && !hit(room.mesh,-1,prev.position,target/range,.02f,range-.012f),
            "relic tour does not end on key");
    std::printf("PASS B-64 track: %d samples, %.2fm, turn %.3f deg, hand-off %.5fm, key %.2fm\n",
                samples,travel,maxTurn,maxJump,range);
    require(maxTurn<2.8f && maxJump<.01f,"B-64 camera or handoff discontinuity");
}

// Independently sample every tenth of a second. Check the swept optical
// centre against the real triangles, and a pilot takeover against the
// coarser manoeuvring volumes. A path can pass one test and fail the other.
void checkKeel(const MeshData& bow,const MeshData& gear,const Room& hold,vec3 center) {
    require(nextTourShot(kKeelShot)==kKeelShot && rovOnly(kKeelShot),"cargo loop");
    ViewPose prev=fixedView(kKeelShot);
    const int samples=10*tourSeconds(kKeelShot);
    float arc=0.f,maxJump=0.f,maxTurn=0.f;
    int entries=0;
    for(int i=0;i<=samples;++i) {
        auto pose=tourPose(kKeelShot,float(i)/samples);
        auto p=pose.position;
        auto move=p-prev.position;
        const float distance=glm::length(move);
        require(finite(p) && std::isfinite(pose.pitchDeg) && std::isfinite(pose.yawDeg) &&
                std::abs(pose.pitchDeg)<84.f && distance<.185f &&
                (i?distance>1.e-5f:distance<1.e-5f),"cargo path speed or opening pose");
        const float turn=std::hypot(std::remainder(pose.yawDeg-prev.yawDeg,360.f),pose.pitchDeg-prev.pitchDeg);
        maxTurn=std::max(maxTurn,turn);
        if(i)for(auto part:{&gear,&hold.mesh,&bow})
            require(!hit(*part,-1,prev.position,move/distance,0,distance),
                    "cargo camera intersects wreck at "+std::to_string(i));
        if(p.y<center.y && prev.position.y>=center.y) {
            ++entries;
            require(glm::length(p-center)<.78f,"camera missed No. 3");
        }
        Rov pilot;
        pilot.setPose(p,pose.yawDeg,pose.pitchDeg);
        pilot.update(1.f/60.f,PilotInput{});
        auto jump=glm::length(pilot.state().position-p);
        if(jump>.01f && jump>maxJump)
            std::fprintf(stderr,"cargo handoff %d (%.2f %.2f %.2f) moved %.4f\n",i,p.x,p.y,p.z,jump);
        maxJump=std::max(maxJump,jump);
        arc+=distance;
        prev=pose;
    }
    float floor;
    require(arc>35.f && entries==1 && collision::roomFloorAt(prev.position,floor) &&
            prev.position.y>floor+.85f && prev.position.y<1.f,"cargo end");
    std::printf("PASS Keel: %d samples, %.2fm, max turn %.2f deg, hand-off %.5fm\n",samples,arc,maxTurn,maxJump);
    require(maxTurn<2.8f && maxJump<.01f,"cargo camera or handoff discontinuity");
}

void checkWell(const MeshData& bow,const Room& hold) {
    auto gear=deckgear::build();
    geometry(gear,"well-deck structure and rigging");
    require(gear.triangles()<57000,"over budget on well deck");
    require(hold.otherPortals.size()==1,"missing second cargo entrance");
    const auto& second=hold.otherPortals.front();
    const vec3 center=.5f*(vec3(second[0])+vec3(second[2]));
    require(std::abs(center.z-49.2f)<.01f,"No. 3 is not over the cargo room");
    const vec3 down(0,-1,0);
    for(float s:well::kLips) {
        const vec3 p=well::seat(s);
        require(hit(gear,surface_kind::kAnchor,p-down*.04f,down,.032f,.049f),
                "the coaming missed its bearing point");
        const float r=well::radius(s);
        require(hit(gear,surface_kind::kShackle,well::axis(s),down,r-.022f,r+.028f),
                "the mast is floating above a hatch");
    }
    collision::clearCarvedRooms();
    collision::addCarvedRoom(hold);
    float floor;
    // Sample a 1.2 metre wide vertical corridor, not just a single ray
    // through the portal metadata. All three real meshes must be open.
    for(vec3 mid:{vec3(0,9,42.9f),vec3(.35f,9,42.1f),center}) {
        for(int i=0;i<=8;++i) {
            const float angle=i*.78539816f;
            const auto start=mid+vec3(std::cos(angle),0,std::sin(angle))*(i==8?0.f:.60f)+vec3(0,4.9f,0);
            require(!hit(gear,-1,start,down,0,8.4f),"mast/rigging blocks the cargo entrance");
            require(!hit(hold.mesh,-1,start,down,0,8.4f),"cargo ceiling not open");
            require(!hit(bow,-1,start,down,0,8.4f),"well floor not open");
        }
        require(collision::roomFloorAt(mid+vec3(0,1,0),floor) && floor<0.f,"missing cargo portal prism");
    }
    // Cargo free space must not cancel contacts with the fallen mast,
    // the beams over the web, or the hatch rims.
    const vec3 spine=well::axis(49.f);
    vec3 normal;
    const float contact=collision::raycast(spine+vec3(0,2,0),down,3.f,&normal);
    require(contact>1.52f && contact<1.82f && normal.y>.84f &&
            collision::insideHull(spine),"range sensor missed foremast above a portal");
    vec3 feet=spine+vec3(0,.24f,0),velocity(0,-.6f,0);
    require(collision::resolveCapsule(feet,velocity,.6f,2.1f,0.f,1.f/120.f) &&
            feet.y>spine.y+.32f && velocity.y>-.07f,"diver fell through foremast");
    require(!collision::roomFloorAt({0,10,46.1f},floor),"two portals accidentally merged");
    require(hit(hold.mesh,-1,{0,10,46.1f},down,0,1.4f) && hit(bow,-1,{0,10,46.1f},down,0,1.4f),
            "deck strip missing between cargo openings");
    vec3 p=center+vec3(0,3.2f,0);
    Rov rov;
    rov.setPose(p,0,-55);
    for(int leg=0;leg<2;++leg) {
        PilotInput pilot;
        pilot.heave=leg?1.f:-1.f;
        for(int i=0;i<400;++i) {
            vec3 velocity(0,2.f*pilot.heave,0);
            p.y+=velocity.y/120.f;
            require(!collision::resolveCapsule(p,velocity,.6f,2.1f,.35f,1.f/120.f),"suit blocked at No. 3");
        }
        for(int i=0;i<1400;++i) {
            rov.update(1.f/120.f,pilot);
            auto q=rov.state().position;
            require(std::abs(q.z-center.z)<.015f && std::abs(q.x)<.015f,"ROV displaced at No. 3");
            if(leg?q.y>12.f:q.y<6.f)break;
        }
        require(leg?rov.state().position.y>12.f:rov.state().position.y<6.f,"ROV blocked at No. 3");
    }
    checkKeel(bow,gear,hold,center);
    collision::clearCarvedRooms();
    std::printf("PASS No. 2 and 3 cargo mouths, three load seats, clear ceiling, suit and ROV round trip\n");
}

void checkPortal(const Room& r) {
    geometry(r.mesh,r.name);
    collision::clearCarvedRooms();
    collision::addCarvedRoom(r);
    vec3 center=(vec3(r.portal[0])+vec3(r.portal[1])+vec3(r.portal[2])+vec3(r.portal[3]))*.25f;
    float start=center.y+3.1f;
    auto preset=fixedView(r.roomId==4?25:r.roomId==5?24:20+r.roomId);
    float floor;
    require(collision::roomFloorAt(preset.position,floor) && preset.position.y>=floor+.85f,
            std::string("room camera outside: ")+r.name);
    // Inside the actual triangle mesh the inspection camera must not
    // cross any portal beams, props or lines between sample points.
    const int shot=r.roomId==4?25:r.roomId==5?24:20+r.roomId;
    require(isCabinShot(shot),"missing tour");
    auto last=cabinTourPose(shot,0.f);
    float arc=0.f;
    for(int i=1; i<=90; ++i) {
        auto now=cabinTourPose(shot,i/90.f);
        require(finite(now.position) && std::isfinite(now.yawDeg) && std::isfinite(now.pitchDeg),
                std::string("invalid cabin view: ")+r.name);
        require(collision::roomFloorAt(now.position,floor) && now.position.y>floor+.29f,
                std::string("cabin camera outside: ")+r.name);
        auto dir=now.position-last.position;
        const float step=glm::length(dir);
        require(step>0.f && step<.25f,"unexpected step");
        require(!hit(r.mesh,-1,last.position,dir/step,0,step),std::string("shot through prop: ")+r.name);
        arc+=step;
        last=now;
    }
    std::printf("PASS interior tour %d: %.2f m, 90 unobstructed camera segments\n",shot,arc);
    if(r.roomId==1) {
        require(r.mesh.triangles()>60000 && r.mesh.triangles()<119000,"cargo detail budget");
        const vec3 eye(3.f,-.22f,50.72f);
        const vec3 dir=manifest::lock-eye;
        require(!hit(r.mesh,-1,eye,glm::normalize(dir),.04f,glm::length(dir)-.04f),
                "cargo blocks safe on approach");
        size_t canvas=0;
        float clearance=1e5f;
        for(auto& v:r.mesh.vertices)if(v.kind==surface_kind::kLinen && v.wear>.7f) {
            ++canvas;
            for(float x:{-3.4f,3.4f})for(float z:{37.2f,47.f}) {
                glm::vec2 d=glm::vec2(v.position.x-x,v.position.z-z);
                clearance=std::min(clearance,glm::length(d));
            }
        }
        require(clearance>.224f,"canvas intersects a hold pillar");
        require(canvas>4000,"cargo mail detail missing");
        std::printf("PASS cargo dressing leaves lock visible, %zu canvas vertices\n",canvas);
    }
    if(r.roomId==2) {
        require(r.mesh.triangles()>60000 && r.mesh.triangles()<108000,"landing detail budget");
        const auto bell=interior_stairs::keyItemPosition();
        for(auto p:{vec3(.34f,17.61f,86.51f),vec3(1.12f,18.36f,88.01f)}) {
            auto d=bell-p;
            require(!hit(r.mesh,-1,p,glm::normalize(d),.04f,glm::length(d)-.17f),
                    "stairwell access to bell");
        }
        auto dial=vec3(.68f,20.255f,79.467f), eye=vec3(-.41f,20.72f,82.25f);
        require(hit(r.mesh,surface_kind::kEnamel,eye,glm::normalize(dial-eye),.04f,3.3f),
                "missing landing dial");
        std::printf("PASS dial and bell clear of landing ironwork\n");
    }
    if (r.roomId==3) {
        int holes=0;
        for (float z:{103.05f,111.05f,119.05f}) for (float x:{-2.52f,2.52f}) {
            int open=0;
            for (int i=-1;i<=1;++i) {
                vec3 o(x+1.25f*i,9.1f,z+.38f),dir(0,0,-1);
                if (hit(r.mesh,surface_kind::kFurnace,o,dir,.25f,.42f)) continue;
                ++open;
                require(!hit(r.mesh,-1,o,dir,.02f,1.72f),"blocked firing throat");
                require(hit(r.mesh,surface_kind::kVoid,o,dir,1.79f,1.91f),"missing flue cap");
            }
            require(open==1,"need one real opening in each tube sheet");
            holes+=open;
        }
        require(r.mesh.triangles()<145000,"boiler detail budget");
        std::printf("PASS %d deep interior flues, 12 closed ports\n",holes);
    }
    if(r.roomId==5) {
        require(r.mesh.triangles()>20000 && r.mesh.triangles()<62000,"radio room detail budget");
        const auto coil=interior_marconi::keyItemPosition();
        for(auto pair:{std::make_pair(vec3(-1.72f,22.94f,132.4f),manifest::tape),
                       std::make_pair(vec3(1.74f,22.46f,132.72f),coil)}) {
            auto ray=pair.second-pair.first;
            require(!hit(r.mesh,-1,pair.first,glm::normalize(ray),.04f,glm::length(ray)-.09f),
                    "wireless equipment obscures a find");
        }
        std::printf("PASS wireless slip and coil clear of bench fittings\n");
    }
    if (r.roomId==4) {
        using namespace manifest;
        MeshData oxide;
        auto shell=superstructure::build(&oxide);
        auto trim=hulltrim::build(&oxide);
        geometry(shell,"decks around B-64");
        checkRelic(shell,trim,oxide,r);
        checkPromenade(shell,r);
        require(r.mesh.triangles()<136000,"stateroom detail exceeded budget");
        // The porcelain and cloth must never cover the recovery dish.
        for(V eye : {V(8.98f,16.11f,114.919f),V(9.41f,15.87f,114.72f),V(8.52f,15.66f,115.06f)}) {
            float distance=glm::length(key-eye);
            require(!hit(r.mesh,-1,eye,(key-eye)/distance,.02f,distance-.013f),"key obscured by dressing table");
        }
        std::printf("PASS B-64 key visible from three approaches\n");
        for(float u:{-.68f,0.f,.68f})for(float v:{-.72f,0.f,.72f}) {
            const V origin=breach+V(2.f,v,u);
            require(!hit(shell,-1.f,origin,{-1,0,0},0,2.69f),"steel closes cabin");
            require(!hit(r.mesh,-1.f,origin,{-1,0,0},0,2.69f),"prop closes cabin");
        }
        const V sideOrigin=breach+V(2.f,.3f,1.86f);
        require(hit(r.mesh,-1.f,sideOrigin,{-1,0,0},0,2.69f),"side frame lost");
        Rov rov;
        rov.setPose({16.2f,15.8f,centerZ},270,0);
        PilotInput pilot;
        for(int leg=0;leg<2;++leg) {
            pilot.surge=leg?-1.f:1.f;
            for(int i=0;i<1500;++i) {
                rov.update(1.f/120.f,pilot);
                V q=rov.state().position;
                require(finite(q) && std::abs(q.z-centerZ)<.11f,"ROV slid out the side");
                if(leg?q.x>15.6f:q.x<10.67f)break;
            }
            require(leg?rov.state().position.x>15.6f:rov.state().position.x<10.67f,"ROV side route");
        }
        for(bool walk:{false,true}){
            Ads suit;
            suit.init({walk?10.4f:16.5f,walk?14.32f:14.54f,centerZ},walk?.5f*kPi:1.5f*kPi,0);
            AdsInput cmd;
            cmd.moveForward=1;
            cmd.boost=true;
            for(int i=0;i<1200;++i) {
                const V before=suit.state().position;
                suit.update(1.f/120.f,cmd);
                const V p=suit.state().position;
                require(finite(p) && glm::length(p-before)<.06f,"suit jumped at the sill");
                if(walk?p.x>15.4f:p.x<9.9f) break;
            }
            require(walk?suit.state().position.x>15.4f:suit.state().position.x<9.9f,"suit passage");
            if(walk)require(suit.state().mode==AdsMode::Swimming,"walked in open water");
        }
        std::printf("PASS B-64 open skin, ROV round trip, ADS ingress and walk off sill\n");
        collision::clearCarvedRooms();
        return;
    }
    float end=std::max(center.y-3.1f,r.boundsMin.y+.51f);
    vec3 pos(center.x,start,center.z);
    for(int leg=0;leg<2;++leg) {
        constexpr int count=360;
        float step=(end-start)/count*(leg?-1:1);
        for(int i=0;i<count;++i) {
            vec3 velocity(0,step*120,0);
            pos.y+=step;
            vec3 before=pos;
            collision::resolveCapsule(pos,velocity,.60f,2.1f,.35f,1.f/120.f);
            require(finite(pos) && glm::length(pos-before)<.01f,std::string("blocked capsule: ")+r.name);
            require(!collision::insideHull(pos),std::string("inside hull: ")+r.name);
        }
    }
    require(std::abs(pos.y-start)<.004f,"portal did not return");
    std::printf("PASS %s: capsule along (%.2f, %.2f), y %.2f to %.2f and back\n",r.name,center.x,center.z,start,end);
    Rov camera;
    camera.setPose(vec3(center.x,start,center.z),180,-65);
    PilotInput pilot;
    for(int leg=0;leg<2;++leg) {
        pilot.heave=leg?1.f:-1.f;
        for(int tick=0;tick<1400;++tick) {
            camera.update(1.f/120.f,pilot);
            auto p=camera.state().position;
            require(finite(p) && glm::length(glm::vec2(p.x-center.x,p.z-center.z))<.01f,
                    std::string("ROV side exit: ")+r.name);
            if(leg?p.y>start:p.y<end+.72f) break;
        }
        require(leg?camera.state().position.y>start:camera.state().position.y<end+.72f,
                std::string("ROV cannot cross opening: ")+r.name);
    }
    std::printf("PASS ROV descending and ascending through %s\n",r.name);
    collision::clearCarvedRooms();
}

// Test the actual torn shell, equipment and freestanding debris with the
// recorder's Catmull-Rom path. Also exercise taking control at the close-up.
void fracture(const MeshData& mesh) {
    require(nextTourShot(kFractureShot)==kFractureShot,"fracture loop must be independent");
    MeshData detail;
    const auto main=wreckbreak::build(&detail);
    geometry(main,"break at distance");
    geometry(detail,"break close detail");
    require(main.triangles()+detail.triangles()==mesh.triangles(),"break batch lost triangles");
    for(const auto& v:detail.vertices)
        require(v.kind==surface_kind::kRusticle,"distance gate lost structural geometry");
    require(!break_plant::visibleDetail({0,6,166},false) &&
            break_plant::visibleDetail({0,6,166},true) &&
            !break_plant::visibleDetail({0,6,169},true),"unstable detail selection");
    require(break_plant::visibleDetail(fractureTourPose(0).position,false),"first-frame details absent");
    MeshData debris=plates::build();
    geometry(debris,"break debris");
    auto last=fractureTourPose(0.f);
    float arc=0.f;
    float margin=100.f;
    constexpr int segments=144;
    for(int i=1;i<=segments;++i) {
        auto p=fractureTourPose(i/float(segments));
        require(finite(p.position)&&std::isfinite(p.yawDeg)&&std::isfinite(p.pitchDeg),"invalid break path");
        const vec3 delta=p.position-last.position;
        const float step=glm::length(delta);
        require(step>.0001f && step<.26f,"fracture camera jumped");
        require(!hit(mesh,-1,last.position,delta/step,0,step),"path intersects structure");
        require(!hit(debris,-1,last.position,delta/step,0,step),"path intersects debris");
        require(!insideSolid(p.position,.7f),"fracture path enters hull");
        require(break_plant::visibleDetail(p.position,true),"close detail dropped");
        require(p.position.y>collision::groundHeight(p.position.x,p.position.z)+.80f,"fracture path hits silt");
        margin=std::min(margin,-break_plant::contact(p.position).inside);
        arc+=step;
        last=p;
    }
    require(margin>.71f,"insufficient ROV clearance");
    std::printf("PASS fracture path %.3f m, %d swept segments, equipment clearance %.3f m\n",
                arc,segments,margin);

    // Check the literal holes through the tube sheets separately from
    // the virtual collision envelope. Grates and doors are separate kinds.
    for(const auto& b:break_plant::boilers) {
        vec3 axis=b.axis(),right=glm::cross(vec3(0,1,0),axis);
        float phi=glm::radians(b.roll);
        for(int j=-1;j<=1;++j) {
            float x=1.25f*j;
            vec3 p=b.face+right*(std::cos(phi)*x-.30f*std::sin(phi))+
                   vec3(0,std::sin(phi)*x+.30f*std::cos(phi),0);
            bool open=j==int(b.seed%3u)-1;
            require(hit(mesh,surface_kind::kFurnace,p+axis*.15f,-axis,.08f,.17f)!=open,"incorrect port cut");
            if(open) require(hit(mesh,surface_kind::kVoid,p+axis*.15f,-axis,1.5f,1.8f),"missing recessed flue");
        }
    }
    require(break_plant::contact({2.77f,6.33f,146.96f}).inside>.25f,"steam main contact");
    require(break_plant::contact({-6.2f,9.28f,145.63f}).inside>0.f,"walkway contact");
    const auto& b=break_plant::boilers[1];
    auto contactPoint=b.face+.25f*b.axis();
    require(collision::insideHull(contactPoint),"boiler contact");
    vec3 n(0.f);
    const float dist=collision::raycast(b.face+b.axis()*20.f,-b.axis(),30.f,&n);
    require(std::abs(dist-19.67f)<.04f,"ray missed faceplate");
    vec3 feet=b.face+vec3(0,-.9f,.44f),velocity(0,0,-1);
    require(collision::resolveCapsule(feet,velocity,.6f,2.1f,0.f,1.f/120.f) &&
            feet.z>b.face.z+.90f,"suit entered boiler");
    Rov camera;
    camera.setPose(last.position,last.yawDeg,last.pitchDeg);
    PilotInput pilot;
    pilot.surge=1.f;
    bool contact=false;
    for(int i=0;i<580;++i) {
        camera.update(1.f/120.f,pilot);
        const auto& state=camera.state();
        require(finite(state.position)&&break_plant::contact(state.position).inside<-.67f,"ROV entered boiler");
        contact|=state.touchingHull;
    }
    require(contact,"ROV did not reach equipment");
    std::printf("PASS 3 open flues, 6 closed doors, boiler ray, suit and ROV contacts\n");
}

void trailChecks() {
    using namespace manifest;
    auto add=[](const Room& room){collision::addCarvedRoom(room);};
    collision::clearCarvedRooms();
    add(interior_cargo::build());add(interior_b64::build());add(interior_marconi::build());
    for(int i=0;i<parts;++i) {
        auto mesh=manifest::build(Part(i));
        geometry(mesh,("trail part "+std::to_string(i)).c_str());
    }
    auto aim=[](V eye,V p){
        Camera cam;
        V v=p-eye;
        cam.position=eye;
        cam.yaw=std::atan2(v.x,-v.z);
        cam.pitch=std::atan2(v.y,std::hypot(v.x,v.z));
        return cam;
    };
    // Rigid lock transforms keep the bit in the keyway and all dial
    // centres attached as the wheel drives the door around the hinge.
    for(float t:{0.f,.13f,.6f,1.f}){
        auto map=[](glm::mat4 m,V p){return V(m*glm::vec4(p,1.f));};
        require(glm::length(map(doorModel(t),hinge)-hinge)<.0001f,"hinge moved");
        require(glm::length(map(keyModel(t,.75f),keyhole)-map(doorModel(t),keyhole))<.0001f,"key slipped");
        const auto seat=insertModel(t,.75f);
        require(glm::length(map(seat,key+keyAxis*.061f)-map(doorModel(t),keyhole))<.0001f,
                "key shank off axis");
        require(glm::length(map(seat,key)-map(doorModel(t),keyhole+safeFront*.061f))<.0001f &&
                std::abs(glm::determinant(glm::mat3(seat))-1.f)<.0001f,"key pose changed scale");
        for(int i=0;i<3;++i){
            const V axle=dialLocal(i);
            const V p=safeOrigin+axle.x*safeRight+axle.y*up+axle.z*safeFront;
            require(glm::length(map(dialModel(t,i,4.f),p)-map(doorModel(t),p))<.0001f,"loose dial");
        }
    }
    const Camera tray=aim({8.47f,16.04f,114.83f},key);
    const Camera paper=aim({-1.72f,22.94f,132.4f},tape);
    const Camera face=aim({3.f,-.22f,50.72f},lock);
    const Camera rear=aim(safeOrigin-safeFront*1.47f,lock);
    const Camera gem=aim(face.position,pendant);
    auto check=[&](bool tapeFirst) {
        setDoorContact(0.f);
        Trail t;
        auto use=[&](const Camera& c,bool clean=true){return t.update(1.f/60.f,c,true,false,clean);};
        require(!use(rear) && !t.inspected(),"reached through rear of safe");
        require(!use(aim({6.25f,15.72f,114.82f},key)),"reached through cabin wall");
        require(!use(aim({7.04f,14.45f,114.82f},key)),"reached through dresser");
        require(!use(aim({7.04f,15.81f,117.58f},key)),"key beyond arm reach");
        require(!use(aim({8.47f,16.04f,114.83f},{10.f,16.f,114.8f})),"key behind diver");
        require(!use(aim({-1.9f,21.71f,134.2f},tape)),"reached through recorder");
        require(use(face,false) && t.inspected() && !t.outerOpen(),"muddy safe");
        require(use(face) && !t.outerOpen() && !t.entering(),"safe without key");
        if(tapeFirst)require(use(paper) && t.hasTape(),"tape-first route");
        require(use(tray) && t.hasKey() && !use(tray),"key duplicated or lost");
        if(!tapeFirst) {
            require(use(face) && t.outerOpen() && !t.entering(),"entered without reading tape");
            require(use(paper) && t.hasTape(),"tape after unlocking outer door");
        }
        require(!use(paper),"copied tape still consuming the action key");
        require(use(face,false) && !t.entering(),"uncleared inner lock");
        require(use(face) && t.entering(),"keypad did not open");
        t.press(4);t.press(3);t.press(Trail::Erase);
        require(t.digits()=="4","backspace");
        t.press(Trail::Accept);
        require(t.entering() && !t.unlocked(),"short entry");
        t.press(Trail::Cancel);
        require(t.outerOpen() && !t.entering() && t.digits().empty(),"cancel lost key or kept digits");
        require(use(face) && t.entering(),"retry");
        t.update(.02f,tray,false,false,true);
        require(!t.entering(),"input after leaving safe");
        require(use(face) && t.entering(),"approach again");
        for(int n:{8,7,4,2})t.press(n);
        require(t.digits()=="874","fourth digit should be ignored");
        t.press(Trail::Accept);
        require(t.rejected() && t.entering() && !t.unlocked(),"wrong code accepted");
        for(const char* c=code;*c;++c)t.press(*c-'0');
        t.press(Trail::Accept);
        require(t.unlocked() && !t.entering() && t.openAmount()==0.f,"code did not release door");
        require(!t.update(swingSeconds*.5f,gem,true,false,true) && !t.recovered(),"pickup during swing");
        t.update(swingSeconds,gem,false,false,true);
        require(t.openAmount()==1.f && t.next()==Target::Jewel,"door did not open");
        require(!use(aim(rear.position,pendant)),"jewel through safe wall");
        require(use(gem) && !use(gem) && t.returning(),"jewel duplicate or missing");
        require(!t.delivered() && t.update(.01f,gem,false,true,true) && t.delivered(),"delivery missing");
        require(!t.update(.01f,gem,true,true,true) && t.next()==Target::None,"duplicate delivery");
    };
    check(false);check(true);
    collision::clearCarvedRooms();
    std::printf("PASS side quest permutations, obstruction, two locks, retry, timing and delivery\n");
}

void riftChecks() {
    MeshData oxides;
    const auto deck=boatdeck::build(), shell=superstructure::build(&oxides), scree=slide::build(), trim=hulltrim::build(&oxides);
    const auto& crust=oxides;
    geometry(crust,"gallery oxides");
    require(crust.triangles()>16000 && crust.triangles()<115000,"gallery corrosion budget");
    size_t onPort=0,onStarboard=0;
    for(const auto& v:crust.vertices) {
        require(std::abs(v.position.x)>8.f && v.position.y>8.f &&
                std::abs(v.position.z-manifest::centerZ)>3.8f,"oxide crosses navigable volume");
        if(v.position.x>0.f) ++onStarboard;
        else ++onPort;
    }
    require(onStarboard>3200 && onPort>3200,"missing rust on a gallery");
    geometry(deck,"boat deck fitments");
    geometry(scree,"displaced windows and scree");
    const auto talusField=talus::build(scree);
    geometry(talusField.rubble,"loose fragments and sediment fans");
    require(talusField.rubble.triangles()>9000 && talusField.rubble.triangles()<42000,
            "settled debris budget");
    require(talusField.pixels.size()==size_t(talus::width)*talus::height*2,"bed atlas size");
    int marks[2]={},fringes=0;
    for(size_t i=0;i<talusField.pixels.size();i+=2) {
        int x=int((i/2)%talus::width);
        if(talusField.pixels[i]>80) ++marks[x<talus::width/2];
        if(talusField.pixels[i+1]>80 && !talusField.pixels[i])++fringes;
    }
    require(marks[0]>3500 && marks[1]>3500 && fringes>10000,"bed contacts on both sides");
    for(const auto& v:talusField.rubble.vertices) {
        auto p=v.position;
        float depth=p.y-noise::seabedHeight(p.x,p.z);
        require(depth>-.7f && depth<.7f,"loose debris floats or is buried");
        require(v.kind==surface_kind::kSeabed || v.kind>=talus::loose,"unmarked loose fragment");
    }
    require(deck.triangles()<85000 && scree.triangles()<55000,"exterior detail budget");
    // Projecting hoods must match all six recesses. Keep the skylight
    // clear across the centre and the swept radius of a dive through it.
    for(float sign:{-1.f,1.f})for(float offset:superstructure::house::kWindows) {
        using namespace superstructure::house;
        float s=kHouseS0+offset, t=kHouseHalf/boatDeckHalf(s);
        vec3 from{sign*(kHouseHalf+.35f),kBoatDeckY+kDeckCamber*(1.f-t*t)+kWinTop+.05f,s+kZ0};
        require(hit(deck,surface_kind::kShackle,from,{-sign,0,0},0,.29f),"missing radio eyebrow");
    }
    for(float dx:{-.65f,0.f,.65f})for(float dz:{-.65f,0.f,.65f}) {
        vec3 origin{dx,25.00f,130.80f+dz};
        require(!hit(deck,-1,origin,{0,-1,0},0,2.05f) &&
                !hit(shell,-1,origin,{0,-1,0},0,2.05f),"radio skylight obstructed");
    }
    std::printf("PASS Marconi exterior: 6 window hoods, 9 clear roof probes\n");
    require(nextTourShot(kRiftShot)==kRiftShot && kRiftShot!=kPromenadeShot,"ascent cannot loop separately");
    // The displacement derivative never reverses the ordering of two
    // decks. A vertical tangent remains vertical, including the kink.
    float deepest=0,least=1.f;
    for(int i=-54;i<=54;++i)for(int j=220;j<=620;++j) {
        float x=.25f*i,z=.25f*j;
        float drop=rift::sag(x,z);
        deepest=std::max(deepest,drop);
        require(drop>=0 && std::isfinite(drop),"invalid deck drop");
        if(std::abs(x)<6.f && z<139.f)require(drop==0,"centreline moved");
        float prev=10.f;
        for(int n=1;n<=48;++n) {
            float y=rift::height(10.f+n*.25f,x,z);
            least=std::min(least,(y-prev)*4.f);
            prev=y;
        }
    }
    require(least>.25f && deepest>3.5f,"inverted or absent gallery failure");
    for(auto g:{rift::starboard,rift::port}) {
        float s=.5f*(g.first+g.last);
        float edge=rift::edgeWidth(g.side,s);
        require(edge>8.7f && edge<boatDeckHalf(s)-1.5f,"torn lip width");
        require(rift::edgeInset(g.side,g.first)==0 && rift::edgeInset(g.side,g.last)==0,"discontinuous roof cut");
        float x=g.side*(edge-.85f);
        float y=rift::height(kBoatDeckY+kDeckCamber*(1.f-x*x/(boatDeckHalf(s)*boatDeckHalf(s))),x,s+kZ0);
        require(std::abs(y-collision::groundHeight(x,s+kZ0))<.05f,"collision lags sag");
        require(hit(shell,surface_kind::kDeck,{x,y+.5f,s+kZ0},{0,-1,0},.34f,.66f),"walk height above empty gap");
    }
    for(float z:{84.f,95.f,130.8f})
        require(!hit(deck,-1,{0,27,z},{0,-1,0},0,6.f),"new fitments block a dive shaft");
    require(hit(deck,-1,{0,21.47f,120.f},{0,-1,0},.25f,2.02f),"missing after uptake interior");
    // The compass guides an upright pressure suit down the centreline.
    // At cruise altitude, test the full capsule, including a small
    // cross-track drift, instead of only following a camera at y=27.
    for(float x:{-.28f,0.f,.28f})for(int j=0;j<=180;++j) {
        vec3 feet{x,25.62f-Ads::eyeHeight(),93.f+.21f*j}, pos=feet, velocity{0,0,-.8f};
        collision::resolveCapsule(pos,velocity,.60f,2.10f,.35f,1.f/120.f);
        require(glm::length(pos-feet)<.012f,"navigation corridor obstructed at "+std::to_string(j));
    }
    require(deck_remains::contact({6.96f,22.f,112.34f}).inside>0 &&
            collision::insideHull({6.96f,22.f,112.34f}),"missing trunk collision");
    require(deck_remains::contact({0,22.f,95.f}).inside<-1.f,"trunk seals boiler access");
    require(noise::seabedHeight(14,130)-noise::seabedHeight(24,130)>3.f &&
            noise::seabedHeight(-14,94)-noise::seabedHeight(-24,94)>2.f,"missing slide bank");
    for(int i:{0,1}) {
        vec3 nose=slide::framePoint(i,0,2.56f);
        auto n=glm::normalize(slide::framePoint(i,0,2.56f,.5f)-nose);
        require(hit(scree,-1,nose+n*.8f,-n,.56f,1.08f),"fallen lintel missing");
        require(slide::contact(nose).inside>0 && collision::insideHull(nose),"suit missed lintel");
        auto hole=slide::framePoint(i,0,1.39f);
        require(slide::contact(hole).inside<-.43f && !collision::insideHull(hole),"false plane across fallen window");
        vec3 normal;
        float dist=collision::raycast(nose+n*1.55f,-n,2.5f,&normal);
        require(dist>1.f && dist<1.75f && glm::dot(n,normal)>.68f,"ray missed lintel");
        float empty=collision::raycast(hole+n*.27f,-n,.54f,&normal);
        require(empty==0.f,"ray hit nonexistent glass");
    }
    constexpr int count=288;
    auto prev=riftTourPose(0);
    float travel=0,clearance=100.f,maxTurn=0;
    require(prev.position.y<4.f,"ascent must start low");
    for(int i=1;i<=count;++i) {
        auto p=riftTourPose(i/float(count));
        vec3 move=p.position-prev.position;
        float d=glm::length(move);
        require(d>.0001f && d<.31f && finite(p.position),"abrupt ascent");
        maxTurn=std::max(maxTurn,std::hypot(p.pitchDeg-prev.pitchDeg,std::remainder(p.yawDeg-prev.yawDeg,360.f)));
        require(std::isfinite(maxTurn) && maxTurn<3.f,"abrupt tilt on ascent");
        for(auto part:{&shell,&scree,&deck,&trim,&crust,&talusField.rubble})
            require(!hit(*part,-1,prev.position,move/d,0,d),"camera crosses new geometry");
        require(!insideSolid(p.position,.7f) && slide::contact(p.position).inside<-.7f &&
                deck_remains::contact(p.position).inside<-.7f,"ascent crosses a collision proxy");
        clearance=std::min(clearance,p.position.y-noise::seabedHeight(p.position.x,p.position.z));
        // Taking the controls at any sample must not eject the ROV.
        Rov rov;
        rov.setPose(p.position,p.yawDeg,p.pitchDeg);
        rov.update(1.f/60.f,PilotInput{});
        require(glm::length(rov.state().position-p.position)<.01f,"jump on manual takeover");
        travel+=d;
        prev=p;
    }
    require(travel>35.f && clearance>1.f && prev.position.y>24.f,"incomplete ascent");
    std::printf("PASS gallery: drop %.3f m, minimum vertical scale %.3f, ascent %.2f m, "
                "bed margin %.2f m, turn %.2f degrees per sample, %d clear segments and handoffs\n",
                deepest,least,travel,clearance,maxTurn,count);
}

void standOffChecks() {
    require(nextTourShot(kStandOffShot)==kStandOffShot,"stand-off tour must loop independently");
    require(kStandOffLamp.y>solidTop(kStandOffLamp.z-kZ0,kStandOffLamp.x)+5.f,"carrier clearance");
    const auto start=fixedView(kStandOffShot);
    const vec3 stem(0,12,kZ0);
    auto prev=start;
    Rov rov;
    for (int i=0;i<=1200;++i) {
        const auto p=standOffPose(float(i)/1200.f);
        require(finite(p.position) && std::abs(glm::length(p.position-stem)-45.f)<.001f,"45 m stand-off");
        require(!insideSolid(p.position,1.f) && p.position.y>noise::seabedHeight(p.position.x,p.position.z)+3.f,
                "stand-off path intersects terrain");
        require(glm::length(p.position-prev.position)<.060f,"jump during survey");
        rov.setPose(p.position,p.yawDeg,p.pitchDeg,true);
        const auto eye=rov.camera();
        require(std::abs(eye.fovY-24.f*kDegToRad)<.001f,"survey zoom");
        require(glm::dot(eye.forward(),glm::normalize(vec3(2,10.15f,3)-p.position))>.99999f,"survey aim");
        prev=p;
    }
    require(glm::length(prev.position-start.position)<.001f,"survey loop seam");
    rov.setPose(start.position,start.yawDeg,start.pitchDeg);
    require(std::abs(rov.camera().fovY-55.f*kDegToRad)<.001f,"zoom leaked to a normal view");
}

void track() {
    standOffChecks();
    require(nextTourShot(3)==1 && nextTourShot(21)==22 && nextTourShot(24)==25 && nextTourShot(25)==21,
            "room and deck cycles must stay separate");
    for(int shot=1;shot<=kSurveyShots;++shot) for(int i=0;i<=480;++i) {
        auto p=bowTourPose(shot,float(i)/480.f);
        require(finite(p.position)&&std::isfinite(p.yawDeg)&&std::isfinite(p.pitchDeg),"invalid survey path");
        require(!hull::shape::insideSolid(p.position,.4f),"survey path inside hull");
        require(p.position.y>noise::seabedHeight(p.position.x,p.position.z)+.67f,"survey path inside ground");
    }
    std::printf("PASS survey path clears hull envelope and seabed\n");
}
}
int main() {
    try {
        {
            using namespace work_lamps;
            require(target(.42f)==1.f && target(2.f)==0.f && target(0.f)==0.f,"arm limits");
            require(extend(.12f,1.f)==.12f && extend(.85f,1.f)<.15f,"inboard lamps");
            for(int a=0;a<12;++a) {
                const float yaw=a*.52359878f;
                vec3 last;
                for(int j=-90;j<=90;++j) {
                    const float t=j*.01745329f;
                    vec3 aim(std::sin(t)*std::cos(yaw),-std::cos(t),std::sin(t)*std::sin(yaw));
                    const auto right=floodAxis(aim);
                    require(finite(right) && std::abs(glm::length(right)-1.f)<.0001f &&
                            std::abs(glm::dot(aim,right))<.0001f,"invalid flood basis");
                    require(j==-90 || glm::dot(last,right)>.9998f,"key and fill changed sides");
                    last=right;
                }
            }
            DepthPatch d;
            d.fill(1.f);
            d[4]=.8f;
            require(median(d,.1f,100.f)==0.f,"single close pixel moves arm");
            d[1]=d[3]=d[5]=d[7]=.8f;
            const float near=median(d,.1f,100.f);
            require(near>.48f && near<.51f,"near plate missed");
            float folds[3]{};
            for(int k=0;k<3;++k) {
                const int hz=30<<k;
                for(int j=0;j<hz/2;++j) folds[k]=follow(folds[k],.73f,1.f/hz);
                require(folds[k]>.87f && std::abs(folds[k]-folds[0])<.001f,"frame-dependent light");
                float back=folds[k];
                for(int j=0;j<hz*3;++j) back=follow(back,0.f,1.f/hz);
                require(back==0.f,"arm not at rest");
            }
        }
        geometry(ads_gear::build(),"helmet and jet");
        {
            Ads lit, dark;
            for(Ads* suit:{&lit,&dark}) {
                suit->init({0,28,-20},0,0);
                suit->refit();
                suit->setInfiniteResources(false);
            }
            dark.setWorkLights(false);
            for(int i=0;i<120;++i) { lit.update(1.f/60.f,{});dark.update(1.f/60.f,{}); }
            require(dark.state().battery-lit.state().battery>.00027f,"lamp switch does not save power");
            require(std::abs(lit.state().oxygenSeconds-dark.state().oxygenSeconds)<.01f,"lamp changes scrubber");
            const auto charge=lit.state().battery;
            lit.setPose({0,27,-20},10,20);
            require(lit.state().battery==charge,"view change refilled battery");
            lit.setGearVisible(true);
            bool jet=false;
            lit.onToolImpact=[&](glm::vec3 p,glm::vec3 dir){
                const auto ref=glm::vec3(lit.gearTransform()*glm::vec4(ads_gear::nozzle(),1.f));
                require(glm::length(p-ref)<.001f,"jet origin differs from tool");
                require(std::abs(glm::length(dir)-1.f)<1.e-5f,"invalid jet direction");
                jet=true;
            };
            AdsInput input;input.zoom=true;
            lit.update(1.f/60.f,input);
            require(jet,"no jet in open water");
        }
        geometry(argonaut::build(),"recovery vehicle");
        for(const auto& joint:ads_gear::manipulator())geometry(joint,"claw link");
        for(const auto& item:artifacts::pickups())geometry(item.mesh,item.name.c_str());
        for(glm::vec3 tip : {ads_gear::parked,glm::vec3(.12f,-.04f,-2.2f),glm::vec3(0,-.7f,-.82f)}) {
            const auto open=ads_gear::reach(tip,0.f),shut=ads_gear::reach(tip,1.f);
            const auto fingertip=glm::vec4(.003f,.145f,0,1);
            for (int i=ads_gear::Finger0;i<ads_gear::JointCount;++i){
                require(glm::length(glm::vec3(shut[i]*fingertip)-tip)<.022f,"claw contact missed");
                require(glm::length(glm::vec3(open[i]*fingertip)-tip)>.05f,"claw could not open");
                require(glm::length(open[i][3]-shut[i][3])<1.e-5f,"finger pin moved");
            }
            for(const auto& joint:shut)require(glm::determinant(joint)>0.f,"claw collapsed");
        }
        auto m=hull::buildBow();
        geometry(m,"bow skin");
        apertures(m);
        track();
        auto trim=hulltrim::build();
        geometry(trim,"seams, strake heads and rims");
        geometry(anchors::build(),"all anchors");
        geometry(bow_gear::build(),"deck machinery");
        geometry(bow_weather::build(),"cambered drifts");
        geometry(railings::build(),"rails");
        riftChecks();
        geometry(rusticles::build(),"oxide");
        auto a=wreckbreak::build(), b=wreckbreak::build();
        geometry(a,"torn break");
        fracture(a);
        require(a.indices==b.indices,"nondeterministic break");
        {
            const Room cargo=interior_cargo::build();
            checkWell(m,cargo);
            checkPortal(cargo);
        }
        checkPortal(interior_stairs::build());
        checkPortal(interior_boiler::build());
        checkPortal(interior_marconi::build());
        checkPortal(interior_b64::build());
        trailChecks();
    } catch(const std::exception& e) {
        std::fprintf(stderr,"FAIL: %s\n",e.what());
        return 1;
    }
    return 0;
}
