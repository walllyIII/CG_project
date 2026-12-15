#pragma once
#include "scene/mesh_data.hpp"     // MeshData (rooms.hpp uses it but includes only engine/mesh.hpp)
#include "scene/rooms.hpp"

// M4 interior region 1: the forward cargo hold of the bow piece (v2 section 8, region 1).
//
// Entered only by dropping through the No.2 well-deck hatch (s = 48.9, x = 0, well-deck
// surface y ~ 9.07). The hold is a closed steel box below the well deck:
//   s 40..60 (world z +34..+54), x +-5.5 above the bilge turn (walls taper inboard below
//   it to follow the hull), floor y = -2.2, ceiling y ~ 8.97 (underside of the well deck).
// The drop from the hatch to the floor is ~11.2 m.
//
// Contents: 17 collapsed crate stacks, drifts of mail sacks, the wreck of a 1900s Renault,
// a cargo ladder under the hatch, fallen hatch boards, coal, sediment and debris.
// The pickable safe that stands in the after-starboard corner is NOT part of this mesh:
// pickups are separate draw items owned by scene/artifacts.cpp (artifacts::pickups()). The room
// shell has riveted plate walls with transverse frames + stringers, deck beams, hatch side
// girders, pillars and a torn dark niche in the forward bulkhead (sealed).
//
// Room::portal = the No.2 hatch opening at the ceiling plane, wound CCW as seen from inside
// the hold so the quad normal points down into the room ("wound like the wall").
// Everything is world space and closed except for that hatch quad.
namespace interior_cargo {
Room build();
}