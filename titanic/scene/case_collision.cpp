#include "scene/case_collision.hpp"
#include "scene/case_layout.hpp"

#include <algorithm>
#include <cmath>

namespace manifest {
namespace {
struct Box {
    V centre,half;
    V x{1,0,0};
    V z{0,0,1};
    V local(V p)const{return {glm::dot(p,x),p.y,glm::dot(p,z)};}
    V axis(int k)const{return k==0?x:(k==1?up:z);}
};
const Box car{{.2f,-1.05f,48.f},{.83f,.87f,1.64f},{.82904f,0,-.559193f},{.559193f,0,.82904f}};
const Box safe{safeOrigin,{.54f,.59f,.47f},safeRight,safeFront};
const Box bed{{8.f,14.92f,117.f},{1.151f,.73f,.818f}};
const Box washstand{{7.055f,14.681f,114.46f},{.50f,.53f,1.039f}};
const Box trunk{{7.6f,14.829f,112.73f},{.51f,.606f,.69f}};
const Box bags{{10.98f,14.56f,118.15f},{.65f,.36f,.59f}};
const Box recorder{{-2.30f,21.624f,134.175f},{1.25f,.446f,.625f}};
const Box radio{{1.675f,21.65f,134.43f},{1.625f,.465f,.45f}};
const Box chair{{-3.04f,21.65f,132.96f},{.257f,.479f,.33f}};
const Box cabinet{{3.43f,21.93f,129.38f},{.475f,.65f,.425f}};
const Box lockers{{1.46f,-1.45f,52.73f},{.56f,.718f,.55f}};
const Box boxes{{4.55f,-1.50f,49.91f},{.57f,.63f,.601f}};

// Only the body of the safe is a solid for a pickup ray. The jewel
// is recessed inside the box, so test the jambs and lid individually.
Box door(float t) {
    const glm::mat4 tr=doorModel(t);
    return {V(tr*glm::vec4(safeOrigin+safeFront*.486f,1)),{.441f,.481f,.061f},
            V(tr*glm::vec4(safeRight,0)),V(tr*glm::vec4(safeFront,0))};
}
template<class F>
void furniture(V p,F fn,float doorT,bool ray) {
    if(p.z>104 && p.z<126 && p.x>2 && p.y>10.f && p.y<21.f) {
        fn(washstand);fn(bed);fn(trunk);fn(bags);
        // The remaining skins around the side breach, including its sill.
        fn(Box{{6.42f,15.52f,centerZ},{.10f,1.41f,3.82f}});
        // Solid lips on both sides of the aperture. A low approach meets
        // the sill before the capsule can be lifted by the cabin floor.
        fn(Box{{shellX-.07f,floorY-.29f,centerZ},{.19f,.424f,halfMouth}});
        fn(Box{{shellX-.07f,deckhead+.22f,centerZ},{.19f,.337f,halfMouth}});
        for(float sign:{-1.f,1.f}){
            fn(Box{{9.49f,15.54f,centerZ+sign*3.79f},{3.11f,1.39f,.055f}});
            fn(Box{{12.45f,15.515f,centerZ+sign*2.655f},{.23f,1.41f,1.129f}});
        }
    }
    if(p.z>125 && p.z<139 && p.y>17 && p.y<26){
        fn(recorder);fn(radio);fn(chair);fn(cabinet);
        if(ray) {
            fn(Box{{-2.385f,21.99f,130.90f},{1.635f,.846f,.054f}});
            fn(Box{{2.285f,21.99f,130.90f},{1.735f,.846f,.054f}});
        }
    }
    if(p.z>40 && p.z<59 && p.y<4.f){
        fn(car);fn(lockers);fn(boxes);
        if(!ray)fn(safe);
        else {
            fn(Box{safeOrigin-safeFront*.426f,{.491f,.542f,.05f},safeRight,safeFront});
            for(float s:{-1.f,1.f}) {
                fn(Box{safeOrigin+safeRight*(s*.481f),{.048f,.553f,.47f},safeRight,safeFront});
                fn(Box{safeOrigin+up*(s*.514f),{.445f,.039f,.47f},safeRight,safeFront});
            }
        }
        fn(door(doorT));
    }
}

float intersect(const Box& b, V origin, V dir, float limit, V& normal) {
    V v=b.local(origin-b.centre),d=b.local(dir);
    float enter=-1e6f, exit=limit;
    V n{0,0,0};
    for(int i=0;i<3;++i) {
        if(std::abs(d[i])<1.e-7f){
            if(std::abs(v[i])>b.half[i])return 0.f;
            continue;
        }
        float a=(-b.half[i]-v[i])/d[i],c=(b.half[i]-v[i])/d[i];
        if(a>c)std::swap(a,c);
        if(a>enter){enter=a;n=(d[i]>0?-1.f:1.f)*b.axis(i);}
        exit=std::min(exit,c);
        if(enter>exit)return 0.f;
    }
    if(exit<=0.f)return 0.f;
    normal=enter>0?n:-dir;
    return std::max(.0001f,enter);
}
float doorT=0;
} // namespace

void setDoorContact(float t) {doorT=glm::clamp(t,0.f,1.f);}

float furnitureRay(V origin,V dir,float range,V& normal) {
    float best=0;
    furniture(origin,[&](const Box& b){
        V n;
        float t=intersect(b,origin,dir,range,n);
        if(t>0.f && (!best||t<best)){best=t;normal=n;}
    },doorT,true);
    return best;
}

// Only resolve large solids. Let the tools, the rail ends and thin fabric
// pass through the suit's outer envelope, avoiding snagging at the hatch.
bool resolveFixtures(V& base,V& velocity,float radius,float height) {
    bool any=false;
    auto slide=[&](V n,float amount) {
        base+=n*amount;
        velocity-=n*std::min(0.f,glm::dot(velocity,n));
        any=true;
    };
    for (int pass=0;pass<4;++pass) {
        float depth=0;
        V normal(0);
        furniture(base,[&](const Box& b) {
            V a=b.local(base-b.centre);
            float r=radius;
            // Distance of the vertical centreline to the closest box point.
            a.y=glm::clamp(0.f,a.y+r,a.y+height-r);
            V delta=a-glm::clamp(a,-b.half,b.half);
            float len=glm::length(delta);
            if(len>=r-1e-5f)return;
            float amount=r-len;
            V dir(0);
            if(len>.0001f)dir=(delta.x*b.x+delta.y*up+delta.z*b.z)/len;
            else {
                // Choose a lateral exit if starting inside a cabinet.
                int k=b.half.x-std::abs(a.x)<b.half.z-std::abs(a.z)?0:2;
                amount=r+b.half[k]-std::abs(a[k]);
                dir=b.axis(k)*(a[k]>=0.f?1.f:-1.f);
            }
            if(amount>depth){depth=amount;normal=dir;}
        },doorT,false);
        if(depth<=.00001f)break;
        slide(normal,depth);
    }
    if(base.x>innerX-.08f && base.x<shellX+.23f && std::abs(base.z-centerZ)<halfLength &&
       base.y>floorY-.25f && base.y<deckhead) {
        if(base.y+height>deckhead-.13f)slide(-up,base.y+height-deckhead+.13f);
        if(base.y<floorY+.14f)slide(up,floorY+.14f-base.y);
    }
    return any;
}
} // namespace manifest
