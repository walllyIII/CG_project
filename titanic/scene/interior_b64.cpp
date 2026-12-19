#include "scene/interior_b64.hpp"
#include "scene/case_props.hpp"
#include "scene/washstand.hpp"
#include "scene/hull.hpp"

#include <cmath>

namespace interior_b64 {
namespace {
using namespace manifest;
using namespace surface_kind;
using geo::Frame;
constexpr float D=shellX-innerX, H=deckhead-floorY, W=halfLength;
// X goes to the right as seen through the opening. Z faces out to sea.
// Build the furniture in a straight room and transform it exactly once.
const Frame basis{{innerX,floorY,centerZ},{0,0,-1},{0,1,0},{1,0,0}};

struct Fixtures {
    MeshData m;
    geo::Rng rng{64041};
    void box(V p,V half,float kind,float wear=.47f,float roll=0.f){
        Frame f=geo::frameFromY(p,{-std::sin(roll),std::cos(roll),0},{1,0,0});
        m.kind=kind;
        geo::box(m,f,V(0),half,wear);
    }
    void bar(V a,V b,float r,float kind,float wear=.44f,int sides=9) {
        m.kind=kind;
        geo::cylinder(m,a,b,r,r,sides,wear,true);
    }
    void tube(std::vector<V> path,float r,float kind,float wear=.54f) {
        m.kind=kind;
        geo::tube(m,path,r,8,wear);
    }
    void oval(V o,float w,float h,float r,float kind,float wear=.55f) {
        m.kind=kind;
        Frame f; f.o=o;
        geo::ring(m,f,w,h,r,36,7,wear);
    }
    geo::Rng corrosion{51064};
    void drip(V p,float length) {
        // Iron accretes around a thicker neck and falls away unevenly.
        // Independent noise keeps the cabin furnishings stable across edits.
        m.kind=kRusticle;
        const float wear=rng.next(),w=std::min(.036f,length*corrosion.range(.065f,.155f));
        const V drift{corrosion.signedUnit()*.11f,-1.f,corrosion.signedUnit()*.09f};
        const V side{corrosion.signedUnit(),0,corrosion.signedUnit()};
        auto point=[&](float f,float k){return p+drift*(length*f)+w*side*k;};
        geo::tube(m,{point(-.05f,0),point(.08f,.11f),point(.25f,-.22f),point(.54f,.13f),
                     point(.65f,.24f),point(.87f,.06f),point(1.f,.33f)},
                    {1.22f*w,.96f*w,.56f*w,.45f*w,.51f*w,.25f*w,.117f*w},6,wear,true,true,true);
        if(w>.012f && corrosion.next()<.56f) {
            const float sideLen=corrosion.range(.32f,.82f);
            geo::tube(m,{point(.06f,0),point(.19f,1.33f),point(.26f,1.43f),point(sideLen,1.61f)},
                        {.67f*w,.56f*w,.39f*w,.076f*w},5,.73f*wear,false,true,true);
        }
    }
    void trim(V center,float w,float h,float r,float kind) {
        for(float s:{-1.f,1.f}) {
            box(center+V(0,s*h,0),{w+r,r,.017f},kind,rng.next());
            box(center+V(s*w,0,0),{r,h,.017f},kind,rng.next());
        }
    }
    void panelling() {
        box({0,-.069f,D*.5f},{W+.05f,.069f,D*.5f},kDeck);
        box({0,H+.057f,D*.5f},{W,.057f,D*.5f},kSteel);
        box({0,H*.5f,-.075f},{W,.5f*H,.075f},kSteel);
        for(float side:{-1.f,1.f}) {
            box({side*(W+.04f),H*.5f,D*.5f},{.04f,H*.5f,D*.51f},kSteel);
            // The lining stops short of the jagged frame.
            box({side*(W+halfMouth)*.5f,H*.5f,D-.235f},
                {(.5f*(W-halfMouth)),H*.5f,.035f},kTimber);
            box({side*3.72f,.072f,D*.5f},{.11f,.09f,D*.5f},kTimber);
            for(int i=0;i<8;++i) {
                float z=.375f+.75f*i;
                box({side*3.787f,1.38f,z},{.029f,1.28f,.369f},kTimber,rng.next());
                box({side*3.737f,1.38f,z+.37f},{.025f,1.28f,.016f},kRail);
                box({side*3.726f,.86f,z},{.027f,.028f,.37f},kTimber);
            }
        }
        for(int i=0;i<9;++i) {
            float x=-3.36f+.84f*i;
            if(i==7 || i==0 || i==3 || i==4)continue;
            box({x,1.35f,.037f},{.412f,1.31f,.033f},kTimber,rng.range(.16f,.87f));
            trim({x,1.64f,.086f},.353f,.706f,.015f,kTimber);
            trim({x,.485f,.08f},.35f,.295f,.016f,kTimber);
            if(i%3!=0)trim({x,1.64f,.101f},.31f,.65f,.006f,kBronze);
            for(float s:{-1.f,1.f})box({x+s*.398f,1.35f,.086f},{.016f,1.324f,.025f},kRail);
        }
        // Cornices, opened ribs and torn ceiling panels.
        for(float y:{.137f,.868f,2.476f,2.55f})
            if(y>2.35f || y<.33f)box({0,y,.118f},{3.73f,.027f,.039f},kTimber);
            else {
                box({-2.485f,y,.118f},{1.226f,.027f,.039f},kTimber);
                box({2.15f,y,.118f},{1.57f,.027f,.039f},kTimber);
            }
        for(int i=0;i<8;++i) {
            float z=.29f+i*.785f;
            box({0,H-.047f,z},{W,.046f,.034f},kSteel,rng.next());
            box({0,H-.094f,z},{W,.014f,.078f},kRail,rng.next());
            if(i==3 || i==5) {
                box({-2.69f,H-.24f,z+.305f},{1.04f,.019f,.29f},kSteel,.84f,.135f);
                for(int j=0;j<10;++j)drip({rng.range(-3.6f,-1.5f),H-.097f,z},rng.range(.12f,.46f));
            }
        }
        for(int i=0;i<5;++i) {
            const float x=-3.12f+1.5f*i;
            bar({x,H-.16f,.18f},{x,H-.15f,D-.32f},.025f,kRail);
            for(float z:{.3f,1.86f,3.43f,5.0f})bar({x,H-.106f,z},{x,H-.175f,z},.022f,kRail);
        }
        tube({{-3.7f,2.55f,.39f},{-2.99f,2.36f,1.71f},{-1.57f,2.09f,1.63f},
              {-.8f,2.25f,1.36f},{.38f,2.59f,1.58f}},.018f,kShackle);
        // A tilted service door and an enamel number on its frame.
        box({-3.12f,1.035f,.172f},{.532f,1.028f,.053f},kTimber,.71f,-.067f);
        trim({-3.14f,1.085f,.208f},.568f,1.08f,.035f,kSteel);
        box({-3.11f,1.667f,.255f},{.198f,.078f,.013f},kShackle);
        Frame title;
        title.o={-3.11f,1.667f,.274f};
        stamp(m,title,"B-64",.092f,kEnamel);
        bar({-2.79f,.977f,.22f},{-2.79f,.977f,.32f},.043f,kBronze);
    }
    // The wall behind the bed lost its veneered boards in a diagonal
    // tear. Backing laths, a disconnected pipe and loose wiring remain.
    void fracturedLining() {
        for(int i=0;i<11;++i) {
            float y=.319f+.202f*i;
            float len=1.47f-.081f*i;
            box({.482f-.5f*len,y,.023f},{.5f*len,.036f,.021f},kShackle,rng.next(),.007f);
        }
        tube({{-.53f,2.59f,.077f},{-.526f,2.16f,.068f},{-.67f,1.67f,.113f},
              {-.695f,1.11f,.11f},{-.741f,.283f,.087f}},.035f,kBronze);
        for(int i=0;i<18;++i) {
            float x=-1.276f+i*.095f;
            float y=.677f+.79f*(1.06f-x)+rng.signedUnit()*.247f;
            float cut=glm::clamp(y,.32f,2.435f);
            float height=.5f*(2.61f-cut);
            if(i<16 && i!=10) {
                box({x,2.61f-height,.095f},{.046f,height,.029f},kTimber,.83f,-.008f);
                bar({x-.037f,cut+.089f,.093f},{x+.017f,cut-.117f*rng.next(),.161f},.013f,kRail);
                if(i%4==0)drip({x,cut,.095f},rng.range(.102f,.281f));
            }
            if(i>2 && i%6) {
                float h=rng.range(.189f,.411f);
                box({x,h,.098f},{.046f,h,.04f},kTimber,rng.next(),rng.signedUnit()*.031f);
            }
        }
        for(int i=0;i<4;++i) {
            std::vector<V> line;
            for(int j=0;j<=32;++j) {
                float t=j/32.f;
                line.push_back({-1.49f+1.80f*t,2.489f-.348f*t-(.52f+.147f*i)*std::sin(3.14f*t),
                    .128f+.165f*std::sin(3.14f*t)+.025f*std::sin(7.65f*t+1.92f*i)});
            }
            tube(line,i==0?.015f:.007f,i==1?kBronze:kShackle);
        }
        // The snapped piece of cornice has dropped toward the centre.
        box({-.544f,1.922f,.239f},{.852f,.035f,.052f},kTimber,.63f,-.57f);
        box({-.556f,1.931f,.292f},{.853f,.009f,.012f},kBronze,.41f,-.57f);
        for(int i=0;i<33;++i) {
            float u=rng.range(-1.23f,.31f);
            drip({u,2.466f,rng.range(.119f,.153f)},rng.range(.12f,.484f));
        }
        for(int i=0;i<18;++i) {
            float u=rng.range(-3.67f,3.6f);
            for(int k=0;k<4;++k)
                drip({u+.071f*rng.signedUnit(),H-.098f,1.075f+(.066f*rng.signedUnit())},rng.range(.038f,.24f));
        }
        // Rust sheets hanging from the broken drain on the far right.
        tube({{3.383f,.156f,.183f},{3.39f,1.832f,.176f},{3.07f,2.416f,.177f},
              {2.551f,2.478f,.19f},{2.003f,2.479f,.213f}},.083f,kRail);
        for(int k=0;k<26;++k) {
            float t=rng.next();
            drip({2.015f+1.06f*t,2.44f-.041f*t,.202f+.081f*rng.signedUnit()},
                 .069f+rng.next()*(.136f+.549f*t));
        }
    }

    // Torn and silt-laden fabric caught on the exposed springs. Sample
    // folds in the continuous sheet so the light rolls across the ribs.
    void bedLinen(){
        const auto surface=[](float u,float v) {
            float thread=geo::vnoise2(21.f*u,5.f*v)-.5f;
            float z=1.18f+v*(1.215f+.224f*std::sin(4.8f*u)+.126f*thread);
            float t=glm::smoothstep(.58f,.895f,u);
            float fold=.033f*std::sin(12.f*z+2.13f*u)+.017f*std::cos(28.f*z+4.f*u);
            float x=-2.42f+1.974f*u-.193f*t+.048f*std::sin(v*4.9f);
            float y=.669f+.069f*std::sin(3.41f*u)-.56f*t+.021f*thread;
            y+=.102f*std::sin(3.14f*v)*std::sin(4.27f*u);
            return V(x+fold*t,y+fold*(1-t),z);
        };
        auto sample=[&](int a,int b){
            float u=a/48.f,v=b/40.f;
            V p=surface(u,v);
            V n=glm::normalize(glm::cross(surface(u,v+.002f)-surface(u,v-.002f),
                                          surface(u+.002f,v)-surface(u-.002f,v)));
            return geo::vertex(p,n,{u,v},.91f);
        };
        m.kind=kLinen;
        for(int j=0;j<40;++j)for(int i=0;i<48;++i) {
            if((i>26 && i<29 && j>27+std::abs(i-27)*4) ||
               (i>37 && j<6 && i-37>j) || (j>37 && i%8<3)) continue;
            auto a=sample(i,j),b=sample(i,j+1),c=sample(i+1,j+1),d=sample(i+1,j);
            geo::quadFacing(m,a,b,c,d,a.normal);
        }
        for(int j=0;j<22;++j) {
            float v=rng.range(.13f,.87f);
            V p=surface(.99f,v);
            bar(p,p+V(rng.range(.081f,.222f),-.045f,rng.signedUnit()*.029f),.0024f,kLinen,.92f,4);
        }
        for(int i=0;i<31;++i) {
            float x=-1.7f+rng.range(-.79f,.79f);
            float f=std::abs(x+1.7f)/.79f;
            if(i%4==0)continue;
            drip({x,1.09f+.168f*(1-f*f)+.066f*(x+1.7f),2.68f+.136f*(1-f*f)},
                 rng.range(.035f,.199f)*(.9f+.45f*f));
        }
    }

    void lostDrawer(){
        // A bare aperture, with the broken drawer lying on its side.
        box({.39f,.52f,.639f},{.406f,.118f,.012f},kAnchor);
        for(float x:{.006f,.771f}) {
            box({x,.437f,.863f},{.023f,.027f,.231f},kTimber,.44f);
            bar({x,.461f,.653f},{x,.461f,1.069f},.007f,kBronze);
        }
        box({.566f,.419f,.953f},{.154f,.018f,.077f},kTimber,.46f,.017f);
        bar({.009f,.41f,1.093f},{.79f,.408f,1.093f},.01f,kRail);
        box({.067f,.359f,1.13f},{.014f,.14f,.033f},kTimber,.79f,.15f);
        box({.153f,.507f,1.124f},{.19f,.024f,.018f},kTimber,.9f,-.506f);
        const auto d=geo::frameFromY({.019f,.11f,1.683f},{-.061f,1,.058f},{.704f,.075f,.71f});
        auto plank=[&](V p,V h,float w) {
            m.kind=kTimber;
            geo::box(m,d,p,h,w);
        };
        plank({0,.01f,0},{.413f,.026f,.235f},.84f);
        plank({0,.123f,.252f},{.421f,.111f,.025f},.69f);
        plank({-.402f,.11f,0},{.018f,.102f,.237f},.76f);
        plank({.398f,.081f,.12f},{.021f,.075f,.111f},.86f);
        tube({d.point({-.102f,.146f,.276f}),d.point({-.088f,.092f,.34f}),
              d.point({.093f,.112f,.34f}),d.point({.11f,.149f,.27f})},.012f,kBronze);
        for(int i=0;i<9;++i){
            float x=rng.range(-.29f,.302f);
            m.kind=kDrift;
            geo::blob(m,d.point({x,.045f,.027f}),{.13f,rng.range(.045f,.11f),.125f},.236f,rng.nextU32(),4,8,.43f);
        }
    }
    void fragments() {
        // Fallen lengths of the missing moulding, half-buried beneath
        // the footboard and along the cabinet. Leave the central path clear.
        for(int k=0;k<32;++k) {
            float x=k<14?rng.range(-1.54f,-.58f):rng.range(1.56f,3.46f);
            float z=k<14?rng.range(1.23f,3.17f):rng.range(1.19f,2.88f);
            float y=(k<14?.096f:.116f)+.057f*rng.next();
            Frame f=geo::frameFromY({x,y,z},{.02f,1,.11f*rng.signedUnit()},{1,0,rng.range(-1.9f,1.9f)});
            m.kind=k%5?kTimber:kShackle;
            geo::box(m,f,V(0),{rng.range(.061f,.419f),.024f,rng.range(.022f,.08f)},rng.next());
        }
        // A fallen, bent picture frame. Torn steel back, gilding in the edges.
        Frame picture=geo::frameFromY({-2.815f,.395f,2.52f},{-.61f,.707f,-.434f},{1.f,.87f,0});
        m.kind=kTimber;
        geo::box(m,picture,V(0),{.417f,.33f,.02f},.86f);
        m.kind=kShackle;
        geo::box(m,picture,{0,0,.029f},{.383f,.288f,.011f},.74f);
        for(float sign:{-1.f,1.f}) {
            bar(picture.point({sign*.399f,-.328f,.04f}),picture.point({sign*.399f,.328f,.04f}),.021f,kBronze);
            bar(picture.point({-.402f,sign*.318f,.04f}),picture.point({.402f,sign*.318f,.04f}),.023f,kBronze);
        }
    }
    void bed(){
        const float x=-1.7f;
        // Four turned corner posts. The foot hoop no longer stands plumb.
        for(float s:{-1.f,1.f})for(bool high:{true,false}) {
            float c=x+s*.795f, z=high?.48f:2.68f, top=high?1.61f:1.126f;
            bar({c,-.014f,z},{c,.083f,z},.044f,kRail,.58f);
            bar({c,.027f,z},{c,.06f,z},.061f,kAnchor,.58f);
            m.kind=kBronze;
            Frame f;f.o={c,.053f,z};
            geo::lathe(m,f,{{.057f,0},{.05f,.099f},{.029f,.15f},{.029f,.37f},{.054f,.397f},
                 {.05f,.44f},{.032f,.47f},{.031f,top-.081f},{.062f,top-.067f},
                 {.06f,top-.04f},{.036f,top-.013f},{.032f,top}},12,.54f);
            m.kind=kBrass;
            geo::blob(m,{c,top+.118f,z},{.069f,.084f,.069f},.065f,rng.nextU32(),6,12,.64f);
        }
        for(float s:{-1.f,1.f}) {
            box({x+s*.78f,.456f,1.579f},{.035f,.074f,1.10f},kAnchor,.5f);
            box({x,.455f,1.58f+s*1.1f},{.798f,.064f,.033f},kRail);
        }
        for(int i=0;i<19;++i) {
            const float z=.51f+i*.116f;
            if (i==11 || i==7 || i==15)continue;
            box({x,.459f,z},{.758f,.026f,.05f},kTimber,rng.next(),i==12?.09f:.002f);
        }
        for(bool high:{true,false}) {
            const float top=high?1.54f:1.09f;
            std::vector<V> curve;
            for(int i=-16;i<=16;++i) {
                float u=i/16.f;
                curve.emplace_back(x+.789f*u,top+.171f*(1-u*u)+(high?0:.055f*u),
                                   high?.49f:2.68f+.136f*(1-u*u));
            }
            tube(curve,.034f,kBronze);
            for(int i=-6;i<=6;++i) {
                if(!high && (i==-4 || i==3))continue;
                float u=i/6.5f;
                V a{x+.79f*u,.483f,high?.491f:2.68f};
                V b=curve[size_t(std::lround((u+1.f)*16.f))];
                if(!high && i==4)b={b.x-.157f,.812f,b.z+.086f};
                bar(a,b,.012f,kBronze,.65f,7);
                if(i%2==0) {
                    V bead=glm::mix(a,b,.73f);
                    bar(bead-V(0,.03f,0),bead+V(0,.03f,0),.026f,kBrass);
                }
            }
            if(high) {
                oval({x,1.344f,.545f},.289f,.228f,.028f,kBronze);
                for(int j=0;j<6;++j) {
                    float a=j*geo::kTwoPi/6.f;
                    oval({x+.09f*std::sin(a),1.34f+.086f*std::cos(a),.571f},.055f,.05f,.009f,kBrass);
                }
            }
        }
        // Coils and silt on the exposed spring base.
        for(int i=0;i<21;++i) {
            float xx=x-.68f+.21f*(i%7),z=.664f+.26f*(i/7);
            std::vector<V> spiral;
            for(int t=0;t<25;++t) {
                float a=geo::kTwoPi*3.f*t/24.f;
                spiral.emplace_back(xx+.075f*std::cos(a),.49f+.007f*t,z+.075f*std::sin(a));
            }
            tube(spiral,.0065f,kShackle);
        }
        m.kind=kLinen;
        geo::blob(m,{x,.54f,1.91f},{.721f,.095f,.633f},.27f,602u,7,21,.88f);
        m.kind=kDrift;
        geo::blob(m,{x-.321f,.626f,1.63f},{.446f,.116f,.436f},.24f,632u,7,15,.61f);
    }
    void dresser(){
        // A broken oval looking-glass. The tarnished centre and individual
        // missing silvered wedges sit behind two turned, concentric brass rims.
        const float cx=.84f;
        // Carcass, left slide void and inset back. The missing drawer
        // leaves a cavity with its own cast shadow, even at a low angle.
        box({cx,.518f,.42f},{.966f,.459f,.216f},kTimber,.49f);
        box({cx+.462f,.518f,.853f},{.504f,.459f,.223f},kTimber,.49f);
        box({cx-.922f,.518f,.853f},{.044f,.459f,.223f},kTimber,.49f);
        for(float y:{.228f,.807f})box({.38f,y,.853f},{.418f,.166f,.223f},kTimber,.49f);
        washstand::slab(m);
        box({cx,.94f,.63f},{.993f,.028f,.476f},kBronze,.68f);
        for(float side:{-1.f,1.f}) {
            float x=cx+.45f*side;
            for(int i=0;i<3;++i) {
                float y=.267f+i*.25f, offset=(i==2&&side>0)?.182f:.0f;
                if(side<0 && i==1)continue;
                box({x,y,1.106f+offset*.5f},{.415f,.112f,.042f+offset*.5f},kTimber,.6f);
                trim({x,y,1.157f+offset},.368f,.084f,.009f,kBronze);
                if(i!=1||side>0) {
                    for(float s:{-1.f,1.f})bar({x+.1f*s,y,1.152f+offset},{x+.1f*s,y,1.189f+offset},.021f,kBrass);
                    tube({{x-.1f,y,1.195f+offset},{x-.075f,y-.045f,1.21f+offset},
                          {x+.074f,y-.045f,1.21f+offset},{x+.1f,y,1.193f+offset}},.012f,kBrass);
                }
                if(offset>.12f)drip({x-.31f,y-.111f,1.311f},.145f);
            }
            float col=cx+side*.526f;
            bar({col,1.04f,.37f},{col,1.849f,.37f},.034f,kBronze);
            for(float h:{1.09f,1.19f,1.698f,1.825f})bar({col,h-.026f,.37f},{col,h+.027f,.37f},.053f,kBrass);
            bar({col,1.733f,.37f},{cx+side*.399f,1.733f,.37f},.026f,kBronze);
        }
        V c{cx,1.735f,.374f};
        oval(c,.45f,.609f,.044f,kBronze,.43f);
        oval(c+V(0,0,.029f),.414f,.58f,.013f,kBrass,.38f);
        auto edge=[&](int i) {
            float a=i*geo::kTwoPi/46.f;
            return c+V(.43f*std::cos(a),.596f*std::sin(a),.001f);
        };
        m.kind=kMirror;
        V dir{0,0,1},hub=c+V(-.18f,.21f,-.014f);
        auto vert=[&](V p){return geo::vertex(p,dir,{p.x,p.y},.45f);};
        for(int i=0;i<46;++i) {
            if(i>=11 && i<=16)continue;
            V a=edge(i),b=edge(i+1);
            V inner=(i>=17 && i<20)?glm::mix(hub,a,.38f):hub;
            geo::triFacing(m,vert(inner),vert(a),vert(b),dir);
        }
        for(int i:{3,10,17,21,28,38}) {
            V p=edge(i);
            tube({hub+V(0,0,.021f),glm::mix(p,hub,.62f)+V(0,.028f,.019f),p+V(0,0,.013f)},.0032f,kShackle);
        }
        for(int i=0;i<21;++i) {
            V p=edge(26+i%16);
            if(rng.next()<.5f)drip(p+V(0,-.011f,.028f),rng.range(.067f,.17f));
        }
        // Enamel wash bowl and taps. The key sits on a separate cracked dish.
        washstand::china(m);
        washstand::remnants(m);
        for(float s:{-1.f,1.f}) {
            float x=1.35f+.123f*s;
            tube({{x,1.04f,.457f},{x,1.341f,.457f},{x,1.362f,.517f},
                  {x,1.358f,.635f},{x,1.322f,.645f}},.023f,kBronze);
            bar({x-.06f,1.413f,.457f},{x+.06f,1.413f,.457f},.013f,kBrass);
            bar({x,1.335f,.457f},{x,1.415f,.457f},.016f,kBronze);
        }
        m.kind=kShackle;
        geo::cylinder(m,{.48f,1.041f,.855f},{.48f,1.057f,.855f},.228f,.231f,28,.47f);
        Frame edgeDish=geo::frameFromY({.48f,1.072f,.855f},{0,0,-1},{1,0,0});
        m.kind=kBrass;
        geo::ring(m,edgeDish,.226f,.226f,.009f,32,5,.62f);
        // Watch and parted chain left beside the key.
        const V watch{.112f,1.043f,.715f};
        Frame caseBack;caseBack.o=watch;
        m.kind=kBronze;
        geo::lathe(m,caseBack,{{.057f,0},{.075f,.003f},{.082f,.01f},{.082f,.019f},
                               {.078f,.024f},{.075f,.032f},{.068f,.032f}},42,.58f,false);
        auto bezel=[&](V p,float radius,float wire,float kind) {
            Frame f{{watch+p},{1,0,0},{0,0,-1},{0,1,0}};
            m.kind=kind;
            geo::ring(m,f,radius,radius,wire,42,6,.49f);
        };
        bezel({0,.018f,0},.081f,.0021f,kBrass);
        bezel({0,.031f,0},.073f,.0042f,kBrass);
        bar(watch+V(0,.021f,0),watch+V(0,.029f,0),.069f,kEnamel,.51f,42);
        bezel({0,.030f,0},.063f,.0012f,kBronze);
        for (int i=0;i<60;++i){
            const float a=i*.1047197551f;
            const V out{std::sin(a),0,-std::cos(a)};
            const V p=watch+V(0,.0301f,0);
            const bool hour=i%5==0;
            bar(p+out*(hour?.049f:.058f),p+out*.061f,hour?.00188f:.00069f,kVoid,.24f,5);
        }
        bezel({0,.0302f,-.032f},.013f,.0013f,kBronze);
        bar(watch+V(0,.031f,-.032f),watch+V(.006f,.031f,-.041f),.0014f,kShackle);
        for(float a:{-.969f,1.06f}) {
            const V out{std::sin(a),0,-std::cos(a)};
            const V p=watch+V(0,a>0?.035f:.033f,0);
            bar(p-out*.012f,p+out*(a>0?.05f:.039f),a>0?.002f:.0028f,kVoid);
            bezel(p-watch+out*.027f,.004f,.0014f,kShackle);
        }
        bar(watch+V(0,.035f,0),watch+V(0,.038f,0),.0043f,kBrass);
        bar(watch+V(0,.016f,.078f),watch+V(0,.016f,.094f),.006f,kBrass);
        bar(watch+V(0,.016f,.086f),watch+V(0,.016f,.093f),.011f,kBronze,.64f,12);
        bezel({0,.016f,.105f},.014f,.0028f,kBrass);
        for(int i=0;i<17;++i) {
            float a=.37f*i;
            Frame link;link.o={.109f+.041f*std::sin(a),1.055f,.834f+i*.017f};
            link.y={0,0,1};link.x=i%2?V(.64f,.768f,0):V(1,0,0);link.z=glm::cross(link.x,link.y);
            m.kind=kBrass;
            geo::ring(m,link,.008f,.014f,.003f,7,4,.6f);
        }
        for(int i=0;i<16;++i) {
            float x=rng.range(-.095f,1.79f);
            if(std::abs(x-.48f)<.295f)continue;
            m.kind=kDrift;
            geo::blob(m,{x,1.037f,rng.range(.18f,.54f)},{rng.range(.043f,.114f),rng.range(.009f,.029f),.085f},.38f,rng.nextU32(),4,8,.52f);
        }
    }
    void trunk(V p,float angle,float scale) {
        const Frame f=geo::frameFromY(p,{0,1,0},{std::cos(angle),0,-std::sin(angle)});
        auto plate=[&](V center,V half,float kind) {
            m.kind=kind;
            geo::box(m,f,scale*center,scale*half,rng.range(.28f,.89f));
        };
        plate({0,.26f,0},{.56f,.245f,.339f},kTimber);
        plate({0,.53f,0},{.575f,.049f,.347f},kTimber);
        for(float x:{-.49f,-.277f,.277f,.49f}) {
            plate({x,.285f,.345f},{.023f,.274f,.009f},kShackle);
            plate({x,.582f,0},{.022f,.006f,.345f},kShackle);
            for(int i=0;i<5;++i) {
                V o=f.point(scale*V(x,.088f+i*.104f,.355f));
                bar(o,o+f.z*.011f,.011f,kBronze);
            }
        }
        plate({0,.434f,.359f},{.064f,.082f,.012f},kBrass);
        plate({0,.427f,.374f},{.012f,.029f,.004f},kVoid);
        tube({f.point(scale*V(-.17f,.31f,.37f)),f.point(scale*V(-.13f,.243f,.422f)),
              f.point(scale*V(.13f,.243f,.422f)),f.point(scale*V(.17f,.31f,.37f))},.018f,kRail);
    }
    void silt() {
        m.kind=kDrift;
        auto field=[](float x,float z) {
            // Material caught in the lee of the furniture, instead of a
            // uniform thin layer running flat under every leg.
            auto mound=[&](float cx,float cz,float rx,float rz){
                float u=(x-cx)/rx,v=(z-cz)/rz;
                float t=std::max(0.f,1.f-u*u-v*v);
                return t*t;
            };
            const float drifts=.23f*mound(-.93f,2.73f,1.33f,.967f)
                +.207f*mound(1.78f,1.04f,.638f,.779f)
                +.128f*mound(2.04f,1.68f,1.29f,1.59f)
                +.286f*mound(-2.731f,2.09f,.944f,1.23f)
                +.128f*mound(-2.251f,4.11f,1.61f,.82f);
            const float side=glm::smoothstep(1.46f,3.78f,std::abs(x));
            const float seam=1.f-glm::smoothstep(0.f,1.3f,z);
            const float wake=.32f*std::sin(2.2f*x+z*.86f);
            return drifts+.038f+.19f*side+.082f*seam+.091f*geo::fbm2(1.8f*x+1.2f,z*1.12f,4)
                 +.013f*std::sin(z*14.f+wake*8.f)+.021f*geo::vnoise2(7.f*x,6.f*z);
        };
        auto sample=[&](int i,int j){
            float x=-W+2*W*i/70.f,z=(D-.021f)*j/62.f;
            float e=.021f;
            V n=glm::normalize(V(field(x-e,z)-field(x+e,z),2*e,field(x,z-e)-field(x,z+e)));
            return geo::vertex({x,field(x,z),z},n,{x,z},.42f);
        };
        for(int j=0;j<62;++j)for(int i=0;i<70;++i)
            geo::quadFacing(m,sample(i,j),sample(i+1,j),sample(i+1,j+1),sample(i,j+1),{0,1,0});
        for(int i=0;i<103;++i) {
            float x=rng.range(-3.67f,3.67f),z=rng.range(.2f,5.86f);
            float y=field(x,z),size=rng.range(.018f,.123f);
            if(std::abs(x)<1.f) size*=.49f;
            if(i%6==0)size*=.64f;
            if(i%6==0) {
                Frame f=geo::frameFromY({x,y+.012f,z},{rng.signedUnit()*.085f,1,rng.signedUnit()*.13f},{1,0,rng.signedUnit()});
                m.kind=kTimber;
                geo::box(m,f,V(0),{.4f*size,.017f,size*3.7f},rng.next());
            } else {
                m.kind=i%4?kRock:kEnamel;
                geo::blob(m,{x,y,z},{size,size*.45f,size*.62f},.44f,rng.nextU32(),4,7,rng.next());
            }
        }
        // Slivers of panelling, escaping horsehair and dark accretions.
        // Register every root to the *same* patch of sediment as the floor.
        geo::Rng drift(19642u);
        for(V seed:{V(-.84f, .42f, 2.86f),V(-2.42f,.48f,2.55f),V(-.64f,.44f,1.31f),
                    V(.44f,.42f,1.85f),V(1.91f,.69f,1.51f),V(.91f,.53f,1.28f),
                    V(-.89f,.34f,3.19f),V(2.83f,.77f,2.20f),V(-2.55f,.69f,4.32f),
                    V(2.07f,.63f,3.86f),V(-1.36f,.71f,3.66f),V(.16f,.34f,2.11f)}) {
            for(int j=0;j<29;++j) {
                float x=seed.x+drift.signedUnit()*seed.y;
                float z=seed.z+drift.signedUnit()*seed.y*.62f+.39f*(x-seed.x);
                float y=field(x,z);
                float r=drift.range(.016f,.094f);
                if(j%4==0) {
                    float length=r*drift.range(1.26f,3.45f);
                    V axis=glm::normalize(V(drift.range(.5f,1.f),0,drift.range(-.14f,.81f)));
                    V side{axis.z,0,-axis.x};
                    auto at=[&](float t,float w,float h) {
                        V p=V(x,0,z)+axis*t*length+side*w*r;
                        p.y=field(p.x,p.z)+r*h;
                        return p;
                    };
                    V a=at(-1.f,.2f,-.15f),b=at(-.85f,-.17f,-.11f);
                    V c=at(.14f,-.42f,.49f),d=at(.31f,.31f,.56f),e=at(.88f,-.18f,.31f);
                    m.kind=j%3?kTimber:kAnchor;
                    auto vtx=[](V p){return geo::vertex(p,{0,1,0},{p.x,p.z},.72f);};
                    geo::quadFacing(m,vtx(a),vtx(b),vtx(c),vtx(d),{0,1,0});
                    geo::triFacing(m,vtx(c),vtx(d),vtx(e),{0,1,0});
                    bar(a,d,.096f*r,kTimber,.74f,4);
                } else {
                    m.kind=j%5==0?kAnchor:(j%3?kDrift:kRock);
                    geo::blob(m,{x,y-.061f*r,z},V(1.1f,.53f,.71f)*r,.57f,drift.nextU32(),3,5,drift.range(.24f,.84f));
                }
            }
        }
        // Two loose lengths of wire lies across the drawer lip in a shallow arc.
        for(int k=0;k<2;++k) {
            std::vector<V> strand;
            for(int i=0;i<=23;++i) {
                float x=-.41f+.88f*i/23.f+.08f*k;
                float z=1.903f+.174f*std::sin(4.78f*x)+.02f*k;
                strand.push_back({x,field(x,z)+.216f*std::sin(geo::kTwoPi*.5f*i/23.f)-.015f,z});
            }
            tube(strand,k?.005f:.012f,kBronze,.81f);
        }
    }
    // Left behind when the canopy came apart. The free ends hook
    // round two uprights and the upper band sags between the posts.
    void canopy() {
        geo::Rng cloth(9812u);
        auto clothPoint=[](float u,float v) {
            const float drape=4.f*u*(1.f-u);
            float fall=.16f+.41f*drape+.059f*std::sin(18.f*u)+.014f*std::cos(111.f*u);
            float fold=.043f*std::sin(19.f*u+.59f*v)+.022f*std::sin(52.f*u+5.3f*v);
            float y=2.577f-drape*.11f-fall*v+.034f*std::sin(u*9.f)*v;
            float x=-2.974f+1.95f*u+v*v*(.091f+.04f*std::sin(13.f*u));
            return V(x,y,.405f+.20f*drape+fold+.135f*v*v);
        };
        auto vt=[&](float u,float v) {
            V p=clothPoint(u,v);
            V n=glm::cross(clothPoint(u,v+.003f)-clothPoint(u,v-.003f),
                           clothPoint(u+.003f,v)-clothPoint(u-.003f,v));
            return geo::vertex(p,n,{u,v},.238f);
        };
        bar({-3.136f,2.58f,.39f},{-.783f,2.58f,.39f},.023f,kBronze,.74f);
        m.kind=kLinen;
        for(int i=0;i<51;++i) for(int j=0;j<13;++j) {
            if((j>4 && (i==19 || i==33)) || (i>20 && i<=24 && j>=8+(i-20)/2) ||
                    (i%5==1 && j==12) || (i>34 && i<=40 && j>=5+std::abs(i-38)))continue;
            float u=i/51.f,a=(i+1)/51.f,v=j/13.f,b=(j+1)/13.f;
            auto p=vt(u,v);
            geo::quadFacing(m,p,vt(u,b),vt(a,b),vt(a,v),p.normal);
        }
        for(int j=0;j<10;++j) {
            V p=clothPoint((j+.5f)/10.f,0.f);
            bar(p,{p.x,2.58f,.39f},.009f,kBronze,.74f,5);
        }
        for(int j=0;j<56;++j) {
            float u=cloth.next();
            if((u>.35f && u<.5f) || (u>.63f && u<.83f)) continue;
            V p=clothPoint(u,.904f);
            bar(p,p+V(.022f,-cloth.range(.053f,.13f),.027f),.003f,kLinen,.76f,4);
        }
    }
    void lip() {
        // Torn flanges both sides of the aperture, with non-repeating bent tips.
        for(float s:{1.f,-1.f}) {
            box({s*(halfMouth+cutHalf)*.5f,H*.5f,D-.081f},{.5f*(cutHalf-halfMouth)+.045f,H*.5f+.035f,.102f},kSteel);
            for(int i=0;i<12;++i) {
                float y=i*.218f+.11f;
                float w=rng.range(.046f,.241f);
                box({s*(halfMouth+.023f-w*.36f),y,D+rng.range(-.02f,.071f)},{w*.61f,.132f,.044f},kAnchor,rng.next(),s*rng.signedUnit()*.32f);
                if(i%2)drip({s*(halfMouth-w*.5f),y,D+.091f},rng.range(.112f,.343f));
            }
            tube({{s*1.76f,.148f,D+.1f},{s*1.79f,1.38f,D+.23f},{s*1.91f,1.72f,D+.496f},
                  {s*1.89f,2.21f,D+.31f},{s*1.86f,2.588f,D+.13f}},.047f,kRail);
        }
        box({0,-.036f,D-.016f},{cutHalf+.03f,.154f,.159f},kAnchor);
        box({0,H-.01f,D-.058f},{cutHalf+.03f,.08f,.14f},kSteel);
        for(int j=0;j<33;++j) {
            float x=rng.range(-2.f,2.f);
            drip({x,H-.047f,D+.035f},rng.range(.052f,.17f)+.29f*glm::smoothstep(1.1f,2.f,std::abs(x)));
        }
        // Diagonal tears in the lost sill and remaining corners.
        for(float sign : {-1.f,1.f}) {
            float l=sign<0?.83f:.56f;
            V corner{sign*1.645f,H-.13f,D+.03f};
            for(int k=0;k<7;++k) {
                float d=l*(k+.5f)/7.f;
                float span=(l-d)*(.55f+.29f*rng.next());
                V tip=corner+V(-d*sign,-.5f*span,.065f+.056f*k);
                box(tip,{.073f,.59f*span,.023f},kSteel,rng.next(),-.27f*sign);
                if(k%2==0)drip(tip-V(0,.59f*span,0),rng.range(.08f,.29f));
            }
            for(int k=0;k<23;++k) {
                float d=.074f*k;
                float r=.12f+.24f*std::pow(1.f-float(k)/23.f,2.f);
                float h=rng.range(.01f,r);
                m.kind=kAnchor;
                geo::blob(m,{sign*(1.77f-d),.098f,D+.086f},{.172f,h,.148f},.34f,rng.nextU32(),4,9,.63f);
                if(k%3==0)drip({sign*(1.77f-d),.056f,D+.162f},.135f+.23f*rng.next());
            }
        }
        tube({{-1.77f,2.625f,D+.14f},{-1.341f,2.441f,D+.286f},{-.89f,2.24f,D+.487f},
              {-.69f,2.31f,D+.544f}},.03f,kBronze);
        // Fragments of the lost window frame and a station plate on the pier.
        tube({{-1.859f,1.19f,D+.2f},{-1.724f,1.41f,D+.68f},{-1.614f,2.022f,D+.97f}},.036f,kSteel);
        // Steel clips on the bowed upright, rolled the same way as the surviving rail.
        for(float y:{1.424f,1.596f}){
            box({1.924f,y,D+.24f},{.03f,.021f,.216f},kRail,.48f);
            box({1.924f,y,D+.05f},{.087f,.04f,.02f},kSteel,.51f);
            for(float x:{1.724f,2.096f})
                bar({x,y,D+.504f},{x,y,D+.529f},.013f,kBronze,.45f,6);
        }
        box({1.91f,1.51f,D+.474f},{.233f,.128f,.043f},kShackle);
        for(float y:{1.402f,1.618f})box({1.91f,y,D+.518f},{.217f,.004f,.003f},kBronze);
        // Riveted straps have pulled away from the side, curling towards the
        // water. Continuous shared ribs leave the central passage unobstructed.
        for(float sign:{-1.f,1.f}) {
            V last,edge;
            for(int i=0;i<=21;++i) {
                float u=i/21.f,y=.126f+2.54f*u;
                float tear=std::sin(9.62f*u+sign*1.9f)*.23f+.14f*std::sin(4.11f*u);
                V seam{sign*(1.964f+.084f*std::sin(8.61f*u)),y,D+.045f};
                V tip{sign*(1.46f+tear+.14f*corrosion.signedUnit()),y+corrosion.signedUnit()*.06f,
                      D+.233f+.47f*std::abs(tear)+.038f*corrosion.signedUnit()};
                if(i) {
                    const V n=glm::normalize(sign*glm::cross(seam-last,tip-last));
                    m.kind=i%6==0?kAnchor:kSteel;
                    auto vertex=[&](V v) {return geo::vertex(v,n,{v.x,v.y},.68f);};
                    geo::quadFacing(m,vertex(last),vertex(seam),vertex(tip),vertex(edge),n);
                    bar(edge,tip,.011f,kRail,.8f,5);
                    V rivet=.84f*seam+.16f*tip;
                    bar(rivet-n*.008f,rivet+n*.022f,.023f,kAnchor,.63f,7);
                    if(i%4==0)drip(tip,corrosion.range(.087f,.211f));
                }
                last=seam;edge=tip;
            }
        }
        std::vector<V> cable;
        for(int j=0;j<=21;++j) {
            float t=j/21.f;
            cable.push_back({-1.63f+.91f*t,H-.53f+.153f*t-1.28f*t*(1-t),D+.889f-.35f*t});
        }
        tube(cable,.012f,kShackle,.58f);
        Frame plate;plate.o={1.91f,1.51f,D+.518f};
        stamp(m,plate,"B-64",.122f,kBrass);
    }
};
} // namespace
Room build() {
    Fixtures f;
    f.panelling();
    f.bed();
    f.dresser();
    f.trunk({2.576f,.121f,1.145f},-.337f,1.16f);
    f.trunk({2.76f,.761f,1.124f},.286f,.776f);
    f.trunk({-2.854f,.184f,4.577f},.894f,1.08f);
    f.silt();
    f.lip();
    f.fracturedLining();
    f.bedLinen();
    f.lostDrawer();
    f.fragments();
    f.canopy();
    Room room;
    room.name="B-64 stateroom";
    room.roomId=4;
    room.mesh=std::move(f.m);
    for(auto& v:room.mesh.vertices){
        v.position=basis.point(v.position);
        v.normal=basis.dir(v.normal);
    }
    room.boundsMin={innerX,floorY-.062f,centerZ-W};
    room.boundsMax={shellX+.10f,deckhead,centerZ+W};
    room.portal[0]=glm::vec4(basis.point({-halfMouth,.13f,D}),1);
    room.portal[1]=glm::vec4(basis.point({ halfMouth,.13f,D}),1);
    room.portal[2]=glm::vec4(basis.point({ halfMouth,H-.11f,D}),1);
    room.portal[3]=glm::vec4(basis.point({-halfMouth,H-.11f,D}),1);
    return room;
}
} // namespace interior_b64
