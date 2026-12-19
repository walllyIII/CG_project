#pragma once
#include "scene/mesh_data.hpp"
#include <cstddef>

// Side elevation detail only. The volumes remain sealed, apart from
// the independently cut B-64 opening owned by the stateroom mesh.
namespace promenade {
struct Bay {
    glm::vec3 foot, across, out; // origin at first sill corner, across spans the whole opening
    float height, station;
    bool upper;
};
void corrosion(MeshData* batch, const Bay& bay);
float recession(const Bay& bay);
void frame(MeshData& mesh, const Bay& bay, float depth);
glm::vec3 bend(glm::vec3 p, float side);
void damage(MeshData& mesh, std::size_t first, float side);
}
