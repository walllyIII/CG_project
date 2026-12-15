#pragma once
#include "scene/mesh_data.hpp"

namespace seabed {
// 400 m x 400 m sediment plain, 512 x 512 grid, fBm + bow impact mound.
// UVs are world-space (metres) so the surface shader can triplanar-map at 1 m scale.
MeshData build();
}
