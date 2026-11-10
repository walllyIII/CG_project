#include "combat.h"
namespace encounter {
namespace {
Vec normalized(Vec v){return v*(1./std::max(1e-8,v.length()));}
double intersectBox(Vec from,Vec direction,double range,double margin=0){
    Vec p=from-cover;
    double first=0,last=range;
    auto slab=[&](double x,double d,double h){
        h+=margin;
        if(std::abs(d)<1e-9)return std::abs(x)<=h;
        double a=(-h-x)/d,b=(h-x)/d;
        first=std::max(first,std::min(a,b));last=std::min(last,std::max(a,b));
        return first<=last;
    };
    if(slab(p.x,direction.x,halfCover.x) && slab(p.y,direction.y,halfCover.y) &&
       slab(p.z,direction.z,halfCover.z))return first;
    return range+1;
}
bool clear(Vec from,Vec to,double margin=0){
    Vec v=to-from;
    return intersectBox(from,normalized(v),v.length(),margin)>v.length();
}
void slide(Vec& p,Vec d,double radius){
    auto advance=[&](double& axis,double step,double low,double high){
        Vec old=p;axis=std::clamp(axis+step,low,high);
        if(!clear(old,p,radius))p=old;
    };
    advance(p.x,d.x,-10,10);advance(p.y,d.y,.55,6);advance(p.z,d.z,-12,12);
}
}
void Fight::swim(Vec delta){if(!over())slide(player,delta,.27);}
void Fight::fire(Vec aim){
    if(over() || reload>0 || aim.length()<.001)return;
    aim=normalized(aim);reload=.82;flash=.32;shot=Shot::Miss;
    // Intersect the oriented spindle of the fish, from snout to tail joint.
    Vec p=player-enemy;
    auto metric=[&](Vec a,Vec b){return a.dot(b)/(.31*.31)+
        a.dot(heading)*b.dot(heading)*(1./(.84*.84)-1./(.31*.31));};
    double a=metric(aim,aim),b=metric(p,aim),c=metric(p,p)-1,disc=b*b-a*c;
    double range=8.5,wall=intersectBox(player,aim,range);
    shotEnd=player+aim*std::min(range,wall);
    if(wall<=range)shot=Shot::Cover;
    if(disc<0)return;
    double hit=std::max(0.,(-b-std::sqrt(disc))/a);
    if((-b+std::sqrt(disc))/a<0 || hit>range || hit>=wall)return;
    shot=Shot::Hit;shotEnd=player+aim*hit;
    if(--enemyHealth==0){state=State::Defeated;return;}
    if(state==State::Patrol || state==State::Return){state=State::Alert;windup=.55;}
}
void Fight::step(double seconds){
    if(over() || seconds<=0)return;
    // Small steps keep attack timing and movement stable across render rates.
    if(seconds>.025){
        int n=int(std::ceil(seconds/.025));for(int i=0;i<n && !over();++i)step(seconds/n);
        return;
    }
    clock+=seconds;reload=std::max(0.,reload-seconds);flash=std::max(0.,flash-seconds);
    hurt=std::max(0.,hurt-seconds);biteCooldown=std::max(0.,biteCooldown-seconds);
    Vec gap=player-enemy;double distance=gap.length();
    bool visible=clear(enemy,player),inRange=(player-home).length()<8.2;
    auto steer=[&](Vec goal,double speed){
        Vec dir=normalized(goal-enemy);
        if(!clear(enemy,goal,.33)){
            // The solitary obstruction has open water above it.
            if(enemy.y<3.0)dir={0,1,0};else dir=normalized({dir.x,0,dir.z});
        }
        if(dir.length()>.5)heading=dir;
        slide(enemy,dir*std::min(speed*seconds,(goal-enemy).length()),.32);
    };
    if(state!=State::Patrol && state!=State::Return && (!inRange || distance>8.6)){
        state=State::Return;windup=0;
    }
    switch(state){
    case State::Patrol:
        if(distance<5.4 && visible){state=State::Alert;windup=.75;}
        else steer(home+Vec{1.45*std::sin(clock*.52),.15*std::sin(clock),.65*std::cos(clock*.52)},.85);
        break;
    case State::Alert:
        heading=normalized(gap);windup-=seconds;
        if(windup<=0)state=State::Chase;
        break;
    case State::Chase:
        if(distance<=1.45 && visible && biteCooldown<=0){
            state=State::Attack;windup=.8;heading=normalized(gap);
        }else if(distance>1.12)steer(player,2.05);
        break;
    case State::Attack:
        windup-=seconds;
        if(windup<=0){
            if(distance<=1.65 && visible){--health;hurt=.42;}
            biteCooldown=1.45;state=State::Chase;
        }
        break;
    case State::Return:
        steer(home,1.65);if((enemy-home).length()<.12)state=State::Patrol;
        break;
    case State::Defeated:break;
    }
}
}
