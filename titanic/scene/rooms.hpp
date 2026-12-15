#pragma once
#include "scene/mesh_data.hpp"
#include "engine/math.hpp"

// An interior space (v2 M4). Built in world space as one mesh; the only opening is the
// portal quad, so the renderer can cull the whole room when the quad is off-screen and the
// camera is outside the room bounds (portal culling).
struct Room {
    MeshData mesh;               // world space, closed except for the portal
    glm::vec4 portal[4]{};       // entrance quad corners (world), wound like the wall
    glm::vec3 boundsMin{0.0f};   // room AABB (without the portal opening)
    glm::vec3 boundsMax{0.0f};
    const char* name = "";
    int roomId = 0;              // 1 cargo hold, 2 grand staircase, 3 boiler room, 4 B-64, 5 Marconi
};
