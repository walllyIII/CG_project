#pragma once
#include "scene/scene.hpp"

// W2/M6: 64 m seabed chunks around the player, 4 LOD levels with skirts, plus the shared
// R16F deformation heightfield (scene/deformation.hpp). Owns its meshes; Scene appends
// items() to the draw list and calls update() with the camera position every frame.
namespace seabed_chunks {
void build();
void destroy();
void update(const glm::vec3& focus);          // pick LODs, refresh items()
const std::vector<DrawItem>& items();
unsigned revision();                          // bumps when the chunk set/LODs change
float heightAt(float x, float z);             // noise + deformation, CPU collision query
bool ready();
bool verifyStreaming();                       // optional GL consistency and residency checks
}
