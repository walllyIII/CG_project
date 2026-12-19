#include "scene/washstand.hpp"
#include "scene/geo.hpp"
#include "scene/wreck_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace washstand {
namespace {
using namespace surface_kind;
using geo::Frame;
using V=glm::vec3;
using UV=glm::vec2;
const V up(0,1,0);
constexpr float top=1.042f;

// Local wear intervals distinguish the two ceramics and the marble.
// Other rooms and the interactive objects below use the ordinary enamel.
constexpr float stone=.913f, chinaBlue=.957f, chinaWhite=.989f;
constexpr float runner=.157f;

void line(MeshData& m,V a,V b,float r,float kind,float wear=.54f,int n=7) {
    m.kind=kind;
    geo::cylinder(m,a,b,r,r,n,wear,true);
}

void arc(MeshData& m,const Frame& f,float r,float y,float w,float kind,float wear,
         float first=0.f,float end=geo::kTwoPi,int n=42) {
    std::vector<V> pts;
    for(int i=0;i<=n;++i) {
        float a=glm::mix(first,end,float(i)/n);
        pts.push_back(f.point({r*std::cos(a),y,r*std::sin(a)}));
    }
    m.kind=kind;
    geo::tube(m,pts,w,6,wear,false);
}

// Build a turned profile with continuous normals along the circular
// direction. Cut planes expose the wall thickness on each side of a chip.
void earthenware(MeshData& m,const Frame& f,const std::vector<UV>& shape,float wear,
                 int n,int first,int last,bool pitcher=false) {
    m.kind=kEnamel;
    auto point=[&](int i,int j) {
        auto p=shape[size_t(j)];
        float a=i*geo::kTwoPi/n;
        float end=std::max(0.f,1.f-std::min(i-first,last-i)*.5f);
        float r=p.x,y=p.y;
        if(pitcher) {
            float t=glm::smoothstep(.249f,.339f,y);
            float spout=std::pow(std::max(0.f,-std::cos(a)),21.f);
            r+=t*.065f*spout;
            y+=t*(.028f*spout+.0046f*std::sin(a*6.f));
        } else if(last-first<n) {
            float t=glm::smoothstep(.05f,.18f,y);
            y-=end*t*(.012f+.006f*std::sin(3.7f*j));
            r-=end*t*.009f;
        }
        return f.point({r*std::cos(a),y,r*std::sin(a)});
    };
    const int steps=int(shape.size())-1;
    for(int j=0;j<steps;++j) {
        auto d=glm::normalize(shape[j+1]-shape[j]);
        auto vertex=[&](int i,int k) {
            float a=i*geo::kTwoPi/n;
            V normal=f.dir({d.y*std::cos(a),-d.x,d.y*std::sin(a)});
            return geo::vertex(point(i,k),normal,{float(i)/n,shape[k].y},wear);
        };
        for(int i=first;i<last;++i) {
            const auto v=vertex(i,j);
            geo::quadFacing(m,v,vertex(i+1,j),vertex(i+1,j+1),vertex(i,j+1),v.normal);
        }
    }
    if(last-first==n) return;
    for(int i:{first,last}) {
        float a=i*geo::kTwoPi/n;
        V normal=f.dir({-std::sin(a),0,std::cos(a)})*(i==last?1.f:-1.f);
        for(int j=0;j<steps/2;++j) {
            auto v=[&](int k){return geo::vertex(point(i,k),normal,{0,0},.74f);};
            geo::quadFacing(m,v(j),v(j+1),v(steps-j-1),v(steps-j),normal);
        }
    }
}

void ewer(MeshData& m) {
    Frame f=geo::frameFromY({-.012f,top,.428f},{.015f,1,-.002f},{1,0,-.27f});
    earthenware(m,f,{{.054f,0},{.081f,.004f},{.083f,.017f},{.074f,.029f},
                    {.088f,.04f},{.116f,.072f},{.127f,.111f},{.129f,.142f},{.123f,.173f},
                    {.108f,.202f},{.078f,.235f},{.061f,.264f},{.061f,.309f},{.076f,.337f},
                    {.075f,.343f},{.066f,.342f},{.053f,.307f},{.05f,.265f},{.061f,.244f},
                    {.107f,.172f},{.106f,.096f},{.051f,.031f}},chinaWhite,52,0,52,true);
    m.kind=kVoid;
    geo::cylinder(m,f.point({0,.061f,0}),f.point({0,.068f,0}),.082f,.089f,27,.53f);
    // The handle emerges at the shoulder and bends round to a small thumb rest.
    const std::vector<UV> rail{{.107f,.091f},{.135f,.116f},{.153f,.133f},{.181f,.204f},
        {.192f,.255f},{.187f,.29f},{.166f,.311f},{.134f,.313f},{.091f,.296f},{.056f,.292f}};
    std::vector<V> h;
    for(auto q:rail)h.push_back(f.point({q.x,q.y,0}));
    m.kind=kEnamel;
    geo::tube(m,h,{.024f,.017f,.012f,.011f,.013f,.015f,.016f,.015f,.012f,.023f},9,.34f,true,true);
    // Transfer bands. A chip interrupts one side of the fine cobalt line.
    arc(m,f,.082f,.016f,.0029f,kEnamel,chinaBlue);
    arc(m,f,.126f,.107f,.0044f,kEnamel,chinaBlue);
    arc(m,f,.128f,.118f,.0022f,kEnamel,chinaBlue);
    arc(m,f,.116f,.187f,.0039f,kEnamel,chinaBlue,.37f,6.12f);
    arc(m,f,.062f,.277f,.0037f,kEnamel,chinaBlue);
}

void bowl(MeshData& m) {
    Frame f;f.o={1.35f,top,.745f};
    // A wedge is lost down to the socket. The fallen sector lies to
    // the right. A band of sediment partially buries the drain.
    const std::vector<UV> profile{{.046f,.003f},{.109f,.007f},{.128f,.023f},
        {.135f,.044f},{.165f,.062f},{.191f,.086f},{.221f,.123f},{.236f,.16f},{.243f,.17f},
        {.242f,.18f},{.234f,.184f},{.224f,.179f},{.218f,.16f},{.203f,.128f},{.176f,.092f},
        {.147f,.067f},{.12f,.049f},{.087f,.037f},{.046f,.032f},{.039f,.022f}};
    earthenware(m,f,profile,chinaWhite,56,13,65);
    arc(m,f,.235f,.155f,.0036f,kEnamel,chinaBlue,1.49f,7.24f);
    arc(m,f,.231f,.145f,.0023f,kEnamel,chinaBlue,1.49f,7.24f);
    arc(m,f,.115f,.013f,.004f,kEnamel,chinaBlue);
    line(m,f.o,f.o+up*.032f,.112f,kEnamel,.71f,28);
    line(m,f.o+up*.023f,f.o+up*.036f,.046f,kBronze,.72f,20);
    for(int j=0;j<7;++j) {
        float a=j*geo::kTwoPi/7.f;
        V p=f.o+V(.027f*std::cos(a),.035f,.027f*std::sin(a));
        line(m,p,p+up*.0023f,.0062f,kVoid,.26f,6);
    }
    for(float sign:{-1.f,1.f}) {
        Frame tap;tap.o={1.35f+.123f*sign,top,.457f};
        m.kind=kBronze;
        geo::lathe(m,tap,{{.065f,0},{.066f,.013f},{.048f,.02f},{.046f,.035f},{.024f,.049f}},19,.61f);
        arc(m,tap,.032f,.27f,.009f,kBrass,.68f,0,geo::kTwoPi,16);
        line(m,tap.o+up*.372f,tap.o+up*.385f,.019f,kEnamel,.52f,14);
        for(float t:{-1.f,1.f})
            line(m,tap.o+up*.371f,tap.o+up*.371f+V(0,0,t*.054f),.009f,kBrass,.71f);
    }
}

void bottle(MeshData& m,V p,float size) {
    Frame f;f.o=p;
    m.kind=kEnamel;
    std::vector<UV> section{{.042f,0},{.054f,.012f},{.054f,.098f},{.044f,.111f},{.024f,.121f},
                            {.022f,.156f},{.028f,.16f},{.028f,.171f},{.016f,.171f},{.016f,.134f}};
    for(auto& q:section) q*=size;
    geo::lathe(m,f,section,10,chinaBlue,false);
    arc(m,f,.024f*size,.15f*size,.005f*size,kBronze,.69f,0,geo::kTwoPi,14);
    line(m,p+.131f*up*size,p+.178f*up*size,.016f*size,kTimber,.75f);
}

void chip(MeshData& m,Frame f,float r,float age) {
    std::array<V,5> p;
    std::array<V,5> q;
    int i=0;
    for(UV v:{UV(-1,-.39f),UV(.36f,-.68f),UV(.63f,-.51f),UV(.81f,.37f),UV(-.57f,.42f)}) {
        p[i]=f.point(r*V(v.x,.14f*std::abs(v.x)+.033f*v.y,v.y));
        q[i]=p[i]-f.y*r*.109f;
        ++i;
    }
    m.kind=kEnamel;
    for(i=0;i<5;++i) {
        int j=(i+1)%5;
        auto face=[&](V a,V b,V c,V n) {
            auto v=[&](V x) {return geo::vertex(x,n,{x.x,x.y},age);};
            geo::triFacing(m,v(a),v(b),v(c),n);
        };
        face(p[i],p[j],f.o,f.y);
        face(q[j],q[i],f.o-f.y*r*.109f,-f.y);
        wreck_detail::skin(m,p[i],q[i],q[j],p[j],glm::mix(p[i],p[j],.5f)-f.o,.65f);
    }
    if(r>.042f) line(m,p[3],p[4],r*.039f,kEnamel,chinaBlue,6);
}
} // namespace

// Soft rolled edge with a broken right corner. Polished top and the
// rough exposed edge are separate surfaces, including a real bevel.
void slab(MeshData& m) {
    const std::vector<UV> border{{-.187f,.141f},{1.862f,.141f},{1.867f,.626f},
        {1.847f,.719f},{1.857f,.799f},{1.801f,.861f},{1.741f,.839f},
        {1.684f,.937f},{1.703f,.981f},{1.657f,1.007f},{1.620f,1.079f},
        {1.518f,1.134f},{.747f,1.134f},{.702f,1.125f},{.664f,1.135f},
        {.073f,1.134f},{.039f,1.108f},{.002f,1.113f},{-.158f,1.128f},{-.187f,1.097f}};
    m.kind=kEnamel;
    V mid{.84f,top,.639f};
    const std::array<UV,6> edge{{{.984f,0},{.997f,-.006f},{1.f,-.015f},
                                {.996f,-.028f},{.993f,-.077f},{.983f,-.088f}}};
    for(int i=0;i<int(border.size());++i) {
        int j=(i+1)%border.size();
        auto at=[&](int k,UV profile) {
            V p{border[k].x,top,border[k].y};
            return glm::mix(mid,p,profile.x)+up*profile.y;
        };
        auto vert=[&](V p,V dir){return geo::vertex(p,dir,{p.x,p.z},stone);};
        for(int side:{0,5}) {
            V n=side==0?up:-up;
            auto cap=mid+up*edge[side].y;
            geo::triFacing(m,vert(at(i,edge[side]),n),vert(at(j,edge[side]),n),vert(cap,n),n);
        }
        for(int k=1;k<=5;++k) {
            UV lo=edge[k-1],hi=edge[k];
            V a=at(i,lo),b=at(j,lo),c=at(j,hi),d=at(i,hi);
            wreck_detail::skin(m,a,b,c,d,glm::cross(up,b-a),(i>=3 && i<=10) ? .726f : stone);
        }
    }
    // Remnants of the raised splashback behind the taps.
    geo::box(m,Frame{},{.84f,1.091f,.162f},{1.021f,.054f,.024f},stone);
    for(float x:{.31f,1.36f}) {
        line(m,{x,top,.37f},{x,top+.027f,.37f},.076f,kBronze,.69f,16);
        arc(m,Frame{{x,top,.37f}},.077f,.023f,.0061f,kBrass,.67f,0,geo::kTwoPi,18);
    }
}

void china(MeshData& m) {
    ewer(m);
    bowl(m);
    bottle(m,{.941f,top,.388f},1.03f);
    bottle(m,{1.712f,top,.368f},.79f);
    const Frame a=geo::frameFromY({1.612f,top+.008f,.885f},{.083f,1,-.09f},{.65f,0,.86f});
    chip(m,a,.089f,chinaWhite);
    chip(m,geo::frameFromY({1.38f,top+.003f,1.01f},{.063f,1,-.021f},{.56f,0,-1.f}),.041f,.43f);
    chip(m,geo::frameFromY({1.044f,top+.005f,.65f},{0,1,0},{-.67f,0,1.f}),.056f,.54f);
    geo::Rng rng(640221u);
    // Fallen washbasin fragments over the floor of the open drawer.
    const auto drawer=geo::frameFromY({.019f,.11f,1.683f},{-.061f,1,.058f},{.704f,.075f,.71f});
    for(int i=0;i<9;++i) {
        V p=drawer.point({rng.range(-.37f,.32f),.085f,rng.range(-.153f,.12f)});
        auto f=geo::frameFromY(p,{rng.range(-.3f,.3f),1,rng.range(-.38f,.38f)},{1,0,rng.signedUnit()});
        chip(m,f,rng.range(.035f,.118f),rng.next()<.5f?.75f:chinaWhite);
    }
    // Pear-shaped feet and turned applied handles retain a dull line of brass.
    for(float x:{-.076f,.826f,1.755f}) {
        Frame post;post.o={x,.057f,1.073f};
        m.kind=kTimber;
        geo::lathe(m,post,{{.059f,0},{.061f,.04f},{.055f,.08f},{.035f,.116f},
                           {.029f,.758f},{.047f,.794f},{.052f,.841f},{.043f,.88f}},10,.56f,false);
        for(float y:{.122f,.728f,.799f})arc(m,post,.04f,y,.006f,kBronze,.72f,0,geo::kTwoPi,12);
    }
    for(int row=0;row<3;++row) for(float sign:{-1.f,1.f}) {
        if(row==1 && sign<0) continue;
        const float x=.84f+sign*.45f;
        float y=.267f+.25f*row;
        float z=1.151f+((row==2 && sign>0)?.182f:0);
        Frame rose=geo::frameFromY({x,y,z},{0,0,1},{1,0,0});
        m.kind=kBronze;
        geo::lathe(m,rose,{{.045f,0},{.046f,.007f},{.037f,.013f},{.034f,.014f}},20,.63f,true);
        arc(m,rose,.038f,.013f,.0037f,kBrass,.78f,0,geo::kTwoPi,20);
        auto p=rose.o+V(0,.012f,.013f);
        line(m,p,p+V(0,0,.003f),.009f,kVoid,.21f,10);
        line(m,p+V(0,0,.002f),p+V(0,-.021f,.002f),.0045f,kVoid);
    }
}

void remnants(MeshData& m) {
    // A narrow fragment of waterlogged embroidered cloth caught at
    // the front lip. Pleats fall against the open drawer then turn in.
    auto sheet=[](float u,float v) {
        float hole=.5f+.5f*std::sin(17.f*u+.34f*std::sin(39.f*u));
        float depth=v*(.705f+.063f*hole+.051f*std::sin(7.2f*u)+.021f*std::cos(48.f*u));
        float x=.729f+u*.244f+.12f*depth;
        float bend=glm::smoothstep(.142f,.209f,depth);
        float fold=.012f*std::sin(17.3f*u+2.1f*v)+.007f*std::sin(31.21f*u-4.6f*v)+.004f*std::cos(53.f*u);
        float z=.982f+std::min(depth,.186f)+bend*(fold+.23f*glm::smoothstep(.08f,.29f,u)
                     *(1.f-glm::smoothstep(.405f,.588f,depth)))+.046f*v+.034f*std::sin(3.8f*v)*u;
        float y=top+.018f+(1.f-bend)*fold-std::max(0.f,depth-.166f)*.87f;
        return V{x,y,z};
    };
    m.kind=kLinen;
    constexpr int across=24,down=30;
    auto pt=[&](float u,float v){
        auto p=sheet(u,v);
        V n=glm::cross(sheet(u,v+.002f)-sheet(u,v-.002f),sheet(u+.002f,v)-sheet(u-.002f,v));
        return geo::vertex(p,n,{u,v},runner);
    };
    for(int i=0;i<across;++i)for(int j=0;j<down;++j) {
        if((j>21 && i==5) || (i>12 && i<16 && j>16 && j<23 && j-i>3)
           || (i>18 && j>27) || (i<3 && j>22+i)) continue;
        float u=float(i)/across,v=float(j)/down,a=float(i+1)/across,b=float(j+1)/down;
        auto x=pt(u,v);
        geo::quadFacing(m,x,pt(u,b),pt(a,b),pt(a,v),x.normal);
    }
    geo::Rng rng(9652u);
    for(int i=4;i<19;++i) {
        if(i==5)continue;
        auto p=sheet((i+.5f)/across,1);
        line(m,p,p+V(.01f*rng.signedUnit(),-.031f-.042f*rng.next(),.013f*rng.signedUnit()),
             .0019f,kLinen,.86f,4);
    }
}
} // namespace washstand
