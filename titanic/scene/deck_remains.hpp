#pragma once
#include "scene/mesh_data.hpp"
#include "scene/wreck_contact.hpp"

namespace deck_remains {
void append(MeshData& mesh);
wreck_contact::Hit contact(glm::vec3 p);
// Exterior collision height for the collapsed casings, in world space.
// Returns -1e9 away from their footprint. Leave both dive shafts clear.
float top(float x,float z);
}
