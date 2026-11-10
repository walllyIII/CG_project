#pragma once
#include "scene/mesh_data.hpp"

namespace railings {
// Instanced stanchions (1.5 m spacing, 3 horizontal rails) along the forecastle
// deck edge. A deliberate 8 m gap is left on the starboard (+X) side to match the
// 2024 expedition finding of a collapsed bow railing section.
MeshData build();
}
