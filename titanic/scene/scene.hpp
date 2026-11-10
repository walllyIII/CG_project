#pragma once
#include "engine/mesh.hpp"
#include "scene/materials.hpp"
#include "engine/math.hpp"
#include <vector>

struct DrawItem {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.0f};
    int material = 0;
    bool castShadow = true;
};

class Scene {
public:
    void build();
    void destroy();
    int triangleCount() const;
    const std::vector<DrawItem>& opaqueItems() const { return m_opaque; }
    const MaterialLibrary& materials() const { return m_materials; }
    // Anchors used for camera framing / debug.
    glm::vec3 stemHead() const { return glm::vec3(0.0f, 12.0f, -6.0f); }

private:
    Mesh m_hull, m_railings, m_anchors, m_seabed;
    std::vector<DrawItem> m_opaque;
    MaterialLibrary m_materials;
    int m_triangles = 0;
};
