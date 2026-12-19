#pragma once
#include "scene/mesh_data.hpp"
#include "engine/math.hpp"

#include <array>
#include <vector>

// A room can have multiple entrances. Keep the primary portal as the
// navigation target. Visibility and collision use all of the openings.
struct Room {
    MeshData mesh;
    glm::vec4 portal[4]{};
    using Opening=std::array<glm::vec4,4>;
    std::vector<Opening> otherPortals;
    glm::vec3 boundsMin{0.0f};   // room AABB (without the portal opening)
    glm::vec3 boundsMax{0.0f};
    const char* name = "";
    int roomId = 0;              // 1 cargo hold, 2 grand staircase, 3 boiler room, 4 B-64, 5 Marconi
};
