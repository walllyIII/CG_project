#include "scene/promenade.hpp"
#include "scene/case_layout.hpp"
#include "scene/geo.hpp"
#include "scene/oxide.hpp"
#include "scene/wreck_detail.hpp"
#include "scene/hull.hpp"
#include <cmath>
#include <algorithm>

namespace promenade {
namespace {
using glm::vec2;
using glm::vec3;
using namespace hull::shape;
const vec3 up(0,1,0);

float dent(float station, float side) {
    // Frame failures run across several adjacent bays. The two flanks
    // buckle in different places. Leave both ladders and B-64 untouched.
    auto pocket=[&](float center,float radius) {
        return 1.f-smoothstep(.12f,1.f,std::abs(station-center)/radius);
    };
    if (side>0) return .89f*pocket(83.35f,8.75f)+.58f*pocket(102.8f,6.9f)
                        +.94f*pocket(136.9f,9.4f);
    return .60f*pocket(72.5f,6.8f)+.92f*pocket(101.6f,9.5f)
            +.81f*pocket(129.3f,9.8f);
}

uint32_t seed(const Bay& b) {
    return uint32_t(std::lround(10.f*b.station)) + (b.upper?0u:2000u) + (b.out.x>0?4000u:0u);
}

void beam(MeshData& mesh,vec3 start,vec3 end,vec3 side,float width,float depth,float wear) {
    const auto f=geo::frameFromY((start+end)*.5f,end-start,side);
    geo::box(mesh,f,{},vec3(width,.5f*glm::distance(start,end),depth),wear);
}

void rusticle(MeshData& m, geo::Rng& rng, vec3 root, float length, float radius) {
    const float dz=rng.signedUnit()*.067f;
    const vec3 lean(rng.signedUnit()*.045f,0.f,dz);
    const float previous=m.kind;
    m.kind=surface_kind::kRusticle;
    const float age=rng.next();
    geo::tube(m,{root,root+lean*.55f-up*length*.19f,
                root+lean-up*length*.54f,root+lean*.68f-up*length},
              {radius,radius*rng.range(.70f,1.24f),radius*.55f,.0026f},length<.47f?4:5,age,false,false,true);
    m.kind=previous;
}

void cluster(MeshData& m,geo::Rng& rng,vec3 p,vec3 tangent,float length,int strands) {
    const float span=rng.range(.06f,.21f);
    for(int i=0;i<strands;++i) {
        const float t=rng.signedUnit();
        const float size=length*(1.f-.5f*std::abs(t))*rng.range(.27f,1.1f);
        rusticle(m,rng,p+t*span*tangent,size,rng.range(.009f,.032f)+.018f*size);
    }
}

// Thin slivers hanging from a torn header. The back fold and uneven
// end make the loss readable as thickness at a shallow grazing angle.
void tornSheet(MeshData& m,geo::Rng& rng,vec3 origin,vec3 along,vec3 out,float width,float length) {
    const int strips=8;
    vec3 prev{},tip{};
    const float warp=rng.signedUnit()*.072f;
    for(int i=0;i<=strips;++i) {
        const float u=float(i)/strips;
        vec3 a=origin+along*(width*u);
        const float run=(.20f+.8f*std::sin(u*geo::kTwoPi*.52f))*rng.range(.48f,1.14f);
        vec3 b=a-up*(length*run)+out*(warp*run+rng.range(-.074f,.035f));
        if(i>0) {
            auto face=[&](vec3 p,vec3 q,vec3 r,vec3 s,vec3 n) {
                vec3 normal=glm::normalize(glm::cross(q-p,r-p));
                if(glm::dot(n,normal)<0.f)normal=-normal;
                geo::quadFacing(m,geo::vertex(p,normal,{0,0},.6f),geo::vertex(q,normal,{1,0},.5f),
                               geo::vertex(r,normal,{1,1},.9f),geo::vertex(s,normal,{0,1},.84f),normal);
            };
            face(prev,a,b,tip,out);
            const vec3 fold=out*.021f;
            face(tip,b,b-fold,tip-fold,-up);
        }
        prev=a;tip=b;
    }
}
// A damaged frame sits ahead of the lining, at a different depth in
// each bay. The intervening gap matters when the vehicle travels along
// the wall. The shallow panels beside the working door are left clear.
void reveals(MeshData& m,const Bay& b,float depth) {
    if(depth<.2f)return;
    geo::Rng age(seed(b)+14263u);
    const vec3 along=glm::normalize(b.across);
    const vec3 out=b.out;
    auto at=[&](float u,float v,float recess){
        return b.foot+b.across*u+up*(b.height*v)-out*(depth*recess);
    };
    const int panel=int(age.next()*6.f);
    const float edge=age.range(.08f,.29f);
    const float loss=age.range(.08f,.33f);
    const float saved=m.kind;
    m.kind=surface_kind::kLining;
    // Part of a pressed sheet has buckled off the face of the inner
    // partition. Its return edge and its supporting rail catch light
    // at different azimuths. Leave some bays almost completely dark.
    if(panel!=2 && !(b.upper && panel==1)) {
        const float tail=age.range(.52f,.91f);
        const bool right=panel%2==0;
        const float crease=right?1.f-edge:edge;
        const float anchor=right?1.f:0.f;
        const float reach=panel==3?.32f:.48f;
        const vec3 a=at(anchor,0.f,.80f),b0=at(crease,0.f,reach);
        const vec3 b1=at(crease+(right?-loss:loss),tail,.24f);
        const vec3 c=at(anchor,1.f,.67f);
        const vec3 kink=glm::mix(c,b1,.57f)-up*(.13f*b.height)+out*.058f;
        wreck_detail::skin(m,a,b0,b1,kink,out,.69f);
        wreck_detail::skin(m,a,kink,glm::mix(kink,c,.28f)-up*.041f,c,out,.49f);
        m.kind=surface_kind::kRail;
        beam(m,b0,b1,along,.029f,.025f,.52f);
        if(!b.upper && (panel==3 || panel==0)) {
            // Broken diagonal angle iron, still fastened at the sill.
            const vec3 foot=at(1.f-anchor,0.f,.19f);
            const vec3 joint=glm::mix(b0,b1,age.range(.45f,.9f));
            beam(m,foot,joint,up,.036f,.025f,.61f);
            beam(m,foot+out*.038f,joint+out*.038f,up,.012f,.026f,.39f);
        }
    }
    if(!b.upper && panel!=1) {
        // A loose pipe drops from two surviving clips under the lintel.
        const float dip=age.range(.12f,.53f);
        const float d=age.range(.09f,.17f);
        m.kind=surface_kind::kRail;
        geo::tube(m,{at(.015f,1.f,d),at(.19f,.96f-.62f*dip,d+.02f),
                     at(.52f,.95f-dip,d+.044f),at(.83f,.96f-.72f*dip,d),
                     at(.99f,.91f-.46f*dip,d)},.017f,5,.49f,false);
    }
    m.kind=saved;
}

} // namespace

// These smaller features share the gallery's tightly culled mesh. Position
// them on the bent jamb before the global deck sag is applied by oxide.
void corrosion(MeshData* batch,const Bay& b) {
    if(!batch || std::abs(b.foot.z-manifest::centerZ)<5.6f)return;
    geo::Rng rng(seed(b)+18331u);
    const vec3 t=glm::normalize(b.across),n=b.out;
    const float w=glm::length(b.across);
    const float sign=n.x>0.f?1.f:-1.f;
    auto at=[&](float offset,float y,float d){
        return bend(b.foot+t*offset+up*y+n*d,sign);
    };
    const float scale=dent(b.station,sign);
    const bool damaged=scale>.38f;
    if(!damaged && rng.next()>.42f)return;
    const bool portEdge=rng.next()<.5f;
    const float x=portEdge?-.031f:w+.029f;
    const float h=rng.range(.02f,.54f)*b.height;
    oxide::seam(batch,rng,at(x,h,.036f),at(x+.015f,h+rng.range(.12f,.46f),.038f),n,.041f);
    const float sill=rng.range(.05f,.69f)*w;
    oxide::margin(batch,rng,at(sill,-.059f,.059f),at(sill+.29f,-.059f,.059f),n,.068f,.32f+.42f*scale);
    if(damaged) {
        const float x0=portEdge?0.f:w-.48f;
        oxide::margin(batch,rng,at(x0,b.height+.018f,.046f),at(x0+.48f,b.height+.02f,.046f),n,.083f,.68f,true);
    }
}

float recession(const Bay& b) {
    // The two reveals next to the breach end at a real panel. The
    // simulated recess behind a typical window would enter the room.
    if (!b.upper && b.out.x>0.f && std::abs(b.station+kZ0-manifest::centerZ)<manifest::halfLength+1.f)
        return .095f;
    geo::Rng rng(seed(b));
    return rng.range(.63f,1.02f)+.35f*dent(b.station,b.out.x);
}

void frame(MeshData& m, const Bay& b, float depth) {
    const vec3 t=glm::normalize(b.across),n=b.out;
    const float w=glm::length(b.across),h=b.height;
    auto at=[&](float along,float lift,float proud=0.f){return b.foot+t*along+up*lift+n*proud;};
    geo::Rng rng(seed(b)+517u);
    const float crush=dent(b.station,n.x);
    const float loss=clamp01(.05f+crush*.71f+.42f*rng.next());
    const float previous=m.kind;
    m.kind=surface_kind::kRail;
    // These jambs run along the wall tangent. Offsetting x on a side
    // elevation would collapse the upright into the depth of the window.
    beam(m,at(-.038f,-.02f,.013f),at(-.038f,h+.055f,.013f),t,.044f,.031f,.52f);
    beam(m,at(w+.036f,-.025f,.014f),at(w+.036f,h+.048f,.014f),t,.039f,.030f,.68f);
    beam(m,at(-.04f,h+.036f,.009f),at(w+.045f,h+.036f,.009f),up,.041f,.042f,.57f);
    beam(m,at(-.05f,-.036f,.024f),at(w+.066f,-.036f,.024f),up,.042f,.057f,.42f);

    reveals(m,b,depth);
    // A rib and a sloping rail lie behind the opening. Different recess
    // depths and shadow-casting geometry replace the flat black cards.
    const bool shallow=depth<.2f;
    const float foot=w*rng.range(.13f,.87f);
    const float inner=rng.range(.52f,.9f)*depth;
    if(!shallow && rng.next()>.28f)
        beam(m,at(foot,0,-inner),at(clampf(foot+loss*rng.signedUnit()*.5f,.04f,w-.04f),h,-inner),t,.063f,.058f,.28f);
    if(!shallow && rng.next()<.7f) {
        float high=rng.range(.32f,.92f)*h;
        beam(m,at(0,high,-.79f*depth),at(w,high*rng.range(.39f,1.05f),-.68f*depth),up,.032f,.046f,.40f);
    }
    if(b.upper) {
        const float mid=.5f*w;
        const float y=h*.55f;
        const vec3 centre=at(mid+.17f*loss*rng.signedUnit(),y-.24f*loss,-loss*.18f);
        const vec3 bottom=at(mid,-.025f,.009f),top=at(mid,h+.025f,.006f);
        const vec3 left=at(-.018f,y,.014f),right=at(w+.018f,y,.017f);
        if (loss<.54f) {
            geo::loft(m,{bottom,centre,top},std::vector<vec2>(3,{.041f,.025f}),t,6,.54f,true,true,4.f);
            geo::loft(m,{left,centre,right},std::vector<vec2>(3,{.031f,.025f}),up,6,.57f,true,true,4.f);
        } else {
            // Stubs remain bolted to the outer frame, never floating
            // in the opening after the middle portion has failed.
            if(rng.next()<.8f) {
                const float drop=rng.range(.16f,.81f);
                beam(m,top,at(mid+rng.signedUnit()*.32f,h-drop,-.19f),t,.041f,.028f,.83f);
            }
            if(rng.next()<.68f) {
                const float drop=loss*rng.range(.1f,.69f);
                beam(m,left,at(rng.range(.08f,.94f),y-drop,-.21f),up,.034f,.025f,.75f);
            }
            if(rng.next()<.6f)
                beam(m,right,at(w-rng.range(.09f,.68f),y-.31f*loss,-.17f),up,.045f,.027f,.61f);
        }
    }
    m.kind=surface_kind::kSteel;
    if(!shallow && loss>.53f && rng.next()<.59f) {
        const float width=rng.range(.51f,.99f)*w;
        const float length=rng.range(.25f,.81f)*loss;
        tornSheet(m,rng,at((w-width)*rng.next(),h+.03f,-.035f),t,n,width,length);
    }
    const float decay=rng.next();
    if(decay<.36f+crush*.52f) {
        const float length=rng.range(.17f,.60f);
        cluster(m,rng,at(w*rng.range(.12f,.88f),h+.028f,.035f),t,length,6);
    }
    if(rng.next()<.42f) {
        const float length=rng.range(.13f,.43f);
        cluster(m,rng,at(w*rng.range(.13f,.87f),-.055f,.061f),t,length,5);
    }
    // Build the deposit in the local frame of the sill.
    // The first and last sections sink into the lip, as do both edges.
    if(!shallow && rng.next()<.78f) {
        m.kind=surface_kind::kDrift;
        const float span=rng.range(.28f,.96f)*w;
        const float start=(w-span)*rng.next();
        const auto high=rng.range(.032f,.114f);
        for(int i=0;i<=8;++i) {
            const float u=float(i)/8.f;
            const float crest=std::sin(u*3.14159265f)*high*rng.range(.66f,1.2f);
            const float center=rng.range(-.15f,-.095f);
            auto begin=uint32_t(m.vertices.size());
            for(int j=0;j<=4;++j) {
                const float v=(j-2)*.5f;
                const float mound=1.f-v*v;
                auto pt=at(start+u*span,crest*mound-.008f,center+v*.17f);
                auto norm=glm::normalize(up+n*(2.f*v*crest/.17f)+t*rng.signedUnit()*.12f);
                auto vert=geo::vertex(pt,norm,{u,v},.19f);
                vert.kind=m.kind;
                m.vertices.push_back(vert);
            }
            if(i)for(uint32_t j=begin;j<begin+4;++j) {
                if(n.x>0)m.indices.insert(m.indices.end(),{j-5,j,j+1,j-5,j+1,j-4});
                else m.indices.insert(m.indices.end(),{j-5,j+1,j,j-5,j-4,j+1});
            }
        }
    }
    m.kind=previous;
}

// All attached geometry, including the sheared glass rails, moves in
// one continuous field. Hold both the upper coaming and the hull fixed.
vec3 bend(vec3 p, float side) {
    const float s=p.z-kZ0;
    const float amount=dent(s,side);
    if(amount<=0.f) return p;
    float top=smoothstep(14.0f,18.3f,p.y)*(1.f-smoothstep(19.7f,21.f,p.y));
    if(side>0.f)top*=smoothstep(5.f,7.2f,std::abs(p.z-manifest::centerZ));
    // A broad sag punctuated by local plate folds. The displacement
    // stays inside the existing collision shell plus the diver radius.
    const float fold=std::sin((s-63.7f)*1.46f+.51f*p.y);
    const float weight=amount*top;
    p.y-=weight*(.95f+.11f*fold);
    p.x-=weight*side*(.23f+.09f*std::sin(s*.93f+.66f*p.y));
    p.z+=weight*(.055f*(p.y-17.f)-.034f*fold);
    return p;
}

void damage(MeshData& m, std::size_t first, float side) {
    const float previous=m.kind;
    const auto point=[&](float s,float y,float offset) {
        const float radius=y<kBDeckY?superHalf(s)-.15f:aDeckHalf(s);
        return vec3(side*(radius+offset),y,kZ0+s);
    };
    // Short, slack sections of fallen conduit attached at both ends.
    // Start on the belt course and drape along the outside of the piers.
    geo::Rng rng(side>0?176u:532u);
    for(float start : {65.4f,77.7f,87.2f,99.8f,124.9f,134.6f}) {
        const float s=start+(side>0.f?0.f:1.36f);
        const float span=rng.range(3.3f,6.8f),sag=rng.range(.45f,1.83f);
        const float top=rng.next()<.61f?kPromenadeDeckY:kBDeckY;
        for(int strand=0;strand<2;++strand) {
            std::vector<vec3> path;
            const float down=sag+strand*rng.range(.15f,.4f);
            const float spread=rng.range(.05f,.18f);
            for(int i=0;i<=12;++i) {
                const float u=float(i)/12.f,bend=4.f*u*(1.f-u);
                vec3 p=point(s+u*span,top-.052f,.072f+spread*bend);
                path.push_back(p-up*(down*bend));
            }
            m.kind=surface_kind::kShackle;
            geo::tube(m,path,strand?.015f:.024f,6,.56f);
            cluster(m,rng,path[4+strand*3],vec3(0,0,1),.32f,3);
        }
    }
    for(float s=62.5f;s<147.f;s+=rng.range(.29f,1.68f)) {
        if(side>0.f && std::abs(s+kZ0-manifest::centerZ)<4.6f)continue;
        const float top=rng.next()<.56f?kPromenadeDeckY:kBDeckY;
        const float scale=.45f+dent(s,side);
        cluster(m,rng,point(s,top-.133f,.101f),vec3(0,0,1),rng.range(.35f,1.29f)*scale,5);
    }
    m.kind=previous;
    for(std::size_t i=first;i<m.vertices.size();++i) {
        auto& v=m.vertices[i];
        if(v.kind==surface_kind::kSteel) v.kind=surface_kind::kPromenade;
        const vec3 p=v.position;
        if(p.y<13.5f || p.y>=21.f || dent(p.z-kZ0,side)<=0.f)continue;
        // Transport normals with the inverse transpose of the local
        // deformation gradient, including the recess walls and cables.
        const float e=.012f;
        const auto diff=[&](vec3 axis){return (bend(p+axis*e,side)-bend(p-axis*e,side))/(2.f*e);};
        glm::mat3 jac(diff({1,0,0}),diff({0,1,0}),diff({0,0,1}));
        v.normal=glm::normalize(glm::transpose(glm::inverse(jac))*v.normal);
        v.position=bend(p,side);
    }
}
} // namespace promenade
