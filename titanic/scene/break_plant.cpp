#include "scene/break_plant.hpp"
#include "scene/geo.hpp"
#include "engine/noise.hpp"
#include "scene/interior_boiler.hpp"

namespace break_plant {
namespace {
using V = glm::vec3;
using Path = std::vector<V>;
using namespace surface_kind;
const V up(0,1,0), aft(0,0,1);

void strut(MeshData& mesh, V a, V b, float w, float h, float wear) {
    const auto f = geo::frameFromY(.5f*(a+b),b-a,aft);
    geo::box(mesh,f,V(0),{w*.5f,glm::distance(a,b)*.5f,h*.5f},wear);
}

// Rusticles grow down irrespective of the tilt of the parent structure.
// A few large roots carry many short, branched threads.
void fringe(MeshData& mesh, V root, float length, geo::Rng& rng) {
    const float saved=mesh.kind;
    mesh.kind=kRusticle;
    const float r=.018f+.045f*length;
    const int count=length>.35f ? 5 : 3;
    for (int j=0;j<count;++j) {
        const float f=j==0 ? 1.f : rng.range(.25f,.75f);
        const float radius=r*std::sqrt(f);
        const float dz=rng.signedUnit()*.52f;
        V p=root+V(rng.signedUnit(),0,dz)*r;
        const V tip=p-up*(f*length)+V(rng.signedUnit()*.06f,0,.013f);
        const float leanZ=.02f*rng.signedUnit();
        V lean(.028f*rng.signedUnit(),0,leanZ);
        geo::tube(mesh,{p,glm::mix(p,tip,.30f)+lean,glm::mix(p,tip,.72f)-.4f*lean,tip},
                  {radius,radius*.81f,radius*.56f,.004f},5,rng.range(.25f,.95f),false,true,true);
    }
    mesh.kind=saved;
}

// A kinked length of fireman's walkway with the seaward edge displaced
// past the fireboxes. Keep the uprights, treads and two rail heights on
// the same distorted centreline so that the joints remain connected.
V walkwayPoint(float t, float side, float height) {
    const float hinge=std::max(0.f,t-.68f);
    const float down=std::max(0.f,t-.35f);
    const float fall=1.93f*t+3.3f*down+7.6f*hinge;
    const float twist=.06f-.47f*t+1.25f*hinge;
    const float lean=std::min(.81f, .11f*t+2.07f*hinge);
    return V(-11.95f+9.29f*t+height*lean,
             10.92f-fall+side*twist+height*(1.f-lean*.65f),
             143.13f+4.4f*t-.72f*t*t+side+height*.23f*t);
}

void walkway(MeshData& mesh, geo::Rng& rng) {
    const auto point=walkwayPoint;
    for (float s:{-.55f,.55f}) {
        mesh.kind=kAnchor;
        for(int i=0;i<24;++i) {
            V a=point(i/24.f,s,0),b=point((i+1)/24.f,s,0);
            strut(mesh,a,b,.078f,.22f,.39f);
            strut(mesh,a-.107f*up,b-.107f*up,.159f,.032f,.55f);
            if(s>0 && rng.next()<.68f) fringe(mesh,a,rng.range(.10f,.65f),rng);
        }
        mesh.kind=kRail;
        for (int i=0;i<9;++i) {
            const float t=i/8.f;
            const V foot=point(t,s,0);
            geo::tube(mesh,{foot,point(t,s,.54f),point(t,s,1.05f)},.038f,7,.55f);
            geo::tube(mesh,{foot,point(t,s,.19f)},.074f,7,.43f);
        }
        for (float h:{.54f,1.05f}) {
            Path path;
            for (int i=0;i<=32;++i) {
                const float t=i/32.f;
                const float sag=.084f*std::abs(std::sin(t*8*kPi));
                V p=point(t,s,h-sag);
                if (i==20 && s>0) {
                    geo::tube(mesh,path,.034f,7,.56f);
                    path.clear();
                    p.z+=.13f;
                }
                path.push_back(p);
            }
            geo::tube(mesh,path,.034f,7,.56f);
        }
    }
    for (int i=0;i<65;++i) {
        if (i==17 || i==48 || i==49 || i==61) continue;
        mesh.kind=i%7==0?kShackle:kSteel;
        const float t=i/64.f;
        strut(mesh,point(t,-.58f,.08f),point(t,.58f,.08f),.12f,.052f,rng.range(.24f,.66f));
    }
}

void flange(MeshData& mesh,V p,V axis,float radius,bool open) {
    geo::Frame f;
    f.o=p; f.z=glm::normalize(axis);
    f.x=glm::normalize(glm::cross(f.z,std::abs(f.z.y)>.9f?aft:up));
    f.y=glm::cross(f.z,f.x);
    mesh.kind=kAnchor;
    geo::cylinder(mesh,p-.09f*f.z,p+.025f*f.z,radius*1.54f,radius*1.54f,20,.64f);
    geo::ring(mesh,f,radius*1.48f,radius*1.48f,.042f,20,5,.74f);
    if(open) {
        mesh.kind=kVoid;
        geo::cylinder(mesh,p+.025f*f.z,p+.028f*f.z,radius*.88f,radius*.88f,20,0.f);
    }
    mesh.kind=kShackle;
    for(int j=0;j<10;++j) {
        if (open && (j==2 || j==6 || j==7)) continue;
        float a=geo::kTwoPi*j/10.f;
        V c=p+radius*1.23f*(f.x*std::sin(a)+f.y*std::cos(a));
        geo::cylinder(mesh,c-f.z*.107f,c+f.z*.078f,.034f,.030f,6,.5f);
    }
}

// Twin steam lines descended from above the starboard drums. The torn
// foreground coupling exposes a bore, with several bolts missing.
const Path steamPath={{12.6f,10.4f,142.1f},{9.45f,10.1f,144.12f},{8.63f,9.93f,144.29f},
                     {8.20f,9.63f,144.49f},{7.86f,9.08f,144.72f},{7.56f,8.72f,144.84f},
                     {7.09f,8.57f,144.88f},{5.17f,8.18f,145.23f},{4.32f,7.96f,145.38f},
                     {3.88f,7.76f,145.54f},{3.52f,7.41f,145.82f},{3.19f,6.91f,146.07f},
                     {2.98f,6.53f,146.45f},{2.77f,6.33f,146.96f}};

// Split-spoke wheel still attached to the first steam-line tee.
void handwheel(MeshData& mesh,V root,geo::Rng& rng) {
    V axis=glm::normalize(V(.43f,.39f,1.f));
    geo::Frame f;
    f.z=axis;
    f.x=glm::normalize(glm::cross(up,axis));
    f.y=glm::cross(axis,f.x);
    f.o=root+axis*.77f;
    mesh.kind=kAnchor;
    geo::cylinder(mesh,root,root+.32f*axis,.216f,.14f,12,.5f);
    geo::cylinder(mesh,root+.31f*axis,root+.41f*axis,.183f,.184f,12,.32f);
    mesh.kind=kBronze;
    geo::cylinder(mesh,root+.40f*axis,f.o+.086f*axis,.061f,.056f,10,.56f);
    mesh.kind=kShackle;
    geo::cylinder(mesh,f.o-.075f*axis,f.o+.071f*axis,.125f,.105f,9,.51f);
    mesh.kind=kRail;
    geo::ring(mesh,f,.452f,.417f,.048f,36,7,.64f);
    for(int i=0;i<6;++i) {
        float a=geo::kTwoPi*i/6.f+.17f;
        float r=i==4?.22f:.442f;
        V point=f.point({r*std::cos(a),r*.95f*std::sin(a),0});
        geo::tube(mesh,{f.o-.05f*axis,f.point({.25f*std::cos(a+.11f),
                  .23f*std::sin(a+.11f),-.04f}),point},.037f,7,.52f);
        if(i>2) fringe(mesh,point,rng.range(.08f,.29f),rng);
    }
}

void steamMain(MeshData& mesh,geo::Rng& rng) {
    const auto& line=steamPath;
    for (int j=0;j<2;++j) {
        Path pipe=line;
        if(j) {
            pipe.resize(10);
            for(auto& v:pipe) v+=V(0,.52f,-.24f);
            pipe.back()+=V(.08f,.19f,.15f);
        }
        mesh.kind=j ? kRail : kSteel;
        const float r=j?.113f:.218f;
        geo::tube(mesh,pipe,r,14,j?.63f:.38f);
        for(size_t k : {2u,6u,8u})
            flange(mesh,pipe[k],pipe[k-1]-pipe[k+1],r,false);
        flange(mesh,pipe.back(),pipe.back()-pipe[pipe.size()-2],r,true);
        for (size_t i=2;i<pipe.size();++i) {
            const V p=glm::mix(pipe[i-1],pipe[i],rng.next());
            fringe(mesh,p-r*.85f*up+.32f*r*aft,rng.range(.12f,.68f),rng);
        }
    }
    handwheel(mesh,line[7],rng);
    // Tensioned runs hang clear of the furnace mouths.
    for (int i=0;i<4;++i) {
        mesh.kind=i==1?kRail:kShackle;
        const V a=V(-4.96f,9.62f,144.34f)+up*(.09f*i);
        const V b=line[7]+up*(.08f*i);
        const float sag=rng.range(.62f,1.34f);
        Path cable;
        for(int j=0;j<=24;++j) {
            float t=j/24.f;
            cable.push_back(glm::mix(a,b,t)+4.f*t*(1.f-t)*V(0,-sag,1.21f+.08f*i));
        }
        geo::tube(mesh,cable,.021f+i*.004f,6,.48f);
    }
}

// Cradle timbers and riveted webbing fill the space under the raised
// furnaces. Rust falls from the faceplate, not from arbitrary air points.
void cradle(MeshData& mesh, const Boiler& boiler,geo::Rng& rng) {
    const V axis=boiler.axis(), right=glm::cross(up,axis);
    for(float t : {-.6f,-3.95f}) {
        V start=boiler.face+t*axis-2.62f*up;
        mesh.kind=kAnchor;
        strut(mesh,start-2.27f*right,start+2.27f*right,.44f,.55f,.37f);
        for(float side : {-1.f,1.f}) {
            V high=start+right*side*1.63f,low=high-3.45f*up;
            strut(mesh,high+.82f*up,low,.39f,.27f,.5f);
            strut(mesh,high,low-right*side*2.7f,.18f,.18f,.6f);
            strut(mesh,high+.23f*axis,low+.23f*axis,.12f,.41f,.63f);
        }
    }
    mesh.kind=kShackle;
    const V lip=boiler.face+.06f*axis;
    for (int j=0;j<38;++j) {
        float phi=rng.range(-.22f,kPi+.22f);
        V p=lip+2.22f*(right*std::cos(phi)+up*std::sin(phi));
        fringe(mesh,p,rng.range(.06f,.32f)*(j%7==0?2.2f:1.f),rng);
    }
    for(int i=0;i<3;++i) {
        float roll=glm::radians(boiler.roll);
        V r=right*std::cos(roll)+up*std::sin(roll);
        V top=-right*std::sin(roll)+up*std::cos(roll);
        V c=boiler.face+.135f*axis+top*.30f+r*(1.25f*(i-1));
        for(int j=0;j<9;++j) {
            float phi=rng.range(kPi,geo::kTwoPi);
            fringe(mesh,c+.545f*std::cos(phi)*r+.602f*std::sin(phi)*top,
                   rng.range(.08f,.39f),rng);
        }
    }
}


// The destroyed firing floor is partly buried. Form scalloped banks against
// the surviving cradles, with the actual seabed as the datum at both edges.
void apron(MeshData& mesh,geo::Rng& rng) {
    mesh.kind=kDrift;
    auto bank=[](float x,float z) {
        return V(x,siltTop(x,z,noise::seabedHeight(x,z)-.23f),z);
    };
    const int nx=92, nz=40;
    std::vector<Vertex> row((nx+1)*(nz+1));
    for(int j=0;j<=nz;++j) for(int i=0;i<=nx;++i) {
        const float x=-12.5f+25.f*i/nx,z=138.22f+12.14f*j/nz;
        const V p=bank(x,z);
        const V n=glm::normalize(glm::cross(bank(x,z+.09f)-bank(x,z-.09f),
                                            bank(x+.09f,z)-bank(x-.09f,z)));
        row[j*(nx+1)+i]=geo::vertex(p,n,{x,z},rng.range(.37f,.68f));
    }
    for(int j=0;j<nz;++j) for(int i=0;i<nx;++i) {
        const int a=j*(nx+1)+i,b=a+nx+1;
        mesh.addQuad(row[a],row[b],row[b+1],row[a+1]);
    }
    for (int i=0;i<116;++i) {
        const float x=rng.range(-11.5f,11.5f),z=rng.range(144.7f,148.85f);
        const V p=bank(x,z);
        const float scale=rng.range(.055f,.31f);
        if(i%5==0) {
            mesh.kind=i%2?kAnchor:kSteel;
            const float dz=rng.range(-1.21f,1.27f),dy=rng.range(-.53f,.6f);
            V d(rng.range(.6f,1.9f),dy,dz);
            const float h=rng.range(.042f,.16f);
            strut(mesh,p-.5f*d,p+.6f*d,rng.range(.09f,.46f),h,.56f);
        } else {
            mesh.kind=i%4==0 ? kAnchor : kDrift;
            const auto seed=rng.nextU32();
            geo::blob(mesh,p-.05f*up,scale*V(1.24f,.49f,.83f),.67f,seed,4,7,rng.range(.66f,.94f));
        }
    }
    // Unsupported rolled plate at the right-hand foundation.
    for (int i=0;i<4;++i) {
        float x=i==0?-8.75f:4.39f+i*1.77f;
        float z=i==0?145.68f:144.13f+1.35f*std::sin(i*1.3f);
        Path lip;
        std::vector<glm::vec2> half;
        for(int j=0;j<=9;++j) {
            float t=j/9.f;
            lip.emplace_back(x-1.9f*t,1.02f+(2.8f+.37f*i)*t-.65f*t*t,
                             z+1.68f*t+.37f*std::sin(5.7f*t));
            half.emplace_back(1.42f-.56f*t+.12f*rng.signedUnit(),.051f);
        }
        mesh.kind=kSteel;
        geo::loft(mesh,lip,half,{1,0,0},8,.64f,true,true,8.f);
    }
}


// The lower sill is no longer level. A buckled girder splits at the same
// station as the sunken decks. Its torn webs carry rows of snapped studs
// and a pair of much thinner cable runs, which sag free between brackets.
void hangingStructure(MeshData& mesh,geo::Rng& rng) {
    for (int side:{-1,1}) {
        const bool port=side<0;
        const int sections=port?21:30;
        auto chord=[&](float t) {
            const float kink=std::max(t-(port?.59f:.71f),0.f);
            float x=port ? -12.61f+9.47f*t : 12.42f-14.30f*t;
            float y=port ? 12.98f-.31f*t-6.84f*kink : 13.96f-2.45f*t-4.58f*kink;
            float z=port ? 143.62f+3.65f*t : 144.12f+3.33f*t-1.61f*t*t;
            return V(x,y+.13f*std::sin(t*6.71f),z+.21f*std::sin(t*8.54f));
        };
        mesh.kind=kAnchor;
        Path web;
        for(int i=0;i<=sections;++i) web.push_back(chord(i/float(sections)));
        geo::loft(mesh,web,std::vector<glm::vec2>(web.size(),{.063f,.25f}),aft,6,.53f,true,true,8.f);
        for(float sign:{-1.f,1.f}) {
            Path edge=web;
            for(auto& p:edge) p+=up*(sign*.23f);
            geo::loft(mesh,edge,std::vector<glm::vec2>(edge.size(),{.178f,.039f}),aft,6,.39f,true,true,8.f);
        }
        for(int i=1;i<=sections;++i) {
            V p=web[i];
            mesh.kind=kShackle;
            geo::cylinder(mesh,p+.05f*aft,p+.13f*aft,.053f,.04f,6,.33f);
            if (i%4==1) {
                V b=p-.061f*aft;
                strut(mesh,b,b+V(-.23f*side,1.6f+rng.next(),-1.56f),.17f,.13f,.47f);
            }
            if(rng.next()<.68f) fringe(mesh,p-.21f*up+.12f*aft,rng.range(.15f,.78f),rng);
        }
        for (int i=0;i<2;++i) {
            mesh.kind=i?kRail:kShackle;
            const float sag=rng.range(.88f,1.63f);
            Path cable;
            for (int j=0;j<=20;++j) {
                float u=j/20.f;
                cable.push_back(glm::mix(web[1],web[sections-3],u)+
                                V(0,-sag,.94f+.21f*i)*4.f*u*(1.f-u));
            }
            geo::tube(mesh,cable,i?.032f:.048f,6,.49f);
        }
        // One short twisted return, still folded against the web.
        const V end=web.back();
        mesh.kind=kAnchor;
        const float dir=port ? 1.f : -1.f;
        geo::loft(mesh,{end,end+V(.18f*dir,-.21f,.15f),end+V(.07f*dir,-.34f,.32f),
                  end+V(-.49f*dir,-.51f,.36f)},
                  {{.16f,.046f},{.132f,.057f},{.079f,.051f},{.096f,.035f}},
                  {1,0,0},6,.47f,true,true,6.f);
    }
    // The darker recesses behind the torn folds still carry the frames
    // from which the deck fell. Leave the central bank clear for inspection.
    for(float side:{-1.f,1.f}) {
        for (int j=0;j<5;++j) {
            V foot(side*(9.14f+.73f*j),1.22f,140.2f+.45f*j);
            V head=foot+V(side*rng.range(-1.16f,.32f),9.11f,.85f);
            mesh.kind=j%2?kSteel:kAnchor;
            strut(mesh,foot,head,.29f,.184f,.57f);
            strut(mesh,foot+aft*.13f,head+aft*.13f,.065f,.335f,.40f);
            if (j<3) strut(mesh,foot+2.f*up,head+V(side*1.41f,-2.71f,.67f),.11f,.17f,.6f);
        }
        mesh.kind=kRail;
        Path duct;
        for (int i=0;i<12;++i) {
            float t=i/11.f;
            duct.emplace_back(side*(8.41f+2.99f*t+1.13f*std::sin(4.1f*t)),8.9f-6.52f*t,
                              142.62f+1.08f*std::sin(t*4.f));
        }
        geo::tube(mesh,duct,.219f,9,.49f);
        flange(mesh,duct[5],duct[4]-duct[6],.218f,false);
    }
}

} // namespace

// The closed equipment group is separate from the four enterable rooms.
// Positive values are inside. Use a conservative bound on approach
// so a long sphere-tracing step cannot skip a protruding pipe or door.
Contact contact(V p) {
    if (p.z<132.f || p.z>161.f || std::abs(p.x)>21.f || p.y>19.f) {
        // Bound the step to the *outside* of the machinery (frontmost
        // coupling at z=147.4). Overestimate the extent by a metre.
        return {-std::max({136.f-p.z,p.z-149.f,std::abs(p.x)-14.f,p.y-12.f}),aft};
    }
    Contact best{-1e8f,aft};
    auto keep=[&](float d,V n) {
        if (d>best.inside) best={d,n};
    };
    auto rod=[&](V a,V b,float r) {
        V delta=p-a, ab=b-a;
        V off=delta-ab*glm::clamp(glm::dot(delta,ab)/glm::dot(ab,ab),0.f,1.f);
        float len=glm::length(off);
        keep(r-len,len>.0001f ? off/len : aft);
    };
    for(const Boiler& boiler:boilers) {
        V axis=boiler.axis(), rel=p-boiler.face;
        float z=glm::dot(rel,axis);
        V lateral=rel-z*axis;
        float radius=glm::length(lateral);
        const float lip=.33f-z, flank=2.44f-radius;
        const float back=z+6.1f;
        if(back<std::min(lip,flank)) keep(back,-axis);
        else if(lip<=flank) keep(lip,axis);
        else keep(flank,radius>.0001f ? lateral/radius : up);
        // A small capsule covers the open door projecting out from the front.
        V right=glm::cross(up,axis);
        float phi=glm::radians(boiler.roll);
        float x=1.25f*(int(boiler.seed%3u)-1)-.49f;
        V hinge=boiler.face+right*(std::cos(phi)*x-.3f*std::sin(phi))+
                up*(std::sin(phi)*x+.3f*std::cos(phi));
        rod(hinge+axis*.34f,hinge+axis*.80f,.39f);
    }
    // Shared centreline keeps the safety margin with the rail as it folds.
    V last=walkwayPoint(0.f,0.f,.45f);
    for(int i=1;i<=8;++i) {
        const V next=walkwayPoint(i/8.f,0.f,.45f);
        rod(last,next,.84f);
        last=next;
    }
    for(size_t i=1;i<steamPath.size();++i)
        rod(steamPath[i-1],steamPath[i],.33f);
    rod(steamPath[7],steamPath[7]+glm::normalize(V(.43f,.39f,1.f))*.77f,.47f);
    rod({4.5f,10.2f,141.f},{5.4f,9.f,146.2f},.17f);
    rod({5.4f,9.f,146.2f},{6.7f,8.1f,146.4f},.17f);
    return best;
}

float siltTop(float x,float z,float bed) {
    if (std::abs(x)>=12.5f || z<138.4f || z>149.4f) return bed;
    const float roll=geo::fbm2(.43f*x+16.41f,.87f*z,3);
    const float far=geo::smooth01(138.4f,141.2f,z);
    const float edge=1.f-geo::smooth01(144.7f,147.9f+1.45f*roll,z);
    const float side=1.f-geo::smooth01(9.6f,12.5f,std::abs(x));
    const float saddle=std::exp(-.21f*(x-3.83f)*(x-3.83f));
    const float peak=2.05f+.46f*saddle+.56f*std::sin(x*.91f+.12f*z)+.87f*roll;
    return glm::mix(bed,peak,far*edge*side);
}

void append(MeshData& mesh,MeshData* details) {
    MeshData equipment;
    MeshData& target=details ? equipment : mesh;
    geo::Rng rng(18121912u);
    for (const auto& boiler:boilers) {
        interior_boiler::appendExposedBoiler(target,boiler.face,boiler.yaw,boiler.roll,boiler.seed);
        cradle(target,boiler,rng);
    }
    walkway(target,rng);
    steamMain(target,rng);
    apron(target,rng);
    hangingStructure(target,rng);
    if (!details) return;

    // Keep every bolt on the rims and the silhouette at all distances.
    // Split off the fine oxide threads. Remap each indexed vertex just
    // once at startup, preserving the parent triangles and normals.
    const auto& vertices=equipment.vertices;
    std::vector<uint32_t> remap(vertices.size(),UINT32_MAX);
    for (uint32_t i:equipment.indices) {
        const Vertex& v=vertices[i];
        auto& out=v.kind==kRusticle ? *details : mesh;
        if (remap[i]==UINT32_MAX) {
            remap[i]=uint32_t(out.vertices.size());
            out.vertices.push_back(v);
        }
        out.indices.push_back(remap[i]);
    }
}
} // namespace break_plant
