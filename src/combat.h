#pragma once
#include "shoal.h"

namespace encounter {
using Vec=wildlife::Vec;
enum class State { Patrol, Alert, Chase, Attack, Return, Defeated };
enum class Shot { None, Hit, Miss, Cover };
inline constexpr Vec home{0,2,-2}, cover{1.8,1.1,1.4}, halfCover{.9,1.1,.8};
struct Fight {
    Vec player{0,2,5.8},enemy=home,heading{1,0,0};
    int health=3,enemyHealth=3;
    State state=State::Patrol;
    Shot shot=Shot::None;
    Vec shotEnd{};
    double clock=0,windup=0,biteCooldown=0,reload=0,flash=0,hurt=0;
    bool over() const {return health==0 || enemyHealth==0;}
    void swim(Vec delta);
    void fire(Vec aim);
    void step(double seconds);
};
}
