#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include "engine/render_types.hpp"
#include "engine/water.hpp"

#include <array>

class Shader;

// 8x4x8 first-order spherical-harmonic irradiance probe grid over the wreck site
// (DEV_PROMPT_V2 section 6.3: "environment light - deep water must not be pure black but
// must not use a constant ambient either").
//
// The bake is CPU-side and analytic (a few ms, call it on light changes, not per frame):
//   * every enabled lamp contributes its cone-weighted inverse-square irradiance
//     (attenuated through the water column by water::Optics), projected into L1 SH so
//     surfaces facing a lamp receive more ambient than surfaces facing away;
//   * the water multiple-scattering term of 6.3
//         L_ms = sigma_s * phase_iso * sum(I_i / d_i^2) * T(d_i)
//     is added as an isotropic radiance, with the effective scattering path length taken
//     from the water table itself (1 / the table's band-averaged extinction).
// Lights off => every coefficient is exactly zero, so the world really goes black.
//
// The 4 RGB SH coefficients live in 4 RGBA16F 3D textures (RGB used, alpha 1). The
// suggested "two RGBA16F textures" cannot hold 4 x RGB = 12 channels; four 1 KiB
// textures keep the sampling trivial. GPU side: bind() puts them on units
// shaderUnit()+0..3 and sets uProbeSH0..3 / uProbeMin / uProbeSize; shaders/probe_gi.glsl
// provides probeAmbient(P, N) (irradiance / pi; multiply by albedo for diffuse ambient).
class ProbeGrid {
public:
    static constexpr int kSizeX = 8;
    static constexpr int kSizeY = 4;
    static constexpr int kSizeZ = 8;
    static constexpr int kProbeCount = kSizeX * kSizeY * kSizeZ;   // 256
    static constexpr int kCoefficients = 4;                        // L1 SH
    static constexpr int kTextureCount = kCoefficients;
    static constexpr int kShaderUnit = 11;                         // first of 4 units

    bool init();
    void shutdown();

    // Rebake the whole grid. worldMin/worldMax define the covered volume; probes sit at
    // the cell centres. Safe to call repeatedly (light toggles, dimmer changes, ...).
    void bake(const std::array<SpotLight, kMaxLights>& lights, const water::Optics& optics,
              const RenderParams& params, const glm::vec3& worldMin, const glm::vec3& worldMax);

    // Same bake for tooling/preview: the real rig may grow past kMaxLights.
    void bake(const SpotLight* lights, int lightCount, const water::Optics& optics,
              const RenderParams& params, const glm::vec3& worldMin, const glm::vec3& worldMax);

    // Ambient (irradiance / pi) at world point p, trilinearly interpolated between probes.
    // The 1-argument form returns the direction-independent (DC) term; the (p, n) form
    // evaluates the full L1 SH for normal n. Zero before the first bake / with lights off.
    glm::vec3 ambient(const glm::vec3& p) const;
    glm::vec3 ambient(const glm::vec3& p, const glm::vec3& n) const;

    GLuint texture(int index = 0) const {
        return (index >= 0 && index < kTextureCount) ? m_textures[(size_t)index] : 0;
    }
    GLuint shaderUnit() const { return kShaderUnit; }
    // Bind the four SH textures (and, given a shader, their sampler/bounds uniforms).
    void bind() const;
    void bind(Shader& shader) const;

    bool ready() const { return m_ready; }
    bool baked() const { return m_baked; }
    float lastBakeMs() const { return m_lastBakeMs; }
    int lastLightCount() const { return m_lastLightCount; }
    const glm::vec3& worldMin() const { return m_worldMin; }
    const glm::vec3& worldMax() const { return m_worldMax; }
    // "uProbeSH0" .. "uProbeSH3"
    static const char* uniformName(int index);

private:
    void upload();
    glm::vec3 sampleGrid(const glm::vec3& p, int coefficient) const;

    GLuint m_textures[kTextureCount] = {};
    float m_sh[(size_t)kProbeCount][kCoefficients][3] = {};
    glm::vec3 m_worldMin{-60.0f, -25.0f, -40.0f};
    glm::vec3 m_worldMax{60.0f, 35.0f, 160.0f};
    float m_lastBakeMs = 0.0f;
    int m_lastLightCount = 0;
    int m_lastUsedLights = -1;
    bool m_ready = false;
    bool m_baked = false;
};