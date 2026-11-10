#include "scene/seabed.hpp"
#include "engine/noise.hpp"
#include <cmath>

// PLACEHOLDER seabed (geometry agent replaces with the 512x512 version).
namespace seabed {
MeshData build() {
    MeshData mesh;
    const int res = 96;
    const float extent = 200.0f;
    for (int z = 0; z <= res; ++z) {
        for (int x = 0; x <= res; ++x) {
            float wx = -extent + 2.0f * extent * (float)x / (float)res;
            float wz = -extent + 2.0f * extent * (float)z / (float)res;
            float y = noise::seabedHeight(wx, wz);
            Vertex v;
            v.position = glm::vec3(wx, y, wz);
            float hL = noise::seabedHeight(wx - 1.0f, wz);
            float hR = noise::seabedHeight(wx + 1.0f, wz);
            float hD = noise::seabedHeight(wx, wz - 1.0f);
            float hU = noise::seabedHeight(wx, wz + 1.0f);
            v.normal = glm::normalize(glm::vec3(hL - hR, 2.0f, hD - hU));
            v.uv = glm::vec2(wx, wz);
            mesh.vertices.push_back(v);
        }
    }
    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            uint32_t i0 = (uint32_t)(z * (res + 1) + x);
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + (uint32_t)(res + 1);
            uint32_t i3 = i2 + 1;
            mesh.indices.insert(mesh.indices.end(), {i0, i2, i1, i1, i2, i3});
        }
    }
    return mesh;
}
}
