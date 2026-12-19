#pragma once
#include "scene/mesh_data.hpp"

namespace wireless {
// All dimensions are in metres. The coil and code slip remain separate pickups.
void transmitter(MeshData& m,float top);
void recorder(MeshData& m,float top);
}
