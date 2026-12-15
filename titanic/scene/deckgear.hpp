#pragma once
#include "scene/mesh_data.hpp"

// M1-B/C: everything bolted to the weather decks of the bow piece.
//   * forecastle: capstans/windlass detail, cowl vents (one fallen), mushroom vents,
//     mooring gear, No.1 hatch coaming and the open trunk below it, breakwater
//   * well deck: No.2 / No.3 cargo hatches blown open (coamings + dark trunks), two
//     cargo-derrick pairs (one boom snapped and lying across the deck), the foremast
//     fallen aft with its crow's nest still on it, wire rigging trailing on the deck
// Geometry is baked in world space using hull::shape helpers.
namespace deckgear {
MeshData build();
}
