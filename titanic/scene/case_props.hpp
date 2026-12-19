#pragma once
#include "scene/case_layout.hpp"
#include "scene/mesh_data.hpp"
#include "scene/geo.hpp"

namespace manifest {
// One draw item per transform or visibility change. All static details
// of the stateroom and the tape desk are part of their own room meshes.
enum class Part { Tag, Key, Tape, Cabinet, Door, Wheel, Insert, Dial0, Dial1, Dial2, Silt, Jewel, Count };
constexpr int parts=int(Part::Count);
MeshData build(Part part);
int roomId(Part part);
void stamp(MeshData& mesh,geo::Frame f,const char* text,float height,float material);
}
