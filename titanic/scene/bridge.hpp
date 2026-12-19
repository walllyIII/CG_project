#pragma once
#include "scene/mesh_data.hpp"

namespace bridge {
// Forward cantilevers of the superstructure above the well deck.
void forward(MeshData& m,float cHalf,float bHalf,float aHalf);
}
