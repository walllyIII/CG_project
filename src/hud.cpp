#include "combat.h"
#include "gameplay.h"
#include "shader.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <string>
namespace {
// Five columns per glyph, low bit at the top. The atlas fits one texture row.
constexpr char letters[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/: -";
constexpr unsigned char columns[][5]={
 {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
 {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
 {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
 {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
 {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
 {7,8,112,8,7},{97,81,73,69,67},{62,81,73,69,62},{0,66,127,64,0},
 {66,97,81,73,70},{33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},
 {60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},
 {32,16,8,4,2},{0,0,36,0,0},{0,0,0,0,0},{8,8,8,8,8}
};
GLuint font(){
    static GLuint tex=0;
    if(tex)return tex;
    unsigned char alpha[8][256]={};
    for(unsigned i=0;i<sizeof(letters)-1;++i)
        for(int x=0;x<5;++x)for(int y=0;y<7;++y)
            alpha[y][i*6+x]=(columns[i][x]&(1<<y))?255:0;
    glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,256,8,0,GL_ALPHA,GL_UNSIGNED_BYTE,alpha);
    return tex;
}
void label(const std::string& str,float x,float y,float size){
    glBegin(GL_QUADS);
    for(char ch:str){
        auto glyph=std::find(letters,letters+sizeof(letters)-1,ch)-letters;
        float u=glyph*6/256.f,v=u+5/256.f;
        glTexCoord2f(u,0);glVertex2f(x,y);glTexCoord2f(v,0);glVertex2f(x+5*size,y);
        glTexCoord2f(v,.875f);glVertex2f(x+5*size,y+7*size);
        glTexCoord2f(u,.875f);glVertex2f(x,y+7*size);
        x+=6*size;
    }
    glEnd();
}
}
void drawDiveHud(const DiveGame& game,int w,int h,double time,bool hasSlot,const std::string& notice){
    GLint previousProgram=0;glGetIntegerv(0x8B8D,&previousProgram); // GL_CURRENT_PROGRAM
    shader::bind(0);
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT|GL_TRANSFORM_BIT);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,w,h,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
    float s=std::max(1.f,std::min(w/600.f,h/350.f));
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,font());
    if(game.status==DiveStatus::Preparing){
        float x=w*.5f-96*s,y=h*.46f;
        glDisable(GL_TEXTURE_2D);glColor4f(.015f,.045f,.06f,.94f);
        glRectf(x-12*s,y-14*s,x+240*s,y+86*s);
        glEnable(GL_TEXTURE_2D);glColor4f(.85f,.96f,.94f,1);
        label("CHOOSE YOUR DIVE",x,y,s*1.4f);
        label("ENTER - FREE EXPLORATION",x,y+22*s,s);
        label("O - OXYGEN CHALLENGE",x,y+35*s,s);
        glColor4f(.55f,.76f,.76f,1);
        if(hasSlot){
            label("F9 - CONTINUE SAVED DIVE",x,y+50*s,s);
            label("NEW DIVES REPLACE THE SAVE",x,y+67*s,s);
        }else label("3 MIN OF AIR / 1 SPARE AT ENTRY",x,y+51*s,s);
    }else{
        glColor4f(.82f,.94f,.90f,1);label("ARTIFACTS: "+std::to_string(game.count())+"/4",10*s,10*s,s);
        label(game.objective(),10*s,22*s,s);
        label("RECOVERY "+std::to_string(game.questStep())+"/4   J - LOG",w-156*s,10*s,s);
        if(game.journalOpen){
            float x=w-204*s,y=24*s;
            glDisable(GL_TEXTURE_2D);glColor4f(.012f,.035f,.043f,.92f);
            glRectf(x-4*s,y-3*s,w-5*s,y+80*s);
            glEnable(GL_TEXTURE_2D);
            auto row=[&](const char* title,bool done,int line){
                glColor4f(.75f,.90f,.86f,1);
                label(std::string(done?"OK  ":"-   ")+title,x,y+line*12*s,s);
            };
            row("LOCATE THE WRECK",game.reachedWreck,0);
            row("RECOVER THREE LOOSE RELICS",game.collected[0]&&game.collected[1]&&game.collected[2],1);
            row("OPEN CHEST AND RECOVER PEARL",game.pearlRecovered,2);
            row("RETURN - RECOVERY MANIFEST",game.manifest,3);
            row("OPTIONAL - VISIT SEAGRASS BED",game.surveyNote,4);
            label("F5 SAVE   F9 LOAD",x,y+65*s,s);
        }
        if(game.oxygen.enabled){
            int seconds=int(std::ceil(game.oxygen.remaining/OxygenTank::usePerSecond));
            bool low=game.oxygen.remaining<=OxygenTank::lowLevel;
            float left=10*s,top=h-20*s,right=left+110*s;
            glDisable(GL_TEXTURE_2D);glColor4f(.03f,.08f,.10f,.90f);
            glRectf(left-s,top-s,right+s,top+6*s);
            if(low)glColor4f(1.f,.59f,.24f,1);else glColor4f(.46f,.86f,.84f,1);
            glRectf(left,top,left+110*s*float(game.oxygen.remaining/OxygenTank::capacity),top+5*s);
            glEnable(GL_TEXTURE_2D);
            std::string timer=std::to_string(seconds/60)+":"+(seconds%60<10?"0":"")+std::to_string(seconds%60);
            label((low?"LOW OXYGEN  ":"OXYGEN  ")+timer,left,top-12*s,s);
            if(game.oxygen.remaining<=0 && game.status==DiveStatus::Playing){
                glColor4f(1.f,.44f,.27f,1);
                label("OUT OF AIR - "+std::to_string(int(std::ceil(game.oxygen.grace)))+" SEC",left,top-25*s,s);
            }else if(low && game.status==DiveStatus::Playing){
                label(game.oxygen.spare?"SPARE AT ENTRY - FOLLOW THE CHAIN":"SPARE TANK USED",left,top-25*s,s);
            }
        }
        glColor4f(.82f,.94f,.90f,1);
        if(game.paused)label("PAUSED - PRESS P TO RESUME",10*s,34*s,s);
        else if(game.status!=DiveStatus::Playing)label(game.manifest?"MANIFEST RECORDED - ENTER FOR MENU":"ENTER - CHOOSE NEXT DIVE",10*s,34*s,s);
        else{
            if(time<game.feedbackUntil)
                label(game.feedback,10*s,34*s,s);
            if(game.target>=0){
                std::string prompt=game.prompt();
                float left=w*.5f-3*s*prompt.size(),top=h*.5f+13*s;
                glDisable(GL_TEXTURE_2D);glColor4f(.012f,.035f,.043f,.79f);
                glRectf(left-3*s,top-3*s,w-left+3*s,top+10*s);
                glEnable(GL_TEXTURE_2D);glColor4f(.88f,.97f,.95f,1);
                label(prompt,left,top,s);
                if(game.oxygen.holdProgress>0){
                    glDisable(GL_TEXTURE_2D);
                    float fraction=float(game.oxygen.holdProgress/OxygenTank::swapSeconds);
                    glRectf(left,top+11*s,left+(w-2*left)*fraction,top+13*s);
                    glEnable(GL_TEXTURE_2D);
                }
            }
            glDisable(GL_TEXTURE_2D);glColor4f(.80f,.96f,.9f,.84f);
            glRectf(w*.5f-2*s,h*.5f-.5f*s,w*.5f+2*s,h*.5f+.5f*s);
            glRectf(w*.5f-.5f*s,h*.5f-2*s,w*.5f+.5f*s,h*.5f+2*s);
        }
    }
    if(!notice.empty()){
        glEnable(GL_TEXTURE_2D);glColor4f(.96f,.84f,.56f,1);
        label(notice,10*s,h-64*s,s);
    }
    glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopMatrix();
    glMatrixMode(GL_PROJECTION);glPopMatrix();glPopAttrib();shader::bind(previousProgram);
}
void drawFightHud(const encounter::Fight& f,int w,int h){
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,w,h,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT);
    glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    float s=std::max(1.f,std::min(w/640.f,h/360.f));
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,font());
    glColor3f(.83f,.93f,.88f);
    label("DIVER  "+std::to_string(f.health)+"/3",12*s,12*s,s);
    label("BARRACUDA  "+std::to_string(f.enemyHealth)+"/3",12*s,24*s,s);
    if(f.over()){
        label(f.health?"ENCOUNTER CLEARED":"DIVER DOWN",w*.5f-63*s,h*.44f,1.5*s);
        label("ENTER - RETRY   ESC - EXIT",w*.5f-78*s,h*.5f,s);
    }else{
        const char* cue=nullptr;
        if(f.hurt>0)cue="BITTEN - SWIM CLEAR";
        else if(f.state==encounter::State::Attack)cue="BITE INCOMING - BACK AWAY";
        else if(f.state==encounter::State::Alert)cue="PREDATOR ALERT";
        if(cue){glColor3f(1,.57f,.35f);label(cue,12*s,38*s,s);}
        glColor3f(.83f,.93f,.88f);
        label(f.reload>0?"RELOADING":"SPEARGUN READY",12*s,h-29*s,s);
        label("LEFT CLICK - FIRE   WASD - SWIM   SPACE / CTRL - DEPTH",12*s,h-17*s,s);
        if(f.flash>0)label(f.shot==encounter::Shot::Hit?"HIT":(f.shot==encounter::Shot::Cover?"BLOCKED":"MISS"),w*.5f-14*s,h*.5f+12*s,s);
        glDisable(GL_TEXTURE_2D);
        glRectf(w*.5f-3*s,h*.5f-s*.45,w*.5f+3*s,h*.5f+s*.45);
        glRectf(w*.5f-.45*s,h*.5f-3*s,w*.5f+.45*s,h*.5f+3*s);
    }
    glPopAttrib();glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
}
