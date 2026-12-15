#pragma once
#include "scene/rooms.hpp"

// ===========================================================================
// W3 interior area 5: the Marconi wireless room inside the collapsed officers' /
// Marconi deckhouse on the boat deck (scene/superstructure.cpp builds the outside).
//
// The room occupies the deckhouse interior at world z 125.75..135.05, |x| <= 4.02,
// from the boat-deck floor (~y 21.2) up to a steel ceiling at y = 23.10.  The
// ceiling has one rectangular opening (x -1.75..+1.75, z 129.0..132.6) where the
// deckhouse roof collapsed: that is the only way in, and the Room portal.
//
// Contents: the wireless-cabin partition, the operator's bench with the spark-gap
// transmitter (the induction coil is a W4 pickup - its world position is exported by
// keyItemPosition(), only its deck mount + clamp are built here), the paper-tape
// desk with the tape machine and a trailing strip of tape, filing cabinets, a bunk,
// an officer's desk, conduits, silt drifts, fallen ceiling plates and debris.
// Everything is baked in world space and faces inward; the shell is closed except
// for the ceiling opening.
// ===========================================================================
namespace interior_marconi {

// Room mesh + portal (scene/rooms.hpp). roomId 5, name "marconi room".
Room build();

// World position of the induction coil (W4 pickup key item of this room). The coil
// mesh itself is owned by the W4 artifacts module; here there is only its bench mount.
glm::vec3 keyItemPosition();

}  // namespace interior_marconi
