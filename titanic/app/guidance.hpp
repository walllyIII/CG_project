#pragma once
#include "engine/math.hpp"

class Gameplay;
struct Bearing {
    glm::vec3 position{0};
    const char* label=nullptr;
};

// The next passage, or a visible contact once inside the right room.
// Coordinates refer to the diver's eye. No assistance is applied to motion.
Bearing diveBearing(const Gameplay& game,bool side,glm::vec3 eye,glm::vec3 tender,bool refit=false);
