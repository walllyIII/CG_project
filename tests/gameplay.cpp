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
        game.update(start,{0,0,-1},wreck,true,false,5);assert(game.status==DiveStatus::Completed);
    }
}
