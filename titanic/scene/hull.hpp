#pragma once
#include "scene/mesh_data.hpp"

namespace hull {
// Procedural bow section of RMS Titanic, deck houses included:
//   * 14 station sections lofted from stem to break (s = 0 .. 140 m, +Z aft)
//   * raked stem, forecastle deck (0-45 m), well deck (45-60 m, -3 m),
//     bridge/superstructure blocks aft of 60 m
// World axes: metres, Y up, bow faces -Z (north). Stem head top at ~(0, 12, -6),
// forefoot buried to y ~ -18 at z ~ 0. Railing gap on the starboard (+X) side.
MeshData buildBow();
}
