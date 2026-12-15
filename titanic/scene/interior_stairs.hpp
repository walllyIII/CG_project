#pragma once
#include "scene/rooms.hpp"

// ===========================================================================
// W3 interior area 2: the first-class Grand Staircase well of the bow piece.
//
// The player drops in through the collapsed glass dome above the boat deck (the only
// opening in the room), lands on the top of the staircase and descends A -> B -> C -> D
// deck around the open well:
//   * sealed 18.6 x 14 m hall (s 80..98.6, world z 74..92.6, |x| <= 7): D-deck floor at
//     y = 11.0, B/C/A deck slabs at 17.0 / 14.0 / 19.8, bulkheads on all four sides;
//     every door is a dark-backed recess, so nothing can be seen through to the sea
//     except through the deliberate skylight portal;
//   * the open stair well (|x| <= 3.6, z 79.6..88.4) is cut through the B and C slabs;
//   * the grand staircase itself, collapsed: one broken flight per deck interval, bent
//     stringers, steps spilling into the well, a hanging flight fragment;
//   * the oak balustrade left only as a dark silhouette around the well edges;
//   * the torn steel ribs of the glass dome above the boat-deck breach (the breach in
//     the boat-deck plate is cut in scene/superstructure.cpp; this file owns the drum,
//     the ribs, the fallen glass and the hanging chandelier);
//   * the ship's bell on a transverse beam at s ~ 95.
// Everything is baked in world space and faces inward; the mesh is closed except for
// the portal opening, as scene/rooms.hpp requires.
// ===========================================================================
namespace interior_stairs {

// The room mesh plus the skylight portal (see Room in scene/rooms.hpp). roomId 2.
Room build();

// World position of the ship's bell (the W4 pickup item of this room). The bell mesh is
// owned by the W4 artifacts module; this room only keeps the beam and the hanger.
glm::vec3 keyItemPosition();

}  // namespace interior_stairs
