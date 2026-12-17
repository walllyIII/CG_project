#pragma once
#include "scene/mesh_data.hpp"

namespace railings {
// Open four-course railing along both sides of the forecastle and around the stem
// head, with the fallen section on the port side left out.
MeshData build();

constexpr float kSpacing = 1.52f;     // stanchion pitch (5 ft)
constexpr float kFirstS = 0.62f;      // first / last stanchion, metres aft of the stem head
constexpr float kLastS = 33.98f; // avoid floating above the well deck
constexpr int kCourses = 4;           // three bars + the top rail

// Centre of bar `course` (0 = lowest, kCourses - 1 = top rail) at station s.
// side = +1 starboard, -1 port. Shared with the rusticle generator.
glm::vec3 railPoint(float s, float side, int course);
// False where the rail is missing (outside its run or in the fallen section).
bool present(float s, float side);
}