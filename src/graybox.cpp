#include "combat.h"
#include "gameplay.h"
#include "shoal.h"
#include <GLFW/glfw3.h>
#include <cmath>
#include <algorithm>
#include "current.h"
#include "effects.h"
#include <initializer_list>
#include <map>
#include <vector>

namespace {
constexpr double pi=3.141592653589793;
struct Point { double x,y,z; };
Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
Point operator*(Point a,double k){return {a.x*k,a.y*k,a.z*k};}
Point cross(Point a,Point b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Point unit(Point a){return a*(1/std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z));}
// Index solid faces once in world space, including the torn gunport edges.
struct Triangle { Point a,b,c,normal; };
std::map<std::pair<int,int>,std::vector<Triangle>> solids;
bool indexing=false;
double dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
void indexFace(std::initializer_list<Point> pts){
    GLdouble m[16]; glGetDoublev(GL_MODELVIEW_MATRIX,m);
    auto world=[&](Point p){return Point{
        m[0]*p.x+m[4]*p.y+m[8]*p.z+m[12],m[1]*p.x+m[5]*p.y+m[9]*p.z+m[13],
        m[2]*p.x+m[6]*p.y+m[10]*p.z+m[14]};};
    Point a=world(*pts.begin()), b=world(pts.begin()[1]);
    for(auto it=pts.begin()+2;it!=pts.end();++it){
        Point c=world(*it), n=cross(b-a,c-a);
        if(dot(n,n)>1e-14){
            Triangle tri{a,b,c,unit(n)};
            for(int x=int(std::floor(std::min({a.x,b.x,c.x})));x<=std::floor(std::max({a.x,b.x,c.x}));++x)
                for(int z=int(std::floor(std::min({a.z,b.z,c.z})));z<=std::floor(std::max({a.z,b.z,c.z}));++z)
                    solids[{x,z}].push_back(tri);
        }
        b=c;
    }
}
Point closestPoint(Point p,const Triangle& t){
    Point projected=p-t.normal*dot(p-t.a,t.normal);
    Point vertices[]={t.a,t.b,t.c,t.a}, nearest=t.a;
    bool inside=true;
    for(int i=0;i<3;++i){
        Point start=vertices[i], edge=vertices[i+1]-start;
        if(dot(cross(edge,projected-start),t.normal)<0) inside=false;
        Point q=start+edge*std::clamp(dot(projected-start,edge)/dot(edge,edge),0.,1.);
        if(dot(q-p,q-p)<dot(nearest-p,nearest-p)) nearest=q;
    }
    return inside?projected:nearest;
}
void face(std::initializer_list<Point> pts){
    if(indexing){indexFace(pts);return;}
    const Point* p=pts.begin();
    Point n=unit(cross(p[1]-p[0],p[2]-p[0]));
    glBegin(GL_POLYGON); glNormal3d(n.x,n.y,n.z);
    for(Point v:pts) glVertex3d(v.x,v.y,v.z);
    glEnd();
}
void spar(Point a,Point b,double ra,double rb,bool cap=true,int sides=12){
    Point axis=unit(b-a);
    Point u=unit(cross(axis,std::abs(axis.y)<.9?Point{0,1,0}:Point{1,0,0}));
    Point v=cross(axis,u);
    for(int i=0;i<sides;++i){
        double s=i*2*pi/sides,t=(i+1)*2*pi/sides;
        Point e=u*std::cos(s)+v*std::sin(s), f=u*std::cos(t)+v*std::sin(t);
        face({a+e*ra,a+f*ra,b+f*rb,b+e*rb});
        if(cap && rb>0) face({b,b+e*rb,b+f*rb});
    }
}
// Coordinates on the three strakes immediately forward of the gun opening.
// A positive depth lifts a fragment out of the hull toward the hand torch.
Point gunPlank(double x,double y,double depth){
    double h=(y-.12)/3.43;
    return {x,y,(2.45-.133*(x-2.))*(.24+.76*h)+.045+depth};
}
void scarFace(Point a,Point b,Point c,Point d){
    face({a,b,c});face({a,c,d});
}
void wornGunport(){
    // Separate strips trace the longitudinal split. The surviving narrow
    // tongue projects beyond the dull, recessed fracture beside it.
    for(int row=5;row<=7;++row){
        double y=.12+3.43*row*.1;
        constexpr int bands=12, spans=13;
        for(int band=0;band<bands;++band){
            auto shape=[&](int line,int segment){
                double v=line/double(bands),u=segment/double(spans);
                double end=1.88;
                if(row==7){
                    end=2.03+.088*std::sin(line*2.37);
                    if(line==8) end=1.17;
                    if(line==7 || line==9) end=1.60;
                    if(line==6) end=2.38;
                }else if(row==6){
                    // The missing wedge intersects the old fastening.
                    end=1.84+.44*std::exp(-std::pow((v-.55)/.17,2));
                }else end=1.89+.035*std::cos(line*.71);
                double x=end+(4.995-end)*u;
                double lift=row==6?.25*std::exp(-2.4*(x-1.84))*(.65+.35*v):0.;
                double roll=row==5?.045*std::sin(pi*v):0.;
                double tip=row==7?.085*std::max(0.,2.-x):0.;
                double edge=(v==0 || v==1)?-.018:0.;
                return gunPlank(x,y+.323*v+.012*std::sin(2.6*x+row),lift+roll+edge+tip);
            };
            for(int j=0;j<spans;++j){
                Point a=shape(band,j),b=shape(band,j+1),c=shape(band+1,j+1),d=shape(band+1,j);
                double tone=.96+.047*std::sin(band*1.7);
                glTexCoord2f(.62f,0);glColor3d(.20*tone,.147*tone,.095*tone);
                scarFace(a,b,c,d);
                Point back{0,0,-.104};
                glColor3f(.165f,.139f,.104f);
                if(j==0) scarFace(a,d,d+back,a+back);
                if(band==0) scarFace(a,b,b+back,a+back);
                if(band==bands-1) scarFace(d,c,c+back,d+back);
            }
        }
    }
    // The last few centimetres of the splinter are burnished along the ridge.
    glTexCoord2f(.39f,0);glColor3f(.29f,.23f,.157f);
    Point tip=gunPlank(1.17,2.739,.073);
    face({tip,gunPlank(1.46,2.756,.061),gunPlank(1.43,2.736,.074)});
    // Flattened hoop nail remains in the rib behind the broken notch.
    glTexCoord2f(.58f,0);glColor3f(.13f,.10f,.066f);
    spar(gunPlank(2.02,1.25,-.25),gunPlank(2.14,3.1,-.25),.14,.105,true,7);
    Point shank=gunPlank(2.11,2.37,-.20);
    glTexCoord2f(.58f,.87f);glColor3f(.19f,.129f,.077f);
    spar(shank,shank+Point{.023,-.014,.25},.019,.025);
    spar(shank+Point{.023,-.014,.24},shank+Point{.026,-.014,.258},.047,.043,true,7);
    // Dark silt remains under the worn lip. A short, uneven fan of sand
    // spills down the outside and merges into the existing seabed bank.
    glTexCoord2f(.89f,0);glColor3f(.079f,.070f,.052f);
    for(int j=0;j<10;++j){
        double x=2.36+.102*j;
        Point a=gunPlank(x,1.845+.013*std::sin(1.8*j),.012);
        Point b=gunPlank(x+.11,1.849+.012*std::sin(1.8*(j+1)),.016);
        face({a,b,b+Point{0,.018,.003},a+Point{0,.009,.003}});
    }
    for(int j=0;j<15;++j){
        double x=2.84+.022*j+.029*std::sin(2.8*j);
        Point foot=gunPlank(x,2.164+.014*std::sin(j*2.3),.03);
        glTexCoord2f(.91f,0);glColor3f(.16f,.17f,.12f);
        spar(foot,foot+Point{.002,-.007,.019},.013+.008*(j%3),.006,false,7);
    }
}
void hull(){
    glTexCoord2f(.55f,0);glColor3f(.27f,.13f,.061f);
    const double stations[]={-8,-6,-3,0,2,5,8,9};
    const double beam[]={1.5,2.2,2.45,2.5,2.45,2.05,.9,.08};
    const double rim[]={4.4,4.0,3.6,3.55,3.55,3.8,4.25,4.75};
    for(int i=0;i<7;++i){
        for(int side:{-1,1}){
            auto at=[&](int j,double h){
                double keelX=stations[j];
                if(j>=5) keelX-=(stations[j]-5)*.85;
                if(j==0) keelX+=1.15;
                return Point{keelX+(stations[j]-keelX)*h,.12+(rim[j]-.12)*h,side*beam[j]*(.24+.76*h)};
            };
            // Overlapping strakes have visible upper edges and a staggered,
            // splintered end on either side of the gun opening.
            for(int row=0;row<10;++row){
                if(side>0 && i==4 && row>=5 && row<=7) continue;
                double low=row*.10, high=low+.097;
                bool torn=side>0 && i==3 && row>=5;
                double tone=.91+.13*std::sin(i*4.1+row*1.9);
                glTexCoord2f(.62f,0);glColor3d(.224*tone,.147*tone,.087*tone);
                auto board=[&](double u,double h){
                    Point a=at(i,h), b=at(i+1,h);
                    Point p=a+(b-a)*u;
                    p.y+=.023*std::sin(p.x*1.15+row*1.72);
                    p.z+=side*(.04+.031*std::sin(row*2.3)+.027*std::sin(p.x*1.36+row));
                    return p;
                };
                auto section=[&](double lowerStart,double lowerEnd,double upperStart,double upperEnd){
                    Point a=board(lowerStart,low),b=board(lowerEnd,low);
                    Point c=board(upperEnd,high),d=board(upperStart,high);
                    Point inset{0,0,-side*.12};
                    face({a,b,c,d});face({d,c,c+inset,d+inset});
                    face({a,d,d+inset,a+inset});face({b,b+inset,c+inset,c});
                };
                if(torn){
                    double stub=.06+.055*(1+std::sin(row*2.7));
                    section(0,stub+.055,0,stub*.4);
                    if(row<5 || row>7) section(.91-.045*std::cos(row*3.),1,.97,1);
                }else{
                    // Unequal end checks and eroded corners interrupt straight seams.
                    double chip=.007+.023*(.5+.5*std::sin(i*2.4+row*1.37));
                    section(chip,.998,.002,1.-chip);
                }
            }
            if(i!=3 || side<0){
                glColor3f(.19f,.09f,.038f);
                spar(at(i,.98),at(i+1,.98),.085,.085);
            }

        }
    }
    face({{-6.85,.12,-.36},{-6.85,.12,.36},{-8,4.4,1.5},{-8,4.4,-1.5}});
    wornGunport();
    // Raised stern rail and exposed frames preserve a legible wreck silhouette.
    for(int j=0;j<3;++j){
        double x=-7.8+j*.88, top=4.38-j*.16;
        spar({x,top-.1,1.51+j*.25},{x,top+.52,1.51+j*.25},.075,.065);
    }
    spar({-7.8,4.9,1.51},{-5.95,4.58,2.03},.075,.065);
    for(int j:{1,2,4,5}){
        glColor3f(.17f,.088f,.044f);
        spar({stations[j],1.4,-beam[j]*.5},{stations[j],rim[j]+.12,-beam[j]},.13,.105);
    }
    glColor3f(.18f,.129f,.077f);
    spar({-2.8,1,0},{-4.4,8.25,.25},.32,.20);
    spar({-4.3,7.6,.2},{-5.15,8.75,.22},.14,.018);
    spar({-7.3,6.75,.32},{-.8,5.95,.30},.14,.10);
    spar({-6.9,6.7,.32},{-7.6,4.1,1.25},.045,.045);
    spar({-.85,5.95,.3},{1.2,3.1,-1.6},.05,.05);
}
// A turned barrel carries most of its age at the joints. Mark the joint
// distance per vertex in gun-local Z so both sides of each hoop can oxidize.
void barrelProfile(double z0,double z1,double r0,double r1,double jointDistance0,double jointDistance1){
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=64;++i){
        double a=i*2*pi/64, x=std::cos(a),y=std::sin(a);
        Point n=unit({x,y,(r0-r1)/(z1-z0)});
        glNormal3d(n.x,n.y,n.z);
        glTexCoord4d(.48,.90,1.,jointDistance0);glVertex3d(x*r0,y*r0,z0);
        glTexCoord4d(.48,.90,1.,jointDistance1);glVertex3d(x*r1,y*r1,z1);
    }
    glEnd();
}
void carriageSand(){
    // In gun coordinates the two trucks behind the trunnions sit downhill.
    // A continuous toe of sand climbs their rims but leaves the front axle legible.
    glTexCoord2f(.94f,0);glColor3f(.34f,.295f,.22f);
    auto bed=[](int ring,int step){
        double a=step*2*pi/32,t=ring/10.;
        double scallop=1.+.075*std::sin(3*a)+.035*std::cos(5*a);
        double x=.04+.99*t*scallop*std::cos(a),z=-.52+.91*t*scallop*std::sin(a);
        double h=.34*(1.-t*t*t)*(1.-t*t)+.015*(1.-t)*std::sin(12*x+3*z);
        return Point{x,-.799+h,z};
    };
    for(int i=0;i<32;++i){
        face({bed(0,i),bed(1,i),bed(1,i+1)});
        for(int r=1;r<10;++r)scarFace(bed(r,i),bed(r+1,i),bed(r+1,i+1),bed(r,i+1));
    }
}
void cannon(){
    // All dimensions are ship-local. The muzzle ends inside the broken side.
    glPushMatrix();
    glTranslated(1.12,2.53,.12);
    glRotated(-18,0,1,0);
    glTexCoord2f(.60f,0);glColor3f(.20f,.09f,.04f);
    for(double x:{-.31,.31}){
        // Two stepped oak cheeks carry the trunnions; the wood darkens at
        // the bedding surface and around the iron axle pins.
        Point cheek[]={{x,-.46,-.92},{x,-.46,.57},{x,-.29,.52},
                       {x,-.24,.20},{x,-.09,.08},{x,-.09,-.45},{x,-.25,-.62},{x,-.29,-.90}};
        Point thickness{x>0?.125:-.125,0,0};
        glTexCoord2f(.64f,0);glColor3f(.15f,.097f,.062f);
        for(int j=1;j<7;++j){
            face({cheek[0]+thickness,cheek[j]+thickness,cheek[j+1]+thickness});
            face({cheek[0],cheek[j+1],cheek[j]});
        }
        for(int j=0;j<8;++j)scarFace(cheek[j],cheek[(j+1)%8],cheek[(j+1)%8]+thickness,cheek[j]+thickness);
        for(double z:{-.59,.38}){
            double side=x>0?1:-1;
            glTexCoord2f(.64f,0);glColor3f(.16f,.111f,.069f);
            spar({x,-.57,z},{x+side*.20,-.57,z},.22,.213,true,24);
            glTexCoord2f(.77f,.63f);glColor3f(.129f,.094f,.058f);
            spar({x+side*.198,-.57,z},{x+side*.217,-.57,z},.075,.063,true,12);
        }
    }
    carriageSand();
    glColor3f(.14f,.16f,.166f);
    // The two faces of a band share the seam mask with adjacent barrel spans.
    struct Section {double z,r,seam;};
    const Section profile[]={{-1.70,.09,1},{-1.60,.14,1},{-1.27,.38,.02},
        {-1.24,.43,0},{-1.10,.43,0},{-1.08,.39,0},{-.96,.39,0},
        {-.945,.408,0},{-.90,.408,0},{-.885,.385,0},{-.63,.374,0},
        {-.614,.40,0},{-.54,.40,0},{-.527,.365,0},{.45,.32,0},
        {.464,.341,0},{.522,.341,0},{.536,.318,0},{1.06,.288,0},
        {1.084,.328,0},{1.285,.338,.20},{1.315,.34,.23}};
    for(unsigned j=1;j<sizeof(profile)/sizeof(profile[0]);++j){
        const auto a=profile[j-1],b=profile[j];
        double middle=(a.z+b.z)*.5,r=(a.r+b.r)*.5;
        double gap=(b.z-a.z)*.5;
        barrelProfile(a.z,middle,a.r,r,a.seam,std::min(gap,.25));
        barrelProfile(middle,b.z,r,b.r,std::min(gap,.25),b.seam);
    }
    glTexCoord4f(.62f,.88f,1.f,.17f);
    spar({0,0,-1.69},{0,0,-1.71},.09,.083,true,24);
    spar({-.54,-.08,-.28},{.54,-.08,-.28},.101,.101,true,24);
    // Model the annular lip and recessed bore so the opening reads at close range.
    for(int i=0;i<64;++i){
        auto rim=[](int j,double radius,double z){
            return Point{radius*std::cos(j*pi/32),radius*std::sin(j*pi/32),z};
        };
        glTexCoord2f(.84f,.77f);glColor3f(.021f,.023f,.024f);
        face({rim(i,.333,1.327),rim(i+1,.333,1.327),rim(i+1,.21,1.327),rim(i,.21,1.327)});
        // Only a short arc at the outer bevel has been rubbed clean.
        double wear=(i>=2 && i<=6)?std::sin((i-1)*pi/6):0.;
        glTexCoord2d(.62-.37*wear,.72+.07*wear);
        glColor3d(.024+.42*wear,.027+.54*wear,.029+.63*wear);
        face({rim(i,.34,1.315),rim(i+1,.34,1.315),rim(i+1,.333,1.327),rim(i,.333,1.327)});
        glTexCoord2f(.88f,.74f);glColor3f(.009f,.011f,.012f);
        face({rim(i,.21,1.327),rim(i+1,.21,1.327),rim(i+1,.21,.88),rim(i,.21,.88)});
        face({{0,0,.88},rim(i,.21,.88),rim(i+1,.21,.88)});
    }
    glPopMatrix();
    glTexCoord2f(.58f,0);glColor3f(.18f,.085f,.037f);
    for(int j=0;j<20;++j){
        double x=-3.48+.34*j;
        double wear=.055+.087*(1.+std::sin(j*2.73));
        glColor3d(.16+.026*std::sin(j),.108+.015*std::sin(j),.066);
        face({{x,1.74,-1.82},{x,1.74,1.47-wear},{x+.328,1.74,1.47-.28*wear},{x+.328,1.74,-1.82}});
    }
}
void anchor(){
    glPushMatrix();glTranslated(-2.9,-.78,5.6);glRotated(-22,0,1,0);
    glRotated(20,1,0,0);
    glTexCoord2f(.56f,.62f);glColor3f(.24f,.26f,.26f);
    spar({0,0,0},{0,.15,-2.05},.14,.11);
    spar({-.65,.12,-1.52},{.65,.12,-1.52},.09,.09);
    for(int s:{-1,1}){
        spar({0,0,0},{s*.68,.04,.15},.15,.13);
        spar({s*.68,.04,.15},{s*1.02,.2,-.33},.13,.08);
        face({{s*.69,.18,-.22},{s*1.12,.16,-.14},{s*1.02,.24,-.76}});
    }
    for(int i=0;i<12;++i){
        auto ring=[](int j){double t=j*pi/6;return Point{.22*std::cos(t),.15,-2.23+.22*std::sin(t)};};
        spar(ring(i),ring(i+1),.045,.045);
    }
    glPopMatrix();
}
double bed(double x,double z){
    // A long drift piles against the buried lower strakes. Smaller swells
    // and asymmetric ripple crests share one height field with the props.
    double axis=z+9.0-.32*x;
    double bank=1.58*std::exp(-axis*axis/4.6-x*x/58.);
    double crest=std::sin(6.1*z+2.8*x+.90*std::sin(.7*x)+.58*std::sin(.63*z));
    double pocket=.70*std::exp(-std::pow((x-3.01)/1.12,2)-std::pow((z+7.83)/1.34,2));
    return -.13+bank+pocket+.12*std::sin(.33*x+.25*z)+.055*std::cos(.53*x-.39*z)
        +(.028+.012*std::sin(x*.69))*crest+.012*crest*crest;
}
// Rectangular timbers keep a closed end grain and cast solid torch shadows.
void timber(Point c,double w,double h,double d){
    Point a{c.x-w/2,c.y-h/2,c.z-d/2}, b{a.x+w,a.y,a.z};
    Point e{0,h,0}, f{0,0,d};
    face({a,b,b+e,a+e});face({a+f,a+e+f,b+e+f,b+f});
    face({a+e,b+e,b+e+f,a+e+f});face({a,a+f,b+f,b});
    face({a,a+e,a+e+f,a+f});face({b,b+f,b+e+f,b+e});
}
void ellipsoid(Point c,Point radii){
    auto vertex=[&](int i,int j){
        double u=i*pi/10,v=-pi/2+j*pi/10;
        return Point{c.x+radii.x*std::cos(u)*std::cos(v),c.y+radii.y*std::sin(v),c.z+radii.z*std::sin(u)*std::cos(v)};
    };
    for(int j=0;j<10;++j) for(int i=0;i<20;++i){
        if(j>0) face({vertex(i,j),vertex(i+1,j),vertex(i+1,j+1)});
        if(j<9) face({vertex(i,j),vertex(i+1,j+1),vertex(i,j+1)});
    }
}
void hoops(Point center,double rx,double ry,double tube){
    for(int i=0;i<18;++i){
        auto edge=[&](int j){double t=j*2*pi/18;return center+Point{rx*std::cos(t),ry*std::sin(t),0};};
        spar(edge(i),edge(i+1),tube,tube,false,6);
    }
}
void gunRoom(double time){
    // The roll of the hull makes negative local Z the low side.
    glTexCoord2f(.53f,0);glColor3f(.18f,.089f,.041f);
    timber({2.12,2.66,-1.77},.23,1.86,.25);
    glTexCoord2f(.58f,.83f);glColor3f(.22f,.19f,.14f);
    hoops({2.12,2.52,-1.57},.135,.16,.037);
    glTexCoord2f(.83f,0);glColor3f(.59f,.54f,.40f);
    for(int i=0;i<15;++i){
        double t=i*2.4;
        Point base{2.12+.16*std::cos(t),2.52+.18*std::sin(t),-1.63};
        spar(base,base+Point{.01,.012,.046},.038,.021,false,7);
    }
    // Three twisted hemp strands pass through the ring and slacken onto the deck.
    Point knots[]={{2.18,2.35,-1.72},{2.12,2.55,-1.58},{2.05,2.43,-1.43},
                   {2.04,1.95,-1.19},{1.91,1.80,-.87},{2.18,1.80,-.49},{2.43,1.80,-.61}};
    // The ring stays fixed; deck friction dampens the slack hemp and the
    // frayed end lifts a moment after the exposed ribbon.
    double pull=currentSurge(1.8,-10.1,time-.64);
    knots[3].x+=.065*pull;
    knots[5].x+=.08*pull;
    knots[6].x+=.14*pull;
    knots[6].y+=.085*(1.+pull);
    glTexCoord2f(.81f,0);
    for(int strand=0;strand<3;++strand){
        glColor3d(.33+.047*strand,.21+.034*strand,.106+.021*strand);
        Point prev=knots[0];
        for(int j=0;j<6;++j) for(int k=1;k<=10;++k){
            double t=k/10.,phase=(10*j+k)*.68+strand*2*pi/3;
            Point next=knots[j]+(knots[j+1]-knots[j])*t+Point{.029*std::cos(phase),.014*std::sin(phase),.026*std::sin(phase)};
            spar(prev,next,.023,.022,false,6);prev=next;
        }
        for(int k=0;k<3;++k){
            double t=strand*.65+k*.41;
            spar(prev,prev+Point{.13+.07*std::cos(t),.025*std::sin(4*t)+.032*pull,.12*std::sin(2*t)+.035*std::sin(time*1.2+t)},.010,.002,true,5);
        }
    }
    glTexCoord2f(.56f,0);glColor3f(.23f,.11f,.049f);
    glPushMatrix();glTranslated(2.72,1.98,-1.66);glRotated(71,0,0,1);
    for(double x:{-.14,.14}) timber({x,0,0},.065,.26,.64);
    for(double z:{-.25,.25}) timber({0,-.095,z},.33,.07,.075);
    glPopMatrix();
    glTexCoord2f(.52f,.89f);glColor3f(.20f,.21f,.20f);
    for(Point p: {Point{2.15,1.89,-1.59},Point{2.46,1.89,-1.64},Point{2.78,1.89,-1.39},Point{2.99,1.89,-1.64}})
        ellipsoid(p,{.15,.15,.15});
    // A sheared lid exposes only the near corner of the crushed box.
    glPushMatrix();glTranslated(-.59,1.75,-.39);
    glTexCoord2f(.59f,0);glColor3f(.30f,.16f,.07f);
    for(double x:{-.43,.43})timber({x,.21,0},.065,.42,.80);
    timber({0,.20,-.37},.86,.40,.065);timber({0,.12,.37},.86,.24,.06);
    timber({0,.22,0},.82,.05,.72);
    for(int i=0;i<4;++i){
        double length=i<2?.80:(i==2?.49:.28);
        timber({-.32+i*.215,.435,-.40+length*.5},.208,.072,length);
    }
    for(int i=0;i<4;++i){
        double x=.16+i*.041;
        face({{x,.468,-.115},{x+.04,.468,-.114},{x+.025,.463,.046+.035*std::sin(i)}});
    }
    glColor3f(.15f,.074f,.032f);
    glPushMatrix();glTranslated(-.25,.61,-.08);glRotated(-15,0,0,1);glRotated(32,0,1,0);
    timber({0,0,0},2.26,.23,.27);glPopMatrix();
    // Tin cup with an open mouth, a rolled lip and a loop handle.
    glTexCoord2f(.29f,.76f);glColor3f(.67f,.67f,.60f);
    spar({.23,.245,.17},{.23,.48,.17},.064,.087,false,24);
    glPushMatrix();glTranslated(.23,.48,.17);glRotated(90,1,0,0);hoops({0,0,0},.087,.087,.009);glPopMatrix();
    hoops({.326,.384,.17},.042,.059,.010);
    glTexCoord2f(.32f,0);glColor3f(.80f,.81f,.71f);
    for(int i=0;i<6;++i){
        double x=.03+.048*i,z=.28+.037*std::sin(2.8*i);
        face({{x,.253,z},{x+.074,.26,z+.026},{x+.026,.284,z-.052}});
    }
    glPopMatrix();
    glTexCoord2f(.18f,.79f);glColor3f(.85f,.84f,.76f);
    for(int i=0;i<5;++i){
        double x=-.098-.34*(i%2),z=.21+i*.095;
        glPushMatrix();glTranslated(x,1.757,z);glRotated(12+i*9,0,1,0);glRotated(26+i*8,1,0,0);
        spar({0,-.007,0},{0,.006,0},.057,.057,false,24);
        spar({0,.006,0},{0,.010,0},.057,.051,true,24);
        spar({0,.010,0},{0,.012,0},.024,.021,true,8);glPopMatrix();
    }
    // Torn canvas snagged on projecting wood at the left edge of the opening.
    glTexCoord2f(.86f,0);glColor3f(.19f,.17f,.105f);
    // The soaked strip stays caught on a splinter. Its free end crosses
    // the light path just in front of the gun, including in the depth pass.
    auto strip=[&](int j,double side){
        double t=j/15.,wave=currentSurge(.4,-8.1,time-.88*t);
        return Point{.03+1.03*t+side*.018,2.94-.36*t+.27*t*wave+side*(.078-.053*t),
                     2.15-.41*t+.22*t*wave+.044*t*std::sin(1.7*time-4.*t)+side*.027};
    };
    for(int i=0;i<15;++i){
        double tornEdge=(i==9 || i==12)?.23:1.;
        face({strip(i,-1),strip(i+1,-1),strip(i+1,tornEdge),strip(i,1)});
    }
    for(int i=-2;i<=2;++i){
        Point root=strip(15,i*.42);
        face({root,root+Point{0,.013,0},root+Point{.11+.025*i,.025*std::sin(time+i),-.05}});
    }
    glTexCoord2f(.89f,0);glColor3f(.46f,.48f,.39f);
    for(int i=0;i<32;++i){
        double x=.018+.23*(.5+.5*std::sin(i*2.4)),y=2.81+.21*std::cos(i*3.88);
        Point foot{x,y,2.15+(y-2.8)*.47};
        spar(foot,foot+Point{.009,.012,.043},.025+.008*(i%3),.014,false,8);
    }
    // The line ends stay fixed as the belly of the torn hammock sways.
    glColor3f(.37f,.32f,.21f);
    for(int i=0;i<19;++i){
        auto cloth=[&](int j,double side){
            double t=j/19.,sag=std::sin(pi*t);
            return Point{-2.31+3.16*t,3.78-.67*sag+.115*side*side*sag,
                         -1.24+sag*(.36*side+.115*currentSurge(.4,-10.,time-1.35))};
        };
        if(i==0 || i==18) continue;
        face({cloth(i,-1),cloth(i+1,-1),cloth(i+1,0),cloth(i,0)});
        if(i%7!=3) face({cloth(i,0),cloth(i+1,0),cloth(i+1,1),cloth(i,1)});
    }
    glColor3f(.18f,.09f,.041f);timber({-.55,3.91,-1.26},3.72,.18,.18);
    for(double x:{-2.10,.65}) spar({x,3.90,-1.24},{x,3.63,-1.24},.021,.021);
    glPushMatrix();glTranslated(-.48,3.81,-1.09);glRotated(5.*currentSurge(.4,-10.,time-1.9),0,0,1);
    glTexCoord2f(.54f,.7f);glColor3f(.33f,.24f,.12f);
    hoops({0,-.095,0},.076,.105,.015);
    spar({0,-.22,0},{0,-.26,0},.074,.13);
    for(int j=0;j<4;++j){double t=j*pi/2;Point foot{.095*std::cos(t),-.51,.095*std::sin(t)};
        spar(foot,foot+Point{0,.26,0},.012,.012);}
    spar({0,-.56,0},{0,-.50,0},.085,.12);
    glTexCoord2f(.73f,0);glColor3f(.10f,.088f,.065f);
    spar({0,-.50,0},{0,-.39,0},.05,.024);
    glPopMatrix();
}
void pirateCrest(){
    // A carved escutcheon bolted beside the breach: crossed bones, a domed
    // cranium, inset dark sockets and individual teeth stand proud of the wood.
    glPushMatrix();glTranslated(-.93,2.8,2.23);glRotated(23,1,0,0);
    glTexCoord2f(.59f,0);glColor3f(.085f,.038f,.019f);
    ellipsoid({0,0,0},{.74,.69,.115});
    glTexCoord2f(.49f,.35f);glColor3f(.41f,.27f,.095f);
    for(int k=0;k<24;++k){
        auto rim=[](int i){return Point{.70*std::cos(i*pi/12),.65*std::sin(i*pi/12),.072};};
        spar(rim(k),rim(k+1),.025,.025);
    }
    glTexCoord2f(.76f,0);glColor3f(.69f,.57f,.37f);
    for(int sign:{-1,1}){
        Point a{-.45,-.30*sign,.13},b{.45,.30*sign,.13};
        spar(a,b,.057,.057);
        for(Point tip:{a,b}){ellipsoid(tip+Point{0,.045,0},{.07,.063,.05});ellipsoid(tip-Point{0,.045,0},{.07,.063,.05});}
    }
    ellipsoid({0,.13,.19},{.30,.285,.14});
    for(int i=-2;i<=2;++i) timber({i*.068,-.13,.245},.053,.099,.083);
    glColor3f(.024f,.018f,.012f);
    for(int sign:{-1,1}) ellipsoid({sign*.126,.13,.312},{.085,.082,.026});
    face({{0,.09,.337},{-.047,-.012,.308},{.047,-.012,.308}});
    glPopMatrix();
}
void wreckFittings(){
    pirateCrest();
    glTexCoord2f(.54f,0);glColor3f(.19f,.088f,.042f);
    // Broken stern gallery with framed window bays and a projecting cornice.
    for(int j=0;j<5;++j) timber({-7.7+j*.52,4.72,1.43},.12,1.26,.20);
    timber({-6.66,4.21,1.43},2.27,.16,.24);
    timber({-6.66,5.31,1.43},2.45,.19,.34);
    for(int k=0;k<3;++k){
        spar({-6.8+k*.28,4.25,1.25},{-4.4+k*.08,7.8,0},.025,.025);
    }
}
void tornPennant(double time){
    // Torn pennant folds through depth; the loose edge splits into streamers.
    glTexCoord2f(.85f,0);glColor3f(.16f,.04f,.035f);
    for(int i=0;i<11;++i){
        auto fold=[&](int j){return j/11.*(.30*currentSurge(-3,-11,time-.16*j)+.17*std::sin(1.55*time-.65*j));};
        double x=-4.36+i*.19,y=8.14-i*.055,z=fold(i);
        double zn=fold(i+1),drop=.70-.045*i;
        face({{x,y,z},{x+.19,y-.055,zn},{x+.19,y-.055-drop,zn},{x,y-drop,z}});
        if(i>=8) face({{x,y-drop,z},{x+.41,y-drop-.26,zn+.08},{x+.15,y-drop+.02,zn}});
    }
}
void barrel(double x,double z,double yaw,double scale){
    glPushMatrix();glTranslated(x,bed(x,z)+.46*scale,z);glRotated(yaw,0,1,0);
    glRotated(73,1,0,0);glScaled(scale,scale,scale);
    for(int j=0;j<14;++j){
        double tone=.68+.19*std::cos(j*5.2);
        glTexCoord2f(.53f,0);glColor3d(.24*tone,.173*tone,.102*tone);
        auto stave=[&](int end,double y,double r){
            double a=(j+.025+end*.95)*2*pi/14;
            double loss=(y>0 && j%5==1)?(.055+.052*end):0.;
            return Point{r*std::cos(a),y-loss,r*std::sin(a)};
        };
        for(int half:{-1,1})face({stave(0,0,.49),stave(1,0,.49),stave(1,half*.59,.39),stave(0,half*.59,.39)});
    }
    spar({0,-.57,0},{0,.57,0},.38,.38,true,14);
    glTexCoord2f(.52f,.87f);glColor3f(.24f,.22f,.17f);
    for(double y:{-.45,-.16,.19,.44}){
        double r=.505-.17*std::abs(y);
        spar({0,y-.033,0},{0,y+.033,0},r,r,false,14);
    }
    glPopMatrix();
}
void spill(){
    // The long spar arrests a barrel downslope of the breach.
    barrel(-.64,-5.61,75,1.02);barrel(-1.82,-6.75,-36,.84);
    glTexCoord2f(.62f,0);glColor3f(.22f,.115f,.046f);
    spar({-3.37,bed(-3.37,-5.60)-.09,-5.60},{.20,bed(.20,-4.64)+.28,-4.64},.23,.15);
    // Cargo crates of different sizes, with individual slats and inset seams.
    for(int i=0;i<2;++i){
        const double xs[]={2.18,-3.27},zs[]={-6.15,-6.78};
        double x=xs[i],z=zs[i];
        glPushMatrix();glTranslated(x,bed(x,z)+.31,z);glRotated(22+i*29,0,1,0);glRotated(i*4,0,0,1);
        glTexCoord2f(.59f,0);
        for(int j=0;j<5;++j){
            glColor3d(.195+j*.009,.137+j*.006,.081+j*.006);
            double lostCorner=(j==4?.13:.012)*(1.+.4*std::cos(i+j));
            timber({(j-2)*.22,-lostCorner*.5,0},.214,.75-lostCorner,.79);
        }
        glColor3f(.14f,.073f,.031f);
        for(double end:{-.41,.41}){
            timber({end,0,0},.11,.82,.84);
        }
        glPushMatrix();glRotated(29,0,0,1);timber({0,0,.409},1.10,.095,.08);glPopMatrix();
        glPopMatrix();
    }
    // Fallen boards occupy separate pockets of sand on either side of the chain.
    struct Offcut { double x,z,yaw,length; };
    constexpr Offcut offcuts[]={{-2.82,-4.78,14,1.02},{-1.49,-4.17,-24,.88},
        {-.48,-3.85,31,.62},{2.48,-5.03,52,.66},{2.82,-4.12,-8,.87}};
    for(const auto& board:offcuts){
        glPushMatrix();glTranslated(board.x,bed(board.x,board.z)+.025,board.z);
        glRotated(board.yaw,0,1,0);glTexCoord2f(.57f,0);glColor3d(.215,.092,.044);
        timber({0,0,0},board.length,.09,.15);glPopMatrix();
    }
    glTexCoord2f(.43f,.91f);glColor3f(.21f,.19f,.17f);
    for(int j=0;j<9;++j){
        double x=1.45+.52*std::sin(j*4.4),z=-4.67+.35*std::cos(j*2.5);
        ellipsoid({x,bed(x,z)-.085,z},{.17,.17,.17});
    }
}
// Each site has its own stone bed and rooted tufts, leaving open sand
// between the patches along the dive route.
Point patchCenter(int group){
    return {(group%2?-1.:1.)*(4.+1.4*std::sin(group*3.7)),0,8.-group*2.35};
}
double signedPower(double x,double exponent){
    return std::copysign(std::pow(std::abs(x),exponent),x);
}
void waterwornRock(Point center,double radius,double seed){
    auto position=[&](double angle,double latitude){
        double c=std::cos(latitude),u=c*std::cos(angle),v=std::sin(latitude),w=c*std::sin(angle);
        double shelf=.12*std::sin(4.*u+seed)*std::cos(3.*w-2.*v);
        double ledge=.08*std::tanh(8.*(v+.26*u-.17));
        double cleft=.105*std::exp(-std::pow((w+.33*u-.22)*8.,2))*std::max(0.,v);
        double hollow=.14*std::exp(-12.*((u-.52)*(u-.52)+(w-.50)*(w-.50)));
        double scale=1.+shelf+ledge-hollow-cleft;
        return center+Point{radius*(1.23*signedPower(u,.68)*scale+.13*v),
            radius*(.95+.21*std::sin(seed))*signedPower(v,.64)*scale,
            radius*(.86+.16*std::cos(seed))*signedPower(w,.71)*scale};
    };
    for(int j=0;j<13;++j){
        glBegin(GL_QUAD_STRIP);
        for(int i=0;i<=28;++i) for(int edge:{0,1}){
            double a=2*pi*i/28.,l=-pi/2+(j+edge)*pi/13.;
            double safe=std::clamp(l,-pi/2+.002,pi/2-.002);
            Point p=position(a,l);
            Point n=unit(cross(position(a,safe+.001)-position(a,safe-.001),
                               position(a+.001,safe)-position(a-.001,safe)));
            double burial=std::clamp((p.y-bed(p.x,p.z))/(.45*radius),0.,1.);
            glTexCoord4d(.8,0,2,burial);
            glColor3d(.173+.032*std::sin(seed),.184+.024*std::sin(seed),.159+.031*std::cos(seed));
            glNormal3d(n.x,n.y,n.z);glVertex3d(p.x,p.y,p.z);
        }
        glEnd();
    }
}
void seabedStones(){
    for(int group=5;group<9;++group){
        Point c=patchCenter(group);
        for(int j=0;j<10;++j){
            double seed=group*1.71+j*4.38;
            double x=c.x+1.13*std::cos(seed),z=c.z+.77*std::sin(j*2.34+group);
            if(x>1.6 && x<4.6 && z>-9.3 && z<-6.1) continue;
            double radius=j==0?.57:.13+.115*(1.+std::sin(seed*1.56));
            waterwornRock({x,bed(x,z)-.17*radius,z},radius,seed);
        }
    }
}
void grassBlade(Point root,double angle,double height,double width,double phase,double time){
    // Closed lens-shaped sections twist up the blade. The folded midrib,
    // thin edges and both faces participate in the torch depth pass.
    Point rings[12][6];
    for(int j=0;j<12;++j){
        double t=j/11.,flow=currentSurge(root.x,root.z,time-.72*t)+.16*std::sin(1.42*time+phase-3.*t);
        double a=angle+.85*t+.32*t*flow;
        double reach=height*(.07*t+(.56+.20*std::sin(phase))*t*t);
        Point axis=root+Point{reach*std::cos(angle)+height*t*t*(.20+.39*flow),
            height*(t-(.29+.12*std::cos(phase))*t*t*t),reach*std::sin(angle)+.04*t*t*std::cos(time*.53+phase)};
        double span=width*(.38+.64*std::sin(pi*std::pow(t,.77)))*(1.-.85*std::pow(t,4));
        double notch=(j==8 && std::sin(phase)>.2)?.47:1.;
        Point across{std::cos(a),0,std::sin(a)},fold{-std::sin(a),0,std::cos(a)};
        const double side[]={-notch,-.36,.06,1.,.12,-.45},depth[]={0.,.15,.43,.035,-.09,-.07};
        for(int k=0;k<6;++k) rings[j][k]=axis+across*(side[k]*span)+fold*(depth[k]*span);
    }
    for(int k=0;k<6;++k){
        int next=(k+1)%6;
        glBegin(GL_QUAD_STRIP);
        for(int j=0;j<12;++j){
            double t=j/11.;
            Point tangent=rings[std::min(j+1,11)][k]-rings[std::max(j-1,0)][k];
            Point n=unit(cross(rings[j][next]-rings[j][k],tangent));
            for(int edge:{k,next}){
                bool rib=edge==2;
                glTexCoord4d(.55,0,3,rib?1.:0.);
                double tint=.90+.10*std::cos(phase);
                glColor3d(tint*(.041+.062*t+.014*rib),tint*(.073+.092*t+.020*rib),.024+.041*t);
                Point p=rings[j][edge];glNormal3d(n.x,n.y,n.z);glVertex3d(p.x,p.y,p.z);
            }
        }
        glEnd();
    }
}
void seagrass(double time){
    for(int group=5;group<9;++group){
        Point c=patchCenter(group);
        for(int tuft=0;tuft<6;++tuft){
            double phase=group+tuft*2.40;
            double x=c.x+.86*std::cos(phase),z=c.z+.69*std::sin(phase);
            for(int j=0;j<8;++j){
                double a=j*2.4+phase;
                double px=x+.068*std::cos(a),pz=z+.069*std::sin(a);
                double height=.34+.29*(1.+std::sin(1.63*a));
                grassBlade({px,bed(px,pz)-.065,pz},a,height,.030+.012*(1.+std::cos(a)),phase+.14*j,time);
            }
        }
    }
}
}
double seabedHeight(double x,double z){return bed(x,z);}
static void drawSolids(){
    glPushMatrix();glTranslated(.6,-.48,-9.6);glRotated(-18,0,1,0);glRotated(-12,1,0,0);
    hull();wreckFittings();cannon();glPopMatrix();
    spill();
}
// Query a sphere against the seabed and nearby faces. The largest overlap
// supplies a separating direction, so an oblique approach slides along wood.
double diveOverlap(double x,double y,double z,double radius,double& nx,double& ny,double& nz){
    Point p{x,y,z}, normal{0,1,0};
    double depth=std::max(0.,bed(x,z)+radius-y);
    for(int ix=int(std::floor(x-radius));ix<=std::floor(x+radius);++ix){
        for(int iz=int(std::floor(z-radius));iz<=std::floor(z+radius);++iz){
            auto cell=solids.find({ix,iz});
            if(cell==solids.end()) continue;
            for(const Triangle& t:cell->second){
                if(std::abs(dot(p-t.a,t.normal))>=radius) continue;
                Point delta=p-closestPoint(p,t);
                double d=std::sqrt(dot(delta,delta));
                if(radius-d>depth){depth=radius-d;normal=d>1e-9?delta*(1/d):t.normal;}
            }
        }
    }
    nx=normal.x;ny=normal.y;nz=normal.z;return depth;
}
void initDiveCollision(){
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    indexing=true;drawSolids();indexing=false;
    glPopMatrix();
}
void staticWreck(){
    // More samples near the dive path resolve small sand ridges in silhouette
    // and in the torch shadow map. Outer strips share the same boundary vertices.
    for(double z=-70;z<36;){
        double nextZ=z+(z>=-16 && z<16?.125:2.);
        glTexCoord2f(.93f,0);glColor3f(.42f,.37f,.27f);glBegin(GL_TRIANGLE_STRIP);
        for(double x=-60;x<=60;x+=(x>=-12 && x<12?.125:2.)){
            for(double row:{z,nextZ}){
                Point n=unit({bed(x-.045,row)-bed(x+.045,row),.09,bed(x,row-.045)-bed(x,row+.045)});
                glNormal3d(n.x,n.y,n.z);glVertex3d(x,bed(x,row),row);
            }
        }
        glEnd();z=nextZ;
    }
    drawSolids();
    anchor();seabedStones();
    glTexCoord2f(.60f,.55f);glColor3f(.32f,.33f,.33f);
    for(int i=-10;i<32;++i){
        double z=3.65-i*.34, x=-2.12+i*.105;
        double y=bed(x,z)-.085+.15*std::cos((i+7)*.59);
        auto link=[&](int j){
            double t=2*pi*j/10, across=.11*std::cos(t), along=.20*std::sin(t);
            return Point{x+across*(i%2?.5:1)-along*.28,
                         y+(i%2?across*.82:0),z+along};
        };
        for(int j=0;j<10;++j) spar(link(j),link(j+1),.032,.032);
    }
}

void drawGraybox(double time){
    static GLuint fixedScene=0;
    if(!fixedScene){
        fixedScene=glGenLists(1);glNewList(fixedScene,GL_COMPILE);staticWreck();glEndList();
    }
    glCallList(fixedScene);
    seagrass(time);
    glPushMatrix();glTranslated(.6,-.48,-9.6);glRotated(-18,0,1,0);glRotated(-12,1,0,0);
    gunRoom(time);tornPennant(time);glPopMatrix();
}

// A loose school circles the open water between the chain and the breach.
void drawShoal(){
    glTexCoord4f(.35f,.23f,4,0);
    for(int i=0;i<7;++i){
        const auto& fish=wildlife::shoal[i];
        glPushMatrix();glTranslated(fish.position.x,fish.position.y,fish.position.z);
        glRotated(fish.heading*180/pi,0,1,0);
        double scale=.84+.08*(i%4);
        glScaled(scale,scale,scale);
        // Taper the flank from a rounded snout to a narrow tail joint.
        constexpr double spine[]={.17,.105,-.025,-.13,-.20};
        constexpr double height[]={.008,.060,.073,.047,.013};
        auto skin=[&](int row,int j){
            double a=j*2*pi/12;
            return Point{spine[row],height[row]*std::cos(a),height[row]*.61*std::sin(a)};
        };
        for(int j=0;j<12;++j){
            double shade=.5+.5*std::cos((j+.5)*2*pi/12);
            glColor3d(.49-.40*shade,.58-.38*shade,.60-.34*shade);
            for(int row=0;row<4;++row)
                face({skin(row,j),skin(row+1,j),skin(row+1,j+1),skin(row,j+1)});
        }
        glColor3f(.19f,.32f,.34f);
        face({{.012,.067,0},{-.08,.117,0},{-.105,.049,0}});
        for(int side:{-1,1}){
            glColor3f(.025f,.031f,.035f);
            face({{.091,.032,side*.037},{.114,.027,side*.036},{.102,.016,side*.039}});
        }
        glTranslated(-.193,0,0);glRotated(24*std::sin(fish.tail),0,1,0);
        glColor3f(.23f,.39f,.40f);
        for(int side:{-1,1})face({{.01,side*.008,0},{-.106,side*.067,0},{-.068,0,.009}});
        glPopMatrix();
    }
}

namespace {
struct JellyMotion { Point origin; double period, phase, bearing; };
constexpr JellyMotion jellies[]={
    {{-.74,2.29,-.53},3.15,.4,.38}, {{1.14,2.55,-2.05},4.35,2.7,2.25},
    {{-2.42,1.72,-3.58},3.72,4.6,-1.17}
};
double bellPulse(const JellyMotion& jelly,double time){
    double cycle=2*pi*time/jelly.period+jelly.phase;
    return std::sin(cycle+.29*std::sin(cycle));
}
Point jellyCenter(const JellyMotion& jelly,double time){
    Point p=jelly.origin;
    double phase=.29*time+jelly.phase;
    double drift=.26*std::sin(phase)+.095*bellPulse(jelly,time);
    p.x+=.09*currentSurge(p.x,p.z,time)+std::cos(jelly.bearing)*drift;
    p.z+=std::sin(jelly.bearing)*drift+.055*std::cos(phase);
    p.y+=.09*std::sin(.51*time+jelly.phase)-.051*bellPulse(jelly,time);
    return p;
}
}
void drawJellies(double time){
    Point centers[3];
    GLdouble view[16];glGetDoublev(GL_MODELVIEW_MATRIX,view);
    int order[]={0,1,2};
    for(int i:order) centers[i]=jellyCenter(jellies[i],time);
    auto depth=[&](Point p){return view[2]*p.x+view[6]*p.y+view[10]*p.z;};
    std::sort(order,order+3,[&](int a,int b){return depth(centers[a])<depth(centers[b]);});
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
    glTexCoord4f(.40f,.07f,4,0);
    for(int i:order){
        Point p=centers[i];
        glPushMatrix();glTranslated(p.x,p.y,p.z);
        const JellyMotion& jelly=jellies[i];
        double pulse=bellPulse(jelly,time),radius=(.177+.019*i)*(1.+.10*pulse);
        // Sample earlier bell positions down the strand. The attachment follows
        // the current pulse while the tip still trails the previous stroke.
        Point trail[6];double rings[6];
        for(int j=0;j<=5;++j){
            double u=j/5.,past=time-.23*jelly.period*u;
            trail[j]=(jellyCenter(jelly,past)-p)*.68;
            trail[j].x+=.085*u*currentSurge(p.x,p.z,past);
            rings[j]=(.177+.019*i)*(1.+.10*bellPulse(jelly,past))*.89;
        }
        glTexCoord4f(.62f,.04f,4,0);
        for(int k=0;k<7;++k){
            double a=k*2*pi/7;
            Point prev{rings[0]*std::cos(a),0,rings[0]*std::sin(a)};
            glColor4f(.29f,.45f,.46f,.43f);
            for(int j=1;j<=5;++j){
                double u=j/5.;
                Point next=trail[j]+Point{rings[j]*std::cos(a),
                    -u*(.23+.09*std::sin(k*2.+i)),rings[j]*std::sin(a)+u*.026*std::sin(time+a-2*u)};
                spar(prev,next,.007-.004*(u-.2),.007-.004*u,false,4);prev=next;
            }
        }
        // Smooth normals and a scalloped translucent lip catch a grazing torch.
        for(int band=0;band<6;++band){
            glBegin(GL_QUAD_STRIP);
            for(int j=0;j<=32;++j)for(int ring:{band,band+1}){
                double a=j*2*pi/32,b=.014+1.76*ring/6.,r=radius*std::sin(b);
                double lip=ring==6?1.:0.;
                glTexCoord4d(.66,.02,5,lip);
                glColor4d(.24,.39,.43,.14+.39*lip);
                glNormal3d(std::sin(b)*std::cos(a),std::cos(b),std::sin(b)*std::sin(a));
                glVertex3d(r*std::cos(a),(.143-.018*pulse)*std::cos(b)+lip*.012*std::cos(8*a),r*std::sin(a));
            }
            glEnd();
        }
        glPopMatrix();
    }
    glDepthMask(GL_TRUE);glDisable(GL_BLEND);
}

// First-person equipment uses eye coordinates. Its barrel points away from
// the glove, toward the same side of the frame as the spotlight origin.
void drawHandLight(bool on,const TorchPose& pose){
    glPushMatrix();glLoadIdentity();
    glTranslated(pose.x,pose.y,pose.z);glRotated(pose.pitch,1,0,0);glTranslated(0,0,-.24);glRotated(16,0,1,0);glRotated(12,1,0,0);
    glColor3f(.11f,.136f,.145f);
    spar({0,0,.22},{0,0,-.12},.047,.052,true,24);
    for(int i=0;i<7;++i){
        glColor3f(.17f,.19f,.19f);
        spar({0,0,.10-i*.025},{0,0,.091-i*.025},.053,.053,false,24);
    }
    glColor3f(.22f,.245f,.24f);
    spar({0,0,-.10},{0,0,-.20},.051,.077,true,24);
    glColor3f(.14f,.16f,.16f);
    spar({0,0,-.20},{0,0,-.235},.079,.079,true,24);
    glColor3f(on?.64f:.18f,on?.52f:.16f,on?.21f:.12f);
    spar({0,0,-.19},{0,0,-.201},.077,.077,false,24);
    glColor3f(.054f,.073f,.080f);
    ellipsoid({.04,-.045,.11},{.073,.065,.13});
    for(int i=0;i<3;++i) ellipsoid({-.015,-.025,.025+i*.045},{.046,.035,.025});
    glPopMatrix();
}

bool sceneBlocksRay(DivePoint origin,DivePoint direction,double distance){
    Point p{origin.x,origin.y,origin.z}, d{direction.x,direction.y,direction.z};
    Point end=p+d*distance;
    for(int x=int(std::floor(std::min(p.x,end.x)));x<=std::floor(std::max(p.x,end.x));++x){
        for(int z=int(std::floor(std::min(p.z,end.z)));z<=std::floor(std::max(p.z,end.z));++z){
            auto cell=solids.find({x,z});
            if(cell==solids.end())continue;
            for(const Triangle& t:cell->second){
                double denom=dot(d,t.normal);
                if(std::abs(denom)<1e-9)continue;
                double hit=dot(t.a-p,t.normal)/denom;
                if(hit<=0 || hit>=distance)continue;
                Point q=p+d*hit;
                if(dot(cross(t.b-t.a,q-t.a),t.normal)>=-1e-9 &&
                   dot(cross(t.c-t.b,q-t.b),t.normal)>=-1e-9 &&
                   dot(cross(t.a-t.c,q-t.c),t.normal)>=-1e-9)return true;
            }
        }
    }
    for(double t=0;t<=distance;t+=.04){
        Point q=p+d*t;
        if(q.y<bed(q.x,q.z))return true;
    }
    return false;
}
void drawArtifacts(const DiveGame& game){
    if(game.status==DiveStatus::Preparing)return;
    if(game.oxygen.enabled){
        auto p=supplySite();glPushMatrix();glTranslated(p.x,p.y,p.z);
        glTexCoord4f(.55f,.32f,4,0);glColor3f(.19f,.31f,.30f);
        timber({0,.05,0},.92,.10,.55);timber({0,.30,-.24},.92,.53,.07);
        for(double side:{-.425,.425})timber({side,.27,0},.07,.46,.55);
        timber({0,.14,.245},.92,.18,.06);
        if(game.oxygen.spare){
            glTexCoord4f(.32f,.48f,4,0);glColor3f(.68f,.71f,.65f);
            spar({0,.23,.01},{0,.61,.01},.132,.132,true,24);
            ellipsoid({0,.23,.01},{.132,.11,.132});ellipsoid({0,.61,.01},{.132,.092,.132});
            glColor3f(.13f,.35f,.30f);spar({0,.36,.01},{0,.43,.01},.135,.135,false,24);
            glColor3f(.63f,.49f,.23f);spar({0,.67,.01},{0,.73,.01},.042,.035,true,12);
            timber({0,.735,.01},.135,.022,.032);
        }
        glTexCoord4f(.40f,.15f,4,0);glColor3f(.11f,.17f,.18f);
        spar({-.36,.50,-.22},{-.36,.82,-.22},.03,.028,true,12);
        glTexCoord4f(.50f,0,6,0);glColor3f(.32f,.60f,.53f);
        ellipsoid({-.36,.84,-.22},{.049,.068,.049});
        glPopMatrix();
    }
    if(game.chest==ChestState::Locked){
        auto key=keySite();glPushMatrix();glTranslated(key.x,key.y,key.z);
        glRotated(-24,0,1,0);glRotated(-75,1,0,0);
        glTexCoord2f(.31f,.72f);glColor3f(.86f,.63f,.26f);
        hoops({-.085,0,0},.054,.066,.013);
        spar({-.034,0,0},{.15,0,0},.014,.014);
        for(double x:{.09,.134})timber({x,-.022,0},.025,.054,.025);
        glPopMatrix();
    }
    for(const auto& board:chestBoards(game.lidAngle)){
        glPushMatrix();glTranslated(board.center.x,board.center.y,board.center.z);
        glRotated(board.tilt*180/pi,1,0,0);
        glTexCoord2f(.58f,0);glColor3f(.29f,.17f,.085f);
        timber({0,0,0},2*board.half.x,2*board.half.y,2*board.half.z);glPopMatrix();
    }
    auto chest=chestSite();glPushMatrix();glTranslated(chest.x,chest.y,chest.z);
    glTexCoord2f(.50f,.74f);glColor3f(.33f,.26f,.13f);
    for(double x:{-.34,.34})timber({x,.25,.302},.047,.38,.014);
    timber({0,.36,.306},.13,.13,.024);
    glPushMatrix();glTranslated(0,.44,-.29);glRotated(-game.lidAngle*180/pi,1,0,0);
    for(double x:{-.34,.34})timber({x,.083,.29},.047,.012,.61);
    timber({0,.025,.603},.055,.092,.021);
    glPopMatrix();glPopMatrix();
    if((game.chest==ChestState::Opening || game.chest==ChestState::Opened) && !game.pearlRecovered){
        auto pearl=pearlSite();glTexCoord4f(.20f,.34f,4,0);
        glColor3f(.22f,.44f,.46f);ellipsoid({pearl.x,pearl.y-.015,pearl.z},{.094,.09,.091});
    }
    for(const auto& item:artifacts()){
        if(game.collected[static_cast<int>(item.id)])continue;
        auto c=item.center;
        glPushMatrix();glTranslated(c.x,c.y,c.z);
        glTexCoord2f(.32f,.74f);glColor3f(.76f,.54f,.23f);
        if(item.id==Relic::Compass){
            spar({0,-.05,0},{0,0,0},.154,.161,true,32);
            glColor3f(.13f,.23f,.25f);
            spar({0,.001,0},{0,.005,0},.138,.138,true,32);
            glColor3f(.87f,.73f,.42f);
            face({{-.025,.009,0},{.025,.009,0},{.055,.009,-.12}});
            glColor3f(.62f,.27f,.14f);
            face({{-.025,.009,0},{.025,.009,0},{-.055,.009,.12}});
        }else if(item.id==Relic::Cup){
            glColor3f(.72f,.74f,.70f);
            spar({0,-.095,0},{0,.096,0},.059,.097,false,24);
            hoops({.099,.012,0},.045,.052,.012);
        }else{
            spar({0,-.093,0},{0,-.05,0},.115,.12,true,8);
            spar({0,-.05,0},{0,.07,0},.039,.05,true,12);
            ellipsoid({0,.075,0},{.073,.036,.045});
        }
        glPopMatrix();
    }
}

// Sand shelf used only by the combat prototype. The single block is also
// the obstruction tested by the spear and by the predator's bite.
void drawCombatArena(const encounter::Fight& f){
    glColor3f(.31f,.35f,.31f);
    auto sand=[](int x,int z){return Point{double(x),-.23+.07*std::sin(2.3*z+.41*x),double(z)};};
    for(int z=-16;z<15;++z)for(int x=-15;x<15;++x){
        face({sand(x,z+1),sand(x+1,z+1),sand(x+1,z),sand(x,z)});
    }
    auto b=encounter::cover,h=encounter::halfCover;
    glColor3f(.23f,.17f,.12f);timber({b.x,b.y,b.z},2*h.x,2*h.y,2*h.z);
    glColor3f(.21f,.24f,.22f);
    for(double x:{b.x-.59,b.x+.59})timber({x,b.y,b.z},.085,2*h.y+.012,2*h.z+.014);
    // Beyond the swim boundary, rock spurs enclose the test shelf.
    for(int i=0;i<16;++i){
        double a=i*2*pi/16.;glColor3f(.16f,.24f,.23f);
        ellipsoid({13.5*std::cos(a),-.36,15*std::sin(a)},{1.4,.8+.4*std::cos(i),1.65});
    }
    glPushMatrix();glTranslated(f.enemy.x,f.enemy.y,f.enemy.z);
    glRotated(-std::atan2(f.heading.z,f.heading.x)*180/pi,0,1,0);
    glRotated(std::asin(std::clamp(f.heading.y,-1.,1.))*180/pi,0,0,1);
    if(!f.enemyHealth)glRotated(100,1,0,0);
    const bool struck=f.shot==encounter::Shot::Hit && f.flash>.12;
    glColor3d(struck?.74:.22,struck?.46:.43,.44);
    ellipsoid({-.13,.02,0},{.66,.242,.206});
    glColor3f(.45f,.54f,.49f);
    // A split, tapered snout opens during the windup. The light catches the
    // tooth tips while the mouth interior stays dark.
    ellipsoid({.44,.045,0},{.45,.082,.15});
    double gape=f.state==encounter::State::Attack?.13:.046;
    glPushMatrix();glTranslated(.31,-.041,0);
    glRotated(-gape*105,0,0,1);ellipsoid({.25,0,0},{.32,.048,.126});glPopMatrix();
    glColor3f(.09f,.052f,.056f);
    ellipsoid({.42,-.033,0},{.19,.046,.112});
    glColor3f(.79f,.79f,.63f);
    for(int k:{-1,1})for(int tooth=0;tooth<5;++tooth){
        double x=.52+.066*tooth,z=k*(.12-.013*tooth);
        spar({x,.016,z},{x-.012,-.057+.004*tooth,z},.012,.002,true,6);
    }
    glColor3f(.12f,.27f,.29f);
    face({{-.28,.19,0},{-.40,.46,0},{-.49,.17,0}});
    for(int side:{-1,1}){
        face({{.12,-.03,side*.2},{-.26,-.22,side*.39},{-.12,-.08,side*.19}});
        glColor3f(.87f,.69f,.30f);ellipsoid({.40,.099,side*.137},{.030,.030,.024});
        glColor3f(.035f,.052f,.048f);ellipsoid({.409,.10,side*.154},{.019,.022,.014});
        bool warning=f.state==encounter::State::Attack || f.state==encounter::State::Alert;
        glColor3d(warning?.95:.22,warning?.31:.35,.25);
        for(int j=0;j<3;++j)spar({.33-.046*j,.10,side*.18},{.29-.046*j,-.08,side*.21},.016,.01,false,6);
    }
    glTranslated(-.62,0,0);glRotated(21*std::sin(f.clock*(f.state==encounter::State::Chase?8.:4.)),0,1,0);
    glColor3f(.24f,.38f,.37f);
    for(int k:{-1,1})face({{.04,0,0},{-.54,.32*k,.01},{-.37,.06*k,0}});
    glPopMatrix();
    glDisable(GL_LIGHTING);glPointSize(2);glColor3f(.23f,.33f,.33f);glBegin(GL_POINTS);
    for(int i=0;i<220;++i)glVertex3d(9.5*std::sin(i*1.31)+.34*std::sin(f.clock*.35+i),.5+4*(.5+.5*std::sin(i*4.1)),11*std::cos(i*5.07));
    glEnd();glEnable(GL_LIGHTING);
}
void drawSpeargun(const encounter::Fight& f){
    glPushMatrix();glLoadIdentity();glTranslated(.245,-.215,-.43+.055*f.reload/.82);
    glRotated(13,0,1,0);glRotated(-10,1,0,0);
    glColor3f(.30f,.23f,.15f);timber({0,0,-.32},.075,.068,.68);
    glColor3f(.11f,.16f,.17f);timber({0,-.061,-.04},.064,.14,.09);
    glColor3f(.54f,.64f,.61f);spar({0,.043,.02},{0,.043,-.67},.013,.013,true,10);
    if(f.reload<.20){
        spar({0,.043,-.67},{0,.043,-.84},.016,0,true,10);
        glColor3f(.12f,.17f,.16f);
        for(int k:{-1,1})spar({k*.048,.022,-.61},{0,.052,-.12},.01,.009,true,8);
    }
    glPopMatrix();
}
