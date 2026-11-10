#include "gameplay.h"
#include <algorithm>
#include <cmath>

double seabedHeight(double x,double z);
const std::array<Artifact,3>& artifacts(){
    static const std::array<Artifact,3> items={{
        {Relic::Compass,"BRASS COMPASS",{-2.32,seabedHeight(-2.32,2.6)+.10,2.6},.17},
        {Relic::Cup,"SILVER CUP",{2.18,seabedHeight(2.18,-6.15)+.80,-6.15},.14},
        {Relic::Seal,"CAPTAINS SEAL",{1.28,seabedHeight(1.28,-5.02)+.12,-5.02},.15}
    }};
    return items;
}
DivePoint chestSite(){
    static const DivePoint site{-1.62,seabedHeight(-1.62,-3.10),-3.10};
    return site;
}
DivePoint supplySite(){
    static const DivePoint site{-1.1,seabedHeight(-1.1,7.8),7.8};
    return site;
}
DivePoint keySite(){
    static const DivePoint site{-.84,seabedHeight(-.84,1.8)+.09,1.8};
    return site;
}
DivePoint pearlSite(){return chestSite()+DivePoint{0,.20,.02};}
namespace {
DivePoint tiltX(DivePoint v,double a){
    return {v.x,std::cos(a)*v.y-std::sin(a)*v.z,std::sin(a)*v.y+std::cos(a)*v.z};
}
double overlap(const ChestBoard& board,DivePoint p,double radius){
    DivePoint q=tiltX(p-board.center,-board.tilt);
    DivePoint d{std::max(0.,std::abs(q.x)-board.half.x),std::max(0.,std::abs(q.y)-board.half.y),
                std::max(0.,std::abs(q.z)-board.half.z)};
    return std::max(0.,radius-d.length());
}
// Slab intersection in board coordinates, including the moving lid.
double boardHit(const ChestBoard& board,DivePoint eye,DivePoint forward){
    DivePoint p=tiltX(eye-board.center,-board.tilt),d=tiltX(forward,-board.tilt);
    double near=0,far=1.5;
    auto slab=[&](double origin,double direction,double half){
        if(std::abs(direction)<1e-9)return std::abs(origin)<=half;
        double a=(-half-origin)/direction,b=(half-origin)/direction;
        near=std::max(near,std::min(a,b));far=std::min(far,std::max(a,b));
        return near<=far;
    };
    if(slab(p.x,d.x,board.half.x) && slab(p.y,d.y,board.half.y) && slab(p.z,d.z,board.half.z))return near;
    return 2.;
}
}
std::array<ChestBoard,6> chestBoards(double angle){
    DivePoint p=chestSite();
    DivePoint hinge=p+DivePoint{0,.44,-.29};
    return {{{p+DivePoint{0,.04,0},{.46,.055,.30},0},
             {p+DivePoint{0,.25,.27},{.46,.19,.03},0},
             {p+DivePoint{0,.25,-.27},{.46,.19,.03},0},
             {p+DivePoint{.43,.25,0},{.03,.19,.24},0},
             {p+DivePoint{-.43,.25,0},{.03,.19,.24},0},
             {hinge+tiltX({0,.04,.29},-angle),{.47,.04,.31},-angle}}};
}
double DiveGame::chestOverlap(DivePoint p,double r) const{
    if(oxygen.enabled && (p-supplySite()).length()<1.5+r)
        return overlap({supplySite()+DivePoint{0,.32,0},{.46,.34,.28},0},p,r);
    if((p-chestSite()).length()>1.6+r)return 0;
    double depth=0;
    for(auto board:chestBoards(lidAngle))depth=std::max(depth,overlap(board,p,r));
    return depth;
}
int DiveGame::count() const {return int(std::count(collected.begin(),collected.end(),true))+int(pearlRecovered);}
std::string DiveGame::prompt() const{
    if(target==Supply)return oxygen.spare?"HOLD E TO CHANGE TANK":"SUPPLY CASE EMPTY";
    if(target==CabinKey)return "PRESS E TO TAKE THE BRASS KEY";
    if(target==Lockbox)return chest==ChestState::Locked?"PRESS E TO INSPECT LOCK":"PRESS E TO UNLOCK CHEST";
    if(target==Pearl)return "PRESS E TO TAKE THE BLACK PEARL";
    return target>=0?std::string("PRESS E TO COLLECT ")+artifacts()[target].name:"";
}
void DiveGame::restart(){
    *this=DiveGame{};
}
void DiveGame::begin(bool challenge){
    if(status!=DiveStatus::Preparing)return;
    oxygen.enabled=challenge;
    status=DiveStatus::Playing;
}
void DiveGame::update(DivePoint eye,DivePoint forward,DivePoint previous,bool swam,bool pick,double time,bool holding){
    target=-1;
    double elapsed=lastUpdate<0?0:std::max(0.,time-lastUpdate);
    lastUpdate=time;
    if(status!=DiveStatus::Playing || paused)return;
    // Only the moving lid needs a capped step for its collision sweep.
    double dt=std::min(elapsed,.10);
    if(chest==ChestState::Opening){
        constexpr double openAngle=1.82;
        double next=std::min(openAngle,lidAngle+dt*1.46);
        if(overlap(chestBoards(next).back(),eye,.35)<=overlap(chestBoards(lidAngle).back(),eye,.35)){
            lidAngle=next;
            if(next==openAngle)chest=ChestState::Opened;
        }
    }
    double nearest=1.5;
    double woodHit=2.;
    if((eye-chestSite()).length()<2.6){
        for(auto board:chestBoards(lidAngle))woodHit=std::min(woodHit,boardHit(board,eye,forward));
        if(woodHit<=nearest && !sceneBlocksRay(eye,forward,woodHit) &&
           (chest==ChestState::Locked || chest==ChestState::Unlockable))target=Lockbox;
        nearest=std::min(nearest,woodHit);
    }
    auto select=[&](int id,DivePoint center,double radius){
        DivePoint ray=center-eye;
        double along=ray.dot(forward);
        DivePoint side=ray-forward*along;
        double disc=radius*radius-side.dot(side);
        if(disc<0 || along<0)return;
        double hit=std::max(0.,along-std::sqrt(disc));
        if(hit<=nearest && !sceneBlocksRay(eye,forward,hit)){target=id;nearest=hit;}
    };
    for(const auto& item:artifacts()){
        int id=static_cast<int>(item.id);
        if(!collected[id])select(id,item.center,item.radius);
    }
    if(chest==ChestState::Locked)select(CabinKey,keySite(),.16);
    if(chest==ChestState::Opened && !pearlRecovered)select(Pearl,pearlSite(),.09);
    if(oxygen.enabled){
        const double station=boardHit({supplySite()+DivePoint{0,.32,0},{.46,.34,.28},0},eye,forward);
        if(station<=nearest && !sceneBlocksRay(eye,forward,station))target=Supply;
        const double untilFailure=oxygen.remaining/OxygenTank::usePerSecond+oxygen.grace;
        if(target==Supply && holding && oxygen.spare && oxygen.remaining<OxygenTank::capacity){
            if(oxygen.holdStart<0)oxygen.holdStart=time;
            oxygen.holdProgress=std::max(0.,time-oxygen.holdStart);
        }else oxygen.cancelSwap();

        // Resolve both deadlines on the active clock, even across a slow frame.
        double drainTime=elapsed;
        if(oxygen.holdProgress>=OxygenTank::swapSeconds){
            double afterSwap=oxygen.holdProgress-OxygenTank::swapSeconds;
            if(elapsed-afterSwap<untilFailure){
                oxygen.remaining=OxygenTank::capacity;oxygen.grace=OxygenTank::graceSeconds;
                oxygen.spare=false;oxygen.cancelSwap();drainTime=afterSwap;
                feedback="FRESH TANK FITTED";feedbackUntil=time+2.8;
            }
        }
        double airSeconds=oxygen.remaining/OxygenTank::usePerSecond;
        oxygen.remaining=std::max(0.,(airSeconds-drainTime)*OxygenTank::usePerSecond);
        oxygen.grace=std::max(0.,oxygen.grace-std::max(0.,drainTime-airSeconds));
        if(oxygen.grace<=1e-8){
            oxygen.grace=0;oxygen.cancelSwap();status=DiveStatus::Failed;target=-1;return;
        }
    }
    if(pick && target>=0 && target!=Supply){
        if(target==CabinKey){
            chest=ChestState::Unlockable;feedback="BRASS KEY RECOVERED";
        }else if(target==Lockbox){
            if(chest==ChestState::Locked){inspectedLock=true;feedback="LOCKED - FIND THE KEY BESIDE THE CHAIN";}
            else {chest=ChestState::Opening;feedback="KEY USED - LID OPENING";}
        }else if(target==Pearl){
            pearlRecovered=true;feedback="BLACK PEARL RECOVERED";
        }else{
            collected[target]=true;feedback=artifacts()[target].name;
        }
        feedbackUntil=time+2.8;target=-1;
    }
    // Bookmarks only reposition the camera. Crossing a boundary by swimming
    // advances the objective, even if some artifacts were found beforehand.
    auto entered=[&](DivePoint center,double radius){
        return swam && (previous-center).length()>radius && (eye-center).length()<=radius;
    };
    if(entered({.5,2,-5.7},3.5)) reachedWreck=true;
    if(reachedWreck && count()==4 && entered({-1.5,2.8,10},2.2))status=DiveStatus::Completed;
}
const char* DiveGame::objective() const{
    if(status==DiveStatus::Failed)return "OUT OF OXYGEN - DIVE ENDED";
    if(status==DiveStatus::Completed)return "DIVE COMPLETE";
    if(inspectedLock && chest==ChestState::Locked)return "FIND THE KEY ON THE SAND BESIDE THE CHAIN";
    if(chest==ChestState::Unlockable)return "OPEN THE CHEST LEFT OF THE CARGO";
    if(chest==ChestState::Opening)return "GIVE THE LID ROOM TO OPEN";
    if(chest==ChestState::Opened && !pearlRecovered)return "LOOK INTO THE CHEST FOR THE PEARL";
    if(!reachedWreck)return "FOLLOW THE ANCHOR CHAIN TO THE WRECK";
    if(count()==4)return "FOLLOW THE CHAIN BACK TO THE START";
    if(!collected[0])return "FIND THE COMPASS BESIDE THE CHAIN";
    if(!collected[1])return "FIND THE CUP ON THE CARGO CRATE";
    if(!collected[2])return "FIND THE SEAL IN THE SPILLED CARGO";
    return "FIND THE BRASS KEY BESIDE THE CHAIN";
}
