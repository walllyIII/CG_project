#pragma once
#include "scene/mesh_data.hpp"
#include "engine/math.hpp"

#include <string>
#include <vector>

// ===========================================================================
// W4 pickup artifacts (v2 M5 quest chain items).
//
// Each pickup is a SEPARATE mesh (never merged into the wreck or into an interior
// room mesh) so the gameplay system can remove it from the draw list once it has been
// collected. The meshes are baked in WORLD space (like every other scene builder), so the
// scene can draw each one as its own DrawItem with an identity model; `position` is kept as
// the interaction anchor for the quest system.
//
// The registry is ordered: the four main-line items first, then the side-quest safe.
// id is the stable save-game key; name is the HUD/loot display name; radius is the
// interaction sphere around position (metres).
//
// Positions (world, metres, Y up):
//   ship_bell         interior_stairs::keyItemPosition()      (1.00, 18.05,  89.10)
//   boiler_nameplate  interior_boiler::nameplatePos()         (1.30,  9.45, 122.63)
//   marconi_coil      placeholder until scene/interior_marconi.cpp exports its one
//   compass_binnacle  compass platform top at s = 144         (-3.15, 22.79, 138.15)
//   safe              forward cargo hold, after-starboard     (4.05, -1.47,  52.60)
// ===========================================================================
namespace artifacts {

struct Pickup {
    std::string id;
    std::string name;
    glm::vec3 position{0.0f};
    float radius = 1.0f;
    MeshData mesh;
};

std::vector<Pickup> pickups();

}  // namespace artifacts