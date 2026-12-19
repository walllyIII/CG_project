#include "scene/case_props.hpp"

#include <cstring>

namespace manifest {
namespace {
using namespace surface_kind;
using geo::Frame;
Frame moved(Frame f,V p) {f.o=f.point(p);return f;}

// One set of cast figures for the cabin, luggage and strongbox. A very
// shallow impression of the same type is used on the Marconi message.
// Keep the text in the scene, so hiding the HUD never hides a clue.
void figure(MeshData& m,const Frame& f,float h,char c) {
    using P=glm::vec2;
    auto stroke=[&](std::initializer_list<P> path,float thickness=.052f) {
        std::vector<V> centre;
        for(auto p:path) centre.push_back(f.point({h*p.x,h*p.y,.001f}));
        geo::tube(m,centre,h*thickness,6,.17f);
    };
    switch(c) {
    case 'B':
        stroke({{-.235f,-.472f},{-.235f,.472f}},.074f);
        for(float sign:{1.f,-1.f}) {
            stroke({{-.354f,.465f*sign},{.011f,.465f*sign},{.174f,.425f*sign},
                    {.252f,.328f*sign},{.252f,.18f*sign},{.15f,.061f*sign},{.04f,0},{-.26f,0}});
        }
        break;
    case '-':stroke({{-.198f,0},{.198f,0}});break;
    case '0':
        stroke({{0,.476f},{-.16f,.406f},{-.252f,.225f},{-.273f,0},{-.252f,-.225f},
                {-.16f,-.406f},{0,-.476f},{.16f,-.406f},{.252f,-.225f},{.273f,0},
                {.252f,.225f},{.16f,.406f},{0,.476f}});
        break;
    case '1':
        stroke({{-.17f,.341f},{.048f,.48f},{.048f,-.45f}},.064f);
        stroke({{-.18f,-.46f},{.26f,-.46f}},.038f);
        break;
    case '2':
        stroke({{-.278f,.241f},{-.223f,.366f},{-.104f,.453f},{.052f,.466f},
                {.194f,.396f},{.247f,.287f},{.23f,.133f},{.131f,-.027f},{-.288f,-.446f}},.060f);
        stroke({{-.298f,-.444f},{.229f,-.444f}},.069f);
        stroke({{.208f,-.465f},{.275f,-.294f}},.043f);
        break;
    case '3':
        stroke({{-.264f,.304f},{-.123f,.449f},{.078f,.457f},{.224f,.388f},{.245f,.223f},
                {.16f,.1f},{-.064f,.009f},{.116f,-.012f},{.248f,-.114f},{.258f,-.282f},
                {.167f,-.42f},{-.026f,-.474f},{-.181f,-.43f},{-.265f,-.33f}});
        break;
    case '4':
        stroke({{.127f,-.476f},{.127f,.491f}},.066f);
        stroke({{.135f,.465f},{-.321f,-.15f}},.045f);
        stroke({{-.34f,-.142f},{.323f,-.142f}},.054f);
        stroke({{-.055f,-.466f},{.29f,-.466f}},.036f);
        break;
    case '5':
        stroke({{.235f,.448f},{-.174f,.448f}},.07f);
        stroke({{-.171f,.48f},{-.237f,.03f},{-.088f,.102f},{.105f,.075f},{.236f,-.05f},
                {.257f,-.26f},{.138f,-.427f},{-.053f,-.469f},{-.195f,-.421f},{-.29f,-.31f}});
        break;
    case '6': case '9': {
        float s=c=='6'?1.f:-1.f;
        stroke({{.192f*s,.489f*s},{-.077f*s,.338f*s},{-.219f*s,.125f*s},{-.27f*s,-.117f*s},
                {-.222f*s,-.34f*s},{-.103f*s,-.457f*s},{.089f*s,-.46f*s},{.232f*s,-.36f*s},
                {.267f*s,-.173f*s},{.2f*s,.007f*s},{.04f*s,.086f*s},{-.118f*s,.066f*s},{-.26f*s,-.044f*s}});
        break;
    }
    case '7':
        stroke({{-.31f,.256f},{-.256f,.478f}},.043f);
        stroke({{-.277f,.425f},{.297f,.425f}},.071f);
        stroke({{.278f,.444f},{.088f,.092f},{-.048f,-.242f},{-.102f,-.491f}},.062f);
        break;
    case '8':
        for(float s:{-1.f,1.f})
            stroke({{0,0},{-.183f,.089f*s},{-.247f,.249f*s},{-.186f,.396f*s},{0,.463f*s},
                    {.186f,.396f*s},{.247f,.249f*s},{.183f,.089f*s},{0,0}});
        break;
    }
}
} // namespace

void stamp(MeshData& mesh,Frame f,const char* text,float height,float material){
    mesh.kind=material;
    const float pitch=height*.786f;
    float left=-pitch*(float(std::strlen(text))-1.f)*.5f;
    for(const char* p=text;*p;++p,left+=pitch) figure(mesh,moved(f,{left,0,0}),height,*p);
}

namespace {
struct Metalwork {
    MeshData m;
    Frame root;
    void plate(V p,V half,float kind,float wear=.46f){
        m.kind=kind;
        geo::box(m,root,p,half,wear);
    }
    void stud(V p,float radius,float h,float kind,float wear=.4f,int sides=10) {
        m.kind=kind;
        geo::cylinder(m,root.point(p),root.point(p+V(0,0,h)),radius,radius*.955f,sides,wear,true);
    }
    void rod(V a,V b,float radius,float kind,float wear=.5f) {
        m.kind=kind;
        geo::cylinder(m,root.point(a),root.point(b),radius,radius,8,wear);
    }
    void rim(V p,float rx,float ry,float tube,float kind,float wear=.47f,int n=32) {
        m.kind=kind;
        geo::ring(m,moved(root,p),rx,ry,tube,n,7,wear);
    }
    void tube(std::vector<V> path,float r,float kind,float wear=.4f) {
        for(auto& p:path)p=root.point(p);
        m.kind=kind;
        geo::tube(m,path,r,8,wear);
    }
    void luggageTag(){
        root.o=tag;
        root.x=glm::normalize(V(1,.128f,-.102f));
        root.z=glm::normalize(glm::cross(root.x,up));root.y=glm::cross(root.z,root.x);
        // A fractured leather strap snagged around the upper flange.
        tube({{-.17f,.115f,-.018f},{-.23f,.344f,-.126f},{-.26f,.64f,-.276f},
              {-.29f,.825f,-.31f},{-.26f,1.07f,-.565f},{-.22f,1.075f,-.77f}},.032f,kShackle);
        tube({{.19f,.09f,-.006f},{.166f,.19f,-.22f},{.131f,.241f,-.58f}},.018f,kRail);
        plate({0,0,-.044f},{.365f,.175f,.028f},kShackle,.7f);
        plate({0,0,-.011f},{.336f,.148f,.011f},kBrass,.52f);
        for(float s:{-1.f,1.f}){
            plate({0,.128f*s,.004f},{.31f,.006f,.005f},kBrass);
            for(float t:{-1.f,1.f})stud({s*.292f,t*.095f,0},.014f,.012f,kAnchor);
        }
        stamp(m,moved(root,{0,.012f,.001f}),"B-64",.165f,kVoid);
        rim({-.172f,.19f,0},.038f,.048f,.009f,kBronze);
        for(int i=0;i<19;++i) {
            float x=.032f*(i-9), y=.043f+.096f*geo::hash1(float(i));
            if(i%3==1)tube({{x,-.161f,-.011f},{x-.015f,-.16f-y,.004f}},.009f,kRusticle);
        }
    }
    void keyAndBow(){
        rim({-.09f,0,0},.048f,.066f,.009f,kBrass,.17f);
        for(float s:{-1.f,1.f})rim({-.088f,s*.024f,0},.021f,.023f,.006f,kBrass,.21f,14);
        rod({-.059f,0,0},{.128f,0,0},.012f,kBrass,.16f);
        for(float a:{-.045f,-.031f,.057f,.07f})
            rod({a,0,0},{a+.008f,0,0},.017f,kBrass,.3f);
        for(int i=0;i<3;++i) {
            const float h=i==1?.012f:.022f;
            plate({.081f+.018f*i,-h,0},{.0067f,h,.0075f},kBrass,.19f);
        }
        rim({-.146f,.006f,0},.016f,.015f,.004f,kBronze,.4f,18);
        // Turned shoulders, a grooved shaft and a soldered bow. The
        // key still seats on the same shaft centre and rotation axis.
        for(float a:{-.048f,-.035f,.052f,.067f}) {
            Frame groove=moved(root,{a,0,0});
            groove.x=root.y;groove.y=root.z;groove.z=root.x;
            m.kind=kBronze;
            geo::ring(m,groove,.0131f,.0131f,.0016f,16,5,.64f);
        }
        for(float face:{-1.f,1.f}) {
            stud({-.087f,0,face*.004f},.0084f,face*.0051f,kBronze,.38f,14);
            rod({-.086f,0,face*.004f},{-.048f,0,face*.004f},.0033f,kBronze,.59f);
            for(float sign:{-1.f,1.f}) {
                tube({{-.053f,sign*.044f,face*.001f},{-.043f,sign*.03f,face*.003f},
                      {-.038f,sign*.018f,face*.004f},{-.015f,sign*.009f,face*.004f}},
                     .0031f,kBrass,.29f);
            }
        }
    }
    void telegram(){
        // In the tape desk's local plane +X runs to the operator's right.
        root={tape,{-1,0,0},{0,.29f,.957025f},{0,.957025f,-.29f}};
        plate({0,0,-.031f},{.29f,.134f,.018f},kTimber,.55f);
        plate({0,0,-.009f},{.259f,.115f,.005f},kEnamel,.14f);
        for(float s:{-1.f,1.f}) {
            for(int i=0;i<16;++i)stud({-.225f+.03f*i,.092f*s,-.004f},.004f,.002f,kShackle,.59f,6);
            plate({s*.237f,.004f,.001f},{.009f,.114f,.008f},kBronze);
        }
        // Flatten the type onto the paper, keeping the ink just above
        // its face instead of casting a centimetre-deep brass shadow.
        size_t first=m.vertices.size();
        stamp(m,moved(root,{.006f,0,-.0033f}),code,.136f,kVoid);
        for(size_t i=first;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            float d=glm::dot(v.position-root.o,root.z)+.0033f;
            v.position-=.877f*d*root.z;
            v.normal=glm::normalize(v.normal+7.13f*glm::dot(v.normal,root.z)*root.z);
        }
        tube({{-.192f,-.087f,-.021f},{-.233f,-.25f,-.088f},{-.2f,-.38f,-.19f}},.009f,kLinen);
    }
    void strongbox(){
        for(float s:{-1.f,1.f}) {
            plate({.481f*s,0,0},{.048f,.553f,.467f},kAnchor);
            plate({0,.514f*s,0},{.443f,.039f,.466f},kAnchor);
            plate({.454f*s,0,.467f},{.072f,.53f,.026f},kShackle);
            plate({0,.472f*s,.466f},{.442f,.062f,.026f},kShackle);
            plate({.481f*s,0,.495f},{.011f,.54f,.012f},kBronze);
            plate({0,.51f*s,.491f},{.478f,.011f,.008f},kBronze);
            for(int j=-4;j<=4;++j) {
                stud({.508f*s,j*.108f,.489f},.011f,.012f,kAnchor,.47f,7);
                stud({j*.107f,.536f*s,.49f},.011f,.014f,kAnchor,.38f,7);
            }
            for(float e:{-1.f,1.f})plate({.41f*s,-.631f,.353f*e},{.071f,.084f,.072f},kAnchor);
            rod({-.492f,.307f*s,.535f},{-.492f,.448f*s,.535f},.039f,kAnchor);
            rod({-.492f,.448f*s,.535f},{-.492f,.476f*s,.535f},.043f,kBrass);
            plate({.42f*s,-.21f,.026f},{.011f,.064f,.395f},kBronze);
        }
        plate({0,0,-.427f},{.452f,.514f,.053f},kShackle);
        plate({0,-.225f,0},{.428f,.028f,.412f},kTimber);
        plate({0,-.226f,.416f},{.424f,.025f,.009f},kBronze);
        for(int i=0;i<3;++i) {
            const float x=(i-1)*.266f;
            plate({x,-.347f,.34f},{.129f,.089f,.059f},kTimber,.23f);
            stud({x,-.346f,.395f},.026f,.037f,kBrass);
        }
        // A folded document bundle and the lip of the small jewel tray.
        for(int i=0;i<5;++i)plate({-.299f,-.182f+.022f*i,.064f},{.093f,.01f,.16f},kLinen);
        plate({0,-.19f,.289f},{.219f,.01f,.116f},kShackle);
        plate({0,-.171f,.391f},{.221f,.013f,.012f},kBrass);
        // The velvet block stays in the safe after removing the pendant.
        const V axis=jewelAxis;
        const geo::Frame stand{pendant+up*.053f,safeRight,glm::cross(axis,safeRight),axis};
        m.kind=kShackle;
        geo::box(m,stand,{0,-.089f,-.021f},{.086f,.046f,.024f},.46f);
        // Loose links on the narrow shelf stay behind when the brooch is lifted.
        // Orient alternate links along the tangent so they intersect their
        // neighbours rather than marching through the lip of the wooden tray.
        for(int i=0;i<32;++i) {
            const float a=geo::kTwoPi*i/32.f;
            Frame f=moved(root,{.176f*std::cos(a),-.162f,.303f+.072f*std::sin(a)});
            f.x=glm::normalize(safeFront*(.072f*std::cos(a))-safeRight*(.176f*std::sin(a)));
            f.y=i%2 ? up : glm::cross(up,f.x);
            f.z=glm::cross(f.x,f.y);
            m.kind=kBrass;
            geo::ring(m,f,.019f,.009f,.0027f,10,5,.38f);
        }
        // Plinth, broken timber and accumulated material around the feet.
        plate({0,-.721f,0},{.621f,.073f,.533f},kTimber,.79f);
        geo::Rng rng(8562u);
        for(int i=0;i<34;++i){
            m.kind=kDrift;
            geo::blob(m,root.point({rng.signedUnit()*.701f,-.764f,rng.range(.22f,.58f)}),
                      {rng.range(.04f,.152f),rng.range(.039f,.159f),rng.range(.05f,.155f)},.19f,rng.nextU32(),5,9,.45f);
        }
    }
    void vaultDoor(){
        plate({0,0,.46f},{.409f,.445f,.037f},kSteel);
        plate({0,0,.505f},{.446f,.479f,.036f},kAnchor);
        plate({0,0,.545f},{.398f,.431f,.013f},kShackle);
        for(float s:{-1.f,1.f}){
            for(float x:{.369f,.39f})plate({s*x,0,.561f},{.004f,.41f,.004f},kBrass,.57f);
            for(float y:{.391f,.413f})plate({0,s*y,.561f},{.391f,.004f,.004f},kBrass,.51f);
            for(int j=-3;j<=3;++j)stud({s*.426f,j*.122f,.54f},.012f,.014f,kBronze);
            plate({-.438f,.27f*s,.535f},{.059f,.039f,.021f},kShackle);
            rod({-.492f,.226f*s,.535f},{-.492f,.316f*s,.535f},.038f,kBronze);
            for(int j=0;j<2;++j)rod({.29f,.234f*s,.442f-.02f*j},{.42f,.234f*s,.442f-.02f*j},.022f,kBronze);
            plate({.322f*s,.019f,.416f},{.029f,.33f,.021f},kBronze);
            plate({.02f,.26f*s,.395f},{.35f,.029f,.018f},kSteel);
        }
        plate({0,.332f,.561f},{.18f,.045f,.007f},kBrass);
        stamp(m,moved(root,{0,.332f,.569f}),"B-64",.067f,kVoid);
        plate({-.035f,-.271f,.562f},{.24f,.081f,.012f},kBronze);
        for(int i=0;i<3;++i) {
            const V axle=dialLocal(i);
            stud(axle-V(0,0,.026f),.051f,.022f,kShackle,.43f,28);
            rim(axle,.048f,.048f,.0042f,kBrass);
            for (int n=0;n<10;++n) {
                float a=n*geo::kTwoPi*.1f;
                V dir{std::sin(a),std::cos(a),0};
                rod(axle+dir*.052f-V(0,0,.022f),axle+dir*(n?.058f:.067f)-V(0,0,.022f),
                    n?.0014f:.003f,kBrass,.33f);
            }
        }
        stud({.275f,-.27f,.565f},.048f,.036f,kBrass);
        stud({.275f,-.255f,.602f},.016f,.003f,kVoid);
        plate({.275f,-.285f,.603f},{.007f,.02f,.002f},kVoid);
        rim({0,.06f,.56f},.182f,.182f,.009f,kBronze,.47f,40);
        for(int i=0;i<40;++i) {
            float a=i*geo::kTwoPi/40.f;
            V axis{std::cos(a),std::sin(a),0};
            rod(V(0,.06f,.561f)+axis*.19f,V(0,.06f,.561f)+axis*((i%5)? .199f:.215f),.002f,kBrass);
        }
    }
    void dial(int i){
        const V axle=dialLocal(i);
        stud(axle-V(0,0,.008f),.041f,.028f,kBronze,.32f,28);
        stud(axle+V(0,0,.02f),.037f,.004f,kAnchor,.43f,24);
        for(int k=0;k<15;++k) {
            float a=k*geo::kTwoPi/15.f;
            V e{std::sin(a),std::cos(a),0};
            rod(axle+e*.04f,axle+e*.04f+V(0,0,.02f),.002f,kBronze,.3f);
        }
        rod(axle+V(0,.009f,.027f),axle+V(0,.038f,.027f),.004f,kBrass,.16f);
        stud(axle+V(0,0,.024f),.009f,.005f,kBrass,.28f,9);
    }
    void wheel(){
        stud({0,.06f,.558f},.052f,.108f,kBrass,.36f,20);
        stud({0,.06f,.666f},.036f,.016f,kAnchor,.41f,6);
        rim({0,.06f,.646f},.146f,.146f,.018f,kBrass,.4f,44);
        for(int i=0;i<5;++i){
            float a=i*geo::kTwoPi/5.f;
            V p{.145f*std::cos(a),.145f*std::sin(a),.015f};
            rod({0,.06f,.631f},p+V(0,.06f,.631f),.011f,kBrass,.3f);
        }
        stud({0,.206f,.642f},.022f,.075f,kBronze,.35f);
        stud({0,.206f,.694f},.027f,.026f,kShackle,.23f);
    }
    void sediment(){
        // A single mineral crust over the dials and key slot. The outer
        // rim tapers back inside the safe face, preventing floating pebbles.
        m.kind=kDrift;
        auto vein=[](float x,float y) {
            return geo::fbm2(8.48f*x+5.11f,12.16f*y-5.76f,4);
        };
        auto point=[&](float u,float v){
            const float x=-.372f+.768f*u;
            const float streak=geo::fbm2(18.f*x,1.f,3)-.5f;
            const float mask=1.f-std::pow(std::abs(2*u-1),3.f);
            const float top=-.226f+.087f*mask+.118f*streak;
            const float bot=-.336f-.077f*mask+.155f*streak;
            const float y=glm::mix(bot,top,v);
            const float h=glm::smoothstep(0.f,.168f,std::min(std::min(u,v),std::min(1-u,1-v)));
            const float z=.545f+h*(.091f+.073f*vein(x,y)+.027f*geo::vnoise2(63*x,79*y)-.031f*std::abs(2*v-1));
            return root.point({x,y,z});
        };
        auto sample=[&](int i,int j) {
            const float u=i/66.f,v=j/24.f,e=.002f;
            const V p=point(u,v);
            const V n=glm::normalize(glm::cross(point(u+e,v)-point(u-e,v),point(u,v+e)-point(u,v-e)));
            return geo::vertex(p,n,{u,v},.23f+.56f*vein(u,v));
        };
        for(int i=0;i<66;++i)for(int j=0;j<24;++j)
            geo::quadFacing(m,sample(i,j),sample(i+1,j),sample(i+1,j+1),sample(i,j+1),safeFront);
        geo::Rng rng(8799u);
        for(int i=0;i<21;++i) {
            const float u=rng.range(.12f,.87f);
            const V p=point(u,.167f);
            const float len=rng.range(.018f,.094f)*(.72f+.38f*std::cos(u*8.f));
            m.kind=i%5?kDrift:kRusticle;
            geo::tube(m,{p,p-up*.46f*len+safeFront*.012f,p-up*len+safeRight*.005f},
                      {.012f,.008f,.002f},6,rng.next(),true,true);
        }
    }
    void brooch(){
        // A small gold setting on a velvet support. Gem crown and pavilion
        // have flat per-facet normals, with no added light or glow.
        const V axis=jewelAxis;
        root={pendant+up*.053f,safeRight,glm::cross(axis,safeRight),axis};

        stud({0,.038f,-.025f},.105f,.024f,kBronze,.33f,36);
        rim({0,.038f,0},.101f,.101f,.009f,kBrass,.17f);
        rim({0,.038f,.01f},.059f,.078f,.006f,kBrass,.12f);
        rim({0,.155f,0},.021f,.026f,.005f,kBrass);
        for(int i=0;i<18;++i) {
            float a=i*geo::kTwoPi/18.f;
            V p{.085f*std::cos(a),.038f+.09f*std::sin(a),.012f};
            m.kind=(i%3==0)?kBrass:kEnamel;
            geo::blob(m,root.point(p),{.011f,.011f,.011f},.025f,unsigned(i),5,9,.03f);
        }
        auto ringPoint=[&](float i,float r,float h){
            float angle=geo::kTwoPi*i/10.f;
            return root.point({.055f*r*std::cos(angle),.038f+.073f*r*std::sin(angle),h});
        };
        auto facet=[&](V a,V b,V c,float v) {
            V n=glm::normalize(glm::cross(b-a,c-a));
            if(glm::dot(n,axis)<0)n=-n;
            geo::triFacing(m,geo::vertex(a,n,{0,0},v),geo::vertex(b,n,{1,0},v),geo::vertex(c,n,{0,1},v),n);
        };
        m.kind=kGarnet;
        for(int i=0;i<10;++i){
            V a=ringPoint(i,1,.014f),b=ringPoint(i+1,1,.014f);
            V c=ringPoint(i+.5f,.56f,.044f),d=ringPoint(i+1.5f,.56f,.044f);
            facet(a,b,c,.25f);facet(b,d,c,.75f);facet(c,d,ringPoint(0,0,.044f),.15f);
        }
    }
};
} // namespace

int roomId(Part p) {
    switch(p){
    case Part::Tag:return 0;
    case Part::Key:return 4;
    case Part::Tape:return 5;
    default:return 1;
    }
}

MeshData build(Part p) {
    Metalwork f;
    f.root={safeOrigin,safeRight,up,safeFront};
    switch(p){
    case Part::Tag:f.luggageTag();break;
    case Part::Insert: // same rest mesh, placed with insertModel()
    case Part::Key:
        f.root={key,keyAxis,glm::cross(up,keyAxis),up};
        f.keyAndBow();
        for(auto& v:f.m.vertices)if(v.kind==kBrass)v.kind=kKeyMetal;
        break;
    case Part::Dial0:case Part::Dial1:case Part::Dial2:
        f.dial(int(p)-int(Part::Dial0));break;
    case Part::Tape:f.telegram();break;
    case Part::Cabinet:f.strongbox();break;
    case Part::Door:f.vaultDoor();break;
    case Part::Wheel:f.wheel();break;
    case Part::Silt:f.sediment();break;
    case Part::Jewel:f.brooch();break;
    case Part::Count:break;
    }
    return std::move(f.m);
}
} // namespace manifest
