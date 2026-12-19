#pragma once
#include "engine/math.hpp"

// Analytic collision against the wreck shell/decks, the sediment heightfield and the W3
// interior rooms. Shared by the ADS controller (walk/swim), interaction raycasts and the
// scene (which registers the carved rooms after building them).
// Frame: metres, bow -Z, world z = kZ0 + s, +X starboard, +Y up.
struct Room;
namespace collision {

// Walkable sediment surface height (metres) at (x,z), including silt deformation and the
// walkable deck tops of the bow piece and the stern pile.
float groundHeight(float x, float z);

// Y-aware walkable ground. Everywhere outside a carved room this is identical to
// groundHeight(x, z); inside a carved interior it is the room floor, so a capsule that has
// entered through a portal keeps a sensible ground below it (the 2D query cannot know
// whether a column means "deck above" or "floor below").
float groundHeight(const glm::vec3& feet);

// Physical floor within a carved room or its entry prism. Outside a
// room this returns false so the ROV can use its own exterior clearance.
bool roomFloorAt(const glm::vec3& p,float& floor);

// Moves a capsule (radius 0.6 m, height 2.1 m, feet at \p position) out of the wreck and
// above the sediment; keeps the tangential velocity. Returns true when it was pushed.
bool resolveCapsule(glm::vec3& position, glm::vec3& velocity, float radius, float height,
                    float stepHeight, float dt);

// True when the point is inside the closed hull volume (used for camera/pickup occlusion).
bool insideHull(const glm::vec3& point);

// March a ray against the hull + stern + sediment. Returns the distance to the first hit in
// [0, maxDist], or 0 when nothing was hit. outNormal may be null.
float raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, glm::vec3* outNormal);

// ---- W3 interiors: carved rooms ---------------------------------------------------
// The scene registers every interior room it builds with addCarvedRoom(boundsMin,
// boundsMax, portal). A carved room opens the hull for the capsule:
//   * inside the room AABB or the portal prism the hull solid and the sediment clamp are
//     skipped, so the capsule can swim in and out through the opening (the room's own
//     walls/floors are not collidable in W3; groundHeight(feet) reports the floor);
//   * the portal prism is the portal quad inflated by the capsule radius in its plane and
//     by a few metres along its normal, so crossing between inside and outside is allowed;
//   * everywhere else the collision behaves exactly as before.
// clearCarvedRooms() drops them all (scene rebuild / tests).
void addCarvedRoom(const Room& room);
void addCarvedRoom(const glm::vec3& boundsMin, const glm::vec3& boundsMax, const glm::vec4 portal[4],
                   bool enabled = true);
void clearCarvedRooms();

}  // namespace collision
