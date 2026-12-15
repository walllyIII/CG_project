#pragma once
#include "scene/mesh_data.hpp"

// M1-B (forecastle detail): cowl vents (one standing, one toppled), mushroom vents,
// cargo winch drums, deck ladders, hatch-cover wreckage and boat skids.
// The windlass, cables, bitts, breakwater and No.1 hatch are already built by
// scene/fittings.cpp - do not duplicate them.
namespace forecastle {
MeshData build();
}
