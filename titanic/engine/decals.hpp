#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"

// =============================================================================
// Deferred decals (v2 M6): rust run-off, silt piles, drag grooves, footprints.
//
// Drawn AFTER the opaque pass, BEFORE the water/fog composite, as box proxies that
// reconstruct the visible surface from the scene depth buffer and MULTIPLY the lit HDR
// colour by a per-decal albedo ratio (glBlendFunc(GL_DST_COLOR, GL_ZERO)):
//   ratio below 1  darkens  (drag grooves, compressed boot prints, rust shadows)
//   ratio above 1  brightens (silt piles: silt albedo is far higher than wet steel)
// Because the decal only changes the albedo, it inherits whatever lighting the surface
// already has - decals go black in the dark, warm under a lamp, and cost nothing extra
// (no scene-colour read-back, no G-buffer, no light loop).
//
// Wiring (engine/renderer.cpp, Lead):
//   decals::init();                                              once, after GL init
//   decals::draw(m_sceneDepth, m_viewProj, m_decalFbo.fbo);      after opaquePass(),
//       before atmosphere.composite(). m_decalFbo must have m_sceneColor as its ONLY
//       attachment (no depth attachment), so sampling m_sceneDepth is not a feedback
//       loop. m_viewProj is the jittered camera view-projection used by the opaque pass.
//   decals::setEnabled(params.decalsOn);                         TITANIC_DECAL=0 toggle
//   decals::add(...)                                             gameplay: footprints, jet marks
// =============================================================================

namespace decals {

enum class Type : int {
    Rust = 0,       // vertical run-off streaks down plating; local +Y is downhill
    Sediment = 1,   // soft silt mound against a hull/deck edge; ratio above 1
    Drag = 2,       // dragged-object groove/scour in the sediment; local +Y along the drag
    Footprint = 3,  // boot print, sole + tread; local +Y is the walking direction
    Generic = 4,    // soft blotch for gameplay (water-jet disturbance, stains)
};

// One decal. The box is centred on position, spans halfSize.x/halfSize.y in-plane and
// +/-depth along normal; tangent is the local +X axis (it is orthogonalised internally).
struct Decal {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 tangent{1.0f, 0.0f, 0.0f};
    glm::vec2 halfSize{0.25f, 0.25f};   // metres in the tangent plane
    float depth = 0.15f;                // metres along the normal (half of the box)
    Type type = Type::Rust;
    glm::vec3 tint{1.0f};               // albedo ratio at full coverage, above 1 brightens
    float opacity = 1.0f;               // 0..1
    float seed = 0.0f;                  // pattern variation
    float life = 0.0f;                  // seconds until gone; 0 = permanent (ambient set)
};

void init();                            // needs a current GL context; also spawns ambient decals
void shutdown();
void clear();

void add(const Decal& decal);           // capped, oldest dropped first
int count();
int capacity();

// Per-frame lifetime tick: ages decals with life > 0 and fades their opacity out as the
// life runs out (footprints / water-jet marks); expired decals are dropped. Ambient
// decals (life = 0) are permanent. Call once per frame from the renderer, before draw().
void update(float dt);

void draw(GLuint sceneDepthTexture, const glm::mat4& viewProj, GLuint targetFramebuffer);

void setEnabled(bool enabledValue);
bool enabled();
bool ready();                           // shaders compiled and the proxy VAO exists

}  // namespace decals
