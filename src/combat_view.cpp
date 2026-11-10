#include "combat.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <iostream>

void drawCombatArena(const encounter::Fight&);
void drawSpeargun(const encounter::Fight&);
void drawFightHud(const encounter::Fight&,int,int);
namespace {
using encounter::Fight;
using encounter::Vec;
constexpr double rad=.0174532925199433;
struct Session {
    Fight fight;
    double yaw=0,pitch=0,mx=0,my=0;
    bool firstMouse=true,trigger=false,restart=false,resetClock=false;
};
Session& session(GLFWwindow* w){return *static_cast<Session*>(glfwGetWindowUserPointer(w));}
Vec aim(const Session& s){
    double p=s.pitch*rad,y=s.yaw*rad;
    return {std::sin(y)*std::cos(p),std::sin(p),-std::cos(y)*std::cos(p)};
}
void frame(const Session& s,int w,int h){
    const auto& f=s.fight;
    const GLfloat sea[]={.035f,.096f,.112f,1},ambient[]={.18f,.32f,.35f,1};
    glClearColor(sea[0],sea[1],sea[2],1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glViewport(0,0,w,h);glEnable(GL_DEPTH_TEST);glEnable(GL_NORMALIZE);
    glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_EXP);glFogfv(GL_FOG_COLOR,sea);glFogf(GL_FOG_DENSITY,.115f);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();
    double top=.09*std::tan(30*rad);glFrustum(-top*w/h,top*w/h,-top,top,.09,55);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glEnable(GL_LIGHTING);glEnable(GL_LIGHT0);glEnable(GL_COLOR_MATERIAL);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE,GL_TRUE);
    const GLfloat torch[]={.16f,.02f,0,1},white[]={.89f,.95f,.94f,1},forward[]={0,0,-1};
    glLightfv(GL_LIGHT0,GL_POSITION,torch);glLightfv(GL_LIGHT0,GL_DIFFUSE,white);
    glLightf(GL_LIGHT0,GL_SPOT_CUTOFF,42);glLightfv(GL_LIGHT0,GL_SPOT_DIRECTION,forward);
    glLightf(GL_LIGHT0,GL_QUADRATIC_ATTENUATION,.012f);glLightModelfv(GL_LIGHT_MODEL_AMBIENT,ambient);
    glRotated(-s.pitch,1,0,0);glRotated(s.yaw,0,1,0);
    glTranslated(-f.player.x,-f.player.y,-f.player.z);
    drawCombatArena(f);
    if(f.flash>.21){
        // Draw the brief spear trail from the projected muzzle to the ray hit.
        glDisable(GL_LIGHTING);glColor3f(.67f,.78f,.69f);
        glBegin(GL_LINES);glVertex3d(f.shotEnd.x,f.shotEnd.y,f.shotEnd.z);
        Vec right{std::cos(s.yaw*rad),0,std::sin(s.yaw*rad)};
        Vec muzzle=f.player+aim(s)*1.14+right*.11+Vec{0,-.11,0};
        glVertex3d(muzzle.x,muzzle.y,muzzle.z);glEnd();glEnable(GL_LIGHTING);
    }
    glDisable(GL_FOG);drawSpeargun(f);drawFightHud(f,w,h);
}
}
int runCombat(){
    if(!glfwInit())return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,2);glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,1);
    auto w=glfwCreateWindow(1280,720,"Wrecklight | Combat prototype",nullptr,nullptr);
    if(!w){glfwTerminate();return 1;}
    glfwMakeContextCurrent(w);glfwSwapInterval(1);Session s;
    glfwSetWindowUserPointer(w,&s);glfwSetInputMode(w,GLFW_CURSOR,GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(w,[](GLFWwindow* win,double x,double y){
        auto& s=session(win);
        if(!s.firstMouse && !s.fight.over()){
            s.yaw+=(x-s.mx)*.11;s.pitch=std::clamp(s.pitch-(y-s.my)*.11,-85.,85.);
        }
        s.firstMouse=false;s.mx=x;s.my=y;
    });
    glfwSetMouseButtonCallback(w,[](GLFWwindow* win,int button,int action,int){
        if(button==GLFW_MOUSE_BUTTON_LEFT && action==GLFW_PRESS)session(win).trigger=true;
    });
    glfwSetKeyCallback(w,[](GLFWwindow* win,int key,int,int action,int){
        if(action!=GLFW_PRESS)return;
        if(key==GLFW_KEY_ESCAPE)glfwSetWindowShouldClose(win,true);
        if(key==GLFW_KEY_ENTER && session(win).fight.over())session(win).restart=true;
    });
    glfwSetWindowFocusCallback(w,[](GLFWwindow* win,int){
        auto& s=session(win);s.firstMouse=true;s.trigger=false;s.resetClock=true;
    });
    double last=glfwGetTime();
    while(!glfwWindowShouldClose(w)){
        glfwPollEvents();int width,height;glfwGetFramebufferSize(w,&width,&height);
        if(!glfwGetWindowAttrib(w,GLFW_FOCUSED) || width<1 || height<1){
            glfwWaitEventsTimeout(.1);last=glfwGetTime();continue;
        }
        double now=glfwGetTime(),dt=s.resetClock?0.:std::clamp(now-last,0.,.1);
        last=now;s.resetClock=false;
        if(s.restart){s=Session{};dt=0;}
        auto down=[&](int key){return glfwGetKey(w,key)==GLFW_PRESS;};
        double front=down(GLFW_KEY_W)-down(GLFW_KEY_S),right=down(GLFW_KEY_D)-down(GLFW_KEY_A);
        double y=s.yaw*rad;
        Vec movement{std::sin(y)*front+std::cos(y)*right,double(down(GLFW_KEY_SPACE)-down(GLFW_KEY_LEFT_CONTROL)),
                     -std::cos(y)*front+std::sin(y)*right};
        s.fight.swim(movement*(3.2*dt/std::max(1.,movement.length())));
        if(s.trigger)s.fight.fire(aim(s));
        s.trigger=false;s.fight.step(dt);
        frame(s,width,height);glfwSwapBuffers(w);
    }
    glfwDestroyWindow(w);glfwTerminate();return 0;
}
