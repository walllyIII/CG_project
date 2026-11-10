#include "../src/combat.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
using namespace encounter;
int main(){
    for(int fps:{24,60,120}){
        Fight f;
        f.player={0,2,2.8};f.step(1./fps);assert(f.state==State::Alert);
        f.step(1);assert(f.state==State::Chase);
        int ticks=0;
        while(f.state!=State::Attack && ++ticks<fps*5)f.step(1./fps);
        assert(f.state==State::Attack && f.health==3);
        f.swim({-3,0,0});f.step(.82);assert(f.health==3);
        f.swim({-10,0,0});f.step(.1);assert(f.state==State::Return);
        f.step(6);assert(f.state==State::Patrol);
        f=Fight{};f.player={0,2,2.8};ticks=0;
        while(!f.over() && ++ticks<fps*16)f.step(1./fps);
        assert(f.health==0 && f.enemyHealth==3);
        auto here=f.player;f.swim({3,0,0});f.fire({0,0,-1});
        assert((here-f.player).length()==0 && f.enemyHealth==3);
        f=Fight{};f.fire({0,0,-1});assert(f.enemyHealth==2 && f.shot==Shot::Hit);
        f.fire({0,0,-1});assert(f.enemyHealth==2);
        f.step(.9);f.fire(f.enemy-f.player);f.step(.9);f.fire(f.enemy-f.player);
        assert(f.state==State::Defeated && f.over());
    }
    Fight f;f.player={1.8,1.2,2.55};f.enemy={1.8,1.2,.3};
    f.fire(f.enemy-f.player);assert(f.shot==Shot::Cover && f.enemyHealth==3);
    f.swim({0,0,-3});assert(f.player.z==2.55);
    f.state=State::Attack;f.enemy={1.8,1.2,.6};f.player={1.8,1.2,2.21};f.windup=.01;
    f.step(.02);assert(f.health==3); // inside bite range, opposite sides of cover
    f=Fight{};f.player={0,2,10};f.fire(f.enemy-f.player);assert(f.shot==Shot::Miss);
    f=Fight{};f.fire({1,0,0});assert(f.shot==Shot::Miss);
}
