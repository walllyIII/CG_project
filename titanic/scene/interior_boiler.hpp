#pragma once
#include "scene/rooms.hpp"

// W3 interior room 3: the boiler room under funnel #2 (v2 M4 / section 8).
//   * entered by descending the No.2 funnel uptake: an elliptical throat in the room
//     ceiling at s = 101 matches the boat-deck funnel ellipse (7.4 x 4.9 m)
//   * two rows of single-ended boilers (4.8 m dia, 6.1 m long, three furnace doors each,
//     ash pits, steam drums, superheater tube bundles) in a 30 x 10 x 13 m steel box
//   * central grating catwalk at y = 12.3 with hangers, ladders down into the three
//     firing bays, coal heaps/shovels, hanging steam pipes, valves, gauges, cage lamps
//   * a brass nameplate on the aft bulkhead (the W4 pickup target; see nameplatePos())
// World space, metres, Y up, bow -Z; every face of the shell is built as an inward-facing
// steel plate so the room is closed except for the ceiling portal.
namespace interior_boiler {
Room build();

// Reuse the room's furnace assembly in a collapsed bay. Position is the
// centre of the tube sheet, angles are in degrees about world Y and local Z.
void appendExposedBoiler(MeshData& dst, glm::vec3 face, float yaw, float roll, uint32_t seed);

// World-space centre of the boiler-room nameplate (W4 pickup). It is bolted flat on the
// inner face of the aft bulkhead and faces forward, so the player sees it on the way aft.
glm::vec3 nameplatePos();
}
