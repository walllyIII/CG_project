#include "scene/seabed.hpp"
#include "engine/noise.hpp"

#include <cmath>
#include <vector>

// Sediment plain under the buried bow: 400 m x 400 m, 512 x 512 quad grid.
//
// Surface height comes exclusively from noise::seabedHeight (the same function
// app/rov.cpp uses as the ground for altitude limits), so the rendered mesh and
// the collision surface can never disagree. Fine ripple/grain detail lives in
// the sediment normal map (scene/materials.cpp), not in the height field.
//
// Normals are central finite differences of the *height function*, not averages
// of the mesh facets: that keeps the shading smooth and seam-free even where the
// adaptive triangles are long and thin.

namespace {

constexpr int kSegments = 512;          // 512 x 512 quads, 513 x 513 vertices
constexpr float kExtent = 200.0f;       // half-size in metres
constexpr float kNormalDelta = 0.5f;    // finite-difference step in metres

glm::vec3 seabedNormal(float x, float z) {
    const float hL = noise::seabedHeight(x - kNormalDelta, z);
    const float hR = noise::seabedHeight(x + kNormalDelta, z);
    const float hD = noise::seabedHeight(x, z - kNormalDelta);
    const float hU = noise::seabedHeight(x, z + kNormalDelta);
    // grad(h) = ((hR-hL)/2d, (hU-hD)/2d); normal = normalize(-dhdx, 1, -dhdz).
    return glm::normalize(glm::vec3(hL - hR, 2.0f * kNormalDelta, hD - hU));
}

}  // namespace

namespace seabed {

MeshData build() {
    MeshData mesh;
    const int side = kSegments + 1;
    mesh.vertices.reserve((size_t)side * (size_t)side);
    mesh.indices.reserve((size_t)kSegments * kSegments * 6);

    for (int iz = 0; iz <= kSegments; ++iz) {
        const float wz = -kExtent + 2.0f * kExtent * (float)iz / (float)kSegments;
        for (int ix = 0; ix <= kSegments; ++ix) {
            const float wx = -kExtent + 2.0f * kExtent * (float)ix / (float)kSegments;
            Vertex v;
            v.position = glm::vec3(wx, noise::seabedHeight(wx, wz), wz);
            v.normal = seabedNormal(wx, wz);
            v.uv = glm::vec2(wx, wz);   // world-space metres (triplanar does the real mapping)
            v.wear = 0.0f;
            mesh.vertices.push_back(v);
        }
    }

    for (int iz = 0; iz < kSegments; ++iz) {
        for (int ix = 0; ix < kSegments; ++ix) {
            const uint32_t i0 = (uint32_t)(iz * side + ix);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + (uint32_t)side;
            const uint32_t i3 = i2 + 1;
            // CCW when seen from +Y (front-face culling keeps the top surface visible).
            mesh.indices.insert(mesh.indices.end(), {i0, i2, i1, i1, i2, i3});
        }
    }
    return mesh;
}

}  // namespace seabed
