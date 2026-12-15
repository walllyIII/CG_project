#include "scene/seabed.hpp"
#include "engine/noise.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// Sediment plain under the buried bow: 400 m x 400 m, 512 x 512 quads.
//
// The grid is warped: quads are ~17 cm across around the bow, where the vehicle
// works and the mud has real relief (hummocks, the wall pushed up by the hull),
// and grow to 2 m at the far edge, which is never closer than the fog.
//
// Surface height comes exclusively from noise::seabedHeight (the same function
// app/rov.cpp uses as the ground for altitude limits), so the rendered mesh and
// the collision surface can never disagree. Finer relief (burrows, grain) comes
// from the sediment shader and its detail maps.
//
// Normals are central finite differences of the *height function*, not averages
// of the mesh facets: that keeps the shading smooth and seam-free even where the
// triangles are long and thin.

namespace {

constexpr int kSegments = 512;          // 512 x 512 quads, 513 x 513 vertices
constexpr float kExtent = 200.0f;       // half-size in metres
constexpr float kLinear = 0.22f;        // fraction of the warp that is linear (fine spacing at the centre)
constexpr float kCentreZ = 12.0f;       // the fine part of the grid sits under the forecastle

// u in [-1, 1] -> metres from the grid centre.
float warp(float u) { return kExtent * (kLinear * u + (1.0f - kLinear) * u * u * u); }
float warpSpacing(float u) { return kExtent * (kLinear + 3.0f * (1.0f - kLinear) * u * u) * 2.0f / (float)kSegments; }

glm::vec3 seabedNormal(float x, float z, float delta) {
    const float hL = noise::seabedHeight(x - delta, z);
    const float hR = noise::seabedHeight(x + delta, z);
    const float hD = noise::seabedHeight(x, z - delta);
    const float hU = noise::seabedHeight(x, z + delta);
    // grad(h) = ((hR-hL)/2d, (hU-hD)/2d); normal = normalize(-dhdx, 1, -dhdz).
    return glm::normalize(glm::vec3(hL - hR, 2.0f * delta, hD - hU));
}

}  // namespace

namespace seabed {

MeshData build() {
    MeshData mesh;
    const int side = kSegments + 1;
    mesh.vertices.reserve((size_t)side * (size_t)side);
    mesh.indices.reserve((size_t)kSegments * kSegments * 6);

    for (int iz = 0; iz <= kSegments; ++iz) {
        const float uz = -1.0f + 2.0f * (float)iz / (float)kSegments;
        const float wz = kCentreZ + warp(uz);
        for (int ix = 0; ix <= kSegments; ++ix) {
            const float ux = -1.0f + 2.0f * (float)ix / (float)kSegments;
            const float wx = warp(ux);
            const float spacing = std::max(warpSpacing(ux), warpSpacing(uz));
            Vertex v;
            v.position = glm::vec3(wx, noise::seabedHeight(wx, wz), wz);
            v.normal = seabedNormal(wx, wz, std::min(0.5f, std::max(0.09f, 0.5f * spacing)));
            v.uv = glm::vec2(wx, wz);   // world-space metres (triplanar does the real mapping)
            v.wear = 0.0f;
            v.kind = surface_kind::kSediment;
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