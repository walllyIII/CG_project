#pragma once
#include "scene/mesh_data.hpp"

// M1-A hull trim: the 14 strake lap seams as real 3D ledges, plus the brass porthole
// rims (protruding 4 cm) with dark interiors for the rows that the bow piece keeps.
// The shader already paints strakes/rivets/portholes; this adds the real geometry relief
// that catches grazing light at close range.
namespace hulltrim {
MeshData build(MeshData* crust=nullptr);
}
