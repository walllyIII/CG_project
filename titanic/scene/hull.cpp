#include "scene/hull.hpp"
#include <cmath>

// PLACEHOLDER bow (geometry agent replaces with the 14-station loft).
namespace hull {
MeshData buildBow() {
    MeshData mesh;
    // Simple tapered boxy hull so the renderer has something to light.
    const int stations = 10;
    const float length = 140.0f;
    for (int s = 0; s <= stations; ++s) {
        float t = (float)s / (float)stations;
        float z = t * length;
        float halfW = t < 0.25f ? 1.0f + t * 200.0f * 0.06f : 2.0f + (t - 0.25f) * 14.0f;
        halfW = std::min(halfW, 14.1f);
        float top = 11.0f;
        float bottom = -10.0f - 8.0f * std::exp(-t * 8.0f);
        for (int side = -1; side <= 1; side += 2) {
            Vertex a, b;
            a.position = glm::vec3(side * halfW, top, z);
            b.position = glm::vec3(side * halfW, bottom, z);
            a.normal = b.normal = glm::vec3(side, 0.0f, 0.0f);
            a.uv = glm::vec2(z * 0.05f, 0.0f);
            b.uv = glm::vec2(z * 0.05f, 1.0f);
            if (s > 0) {
                // quad between previous and current station handled below via stored verts
            }
            mesh.vertices.push_back(a);
            mesh.vertices.push_back(b);
        }
    }
    // stitch consecutive stations into quads
    for (int s = 0; s < stations; ++s) {
        for (int side = 0; side < 2; ++side) {
            int i = s * 4 + side * 2;
            int j = (s + 1) * 4 + side * 2;
            mesh.addQuad(mesh.vertices[i], mesh.vertices[i + 1], mesh.vertices[j], mesh.vertices[j + 1]);
        }
    }
    return mesh;
}
}
