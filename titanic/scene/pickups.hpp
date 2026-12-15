#pragma once
#include "engine/math.hpp"
#include "scene/mesh_data.hpp"

#include <vector>

// A collectable artifact (W4 mainline 4 items + side quest). scene/artifacts.cpp builds
// separate meshes (NOT merged into the room/wreck meshes) so the gameplay system can hide
// one after collection. World space, metres.
struct PickupBuild {
    MeshData mesh;
    glm::vec3 position{0.0f};   // centre of the item, for the interaction radius
    float radius = 0.35f;
    int id = 0;                 // 1 bell, 2 boiler nameplate, 3 telegraph coil, 4 compass binnacle,
                                // 10 safe, 11 brass key, 12 pocket watch
    const char* name = "";
    bool sideQuest = false;
};

namespace artifacts {
std::vector<PickupBuild> build();
}
