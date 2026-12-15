#pragma once
#include "scene/scene.hpp"
#include <glm/glm.hpp>
#include <vector>

// W5 / M5 - the wreck's living layer and the debris field's two dangers.
// Cheap by design (~20k dynamic triangles total):
//   - two shoals of small deep-sea fish driven by a CPU boid simulation; they are
//     attracted to the ADS lamp and keep a nervous distance from the visor
//   - blind shrimp clusters on the rusticle curtains, sea lilies, sea cucumbers,
//     crabs, tube-worm clumps and two pale lionfish drifting near the well deck
//   - one sixgill shark that slowly circles the bow; it is light-averse and veers
//     away from the helmet beams (it never attacks)
//   - one giant-squid tentacle cameo far out in the debris-field dark (once)
//   - three cable / wire tangles in the debris field: volumes that can catch the
//     ADS, with a struggle-out state hook for the App
//
// INTEGRATION (Scene/App):
//   build() once after the scene is built, destroy() at shutdown.
//   Every frame: update(dt, time, cameraPosition, cameraForward), then append
//   items() to the draw list. The model matrices change every frame; the item set
//   itself is fixed, so the collector never needs to rebuild.
namespace fauna {

void build();
void destroy();

// Simulates the shoals, the shark, the squid cameo and the sway of the sessile life,
// and refreshes every DrawItem matrix. time = simulation seconds (stills use 12 s).
void update(float dt, float time, const glm::vec3& cameraPosition, const glm::vec3& cameraForward);

const std::vector<DrawItem>& items();
bool ready();

// Entanglement (ADS hook): updateEntanglement(eye) latches onto a cable tangle when
// the eye enters its volume and returns the caught state; struggle(dt, pulling)
// advances the release with the player's pull input and returns progress 0..1
// (1 = free); caught()/tanglePoint() feed the HUD prompt and the pull direction.
bool updateEntanglement(const glm::vec3& playerPos);
float struggle(float dt, bool pulling);
bool caught();
float struggleProgress();
glm::vec3 tanglePoint();
void resetEntanglement();

}  // namespace fauna
