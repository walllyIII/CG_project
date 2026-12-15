#pragma once
#include "scene/mesh_data.hpp"

// W5: the 360 m debris trail that leads from the torn break (z ~ +145) toward the
// stern section (z +520). Everything is baked in world space and grounded/half
// buried on noise::seabedHeight, with a deterministic seed.
//
// Content (v2 section 5.5):
//   * 5 single-ended boilers (4.8 m dia, 6.1 m long, three furnace doors) in a line
//   * hundreds of small coal heaps
//   * stacks of porcelain plates stuck in the mud, wine bottles, teacups
//   * portholes, Welin davits, cast-iron radiators, tile floor slabs, bathtubs,
//     suitcases, pairs of shoes
//   * the safe (side-quest target), the ship's bell, propeller-blade fragments
//   * sediment rims + drag-mark ridges around the large pieces (the pushed-up mud
//     that reads as a depression without cutting the seabed mesh)
// scene/scene.cpp appends this MeshData into the wreck mesh (or a separate debris
// item) - the Lead wires it.
namespace debris_field {
MeshData build();
}
