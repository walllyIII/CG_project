// Geometry and collision checks. This test runs without creating an OpenGL
// context. The undisturbed seabed below is the CPU heightfield before digging.
#include "scene/anchors.hpp"
#include "scene/bow_openings.hpp"
#include "scene/bow_gear.hpp"
#include "scene/bow_weather.hpp"
#include "scene/collision.hpp"
#include "scene/deformation.hpp"
#include "scene/hull.hpp"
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
    require(!hit(m,-1,axis,{0,0,1},0,2.66f),"blocked stem cable eye");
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
void checkPortal(const Room& r) {
    geometry(r.mesh,r.name);
    collision::clearCarvedRooms();
    collision::addCarvedRoom(r.boundsMin,r.boundsMax,r.portal);
    vec3 center=(vec3(r.portal[0])+vec3(r.portal[1])+vec3(r.portal[2])+vec3(r.portal[3]))*.25f;
    float start=center.y+3.1f;
    auto preset=fixedView(r.roomId==5 ? 24 : 20+r.roomId);
    float floor;
    require(collision::roomFloorAt(preset.position,floor) && preset.position.y>=floor+.85f,
            std::string("room camera outside: ")+r.name);
    // Inside the actual triangle mesh the inspection camera must not
    // cross any portal beams, props or lines between sample points.
    const int shot=r.roomId==5?kCabinLast:20+r.roomId;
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

void track() {
    require(nextTourShot(3)==1 && nextTourShot(21)==22 && nextTourShot(24)==21,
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
        geometry(rusticles::build(),"oxide");
        auto a=wreckbreak::build(), b=wreckbreak::build();
        geometry(a,"torn break");
        fracture(a);
        require(a.indices==b.indices,"nondeterministic break");
        checkPortal(interior_cargo::build());
        checkPortal(interior_stairs::build());
        checkPortal(interior_boiler::build());
        checkPortal(interior_marconi::build());
    } catch(const std::exception& e) {
        std::fprintf(stderr,"FAIL: %s\n",e.what());
        return 1;
    }
    return 0;
}
