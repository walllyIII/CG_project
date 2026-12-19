#pragma once
#include "scene/mesh_data.hpp"

namespace landing {
// Fictional decorative remains, in the stairwell's world coordinates.
void fascia(MeshData& m,glm::vec3 centre);
void rails(MeshData& m,glm::vec3 top,float run,float rise,int steps,unsigned seed);
void pendant(MeshData& m,glm::vec3 hook,float length);
}
