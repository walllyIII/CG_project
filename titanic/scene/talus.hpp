#pragma once
#include "scene/mesh_data.hpp"

namespace talus {
// A local 5 cm atlas covers the fallen galleries on both sides. Stored
// interleaved: steel contact and a wider plume of precipitated oxides.
constexpr int density=20, width=80*density, height=100*density;
constexpr float minX=-40.f, minZ=55.f;
constexpr float sizeX=float(width)/density, sizeZ=float(height)/density;
// In surface.vert the offset marks loose pieces that sink with the mud
// but keep their own fragment material and hard normals.
constexpr float loose=32.f;
struct Field {
    std::vector<uint8_t> pixels;
    MeshData rubble;
};
Field build(const MeshData& displaced);
} // namespace talus
