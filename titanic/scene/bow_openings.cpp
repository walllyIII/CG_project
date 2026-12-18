#include "scene/bow_openings.hpp"
#include "scene/geo.hpp"
#include "scene/hull.hpp"
#include "engine/log.hpp"
#include <array>
#include <cmath>
#include <vector>

namespace bow_openings {
using namespace hull::shape;
using glm::vec2;
using glm::vec3;

bool isPort(float s, int row) {
    float cell = std::round((s-kPortholeRowStart[row])/kPortholePitch);
    if(cell<0 || s>kPortholeRowEnd[row]) return false;
    float fx=geo::fractf(cell*.1031f), fy=geo::fractf((row*19.0f+3.0f)*.1031f);
    float d=fx*(fy+33.33f)+fy*(fx+33.33f)+fx*(fy+33.33f);
    return geo::fractf((fx+d+fy+d)*(fx+d)) >= .20f;
}
bool inBolster(float s, float drop) {
    vec2 uv((s-kHawseS)/.74f,(drop-kHawseDrop)/1.02f);
    return glm::dot(uv,uv)<1.f;
}

namespace {
// Polygonal approximation to an ellipse in station/drop or x/station coordinates.
struct Opening {
    vec2 center, axes;
    bool deck;
    bool sideHawse;
    bool cradle=false;
    bool stem=false;
};
const std::vector<Opening>& cuts() {
    static const std::vector<Opening> values=[] {
        std::vector<Opening> holes={
            {{kHawseS,kHawseDrop},{.47f,.71f},false,true},
            {{1.72f,7.20f},{.45f,.6f},true,false},
            {{-1.72f,7.20f},{.45f,.6f},true,false},
            {{0,kCradleS},{kCradleHalfX,kCradleHalfS},true,false,true}
        };
        for(int r=0;r<kPortholeRows;++r) {
            for(int i=0;;++i) {
                float s=kPortholeRowStart[r]+i*kPortholePitch;
                if(s>=33.65f) break;
                if(isPort(s,r)) holes.push_back({{s,kPortholeRowDrop[r]},{.234f,.234f},false,false});
            }
        }
        return holes;
    }();
    return values;
}

vec2 local(vec3 p,bool deck) {
    const float s=p.z-kZ0;
    return deck ? vec2(p.x,s) : vec2(s,fcTop(s)-p.y);
}
Vertex lerpVert(const Vertex& a, const Vertex& b, float t) {
    return geo::vertex(glm::mix(a.position,b.position,t),glm::mix(a.normal,b.normal,t),
                       glm::mix(a.uv,b.uv,t),lerpf(a.wear,b.wear,t));
}
using Polygon = std::vector<Vertex>;
constexpr int kFacets=32;
// Partition against consecutive half-planes. Keep each outside strip and
// discard only the final inside polygon. No fragment discards or depth hacks.
void cut(Polygon poly,const Opening& hole,std::vector<Polygon>& result) {
    const float limit=std::cos(geo::kTwoPi/(2.f*kFacets));
    for(int i=0;i<kFacets && poly.size()>=3;++i) {
        float a=geo::kTwoPi*(i+.5f)/kFacets;
        vec2 axis={std::cos(a),std::sin(a)};
        vec2 normal=axis/hole.axes;
        // Support function of a rounded rectangle (unit circle swept over
        // a smaller rectangle). The well follows the profile of the head.
        float bound=hole.cradle ? .78f*std::abs(axis.x)+.78f*std::abs(axis.y)+.22f*limit : limit;
        auto dist=[&](const Vertex& v){
            auto p=hole.stem?vec2(v.position):local(v.position,hole.deck);
            return glm::dot(p-hole.center,normal)-bound;
        };
        Polygon in,out;
        Vertex prev=poly.back();
        float d0=dist(prev);
        for(auto& v:poly) {
            float d1=dist(v);
            if((d0>0)!=(d1>0)) {
                auto crossing=lerpVert(prev,v,d0/(d0-d1));
                in.push_back(crossing);out.push_back(crossing);
            }
            if(d1>0) out.push_back(v); else in.push_back(v);
            prev=v;d0=d1;
        }
        if(out.size()>=3) result.push_back(std::move(out));
        poly.swap(in);
    }
}

geo::Frame flange(const Opening& h, float hand) {
    if(h.deck) {
        geo::Frame f;
        f.o={h.center.x,deckYAt(h.center.y,h.center.x),kZ0+h.center.y};
        f.x={1,0,0}; f.y={0,0,1}; f.z={0,1,0};
        return f;
    }
    float s=h.center.x, y=fcTop(s)-h.center.y;
    auto sample=[&](float ss, float yy) {
        auto p=surfacePoint(ss,yy);
        float t=(yy-9.55f)/.26f;
        p.x=hand*(p.x+.10f*std::exp(-.5f*t*t)*(1.f-smoothstep(18.f,30.f,ss)));
        return p;
    };
    geo::Frame f;
    f.o=sample(s,y);
    f.x=glm::normalize(sample(s+.035f,y)-sample(s-.035f,y));
    f.y=glm::normalize(sample(s,y+.045f)-sample(s,y-.045f));
    f.z=glm::normalize(glm::cross(f.y,f.x))*hand;
    f.y=glm::normalize(f.y-f.x*glm::dot(f.x,f.y));
    return f;
}
struct Rim { float w,h,offset; };
// Vary both major and minor radii through the wall, from the buried backing
// plate to the chamfer to the shadowed tube. Winding works on either side.
void socket(MeshData& m,const Opening& hole,float hand) {
    const bool hawse=hole.deck || hole.sideHawse;
    const geo::Frame f=flange(hole,hand);
    std::vector<Rim> rings;
    if(hawse) {
        float r=hole.deck?.92f:1.f;
        rings={{.76f*r,1.02f*r,-.24f},{.76f*r,1.02f*r,.031f},
               {.71f*r,.97f*r,.064f},{.615f*r,.86f*r,.073f},
               {.59f*r,.82f*r,.128f},{.535f*r,.765f*r,.174f},
               {.455f*r,.657f*r,.196f},{.385f*r,.556f*r,.143f},
               {.357f*r,.535f*r,.023f},{.337f*r,.498f*r,-.23f},{.298f*r,.432f*r,-.71f}};
    } else {
        rings={{.324f,.324f,-.118f},{.319f,.319f,.031f},{.293f,.293f,.052f},
               {.261f,.261f,.056f},{.255f,.255f,.077f},{.222f,.222f,.084f},
               {.204f,.204f,.064f},{.195f,.195f,-.055f},{.191f,.191f,-.37f}};
    }
    m.kind=surface_kind::kShackle;
    auto point=[&](const Rim& r,float a) {
        return f.point({r.w*std::cos(a),r.h*std::sin(a),r.offset});
    };
    for(size_t j=1;j<rings.size();++j) {
        const Rim a=rings[j-1], b=rings[j];
        if (j+2>=rings.size()) m.kind = surface_kind::kVoid;
        int steps=hawse?48:24;
        for(int i=0;i<steps;++i) {
            float u=geo::kTwoPi*i/steps, v=geo::kTwoPi*(i+1)/steps;
            auto n=[&](float theta) {
                float x=std::cos(theta), y=std::sin(theta);
                float along=((a.w-b.w)*x*x+(a.h-b.h)*y*y);
                return glm::normalize(f.dir({x*(b.offset-a.offset),y*(b.offset-a.offset),along}));
            };
            auto vertex=[&](const Rim& r,float t) {
                return geo::vertex(point(r,t),n(t),{t,r.offset},.47f+.16f*std::sin(t*3.f));
            };
            geo::quadFacing(m,vertex(a,u),vertex(a,v),vertex(b,v),vertex(b,u),n((u+v)*.5f));
        }
    }
    auto end=rings.back();
    geo::Frame interior=f; interior.o=f.o+f.z*end.offset;
    std::vector<vec2> outline;
    for(int i=0;i<32;++i) {
        float a=geo::kTwoPi*i/32;
        outline.push_back({std::cos(a)*end.w*1.03f,std::sin(a)*end.h*1.03f});
    }
    m.kind=surface_kind::kVoid;
    geo::prism(m,interior,outline,.009f,0.f);
    // Recessed studs, occasionally lost, and a few surviving hinge lugs.
    m.kind=surface_kind::kSteel;
    int count=hawse?18:10;
    for(int i=0;i<count;++i) {
        if(geo::hash2(float(i)+hand,hole.center.x)<.11f) continue;
        float t=geo::kTwoPi*(i+.5f)/count;
        vec3 p=point(rings[2],t)-f.x*(std::cos(t)*(hawse?.044f:.011f))-f.y*(std::sin(t)*(hawse?.044f:.011f));
        float r=hawse?.035f:.015f;
        geo::cylinder(m,p-f.z*.009f,p+f.z*r,r,r*.91f,6,.62f);
    }
    if(!hawse) {
        geo::box(m,f,{.0f,.287f,.068f},{.11f,.041f,.04f},.52f);
        geo::cylinder(m,f.point({-.14f,.29f,.1f}),f.point({.14f,.29f,.1f}),.036f,.036f,8,.41f);
    }
}
// Reconstruction of the central cable eye and anchor pocket. Their
// dimensions are fitted to this hull, not survey measurements.
void stemEye(MeshData& m) {
    const vec3 front(0,0,-1), up(0,1,0);
    const vec3 o(0,kStemEyeY,kZ0+stemS(kStemEyeY)+.115f);
    // Thick oval casting narrows aft into the dark cable passage.
    const std::array<Rim,9> form={{{.37f,.615f,-.96f},{.36f,.525f,-.31f},{.345f,.446f,-.038f},
        {.346f,.408f,.056f},{.309f,.365f,.12f},{.263f,.316f,.142f},{.212f,.257f,.09f},
        {.195f,.238f,-.048f},{.17f,.179f,-1.15f}}};
    auto at=[&](const Rim& r,float a) {
        return o+vec3(r.w*std::cos(a),r.h*std::sin(a),-r.offset-.087f*r.h*std::sin(a)
            +.13f*std::abs(std::cos(a))*(1.f-glm::smoothstep(.0f,.13f,r.offset)));
    };
    for(int i=0;i<48;++i) {
        float u=geo::kTwoPi*i/48.f,v=geo::kTwoPi*(i+1)/48.f;
        for(int k=1;k<int(form.size());++k) {
            m.kind=k==8?surface_kind::kVoid:(k<=3?surface_kind::kSteel:surface_kind::kShackle);
            auto a=form[k-1],b=form[k];
            auto vert=[&](Rim r,float t) {
                vec3 normal=glm::normalize(glm::cross(at(b,t)-at(a,t),at(r,t+.01f)-at(r,t-.01f)));
                return geo::vertex(at(r,t),normal,{t,r.offset},.66f);
            };
            auto p=vert(a,u);
            geo::quadFacing(m,p,vert(a,v),vert(b,v),vert(b,u),p.normal);
        }
        m.kind=surface_kind::kVoid;
        geo::triFacing(m,geo::vertex(at(form.back(),u),front,{0,0},0),
            geo::vertex(at(form.back(),v),front,{1,0},0),geo::vertex(o+vec3(0,0,1.15f),front,{.5f,1},0),front);
        if(i%4==0) {
            m.kind=surface_kind::kSteel;
            vec3 p=at(form[4],u);
            geo::cylinder(m,p-front*.028f,p+front*.029f,.023f,.021f,6,.69f);
        }
        if(i>24 && geo::hash1(i*3.8f)>.29f) {
            vec3 p=at(form[2],u);
            m.kind=surface_kind::kRusticle;
            float h=.11f+.36f*geo::hash1(i+.31f);
            geo::tube(m,{p,p+front*.032f-up*h*.25f,p-up*h*.74f,p+vec3(.012f,-h,.015f)},
                      {.024f,.029f,.015f,.002f},5,.6f,false,true,true);
        }
    }
}

void cradle(MeshData& m) {
    constexpr int count=64;
    const vec3 up(0,1,0);
    const vec3 center(0,fcTop(kCradleS)-kCradleDepth,kZ0+kCradleS);
    auto edge=[&](float a,float spread,float dy) {
        // Positive and negative arcs are joined by straight lines on each side.
        float x=kCradleHalfX*std::copysign(.78f+.22f*std::abs(std::cos(a)),std::cos(a));
        float s=kCradleS+kCradleHalfS*std::copysign(.78f+.22f*std::abs(std::sin(a)),std::sin(a));
        x+=std::cos(a)*spread;
        s+=std::sin(a)*spread;
        return vec3(x,deckYAt(s,x)+dy,kZ0+s);
    };
    auto vert=[](vec3 p,vec3 n,float wear) {return geo::vertex(p,n,{p.x,p.z},wear);};
    for(int i=0;i<count;i++) {
        float a=geo::kTwoPi*(i+.5f)/count,b=geo::kTwoPi*(i+1.5f)/count;
        vec3 p=edge(a,-.037f,-kCradleDepth),q=edge(b,-.037f,-kCradleDepth);
        vec3 e=edge(a,-.037f,.052f), f=edge(b,-.037f,.052f);
        vec3 u=edge(a,.057f,.054f), v=edge(b,.057f,.054f);
        vec3 n=glm::normalize(glm::cross(q-p,up));
        m.kind=surface_kind::kShackle;
        geo::triFacing(m,vert(center,up,.66f),vert(p,up,.59f),vert(q,up,.6f),up);
        geo::quadFacing(m,vert(p,n,.69f),vert(q,n,.71f),vert(f,n,.64f),vert(e,n,.51f),n);
        geo::quadFacing(m,vert(e,up,.54f),vert(f,up,.49f),vert(v,up,.58f),vert(u,up,.50f),up);
        geo::quadFacing(m,vert(u,-n,.54f),vert(v,-n,.49f),vert(v-up*.11f,-n,.65f),vert(u-up*.11f,-n,.48f),-n);
        int pins=int(glm::length(u-v)/.258f);
        for(int h=0;h<pins;h++) {
            vec3 pt=glm::mix(.5f*(e+u),.5f*(f+v),(h+.5f)/pins);
            geo::cylinder(m,pt-up*.012f,pt+up*.022f,.021f,.02f,6,.67f);
        }
    }
    // Two heavy transverse keeper straps and four end saddles.
    m.kind=surface_kind::kSteel;
    for(float s:{6.80f,7.96f}) {
        vec3 o(0,deckYAt(s,0),kZ0+s);
        geo::Frame f;f.o=o;
        geo::box(m,f,{0,.033f,0},{.528f,.055f,.14f},.66f);
        for(float sign:{-1.f,1.f}) {
            vec3 p=o+vec3(sign*.407f,.053f,0);
            geo::cylinder(m,p,p+.094f*up,.049f,.041f,6,.51f);
            geo::box(m,f,{sign*.297f,.151f,0},{.042f,.117f,.083f},.56f);
        }
        geo::loft(m,{o+vec3(-.31f,.13f,0),o+vec3(-.26f,.416f,0),o+vec3(-.18f,.494f,0),
                     o+vec3(.18f,.494f,0),o+vec3(.26f,.416f,0),o+vec3(.31f,.13f,0)},
                     std::vector<vec2>(6,{.069f,.029f}),{0,0,1},8,.59f,true,true,4);
    }
}
} // namespace

bool trimStem(MeshData& m,const Vertex (&v)[4],bool reverse) {
    const Opening stem={{0,kStemEyeY},{.276f,.319f},false,false,false,true};
    vec3 lo(1.e6f),hi(-1.e6f);
    for(auto& a:v) {lo=glm::min(lo,a.position);hi=glm::max(hi,a.position);}
    if(lo.z>kZ0+1.62f || lo.y>kStemEyeY+.32f || hi.y<kStemEyeY-.32f ||
       lo.x>.276f || hi.x<-.276f) return false;
    std::vector<Polygon> fragments;
    if(reverse) {
        cut({v[3],v[2],v[1]},stem,fragments);
        cut({v[3],v[1],v[0]},stem,fragments);
    } else {
        cut({v[0],v[1],v[2]},stem,fragments);
        cut({v[0],v[2],v[3]},stem,fragments);
    }
    for(auto& p:fragments) for(size_t i=1;i+1<p.size();++i) {
        vec3 n=glm::cross(p[i].position-p[0].position,p[i+1].position-p[0].position);
        if(glm::dot(n,n)>1.e-16f) m.addTriangle(p[0],p[i],p[i+1]);
    }
    return true;
}

bool trimQuad(MeshData& m,const Vertex (&v)[4],bool deck,bool reverse) {
    if(!deck && trimStem(m,v,reverse)) return true;
    vec2 lo(1.e6f),hi(-1.e6f);
    for(auto& a:v) {
        auto q=local(a.position,deck);lo=glm::min(lo,q);hi=glm::max(hi,q);
    }
    std::vector<Polygon> fragments;
    bool changed=false;
    for(const auto& hole:cuts()) {
        if(hole.deck!=deck || glm::any(glm::lessThan(hi,hole.center-hole.axes)) ||
           glm::any(glm::greaterThan(lo,hole.center+hole.axes))) continue;
        if(!changed) {
            // Keep the diagonal of emitGrid on non-planar quads.
            if(reverse) fragments={{v[3],v[2],v[1]},{v[3],v[1],v[0]}};
            else fragments={{v[0],v[1],v[2]},{v[0],v[2],v[3]}};
            changed=true;
        }
        std::vector<Polygon> next;
        for(auto& poly:fragments) cut(std::move(poly),hole,next);
        fragments.swap(next);
    }
    for(auto& p:fragments) for(size_t i=1;i+1<p.size();++i) {
        auto cross=glm::cross(p[i].position-p[0].position,p[i+1].position-p[0].position);
        if(glm::dot(cross,cross)>1.e-16f) m.addTriangle(p[0],p[i],p[i+1]);
    }
    return changed;
}

MeshData build() {
    MeshData m;
    stemEye(m);
    cradle(m);
    for(auto& a:cuts()) {
        if(a.cradle) continue;
        socket(m,a,1.f);
        if(!a.deck) socket(m,a,-1.f);
    }
    logger::info("bow: two deck wells, two side hawse pipes, %zu recessed ports (%zu tris)",(cuts().size()-4)*2,m.triangles());
    return m;
}
}
