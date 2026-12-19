#pragma once
#include "scene/mesh_data.hpp"

namespace bow_openings {
// Cut the same indexed geometry for the depth, shadow and colour passes.
// A true return means the quad has already been emitted minus its openings.
bool trimQuad(MeshData& m, const Vertex (&v)[4], bool deck, bool reverse);
bool trimStem(MeshData& m, const Vertex (&v)[4], bool reverse);
constexpr float kStemEyeY=10.52f;
constexpr float kCradleS=5.02f;
constexpr float kCradleHalfX=1.49f;
constexpr float kCradleHalfS=1.36f;
constexpr float kCradleDepth=.24f;
MeshData build();
bool isPort(float s, int row);
bool inBolster(float s, float drop);
}
