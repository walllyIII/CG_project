#pragma once
#include "scene/mesh_data.hpp"

// M1: the DSV ARGONAUT, the 3-person submersible that hovers above the pilot and is the
// only big light source down here. Built in LOCAL space, origin at the centre of the
// pressure sphere, +Y up, -Z forward (it looks down at the wreck):
//   * 3.0 m pressure sphere with two viewports (rims + dark glass)
//   * conning-tower hatch, lamp housings and HMI flooding heads below the front
//   * four thruster ducts with shrouds, skids, folded manipulator arms
//   * umbilical cable trailing up out of frame (curving, ~20 m)
// Scene places this mesh with a per-frame model matrix at the Argus light position.
namespace argonaut {
MeshData build();
}
