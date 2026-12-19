#pragma once
#include "scene/mesh_data.hpp"

namespace washstand {
// Positions are in the stateroom frame, applied once in interior_b64::build.
void slab(MeshData& m);
void china(MeshData& m);
void remnants(MeshData& m);
} // namespace washstand
