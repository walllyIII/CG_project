#pragma once
#include "engine/math.hpp"
#include "scene/geo.hpp"

// W5: the stern wreck section (~150 m) that closes the debris trail beyond the bow piece.
// Design language is the opposite of the bow: no intact shell - the plating has peeled away
// so the silhouette is a rib cage (longitudinal frames plus three levels of torn deck edges)
// with the collapsed deck pile on top. The counter stern still reads because its frame ribs
// survive; the rudder and both wing propellers are half buried in the sediment and the two
// reciprocating-engine cylinders lie exposed in the pile.
//
// Local ship frame used by all the builders:
//   s   = 0 at the torpedo break, +150 at the counter stern (local +Z points at the stern)
//   x   = athwartships, + starboard;  y = up, 0 at the anchor sediment level
// placement() maps that frame into the world: the tear sits at (12, mud, 470), local +Z maps
// to the world direction (-0.342, 0, 0.940) (yaw -20 deg), so the counter stern lands near
// (-39, mud, 611) and the piece closes the trail that starts at the bow.
namespace stern {

// ---- placement -------------------------------------------------------------
constexpr float kAnchorX = 12.0f;     // world position of the local origin (tear centre)
constexpr float kAnchorZ = 470.0f;
constexpr float kYawDeg = -20.0f;     // local +Z -> (-sin20, 0, cos20) = (-0.342, 0, 0.940)
constexpr float kListDeg = 4.0f;      // starboard list, like the bow piece
constexpr float kLength = 150.0f;     // tear to counter stern, metres

glm::vec3 worldFromLocal(const glm::vec3& local);
glm::vec3 localFromWorld(const glm::vec3& world);
glm::mat4 placement();

// ---- geometry --------------------------------------------------------------
// The whole stern (world space, surface_kind already stamped per part).
MeshData build();

// ---- collision model (world space) ----------------------------------------
// Coarse solid: the hull plan tapering into the counter stern, filled from the sediment up
// to the collapsed-pile top, plus the exposed engine block on top. It is deliberately much
// simpler than the bow model - the pile is a low mound, not a set of decks to walk into.
bool insideSolid(const glm::vec3& worldPoint);
// Height (world Y) of the walkable pile top at a world column; -1e9 when outside the piece.
float solidTop(float worldX, float worldZ);
// Signed distance to the solid (positive inside, metres); outNormal may be null.
float signedDistance(const glm::vec3& worldPoint, glm::vec3* outNormal);

}  // namespace stern
