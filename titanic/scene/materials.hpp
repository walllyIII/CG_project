#pragma once
#include "engine/math.hpp"
#include "engine/gl.hpp"
#include <vector>

// Procedural detail maps, also used as the offline fallback. The surface
// shader builds the actual materials procedurally from a per-vertex "kind"
// (shell plating, sediment, rusticles, ...) and uses these maps only for
// world-space triplanar micro detail at two scales (tile and tile / 5.7).
//   0 = corrosion crust (all steel, rusticles, rock)
//   1 = sediment
struct Material {
    GLuint albedoTex = 0;      // rgb = 0.5 * albedo modulation, a = roughness detail (0.5 = neutral)
    GLuint normalTex = 0;      // tangent-space detail normal
    float tiling = 0.25f;      // 1 / tile size in metres
};

namespace material_id {
constexpr int kCorrosion = 0;
constexpr int kSediment = 1;
}  // namespace material_id

class MaterialLibrary {
public:
    void build();
    void destroy();
    const Material& get(int index) const { return m_materials[(size_t)index]; }
    int count() const { return (int)m_materials.size(); }
    GLuint surveyColor() const { return m_surface; }
    GLuint surveyRelief() const { return m_relief; }
private:
    void loadSurveyMaps();
    GLuint m_surface=0, m_relief=0;
    std::vector<Material> m_materials;
};
