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
int DiveGame::count() const {return int(std::count(collected.begin(),collected.end(),true));}
void DiveGame::update(DivePoint eye,DivePoint forward,DivePoint previous,bool swam,bool pick,double time){
    target=-1;
    if(status!=DiveStatus::Playing)return;
    double nearest=1.5;
    for(const auto& item:artifacts()){
        int id=static_cast<int>(item.id);
        if(collected[id]) continue;
        DivePoint ray=item.center-eye;
        double along=ray.dot(forward);
        double discriminant=item.radius*item.radius-(ray-forward*along).dot(ray-forward*along);
        if(discriminant<0 || along<0)continue;
        double hit=std::max(0.,along-std::sqrt(discriminant));
        if(hit<=nearest && !sceneBlocksRay(eye,forward,hit)){target=id;nearest=hit;}
    }
    if(pick && target>=0){
        collected[target]=true;lastFound=target;feedbackUntil=time+2;target=-1;
    }
    // Bookmarks only reposition the camera. Crossing a boundary by swimming
    // advances the objective, even if some artifacts were found beforehand.
    auto entered=[&](DivePoint center,double radius){
        return swam && (previous-center).length()>radius && (eye-center).length()<=radius;
    };
    if(entered({.5,2,-5.7},3.5)) reachedWreck=true;
    if(reachedWreck && count()==3 && entered({-1.5,2.8,10},2.2))status=DiveStatus::Completed;
}
const char* DiveGame::objective() const{
    if(status==DiveStatus::Completed)return "DIVE COMPLETE";
    if(!reachedWreck)return "FOLLOW THE ANCHOR CHAIN TO THE WRECK";
    if(count()==3)return "FOLLOW THE CHAIN BACK TO THE START";
    if(!collected[0])return "FIND THE COMPASS BESIDE THE CHAIN";
    if(!collected[1])return "FIND THE CUP ON THE CARGO CRATE";
    return "FIND THE SEAL IN THE SPILLED CARGO";
}
