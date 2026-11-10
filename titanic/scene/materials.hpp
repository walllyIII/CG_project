#pragma once
#include "engine/math.hpp"
#include "engine/gl.hpp"
#include <vector>

// Procedurally generated PBR surface materials (no downloaded assets).
// Index conventions used by the scene:
//   0 = corroded hull steel (rust, dielectric, metallic = 0)
//   1 = exposed bare steel (break edges / wear, metallic = 1)
//   2 = sediment (seabed + deck silt, dielectric)
struct Material {
    glm::vec3 albedo{0.5f};
    float roughness = 0.8f;
    float metallic = 0.0f;
    glm::vec3 albedoWorn{0.5f};     // used when vertex wear / uUseWear is active
    float roughnessWorn = 0.4f;
    float metallicWorn = 0.0f;
    float useWear = 0.0f;
    GLuint albedoTex = 0;
    GLuint normalTex = 0;
    float normalStrength = 1.0f;
    glm::vec2 tiling{4.0f, 4.0f};
    int triplanar = 0;              // 1 = world-space triplanar projection
};

class MaterialLibrary {
public:
    void build();
    void destroy();
    const Material& get(int index) const { return m_materials[(size_t)index]; }
    int count() const { return (int)m_materials.size(); }
private:
    std::vector<Material> m_materials;
};
