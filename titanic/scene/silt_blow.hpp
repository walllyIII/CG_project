#pragma once
#include "engine/math.hpp"
#include <string>

// -----------------------------------------------------------------------------
// W4 silt-blow tool (v2 9.4): the right-mouse water jet.
//
// Owns the gameplay logic of digging, not the rendering: every impact carves the
// sediment with scene/deformation::brush (max 0.4 m), emits the suspended silt cloud
// through engine/particles (dense at first, then settling over ~20-30 s), reveals
// buried artifacts registered by the W4 gameplay layer and turns ADS footfalls into
// dust puffs.
//
// Two ways to drive it, both supported:
//   * per frame : silt_blow::update(dt, Inputs{...})   (smooth continuous jet)
//   * callbacks : silt_blow::jetImpact(origin, dir) / silt_blow::footstep(foot)
//                 (drop-in for the existing App::onToolImpact / onFootstep lambdas)
// The GL side (particles::update/draw) is wired by the renderer.
namespace silt_blow {

struct Inputs {
    glm::vec3 cameraPos{0.0f};
    glm::vec3 cameraForward{0.0f, 0.0f, -1.0f};
    glm::vec3 cameraUp{0.0f, 1.0f, 0.0f};
    bool jetOn = false;             // RMB held
    bool stepNow = false;           // a walk footstep just landed (ADS walk mode)
    glm::vec3 footWorld{0.0f};
    glm::vec3 moveDir{0.0f, 0.0f, 1.0f};
    float stepStrength = 1.0f;      // 0.4 walk .. 1.4 boosted landing
};

// Registered buried recovery item (the artifacts layer calls this at scene build).
struct Artifact {
    const char* name = "";
    glm::vec3 position{0.0f};
    float radius = 0.6f;            // horizontal footprint of the dig that exposes it
    float revealDepth = 0.12f;      // metres of sediment that must be removed
    bool revealed = false;
    // runtime: seconds the jet has been held on the item's footprint (fallback for items
    // buried in interior sediment sheets that do not displace with the terrain field)
    float exposure = 0.0f;
};

void reset();
void update(float dt, const Inputs& in);          // smooth, frame-driven path
bool jetImpact(const glm::vec3& origin, const glm::vec3& dir);   // callback path
void footstep(const glm::vec3& footWorld);        // callback path (dust only)

// HUD / interaction queries for the ADS controller and OSD.
bool haveTarget();
glm::vec3 targetPoint();
glm::vec3 targetNormal();
float jetFlow();                    // 0..1, ramps up and down (update path)
bool digging();                     // jet is on sediment and carving
int liveSiltBursted();              // silt particles spawned in the last call (debug)

// --- buried artifacts -------------------------------------------------------
void registerArtifact(const char* name, const glm::vec3& position, float radius, float revealDepth);
int artifactCount();
float clearing(const std::string& name);
const Artifact* artifacts();
int revealedArtifactCount();
// Pops one pending "artifact exposed" event (the gameplay layer shows the prompt and
// makes the item pickable). Returns false when there is no new event.
bool consumeRevealEvent(glm::vec3& outPosition, const char*& outName);

}  // namespace silt_blow