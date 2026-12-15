#include "engine/probes.hpp"
#include "engine/log.hpp"
#include "engine/shader.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

// First-order SH basis used everywhere (scene + shaders/probe_gi.glsl):
//   Y0 = 0.282095
//   Y1 = 0.488603 * n.y        (coefficient 1)
//   Y2 = 0.488603 * n.z        (coefficient 2)
//   Y3 = 0.488603 * n.x        (coefficient 3)
// Stored coefficients already include the cosine-lobe convolution A1/pi = 2/3 for L1,
// so evaluating sum(c_i * Y_i(n)) directly gives irradiance/pi for normal n.
namespace {

constexpr float kY0 = 0.28209479177f;
constexpr float kY1 = 0.48860251190f;
constexpr float kShL1Convolution = 2.0f / 3.0f;      // A1 / pi of the clamped-cosine lobe
constexpr float kIsoPhase = 1.0f / (4.0f * kPi);     // isotropic phase function
constexpr float kMinLampDistance2 = 0.04f;
constexpr float kMsPathMin = 1.0f;                   // metres of scattering path
constexpr float kMsPathMax = 60.0f;

float coneAttenuation(const SpotLight& light, const glm::vec3& toLight) {
    const float cosAxis = glm::dot(-toLight, light.direction);
    const float t = clampf((cosAxis - light.cosOuter) /
                               std::max(light.cosInner - light.cosOuter, 1e-4f),
                           0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float lightLevel(const SpotLight& light) {
    return std::max(light.intensity.r, std::max(light.intensity.g, light.intensity.b));
}

}  // namespace

bool ProbeGrid::init() {
    if (m_ready) return true;
    for (int i = 0; i < kTextureCount; ++i) {
        glCreateTextures(GL_TEXTURE_3D, 1, &m_textures[(size_t)i]);
        glTextureStorage3D(m_textures[(size_t)i], 1, GL_RGBA16F, kSizeX, kSizeY, kSizeZ);
        glTextureParameteri(m_textures[(size_t)i], GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(m_textures[(size_t)i], GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(m_textures[(size_t)i], GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(m_textures[(size_t)i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(m_textures[(size_t)i], GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    }
    m_ready = true;
    std::memset(m_sh, 0, sizeof(m_sh));
    upload();
    logger::info("probes: %dx%dx%d first-order SH grid (%d probes, %d RGBA16F 3D textures, units %d..%d)",
                 kSizeX, kSizeY, kSizeZ, kProbeCount, kTextureCount, kShaderUnit,
                 kShaderUnit + kTextureCount - 1);
    return true;
}

void ProbeGrid::shutdown() {
    for (int i = 0; i < kTextureCount; ++i) {
        if (m_textures[(size_t)i]) {
            glDeleteTextures(1, &m_textures[(size_t)i]);
            m_textures[(size_t)i] = 0;
        }
    }
    m_ready = false;
    m_baked = false;
}

void ProbeGrid::bake(const std::array<SpotLight, kMaxLights>& lights, const water::Optics& optics,
                     const RenderParams& params, const glm::vec3& worldMin,
                     const glm::vec3& worldMax) {
    bake(lights.data(), kMaxLights, optics, params, worldMin, worldMax);
}

void ProbeGrid::bake(const SpotLight* lights, int lightCount, const water::Optics& optics,
                     const RenderParams& params, const glm::vec3& worldMin,
                     const glm::vec3& worldMax) {
    if (!m_ready) {
        logger::warn("probes: bake() before init(), ignoring");
        return;
    }
    (void)params;   // the light rig in `lights` is already the evaluated RenderParams state
    const auto started = std::chrono::steady_clock::now();

    m_worldMin = worldMin;
    m_worldMax = worldMax;
    const glm::vec3 span = glm::max(m_worldMax - m_worldMin, glm::vec3(1e-3f));
    m_lastLightCount = lightCount;
    std::memset(m_sh, 0, sizeof(m_sh));

    // The multiple-scattering term needs an effective path length. The water table
    // itself gives the band-averaged extinction: 1 / sigma_t is the mean free path, and
    // multiply-scattered light effectively fills roughly that much of the column.
    const float t10 = std::max(optics.transmittance(10.0f).g, 1e-4f);
    const float sigmaT = -std::log(t10) / 10.0f;
    const float msPath = clampf(1.0f / std::max(sigmaT, 1e-3f), kMsPathMin, kMsPathMax);

    int usedLights = 0;
    for (int i = 0; i < lightCount; ++i) {
        const SpotLight& light = lights[i];
        if (!light.enabled || lightLevel(light) < 1e-6f) continue;
        ++usedLights;
    }

    float dcMin = 1e30f, dcMax = -1e30f;
    double dcSum = 0.0;
    for (int iz = 0; iz < kSizeZ; ++iz) {
        for (int iy = 0; iy < kSizeY; ++iy) {
            for (int ix = 0; ix < kSizeX; ++ix) {
                const glm::vec3 t((float)ix + 0.5f, (float)iy + 0.5f, (float)iz + 0.5f);
                const glm::vec3 p = m_worldMin + t / glm::vec3((float)kSizeX, (float)kSizeY, (float)kSizeZ) * span;

                glm::vec3 c0(0.0f), c1(0.0f), c2(0.0f), c3(0.0f);
                glm::vec3 scatterIrradiance(0.0f);
                for (int i = 0; i < lightCount; ++i) {
                    const SpotLight& light = lights[i];
                    if (!light.enabled || lightLevel(light) < 1e-6f) continue;
                    const glm::vec3 d = light.position - p;
                    const float dist2 = std::max(glm::dot(d, d), kMinLampDistance2);
                    const float dist = std::sqrt(dist2);
                    const glm::vec3 toLight = d / dist;
                    const float cone = coneAttenuation(light, toLight);
                    if (cone <= 0.0f) continue;
                    const glm::vec3 E =
                        light.intensity * (cone / dist2) * optics.transmittance(dist);
                    c0 += E * kY0;
                    const float l1 = kY1 * kShL1Convolution;
                    c1 += E * (l1 * toLight.y);
                    c2 += E * (l1 * toLight.z);
                    c3 += E * (l1 * toLight.x);
                    scatterIrradiance += E;
                }
                // Section 6.3 multiple scattering, isotropic: uniform radiance over the
                // sphere => f0 = L * 4*pi*Y0, all L1 terms vanish.
                const glm::vec3 lms = optics.scatter * kIsoPhase * scatterIrradiance * msPath;
                c0 += lms * (4.0f * kPi * kY0);

                float* sh = m_sh[(size_t)((iz * kSizeY + iy) * kSizeX + ix)][0];
                const glm::vec3 coeff[kCoefficients] = {c0, c1, c2, c3};
                for (int c = 0; c < kCoefficients; ++c) {
                    sh[c * 3 + 0] = coeff[c].r;
                    sh[c * 3 + 1] = coeff[c].g;
                    sh[c * 3 + 2] = coeff[c].b;
                }
                const float dc = c0.r * kY0;
                dcMin = std::min(dcMin, dc);
                dcMax = std::max(dcMax, dc);
                dcSum += (double)dc;
            }
        }
    }

    upload();
    const bool firstBake = !m_baked;
    m_baked = true;
    m_lastBakeMs = std::chrono::duration<float, std::milli>(
                       std::chrono::steady_clock::now() - started)
                       .count();
    // The probes re-bake every frame (lamps ride on the camera); log only the first bake
    // and changes of the active light count so the runtime log stays readable.
    if (firstBake || usedLights != m_lastUsedLights) {
        logger::info("probes: baked %d probes from %d/%d lights in %.2f ms "
                     "(DC ambient %.5f..%.5f, mean %.5f, ms path %.1f m)",
                     kProbeCount, usedLights, lightCount, m_lastBakeMs, dcMin, dcMax,
                     dcSum / (double)kProbeCount, msPath);
    }
    m_lastUsedLights = usedLights;
}

void ProbeGrid::upload() {
    float data[(size_t)kProbeCount * 4];
    for (int c = 0; c < kCoefficients; ++c) {
        for (int i = 0; i < kProbeCount; ++i) {
            const float* sh = m_sh[(size_t)i][c];
            float* dst = &data[(size_t)i * 4];
            dst[0] = sh[0];
            dst[1] = sh[1];
            dst[2] = sh[2];
            dst[3] = 1.0f;
        }
        glTextureSubImage3D(m_textures[(size_t)c], 0, 0, 0, 0, kSizeX, kSizeY, kSizeZ,
                            GL_RGBA, GL_FLOAT, data);
    }
}

glm::vec3 ProbeGrid::sampleGrid(const glm::vec3& p, int coefficient) const {
    const glm::vec3 span = glm::max(m_worldMax - m_worldMin, glm::vec3(1e-3f));
    const glm::vec3 uv = (p - m_worldMin) / span;
    const glm::vec3 grid((float)kSizeX, (float)kSizeY, (float)kSizeZ);
    const glm::vec3 c = glm::clamp(uv * grid - 0.5f, glm::vec3(0.0f), grid - 1.0f);
    const int ix = std::min((int)c.x, kSizeX - 2);
    const int iy = std::min((int)c.y, kSizeY - 2);
    const int iz = std::min((int)c.z, kSizeZ - 2);
    const float fx = c.x - (float)ix;
    const float fy = c.y - (float)iy;
    const float fz = c.z - (float)iz;
    auto at = [&](int x, int y, int z) -> glm::vec3 {
        const float* sh = m_sh[(size_t)((z * kSizeY + y) * kSizeX + x)][coefficient];
        return glm::vec3(sh[0], sh[1], sh[2]);
    };
    // trilinear
    const glm::vec3 c00 = glm::mix(at(ix, iy, iz), at(ix + 1, iy, iz), fx);
    const glm::vec3 c10 = glm::mix(at(ix, iy + 1, iz), at(ix + 1, iy + 1, iz), fx);
    const glm::vec3 c01 = glm::mix(at(ix, iy, iz + 1), at(ix + 1, iy, iz + 1), fx);
    const glm::vec3 c11 = glm::mix(at(ix, iy + 1, iz + 1), at(ix + 1, iy + 1, iz + 1), fx);
    return glm::mix(glm::mix(c00, c10, fy), glm::mix(c01, c11, fy), fz);
}

glm::vec3 ProbeGrid::ambient(const glm::vec3& p) const {
    return sampleGrid(p, 0) * kY0;
}

glm::vec3 ProbeGrid::ambient(const glm::vec3& p, const glm::vec3& n) const {
    const glm::vec3 nn = glm::normalize(n);
    const glm::vec3 result = sampleGrid(p, 0) * kY0 +
                             (sampleGrid(p, 1) * nn.y + sampleGrid(p, 2) * nn.z +
                              sampleGrid(p, 3) * nn.x) * kY1;
    return glm::max(result, glm::vec3(0.0f));
}

void ProbeGrid::bind() const {
    for (int i = 0; i < kTextureCount; ++i) {
        glBindTextureUnit(kShaderUnit + i, m_textures[(size_t)i]);
    }
}

void ProbeGrid::bind(Shader& shader) const {
    bind();
    for (int i = 0; i < kTextureCount; ++i) {
        shader.setInt(uniformName(i), kShaderUnit + i);
    }
    shader.setVec3("uProbeMin", m_worldMin);
    shader.setVec3("uProbeSize", glm::max(m_worldMax - m_worldMin, glm::vec3(1e-3f)));
}

const char* ProbeGrid::uniformName(int index) {
    switch (index) {
        case 0: return "uProbeSH0";
        case 1: return "uProbeSH1";
        case 2: return "uProbeSH2";
        case 3: return "uProbeSH3";
        default: return "uProbeSH0";
    }
}