#include "scene/coachwork.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace coachwork {
namespace {
using namespace surface_kind;
using geo::Frame;
using glm::vec2;
using glm::vec3;

struct Mount {
    MeshData& m;
    Frame f;
    void slab(vec3 p,vec3 half,float kind,float wear=.61f) const {
        m.kind=kind;
        geo::box(m,f,p,half,wear);
    }
    void pipe(std::vector<vec3> points,float r,float kind,float wear=.64f,int sides=6) const {
        for(auto& p:points)p=f.point(p);
        m.kind=kind;
        geo::tube(m,points,r,sides,wear);
    }
    void bolt(vec3 p,vec3 delta,float r,float kind,float wear=.62f,int sides=8) const {
        m.kind=kind;
        geo::cylinder(m,f.point(p),f.point(p+delta),r,.97f*r,sides,wear);
    }
    void band(vec3 p,float r,float wire,float kind,float wear=.61f,int steps=32) const {
        auto a=f;
        a.o=f.point(p);
        m.kind=kind;
        geo::ring(m,a,r,r,wire,steps,6,wear);
    }
};

// Rounded, folded sheet metal, with the passenger-side apron
// peeled away on one side. Attach braces to the axle and running board.
void mudguard(const Mount& a,float s,float z,bool broken) {
    std::vector<vec3> edge, inner;
    std::vector<vec2> shape;
    std::vector<vec3> points;
    bool rear=z>0;
    int last=broken?7:18;
    for(int i=0;i<=last;++i) {
        float t=i/18.f;
        float angle=.216f+2.48f*t;
        float tear=broken?.10f*std::pow(i/7.f,3.f):0.f;
        float bend=rear && s<0?.22f*t*t:0.f;
        const vec3 p((.736f+tear+bend)*s,.401f+std::sin(angle)*.572f-.8f*tear-bend,
                     z+std::cos(angle)*.552f*(rear?-1.f:1.f));
        float w=.148f-.086f*tear-.13f*bend;
        points.push_back(a.f.point(p));
        shape.emplace_back(w,.013f);
        edge.push_back(p+vec3(s*w,-.011f,0));
        inner.push_back(p-vec3(s*w,.002f,0));
    }
    a.m.kind=kRail;
    geo::loft(a.m,points,shape,a.f.x,10,.745f,true,true,4.f);
    a.pipe(edge,.012f,kBronze,.71f,5);
    a.pipe(inner,.011f,kShackle);
    if(!broken) a.pipe({{s*.54f,.57f,z},inner[13],edge[13]},.013f,kShackle);
    a.pipe({{s*.55f,.54f,z},inner[3],edge[3]},.014f,kShackle);
    if(broken) {
        for(float k:{.84f,1.f}) {
            auto p=glm::mix(inner.back(),edge.back(),k);
            a.pipe({p,p+vec3(-.013f,.054f,-.068f),p+vec3(.016f,.047f,-.147f)},.009f,kRail);
        }
    }
}
void upholstery(const Mount& a) {
    // Waterlogged rolls are still fixed to a seat frame. Several have
    // rotted through, exposing individual springs and the lower slats.
    auto& m=a.m;
    for(int i=0;i<9;++i) {
        float x=-.447f+.112f*i;
        float lean=.014f*std::sin(i*2.15f);
        if(i!=2 && i!=3 && i!=7) {
            m.kind=kLinen;
            geo::loft(m,{a.f.point({x,.855f,.24f}),a.f.point({x,.933f,.248f}),
                         a.f.point({x+lean,1.173f,.257f}),a.f.point({x+lean,1.227f,.307f})},
                        {{.047f,.041f},{.061f,.065f},{.056f,.061f},{.045f,.04f}},a.f.x,10,.24f,
                        true,true,2.7f);
            a.bolt({x,1.043f,.203f},{0,0,-.026f},.012f,kBronze);
        } else {
            for(int j=0;j<2;++j) {
                std::vector<vec3> helix;
                for(int k=0;k<=25;++k) {
                    float t=k/25.f,w=geo::kTwoPi*t*3.2f;
                    helix.push_back({x+.033f*std::cos(w)+.006f*t,.862f+.158f*j+.162f*t,
                                     .283f+.035f*std::sin(w)-.032f*t});
                }
                a.pipe(helix,.005f,kShackle,.7f,4);
            }
            a.pipe({{x,1.215f,.264f},{x,1.183f,.34f}},.013f,kShackle);
        }
        if(i==5 || i==6) continue;
        m.kind=kLinen;
        geo::loft(m,{a.f.point({x,.846f,-.185f}),a.f.point({x,.858f,-.124f}),
                     a.f.point({x+lean,.854f,.143f}),a.f.point({x+lean,.869f,.243f})},
                    {{.038f,.034f},{.06f,.064f},{.06f,.059f},{.05f,.042f}},a.f.x,
                    10,.258f,true,true,2.9f);
    }
    a.pipe({{-.512f,.94f,.267f},{-.528f,1.23f,.265f},{-.51f,1.26f,.297f},
            {-.05f,1.256f,.302f},{.242f,1.249f,.33f},{.522f,1.26f,.286f},{.536f,.93f,.287f}},.022f,kRail);

    // The surviving rear trunk is lashed into a pair of iron saddles.
    for(float x:{-.448f,-.165f,.164f,.438f}) {
        a.slab({x,1.156f,1.14f},{.013f,.006f,.38f},kTimber,.69f);
        a.bolt({x,1.149f,1.482f},{0,.021f,0},.009f,kShackle);
    }
    a.slab({0,1.13f,1.142f},{.537f,.024f,.414f},kTimber,.72f);
    for(float s:{-1.f,1.f}) {
        a.slab({s*.332f,1.161f,1.157f},{.025f,.01f,.407f},kLinen,.49f);
        a.slab({s*.332f,.887f,1.552f},{.025f,.282f,.013f},kLinen,.49f);
        a.slab({s*.332f,.979f,1.572f},{.041f,.039f,.012f},kBronze);
        a.slab({s*.523f,.883f,1.51f},{.017f,.249f,.064f},kShackle);
        a.slab({s*.471f,.883f,1.547f},{.051f,.249f,.011f},kShackle);
        for(float h:{.702f,.894f,1.06f})
            a.bolt({s*.498f,h,1.547f},{0,0,.019f},.013f,kBronze);
    }
    a.pipe({{-.123f,.926f,1.527f},{-.11f,.872f,1.619f},{.099f,.872f,1.619f},
            {.108f,.926f,1.527f}},.018f,kShackle);
    a.slab({0,.999f,1.551f},{.044f,.089f,.021f},kBronze);
    a.bolt({0,1.021f,1.56f},{0,0,.021f},.017f,kVoid);
    a.slab({0,.994f,1.576f},{.008f,.017f,.006f},kVoid);
}

void radiator(const Mount& a) {
    // Delaminated surround, fins bent at the lower impact, a filler cap
    // and a starter dog. Keep all detailing rigidly attached to the chassis.
    for(float s:{-1.f,1.f}) {
        a.pipe({{s*.24f,.64f,-1.623f},{s*.312f,.672f,-1.624f},{s*.321f,1.224f,-1.611f},
                {s*.282f,1.268f,-1.612f},{s*.22f,1.283f,-1.612f},{.0f,1.296f,-1.612f}},
               .019f,kBronze,.53f,7);
        for(int i=0;i<=6;++i) a.bolt({s*.298f,.708f+.082f*i,-1.622f},{0,0,-.016f},.011f,kBrass,.5f,6);
        a.slab({0,.955f+s*.275f,-1.634f},{.27f,.007f,.007f},kBronze);
        a.slab({s*.331f,.91f,-1.02f},{.008f,.128f,.282f},kShackle);
        for(int j=0;j<8;++j) {
            float z=-1.292f+.076f*j;
            a.pipe({{s*.339f,.808f,z+.015f},{s*.36f,.89f,z},{s*.358f,1.10f,z},
                    {s*.339f,1.122f,z+.024f}},.011f,kRail,.85f,5);
        }
        for(float z:{-1.382f,-.751f}) {
            a.slab({s*.362f,.946f,z},{.019f,.047f,.027f},kBronze);
            a.pipe({{s*.366f,.998f,z},{s*.384f,1.097f,z},{s*.376f,1.15f,z+.006f}},.009f,kBrass);
        }
        a.pipe({{s*.511f,.597f,-1.34f},{s*.537f,.587f,-1.62f},{s*.584f,.497f,-1.805f}},.026f,kShackle);
    }
    a.bolt({0,1.371f,-1.455f},{0,.032f,0},.063f,kBronze);
    a.bolt({-.081f,1.408f,-1.455f},{.155f,0,0},.014f,kBrass);
    a.bolt({0,1.21f,-1.612f},{0,0,-.041f},.062f,kBronze);
    a.band({0,1.21f,-1.656f},.052f,.007f,kBrass,.67f,18);
    a.bolt({0,1.21f,-1.65f},{0,0,-.008f},.034f,kRail);
    a.pipe({{0,.622f,-1.5f},{0,.593f,-1.712f},{-.091f,.477f,-1.714f},
            {-.122f,.474f,-1.861f}},.02f,kBronze);
    a.bolt({-.1f,.472f,-1.747f},{-.018f,0,-.116f},.026f,kTimber);
    for(float shift:{-.03f,.021f})
        a.pipe({{-.788f,.48f+shift,-1.696f},{-.643f,.49f+shift,-1.799f},{-.246f,.51f+shift,-1.824f},
                {.23f,.493f+shift,-1.794f},{.618f,.472f+shift,-1.801f},{.779f,.431f+shift,-1.733f}},
               .023f,kShackle);
}

void dashboard(const Mount& a) {
    a.slab({0,.949f,-.551f},{.518f,.251f,.039f},kTimber);
    a.slab({0,1.156f,-.507f},{.492f,.024f,.015f},kBronze);
    for(int i=0;i<3;++i) {
        vec3 p={-.13f+.129f*i,1.054f,-.51f};
        float r=i==1?.074f:.045f;
        a.bolt(p,{0,0,.018f},r,kShackle);
        a.band(p+vec3(0,0,.019f),r,.009f,kBronze,.46f,20);
        a.bolt(p+vec3(0,0,.016f),{0,0,.006f},r*.88f,i==1?kEnamel:kVoid,.76f,18);
        a.pipe({p+vec3(0,0,.026f),p+vec3(.47f-i*.38f,.57f,.027f/r)*r},.004f,i==1?kVoid:kBrass,.4f,4);
        for(int j=-3;j<=3;++j) {
            vec3 d(std::sin(j*.59f),std::cos(j*.59f),0),o=p+vec3(0,0,.024f);
            a.pipe({o+.61f*r*d,o+.79f*r*d},.0021f,i==1?kVoid:kBrass,.45f,4);
        }
    }
    for(int i=0;i<4;++i)
        a.bolt({-.34f+i*.143f,.93f,-.518f},{0,0,.055f},.021f,kBronze);
    // Cracked lites in the lower channel, hinges and a hanging lead.
    for(float s:{-1.f,1.f}) {
        a.bolt({s*.487f,1.217f,-.528f},{s*.066f,0,0},.043f,kBronze);
        a.bolt({s*.547f,1.217f,-.528f},{s*.026f,0,0},.018f,kBrass);
        geo::Frame pane;
        pane.o=a.f.point({-.003f,1.221f,-.522f});
        pane.x=a.f.x;
        pane.y=glm::normalize(a.f.y+.487f*a.f.z);
        pane.z=glm::cross(pane.x,pane.y);
        a.m.kind=kEnamel;
        geo::prism(a.m,pane,{{.492f*s,.006f},{.141f*s,.006f},{.286f*s,.073f},
                              {.449f*s,s<0?.235f:.14f},{.482f*s,s<0?.282f:.188f}},.004f,.96f);
    }
    a.pipe({{-.232f,.796f,-.53f},{-.22f,.671f,-.403f},{-.263f,.573f,-.219f},
            {-.344f,.541f,-.355f},{-.394f,.752f,-.495f}},.009f,kShackle);
    a.slab({0,.687f,-.352f},{.504f,.023f,.29f},kTimber,.73f);
    for(float x:{.182f,.301f,.406f}) {
        a.pipe({{x,.694f,-.378f},{x,.793f,-.34f}},.012f,kShackle);
        a.slab({x,.792f,-.332f},{.035f,.008f,.046f},kShackle);
    }
    a.pipe({{-.11f,.67f,-.253f},{-.1f,.83f,-.183f},{-.116f,.939f,-.162f}},.014f,kBronze);
    a.bolt({-.114f,.939f,-.162f},{0,.028f,0},.026f,kTimber);
}
} // namespace

void carriage(MeshData& m,const Frame& f,const Frame& door) {
    Mount a{m,f},d{m,door};
    for(float s:{-1.f,1.f}) {
        mudguard(a,s,-.95f,s<0);
        mudguard(a,s,1.f,false);
        for(float z:{-.371f,.092f,.429f}) {
            a.bolt({s*.53f,.552f,z},{s*.289f,-.042f,.014f},.022f,kShackle);
            a.bolt({s*.85f,.52f,z},{0,.043f,0},.017f,kBronze);
        }
        a.slab({s*.876f,.548f,.004f},{.012f,.016f,.61f},kBronze);
        a.pipe({{s*.48f,.614f,-1.36f},{s*.55f,.47f,-.94f},{s*.548f,.586f,-.68f}},
               .021f,kRail);
        d.slab({s*.517f,.021f,.0f},{.031f,.026f,.412f},kBronze);
        d.slab({0,.024f,s*.382f},{.51f,.021f,.024f},kShackle);
        d.slab({s*.4f,.038f,.015f},{.015f,.015f,.344f},kBronze);
        for(int i=0;i<5;++i)d.bolt({s*.517f,.034f,-.307f+i*.154f},{0,.024f,0},.014f,kShackle);
    }
    d.pipe({{.285f,.021f,-.308f},{.29f,.083f,-.311f},{.132f,.088f,-.287f}},.018f,kBrass);
    a.bolt({0,.422f,-.964f},{0,-.01f,1.94f},.058f,kShackle);
    a.bolt({-.131f,.42f,.992f},{.252f,0,0},.125f,kRail);
    a.bolt({-.80f,.42f,1.0f},{.15f,0,0},.085f,kShackle);
    a.bolt({-.904f,.42f,1.0f},{.116f,0,0},.034f,kBronze);
    radiator(a);
    dashboard(a);
    upholstery(a);
    // Rust is concentrated on the lower lip of the radiator, the
    // seams and the projecting step. Growth hangs under gravity.
    geo::Rng rng(3874u);
    const vec3 up(0,1,0);
    for(vec3 p: {vec3(.237f,.665f,-1.624f),vec3(-.306f,.477f,-1.812f),
                 vec3(.85f,.514f,.222f),vec3(-.88f,.524f,-.316f),vec3(.335f,.642f,1.536f),
                 vec3(.162f,1.63f,-.31f),vec3(-.316f,1.619f,-.31f)}) {
        for(int j=0;j<6;++j) {
            float h=rng.range(.024f,.156f),w=h*.067f+.004f;
            const auto start=f.point(p+(std::abs(p.x)>.8f?vec3(0,0,j*.017f):vec3(j*.014f,0,0)));
            m.kind=kRusticle;
            geo::tube(m,{start,start-up*(h*.48f)+f.z*rng.range(-.009f,.004f),start-up*h},
                      {w*1.3f,w*.78f,.002f},5,.68f,false,true,true);
        }
    }
}

void optic(MeshData& m,const Frame& f,bool intact) {
    Mount a{m,f};
    a.band({0,0,-.015f},.124f,.011f,kBronze,.52f,28);
    for(int i=0;i<24;++i) {
        float t=i*geo::kTwoPi/24.f;
        const vec3 u(std::cos(t),std::sin(t),0);
        if(i%3==0)a.bolt(.125f*u+vec3(0,0,-.021f),{0,0,-.013f},.008f,kBrass,.68f,6);
        if(!intact && i<13)continue;
        const float cut=intact || i>=18?.02f:.059f;
        auto v=[&](int id,float r){
            float angle=id*geo::kTwoPi/24.f;
            return geo::vertex(f.point({r*std::cos(angle),r*std::sin(angle),.007f-r*.11f}),
                               -f.z,{r,angle},.944f);};
        m.kind=kEnamel;
        geo::quadFacing(m,v(i,.117f),v(i+1,.117f),v(i+1,cut),v(i,cut),-f.z);
    }
    a.bolt({0,0,.047f},{0,0,-.064f},.017f,kBronze);
    if(intact) {
        for(int j:{4,5,17}) {
            vec3 p(std::cos(j),std::sin(j),0);
            a.pipe({.03f*p,.066f*p+vec3(.011f,0,-.002f),.112f*p+vec3(0,0,-.007f)},.002f,kShackle,.65f,4);
        }
    }
}

// Horizontal, gathered sacks. The curved seam, drawstring and bent
// neck share the cloth section profile in local coordinates.
void mail(MeshData& m,const Frame& frame,float scale,float squash,unsigned seed) {
    geo::Rng rng(seed);
    Mount a{m,frame};
    constexpr float mags[]={.35f,.76f,.96f,1.f,.94f,.88f,.67f,.46f,.236f,.16f,.233f,.206f};
    constexpr float along[]={-.48f,-.411f,-.302f,-.136f,.031f,.21f,.3f,.368f,.43f,.46f,.515f,.551f};
    std::vector<vec2> dims;
    std::vector<vec3> centres,seam;
    float roll=rng.range(-.27f,.21f),k=rng.next();
    for(int i=0;i<12;++i) {
        float x=along[i];
        float h=.283f*mags[i]*squash, w=.348f*mags[i];
        float u=std::max(0.f,x-.31f);
        vec3 p={x,.045f*x+.131f*u+.014f*std::sin(45.f*x+k),x*roll+.031f*std::sin(12.f*x+3.f*k)};
        centres.push_back(frame.point(p*scale));
        dims.emplace_back(w*scale,h*scale);
        if(i<10)seam.push_back(scale*(p+vec3(0,h,.007f)));
    }
    m.kind=kLinen;
    geo::loft(m,centres,dims,frame.z,16,.745f+.085f*rng.next(),true,true,2.46f);
    a.pipe(seam,.006f,kLinen,.48f,4);
    Frame f;
    f.o=centres[9];
    f.x=frame.y;
    f.y=frame.z;
    f.z=frame.x;
    m.kind=kLinen;
    geo::ring(m,f,.051f*squash*scale,.067f*scale,.011f,10,4,.38f);
    geo::ring(m,geo::Frame{f.o-.015f*f.z,f.x,f.y,f.z},.059f*squash*scale,.075f*scale,.008f,10,4,.38f);
    vec3 p=f.o+.059f*f.y*scale;
    geo::tube(m,{p,p+.062f*f.y-.016f*f.x,p+.133f*f.y-.059f*f.x,p+.182f*f.y-.15f*f.x},.007f,4,.42f);
    if(seed%3!=0) {
        Mount tag{m,{p+.077f*f.y-.082f*f.x,frame.x,frame.y,frame.z}};
        tag.slab({0,0,0},{.048f,.063f,.006f},kTimber);
        tag.bolt({0,.045f,0},{0,0,.011f},.012f,kBronze);
    }
}

} // namespace coachwork
