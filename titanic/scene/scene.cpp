#include "scene/scene.hpp"
#include "scene/hull.hpp"
#include "scene/railings.hpp"
#include "scene/anchors.hpp"
#include "scene/seabed.hpp"
#include "engine/log.hpp"

void Scene::build() {
    m_materials.build();

    const MeshData hullData = hull::buildBow();
    const MeshData railingData = railings::build();
    const MeshData anchorData = anchors::build();
    const MeshData seabedData = seabed::build();

    m_hull.upload(hullData.vertices, hullData.indices);
    m_railings.upload(railingData.vertices, railingData.indices);
    m_anchors.upload(anchorData.vertices, anchorData.indices);
    m_seabed.upload(seabedData.vertices, seabedData.indices);

    auto logBounds = [](const MeshData& data, const char* name) {
        if (data.vertices.empty()) {
            logger::info("  bounds %-8s: (empty)", name);
            return;
        }
        glm::vec3 mn(1e30f), mx(-1e30f);
        for (const Vertex& v : data.vertices) {
            mn = glm::min(mn, v.position);
            mx = glm::max(mx, v.position);
        }
        logger::info("  bounds %-8s: min=(%.1f %.1f %.1f) max=(%.1f %.1f %.1f)", name,
                     mn.x, mn.y, mn.z, mx.x, mx.y, mx.z);
    };
    logBounds(hullData, "hull");
    logBounds(railingData, "railings");
    logBounds(anchorData, "anchors");
    logBounds(seabedData, "seabed");

    m_opaque.clear();
    auto add = [&](const Mesh* mesh, int material, bool castShadow) {
        if (mesh->valid()) m_opaque.push_back(DrawItem{mesh, glm::mat4(1.0f), material, castShadow});
    };
    add(&m_seabed, 2, false);
    add(&m_hull, 0, true);
    add(&m_railings, 0, true);
    add(&m_anchors, 1, true);

    m_triangles = (int)(hullData.triangles() + railingData.triangles() + anchorData.triangles() + seabedData.triangles());
    logger::info("scene built: %d triangles (%zu draw items)",
              m_triangles, m_opaque.size());
    logger::info("  hull    : %zu tris", hullData.triangles());
    logger::info("  railings: %zu tris", railingData.triangles());
    logger::info("  anchors : %zu tris", anchorData.triangles());
    logger::info("  seabed  : %zu tris", seabedData.triangles());
}

void Scene::destroy() {
    m_hull.destroy();
    m_railings.destroy();
    m_anchors.destroy();
    m_seabed.destroy();
    m_materials.destroy();
    m_opaque.clear();
    m_triangles = 0;
}

int Scene::triangleCount() const { return m_triangles; }
