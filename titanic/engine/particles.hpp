#pragma once
#include "engine/gl.hpp"
#include "engine/light_env.hpp"
#include "engine/math.hpp"
#include <cstdint>

// -----------------------------------------------------------------------------
// Unified GPU particle system (v2 M6 / 9.4). One SSBO of particles, a compute
// spawn+integration pass, and one instanced billboard draw lit by the lamp rig.
//
// Particle classes:
//   Snow   - the ambient marine snow (persistent, camera-centred wrap volume)
//   Silt   - the water-jet sediment cloud: dense, expands, settles over ~30 s
//   Bubble - bubbles from the jet / the suit exhaust: buoyant, forward-scattered
//   Dust   - footstep and impact puffs: short-lived, kicked up and falling
//
// Rendering: premultiplied-alpha billboards, depth-tested against the scene depth,
// additively-ish for sparse particles and occluding for dense silt. The draw is
// meant to run AFTER the fog composite (same slot as Atmosphere::renderSnow).
namespace particles {

constexpr int kMaxParticles = 65536;      // total SSBO slots (all classes)
constexpr int kMaxSpawnsPerFrame = 1024;  // CPU staging ring for one frame

enum class Type : int { Snow = 0, Silt = 1, Bubble = 2, Dust = 3 };

// Per-frame camera/lighting inputs shared by update() and draw().
struct View {
    glm::mat4 viewProj{1.0f};            // unjittered (same as snow's uViewProj)
    glm::vec3 cameraPos{0.0f};
    glm::vec3 whiteBalance{1.0f};
    glm::vec2 viewport{1.0f, 1.0f};
    float time = 0.0f;
    float dt = 1.0f / 60.0f;
    float pixelsPerRadian = 1000.0f;     // height / (2 tan(fovY/2))
    float focusDistance = 3.0f;
    float cocScale = 6.0f;               // blur px per dioptre of defocus
    float shutter = 0.5f;                // unused by the billboard pass (kept for parity)
};

bool init();                              // needs a current GL context
void shutdown();
void reloadShaders();
bool ready();
int maxParticles();

// Optional: install the persistent marine-snow population (call once after init).
// The W2 Atmosphere::renderSnow pass can then be disabled by the renderer.
void seedMarineSnow(int count, uint32_t seed = 7u);

// --- spawns (call any time between update() calls) --------------------------
void spawnSilt(const glm::vec3& position, const glm::vec3& normal, float radius, float energy, int count,
               uint32_t seed);
void spawnDust(const glm::vec3& position, const glm::vec3& direction, float energy, int count, uint32_t seed);
void spawnBubble(const glm::vec3& position, const glm::vec3& velocity, float size, int count, uint32_t seed);
void footstepDust(const glm::vec3& footWorld, const glm::vec3& moveDir, float strength);
// Water-jet stream: a short cone of droplets/silt from nozzle to impact point.
void spawnJetStream(const glm::vec3& nozzle, const glm::vec3& target, int count, uint32_t seed);

// --- frame ----------------------------------------------------------------
void update(const View& view);            // upload spawns, dispatch spawn + sim
void draw(const View& view, const LightEnv& env, GLuint dstFbo, int width, int height, float amount);

}  // namespace particles
