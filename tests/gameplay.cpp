#include "../src/gameplay.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
static bool blocked;
bool sceneBlocksRay(DivePoint,DivePoint,double){return blocked;}
double seabedHeight(double,double){return 0;}
int main(){
    DiveGame game;
    for(int run=0;run<3;++run){
        game=DiveGame{};
        assert(game.count()==0 && !game.reachedWreck);
        for(auto a:artifacts()){
            DivePoint eye=a.center+DivePoint{0,0,1};
            auto aim=[&](DivePoint dir,bool pick){game.update(eye,dir,eye,false,pick,1);};
            aim({0,0,1},true);assert(game.target==-1);
            blocked=true;aim({0,0,-1},true);assert(game.target==-1);
            blocked=false;eye.z+=2;aim({0,0,-1},true);assert(game.target==-1);
            eye.z-=2;aim({0,0,-1},false);assert(game.target==static_cast<int>(a.id));
            int before=game.count();aim({0,0,-1},true);aim({0,0,-1},true);
            assert(game.count()==before+1);
        }
        DivePoint wreck{.5,2,-5.7},start{-1.5,2.8,10};
        game.update(wreck,{0,0,-1},start,false,false,2);assert(!game.reachedWreck);
        game.update(wreck,{0,0,-1},start,true,false,3);assert(game.reachedWreck);
        game.update(start,{0,0,-1},wreck,false,false,4);assert(game.status==DiveStatus::Playing);
        game.update(start,{0,0,-1},wreck,true,false,5);assert(game.status==DiveStatus::Playing);
        assert(game.chest==ChestState::Locked && game.lidAngle==0 && !game.pearlRecovered);
        DivePoint top=pearlSite()+DivePoint{0,1,0},down{0,-1,0};
        double time=6;
        auto press=[&](DivePoint eye,bool pick=true){game.update(eye,down,eye,false,pick,time+=.05);};
        if(run%2==0){
            press(top);assert(game.inspectedLock && game.chest==ChestState::Locked && game.count()==3);
        }
        press(keySite()+DivePoint{0,1,0});assert(game.chest==ChestState::Unlockable);
        blocked=true;press(top);assert(game.chest==ChestState::Unlockable);blocked=false;
        press(top);assert(game.chest==ChestState::Opening);
        press(top);assert(game.count()==3 && game.chest==ChestState::Opening);
        auto closedLid=chestBoards(0).back();
        assert(game.chestOverlap(closedLid.center,.04)>0);
        for(int frame=0;frame<35;++frame)press(top+DivePoint{0,.55,.45},false);
        assert(game.chest==ChestState::Opened && game.chestOverlap(closedLid.center,.04)==0);
        assert(game.chestOverlap(chestBoards(game.lidAngle).back().center,.04)>0);
        DivePoint behind=chestSite()+DivePoint{0,.20,.95};
        game.update(behind,{0,0,-1},behind,false,true,time+=.05);
        assert(!game.pearlRecovered); // front wall occludes the pearl
        press(top,false);assert(game.target==Pearl);
        press(top);press(top);assert(game.count()==4 && game.pearlRecovered);
        game.update(start,{0,0,-1},wreck,true,false,time+1);assert(game.status==DiveStatus::Completed);
    }
}
