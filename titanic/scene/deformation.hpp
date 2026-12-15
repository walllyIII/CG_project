#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include <vector>

// World-space deformation heightfield for the sediment (paper: v2 5.6 / 9.4).
// One R16F texture covers the whole wreck area; the seabed chunks displace their vertices
// by sampling it, and the collision/height queries read the same CPU mirror so feet and
// render never disagree. A "depth" value is metres of material removed (>= 0).
namespace deformation {
constexpr int kResolution = 1024;          // texels per side
// Atlas covers world x in [-320, 320], z in [-160, 480] (780 m of ship + margin).
constexpr float kMinX = -320.0f;
constexpr float kMinZ = -160.0f;
constexpr float kWorldSize = 800.0f;       // square atlas for simplicity
constexpr float kTexelWorld = kWorldSize / (float)kResolution;

void init();                               // needs a current GL context
void uploadIfDirty();                      // re-uploads the brushed rectangle (once per frame)
void shutdown();
void reset();
void bind(unsigned int unit);              // binds the R16F texture
unsigned int texture();                    // 0 until init()

// Digs a soft crater at (x,z): strength in [0,1] scaled by depth metres (max 0.4 m).
void brush(float x, float z, float radiusMeters, float depthMeters, float strength);
// GPU variant of brush() (v2 M6 / 9.4): the same crater is written into the R16F height
// image by a compute shader (image load/store), and the identical falloff is applied to the
// CPU collision mirror. Nothing is uploaded, so render and collision agree immediately.
// Falls back to brush() when the compute program is unavailable.
void brushGpu(float x, float z, float radiusMeters, float depthMeters, float strength);
bool gpuBrushReady();
// Footprint helper for the ADS walk mode.
void footprint(const glm::vec3& footWorld, float radius = 0.16f, float depth = 0.05f);

float sample(float x, float z);            // depression depth in metres at that point
float heightAt(float x, float z);          // seabed height with the depression applied
const glm::vec2& uvOrigin();               // (minX,minZ) for shader uniforms
float worldSize();
}  // namespace deformation
