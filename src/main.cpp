#include "shoal.h"
#include <GLFW/glfw3.h>
#include "effects.h"
#include "gameplay.h"
#include "savegame.h"
#include <tuple>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
#include <algorithm>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
void drawGraybox(double time);
void drawShoal();
void drawJellies(double time);
void initDiveCollision();
double diveOverlap(double x,double y,double z,double radius,double& nx,double& ny,double& nz);

namespace {
constexpr double rad=3.141592653589793/180;
constexpr Camera views[]={{}, {-1.35,2.45,2.5,12,-9}, {2.15,3.45,-5.65,-22,-20},{1.3101,3.4835,-7.5140,30.1826,-29.5680},{0.4927,3.4423,-7.7811,-3.8180,-36.5875},{0.6520,3.3110,-7.7215,-0.6869,-9.4501},{-1.5,2.8,10,-12,-34},{-2.4,1.7,5.4,18,-24},{-1.8,2.35,-1.45,24,-22},{2.15,3.45,-5.65,32,43},{2.0107,3.2636,-5.5925,11.7315,-28.8653},{0.7984,2.7285,-6.8128,61.0290,-17.7588},{2.9504,2.4184,-8.3554,-26.0711,-28.3130},{0.5549,3.0400,-7.7785,29.2334,-36.4856},{-2.48,1.07,-1.60,-35,-14},{-5.47,.95,-1.94,39,-13}};
constexpr const char* names[]={"discovery","approach","inspection"};

// Replay 120 seconds of camera travel on a fixed simulation clock. The same
// poses drive the interactive bookmarks and the captured review frames.
Camera routePose(double frame){
    struct Stop {double frame; int view;};
    constexpr Stop stops[]={{0,0},{50,0},{170,6},{235,0},{320,6},{465,7},{525,1},{566,14},{596,14},{628,15},{663,8},{715,10},{750,11},{795,2},{811,13},{840,12},{875,3},{925,4},{980,5},{1030,2},{1110,2},{1190,9},{1200,9}};
    int leg=0;
    while(leg+2<int(sizeof(stops)/sizeof(stops[0])) && frame>stops[leg+1].frame) ++leg;
    const Stop from=stops[leg],to=stops[leg+1];
    double t=(frame-from.frame)/(to.frame-from.frame);
    t=t*t*(3-2*t);
    const Camera &a=views[from.view], &b=views[to.view];
    auto mix=[&](double x,double y){return x+(y-x)*t;};
    return {mix(a.x,b.x),mix(a.y,b.y),mix(a.z,b.z),mix(a.yaw,b.yaw),mix(a.pitch,b.pitch)};
}
struct Viewer {Camera camera;Effects effects;double mx=0,my=0;bool first=true;DiveGame game;bool pick=false,restart=false,resetClock=false,save=false,load=false;};
struct DiverMotion {
    double swim=0, lastTime=-1;
    Camera lastCamera;
    BreathCloud bubbles{};

    TorchPose update(const Camera& c,double time,double aspect,bool fixedSample){
        constexpr double breathPeriod=4.4;
        double dt=time-lastTime;
        double distance=std::hypot(std::hypot(c.x-lastCamera.x,c.z-lastCamera.z),c.y-lastCamera.y);
        bool reset=fixedSample || lastTime<0 || dt<=0 || dt>.3 || distance>4.8*dt+.002;
        if(reset){swim=0;bubbles={};}
        else{
            double speed=std::min(1.,distance/(dt*1.55));
            double response=speed>swim?.30:.52;
            swim+=(speed-swim)*(-std::expm1(-dt/response));
        }
        double breath=std::sin(time*(2.*3.14159265359/breathPeriod));
        double stroke=std::sin(time*3.15);
        TorchPose pose;
        pose.x+=.009*swim*stroke+.0012*breath;
        pose.y+=.0027*breath+.0045*swim*std::sin(time*6.30-.42);
        pose.pitch=.22*breath+.78*swim*std::sin(time*3.15-.35);

        // A brief exhalation on alternating breaths. Spawn on the left edge
        // of the mask; after release, each bubble retains its world origin.
        for(int i=0;i<3;++i){
            const double cycle=2*breathPeriod;
            double offset=.72+.145*i;
            double born=offset+cycle*std::floor((time-offset)/cycle);
            if(born<0 || time-born>1.9 || bubbles[i].born==born) continue;
            if(!reset && born<=lastTime) continue;
            double ex=-(.74+.03*i)*.47*std::tan(28*rad)*aspect;
            double ey=-.15+.012*i,ez=-.47-.02*i;
            double pitch=c.pitch*rad,yaw=c.yaw*rad;
            double dy=std::cos(pitch)*ey-std::sin(pitch)*ez;
            double dz=std::sin(pitch)*ey+std::cos(pitch)*ez;
            bubbles[i]={c.x+std::cos(yaw)*ex-std::sin(yaw)*dz,c.y+dy,
                        c.z+std::sin(yaw)*ex+std::cos(yaw)*dz,born,.010+.0025*i};
        }
        lastTime=time;lastCamera=c;
        return pose;
    }
};
void look(GLFWwindow* w,double x,double y){
    auto &v=*static_cast<Viewer*>(glfwGetWindowUserPointer(w));
    if(v.game.status!=DiveStatus::Playing || v.game.paused)return;
    if(!v.first){
        v.camera.yaw+=(x-v.mx)*.11;
        v.camera.pitch=std::clamp(v.camera.pitch-(y-v.my)*.11,-85.,85.);
    }
    v.first=false;v.mx=x;v.my=y;
}
void swimStep(Camera& c,double dx,double dy,double dz,const DiveGame* game=nullptr){
    if(dx==0 && dy==0 && dz==0) return;
    const int steps=std::max(1,int(std::ceil(std::hypot(std::hypot(dx,dy),dz)/.065)));
    for(int i=0;i<steps;++i){
        double nx,ny,nz;
        auto penetration=[&](){
            double scene=diveOverlap(c.x,c.y,c.z,.35,nx,ny,nz);
            return game?std::max(scene,game->chestOverlap({c.x,c.y,c.z},.35)):scene;
        };
        double overlap=penetration();
        auto advance=[&](double& coordinate,double amount){
            if(amount==0) return;
            double previous=coordinate;
            coordinate+=amount;
            double next=penetration();
            if(next>.0001 && next>=overlap) coordinate=previous;
            else overlap=next;
        };
        advance(c.y,std::clamp(c.y+dy/steps,.4,18.)-c.y);
        advance(c.x,dx/steps);
        advance(c.z,dz/steps);
    }
}
TorchPose clearTorch(const Camera& c,TorchPose pose,const DiveGame* game=nullptr){
    // Cover the glove and lamp with overlapping spheres from grip to bezel.
    const double pitch=c.pitch*rad, yaw=c.yaw*rad;
    auto fits=[&](double tuck){
        for(int i=0;i<4;++i){
            double ex=pose.x-.23*tuck-.018*i;
            double ey=pose.y+.19*tuck+.013*i;
            double ez=pose.z+.49*tuck-.15*i;
            double dy=std::cos(pitch)*ey-std::sin(pitch)*ez;
            double dz=std::sin(pitch)*ey+std::cos(pitch)*ez;
            double nx,ny,nz;
            DivePoint probe{c.x+std::cos(yaw)*ex-std::sin(yaw)*dz,c.y+dy,c.z+std::sin(yaw)*ex+std::cos(yaw)*dz};
            if(diveOverlap(probe.x,probe.y,probe.z,.15,nx,ny,nz)>0 || (game && game->chestOverlap(probe,.15)>0))return false;
        }
        return true;
    };
    if(fits(0)) return pose;
    double low=0,high=1;
    for(int i=0;i<7;++i){
        double mid=(low+high)*.5;
        if(fits(mid)) high=mid;else low=mid;
    }
    pose.x-=.23*high;pose.y+=.19*high;pose.z+=.49*high;
    return pose;
}
bool move(GLFWwindow* w,Camera &c,double dt,const DiveGame& game){
    auto key=[&](int k){return glfwGetKey(w,k)==GLFW_PRESS;};
    if(!game.oxygen.enabled){
        if(key(GLFW_KEY_7)){c=views[10];return false;}
        if(key(GLFW_KEY_0)){c=views[14];return false;}
        if(key(GLFW_KEY_9)){c=views[12];return false;}
        if(key(GLFW_KEY_8)){c=views[11];return false;}
        for(int i=0;i<6;++i){
            if(key(GLFW_KEY_1+i) || (i==0 && key(GLFW_KEY_R))){c=views[i];return false;}
        }
    }
    double yaw=c.yaw*rad;
    double f=key(GLFW_KEY_W)-key(GLFW_KEY_S), s=key(GLFW_KEY_D)-key(GLFW_KEY_A);
    double speed=3.2*dt/std::max(1.,std::hypot(f,s));
    swimStep(c,(std::sin(yaw)*f+std::cos(yaw)*s)*speed,
             (key(GLFW_KEY_SPACE)-key(GLFW_KEY_LEFT_CONTROL))*3.2*dt,
             (-std::cos(yaw)*f+std::sin(yaw)*s)*speed,&game);
    return true;
}
void toggle(GLFWwindow* w,int key,int,int action,int){
    auto& viewer=*static_cast<Viewer*>(glfwGetWindowUserPointer(w));
    if(key==GLFW_KEY_E && action==GLFW_RELEASE)viewer.game.oxygen.cancelSwap();
    if(action!=GLFW_PRESS)return;
    if(key==GLFW_KEY_ESCAPE)glfwSetWindowShouldClose(w,true);
    if(key==GLFW_KEY_F9){viewer.load=true;return;}
    if(key==GLFW_KEY_F5){viewer.save=true;return;}
    if(key==GLFW_KEY_J && viewer.game.status!=DiveStatus::Preparing){
        viewer.game.journalOpen=!viewer.game.journalOpen;return;
    }
    if(viewer.game.status==DiveStatus::Preparing){
        if(key==GLFW_KEY_ENTER || key==GLFW_KEY_O){
            bool challenge=key==GLFW_KEY_O;
            viewer.game.begin(challenge);viewer.save=true;viewer.resetClock=true;viewer.first=true;
            if(challenge){viewer.camera.yaw=10;viewer.camera.pitch=-46;}
        }
        return;
    }
    if(key==GLFW_KEY_P && viewer.game.status==DiveStatus::Playing){
        viewer.game.paused=!viewer.game.paused;viewer.game.oxygen.cancelSwap();
        viewer.pick=false;viewer.first=true;viewer.resetClock=true;
    }
    if(viewer.game.paused)return;
    if(key==GLFW_KEY_E)viewer.pick=true;
    if(key==GLFW_KEY_ENTER && viewer.game.status!=DiveStatus::Playing)viewer.restart=true;
    auto &e=viewer.effects;
    if(key==GLFW_KEY_F) e.lamp=!e.lamp;
    if(key==GLFW_KEY_C) e.caustics=!e.caustics;
    if(key==GLFW_KEY_V) e.water=!e.water;
    if(key==GLFW_KEY_H) e.shadows=!e.shadows;
}
void render(const Camera &c,int w,int h,const Effects& effects,double time,const TorchPose& pose,const BreathCloud& bubbles,const DiveGame* game=nullptr){
    const GLfloat water[]={.033f,.055f,.068f,1};
    glClearColor(water[0],water[1],water[2],1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glViewport(0,0,w,h);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();
    double top=.1*std::tan(28*rad),right=top*w/h;
    glFrustum(-right,right,-top,top,.1,110);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glRotated(-c.pitch,1,0,0);glRotated(c.yaw,0,1,0);glTranslated(-c.x,-c.y,-c.z);
    bindEffects(effects,time,c.x,c.y,c.z,c.yaw,c.pitch,pose,game);
    // A distant eye-space surface lets open water receive scattering even
    // when the torch points above every piece of scene geometry.
    glPushMatrix();glLoadIdentity();glTexCoord2f(-1,0);glBegin(GL_QUADS);
    glVertex3d(-200,-80,-85);glVertex3d(200,-80,-85);glVertex3d(200,80,-85);glVertex3d(-200,80,-85);
    glEnd();glPopMatrix();
    drawGraybox(time);
    if(game)drawArtifacts(*game);
    drawShoal();
    drawJellies(time);
    finishDiveView(effects.lamp,time,pose,bubbles);
}
// PPM keeps the framebuffer capture independent of image-library dependencies.
bool capture(const char* path,int w,int h){
    std::vector<unsigned char> pixels(static_cast<size_t>(w)*h*3);
    glReadBuffer(GL_BACK);glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
    std::ofstream file(path,std::ios::binary);
    file<<"P6\n"<<w<<" "<<h<<"\n255\n";
    for(int y=h-1;y>=0;--y) file.write(reinterpret_cast<char*>(pixels.data())+y*w*3,w*3);
    file.close();return file.good() && glGetError()==GL_NO_ERROR;
}
}
int runCombat();
int main(int argc,char** argv){
    if(argc==2 && std::string(argv[1])=="--combat")return runCombat();
    bool film=argc==2 && std::string(argv[1])=="--film";
#ifdef _WIN32
    if(film) _setmode(_fileno(stdout),_O_BINARY);
#endif
    bool snapshot=argc==3 && std::string(argv[1])=="--capture";
    bool route=argc==3 && std::string(argv[1])=="--route";
    bool review=argc==3 && std::string(argv[1])=="--review";
    if(route || review) std::filesystem::create_directories(argv[2]);
    if(argc!=1 && !film && !snapshot && !route && !review){std::cerr<<"Usage: wrecklight [--capture image.ppm | --route output_directory | --review output_directory | --film | --combat]\n";return 2;}
    glfwSetErrorCallback([](int,const char* msg){std::cerr<<msg<<'\n';});
    if(!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,2);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,1);
    glfwWindowHint(GLFW_VISIBLE,(snapshot || route || review || film)?GLFW_FALSE:GLFW_TRUE);
    auto* w=glfwCreateWindow(1280,720,"Wrecklight | Wrecklight dive",nullptr,nullptr);
    if(!w){glfwTerminate();return 1;}
    glfwMakeContextCurrent(w);glfwSwapInterval(route || film?0:1);
    std::cerr<<"OpenGL "<<glGetString(GL_VERSION)<<" / "<<glGetString(GL_RENDERER)<<'\n';
    if(!initEffects()){std::cerr<<"Underwater renderer initialization failed\n";glfwTerminate();return 1;}
    initDiveCollision();
    DiverMotion diver;
    TorchPose pose;
    double lastFishTime=-1;
    Viewer viewer;glfwSetWindowUserPointer(w,&viewer);
    glfwSetKeyCallback(w,toggle);
    if(!film && !snapshot && !route && !review){glfwSetInputMode(w,GLFW_CURSOR,GLFW_CURSOR_DISABLED);glfwSetCursorPosCallback(w,look);}
    if(argc==1)glfwSetWindowFocusCallback(w,[](GLFWwindow* window,int){
        auto& v=*static_cast<Viewer*>(glfwGetWindowUserPointer(window));
        v.resetClock=true;v.pick=false;v.first=true;v.game.oxygen.cancelSwap();
    });
    const auto slot=diveSavePath();
    std::error_code fileError;
    bool hasSlot=argc==1 && std::filesystem::exists(slot,fileError);
    std::string saveNotice;
    double noticeUntil=0,nextSave=15;
    auto notice=[&](const char* message){saveNotice=message;noticeUntil=glfwGetTime()+5;};
    auto saveDive=[&](bool manual){
        if(viewer.game.status!=DiveStatus::Playing && viewer.game.status!=DiveStatus::Completed)return;
        if(writeDive(slot,{viewer.game,viewer.camera,viewer.effects})){
            hasSlot=true;if(manual)notice("DIVE SAVED");
        }else{notice("SAVE FAILED - CHECK SAVE FOLDER");std::cerr<<"Cannot save dive to "<<slot<<'\n';}
    };
    auto milestones=[&](){
        const auto& g=viewer.game;
        return std::make_tuple(g.count(),g.chest,g.reachedWreck,g.manifest,g.surveyNote,g.oxygen.spare);
    };
    double diveTime=0;
    double last=glfwGetTime();bool ok=true;int frame=0;
    struct Comparison {const char* name; int view; Effects effects; double time;};
    const Comparison checks[]={
        {"far-water",0,{},4},{"far-clear",0,{false,true,true,true},4},
        {"mid-lit",1,{},4},{"mid-lamp-off",1,{true,true,true,false},4},{"mid-no-caustics",1,{true,false,true,true},4},
        {"mid-later",1,{},8},{"mid-no-shadows",1,{true,true,false,true},4},
        {"near-dark",2,{true,true,true,false},4},{"near-lamp",2,{true,true,true,true},4},
        {"near-oblique",2,{true,true,true,true},4},
        {"plank-near",2,{true,false,true,true},4},
        {"plank-middle",2,{true,false,true,true},4},
        {"plank-far",2,{true,false,true,true},4},
        {"gun-room-rope",3,{},4},{"gun-room-crate",4,{},4},{"gun-room-berth",5,{},4},{"gun-room-berth-later",5,{},6},
        {"open-water",0,{},5},{"chain",6,{},17},{"chain-ahead",7,{},46.5},
        {"drift",8,{},69},{"current-a",2,{},103},{"current-b",2,{},105},{"turned-away",9,{},119},{"aged-front",10,{},72},{"aged-side",11,{},72},{"wheel-sand",12,{},84},{"muzzle-wear",13,{},81},{"grass-front",14,{},56.6},{"grass-side",15,{},56.6},{"grass-current",14,{},59.6},{"cargo-clearance",8,{},69}
    };
    constexpr int filmFrames=24*120;
    std::vector<char> filmPixels;
    while(!glfwWindowShouldClose(w)){
        glfwPollEvents();
        if(argc==1 && !glfwGetWindowAttrib(w,GLFW_FOCUSED)){
            viewer.pick=false;viewer.first=true;
            glfwWaitEventsTimeout(.1);last=glfwGetTime();
            continue;
        }
        int width,height;glfwGetFramebufferSize(w,&width,&height);
        if(width<1 || height<1){
            glfwWaitEventsTimeout(.05);last=glfwGetTime();viewer.resetClock=true;
            continue;
        }
        double now=glfwGetTime();
        if(argc==1 && viewer.load){
            viewer.load=false;
            DiveSnapshot snap;
            switch(readDive(slot,snap)){
            case ReadResult::Loaded:
                viewer.game=snap.game;viewer.camera=snap.camera;viewer.effects=snap.effects;
                viewer.pick=false;viewer.save=false;viewer.restart=false;
                viewer.first=true;viewer.resetClock=true;hasSlot=true;
                diver=DiverMotion{};pose=clearTorch(viewer.camera,TorchPose{},&viewer.game);
                lastFishTime=-1;diveTime=0;nextSave=15;
                notice("DIVE LOADED");break;
            case ReadResult::Missing:hasSlot=false;notice("NO SAVED DIVE");break;
            case ReadResult::Unsupported:notice("UNSUPPORTED SAVE VERSION");break;
            case ReadResult::Invalid:notice("DAMAGED SAVE - START A NEW DIVE");break;
            case ReadResult::Unavailable:notice("CANNOT READ SAVE FILE");break;
            }
        }
        const auto beforeUpdate=milestones();
        const double frameSeconds=viewer.resetClock?0.:std::max(0.,now-last);
        viewer.resetClock=false;
        const double tick=film?1200.*frame/(filmFrames-1):frame;
        bool swam=false;Camera previous=viewer.camera;
        if(review){
            viewer.camera=views[checks[frame].view];
            viewer.effects=checks[frame].effects;
            std::string shot=checks[frame].name;
            if(shot=="cargo-clearance") viewer.camera={-.6,3.4,-2.0,0,-42};
            if(shot=="near-oblique") viewer.camera={1.45,3.30,-5.55,-12,-18};
            if(shot.rfind("plank-",0)==0){
                double distance=shot=="plank-near"?3:(shot=="plank-middle"?10:22);
                // Look straight at a fixed point on the starboard plank, across all distances.
                viewer.camera={3.8,2.45,-6.25+distance,0,0};
            }
        }else if(route || film){
            viewer.camera=routePose(tick);viewer.effects.lamp=true;
        }
        else if(!snapshot){
            if(viewer.restart){
                viewer.game.restart();viewer.camera=views[0];viewer.effects=Effects{};
                viewer.pick=false;viewer.restart=false;viewer.first=true;
                diver=DiverMotion{};lastFishTime=-1;diveTime=0;nextSave=15;
            }else if(viewer.game.status==DiveStatus::Playing && !viewer.game.paused){
                diveTime+=frameSeconds;
                swam=move(w,viewer.camera,std::min(frameSeconds,.05),viewer.game);
            }
        }
        last=now;
        double time=review?checks[frame].time:((route || film)?tick*.1:(snapshot?0.:diveTime));
        const bool animate=argc!=1 || (!viewer.game.paused && viewer.game.status==DiveStatus::Playing);
        if(animate){
            pose=diver.update(viewer.camera,time,double(width)/height,review || snapshot);
            pose=clearTorch(viewer.camera,pose,argc==1?&viewer.game:nullptr);
        }
        const Camera& c=viewer.camera;
        auto toWorld=[&](wildlife::Vec v){
            double pitch=c.pitch*rad,yaw=c.yaw*rad;
            double z=std::sin(pitch)*v.y+std::cos(pitch)*v.z;
            return wildlife::Vec{std::cos(yaw)*v.x-std::sin(yaw)*z,
                std::cos(pitch)*v.y-std::sin(pitch)*v.z,std::sin(yaw)*v.x+std::cos(yaw)*z};
        };
        wildlife::Vec eye{c.x,c.y,c.z};
        auto lamp=eye+toWorld({pose.x,pose.y,pose.z});
        auto beam=toWorld({0,std::sin(pose.pitch*rad),-std::cos(pose.pitch*rad)});
        if(animate || lastFishTime<0)wildlife::update(time,(review || lastFishTime<0)?0:time-lastFishTime,eye,lamp,beam,viewer.effects.lamp);
        lastFishTime=time;
        const bool playingMode=argc==1;
        if(playingMode){
            viewer.game.update(eye,toWorld({0,0,-1}),{previous.x,previous.y,previous.z},swam,viewer.pick,time,glfwGetKey(w,GLFW_KEY_E)==GLFW_PRESS);
            viewer.pick=false;
        }
        render(viewer.camera,width,height,viewer.effects,time,pose,diver.bubbles,playingMode?&viewer.game:nullptr);
        if(playingMode){
            const bool due=viewer.game.status==DiveStatus::Playing && diveTime>=nextSave;
            if(viewer.save || beforeUpdate!=milestones() || due){
                saveDive(viewer.save);viewer.save=false;nextSave=diveTime+15;
            }
            drawDiveHud(viewer.game,width,height,time,hasSlot,now<noticeUntil?saveNotice:"");
        }
        if(review){
            auto path=std::filesystem::path(argv[2])/(std::string(checks[frame].name)+".ppm");
            ok=capture(path.string().c_str(),width,height);
            if(!ok || frame==int(sizeof(checks)/sizeof(checks[0]))-1) break;
        }
        if(snapshot){ok=capture(argv[2],width,height);break;}
        if(film){
            filmPixels.resize(static_cast<size_t>(width)*height*3);
            glPixelStorei(GL_PACK_ALIGNMENT,1);glReadBuffer(GL_BACK);
            glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,filmPixels.data());
            // Concatenated PPMs keep frames self-describing on high-DPI displays.
            std::cout<<"P6\n"<<width<<" "<<height<<"\n255\n";
            for(int y=height-1;y>=0;--y) std::cout.write(filmPixels.data()+y*width*3,width*3);
            ok=std::cout.good() && glGetError()==GL_NO_ERROR;
            if(!ok || frame+1==filmFrames) break;
        }
        if(route && (frame==0 || frame==525 || frame==1030)){
            int view=frame==0?0:(frame==525?1:2);
            std::string path=(std::filesystem::path(argv[2])/(std::string(names[view])+".ppm")).string();
            ok=capture(path.c_str(),width,height);
            std::cout<<"Route frame "<<frame<<" ("<<frame/10<<" s): "<<names[view]<<std::endl;
            if(!ok) break;
        }
        if(route && frame==1200) break;
        glfwSwapBuffers(w);
        ++frame;
    }
    if(argc==1)saveDive(false);
    releaseEffects();glfwDestroyWindow(w);glfwTerminate();return ok?0:1;
}
