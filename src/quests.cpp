#include "gameplay.h"

void DiveGame::advanceQuest(DivePoint previous,DivePoint eye,bool swam,double time){
    // Bookmarks only reposition the camera. Crossing a boundary by swimming
    // advances the objective, even if some artifacts were found beforehand.
    auto entered=[&](DivePoint center,double radius){
        return swam && (previous-center).length()>radius && (eye-center).length()<=radius;
    };
    if(!surveyNote && entered({-2.48,1.07,-1.60},1.15)){
        surveyNote=true;feedback="SEAGRASS FIELD NOTE RECORDED";feedbackUntil=time+2.8;
    }
    if(entered({.5,2,-5.7},3.5)) reachedWreck=true;
    if(questStep()==4 && entered({-1.5,2.8,10},2.2)){
        manifest=true;status=DiveStatus::Completed;
    }
}
int DiveGame::questStep() const{
    if(!reachedWreck)return 1;
    if(!collected[0] || !collected[1] || !collected[2])return 2;
    if(!pearlRecovered)return 3;
    return 4;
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
