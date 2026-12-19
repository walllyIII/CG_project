#pragma once
#include "scene/mesh_data.hpp"

// M1-E: the torn break that ends the bow piece (deckhouse cut at s = kBreakS, world
// z = +143; the hull shell itself runs on to s = kLength, z = +145).
//   * torn collar over the open shell ring: jagged teeth, peeled/rolled flaps of
//     shell plating thrown outboard, lips folded back into the opening
//   * the full aft face closed from the mud line to above the boat deck: dark kVoid
//     backing behind torn bulkhead shards, vertical T-bar deckhouse ribs
//   * exposed deck stack - C 14 / B 17 / A 19.8 / boat 21 m plus collapsed layers,
//     sagging and staggered, with torn skirts, partial bulkheads, posts and beams,
//     so the break reads as a layer cake of decks (0.3-1.5 m slots between layers)
//   * exposed boilers, slumped walkway and severed steam lines below C deck
//   * exposed transverse hull frames (T-bars at 0.61 m pitch) following the shell
//     curvature, two bare ribs left standing out past the plating, stringers
//   * broken pipes and sagging cable bundles hanging out of the opening
//   * boat-deck bulwark / deckhouse stubs above kBoatDeckY, two big peeled wall
//     panels and plates thrown up off the boat deck (the torn silhouette)
// Geometry is baked in world space from the analytic hull in scene/hull.hpp.
// The large torn plates on the sea bed are built by scene/plates.cpp.
namespace wreckbreak {
// Pass a separate destination for distance-gated fine oxide strands.
MeshData build(MeshData* detail=nullptr);
}
