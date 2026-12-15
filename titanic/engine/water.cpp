#include "engine/water.hpp"
#include "engine/log.hpp"

#include <cmath>
#include <vector>

namespace water {
namespace {

constexpr int kBands = 31;               // 400, 410, ... 700 nm
constexpr float kLambda0 = 400.0f;
constexpr float kLambdaStep = 10.0f;

// Pure water absorption a_w (1/m), Pope & Fry 1997 (integrating cavity), 10 nm steps.
const float kPureWaterAbsorption[kBands] = {
    0.00663f, 0.00473f, 0.00454f, 0.00495f, 0.00635f, 0.00922f, 0.00979f, 0.0106f,
    0.0127f,  0.0150f,  0.0204f,  0.0325f,  0.0409f,  0.0434f,  0.0474f,  0.0565f,
    0.0619f,  0.0695f,  0.0896f,  0.1351f,  0.2224f,  0.2644f,  0.2755f,  0.2916f,
    0.3108f,  0.340f,   0.410f,   0.439f,   0.465f,   0.516f,   0.624f};

float gauss(float x, float mean, float sigma) {
    const float d = (x - mean) / sigma;
    return std::exp(-0.5f * d * d);
}

// Cool-white LED: narrow blue pump + broad yellow phosphor.
float lampSpectrum(float lambda) {
    return 1.00f * gauss(lambda, 452.0f, 11.0f) + 0.62f * gauss(lambda, 560.0f, 58.0f);
}

// Broadcast-camera style channel sensitivities.
float sensorResponse(int channel, float lambda) {
    switch (channel) {
        case 0: return gauss(lambda, 600.0f, 35.0f);
        case 1: return gauss(lambda, 540.0f, 40.0f);
        default: return gauss(lambda, 460.0f, 30.0f);
    }
}

}  // namespace

bool Optics::update(float cdom440, float turbidity, float whiteBalanceDistance) {
    if (lut != 0 && cdom440 == m_cdom && turbidity == m_turbidity &&
        whiteBalanceDistance == m_wbDistance) {
        return false;
    }
    m_cdom = cdom440;
    m_turbidity = turbidity;
    m_wbDistance = whiteBalanceDistance;

    float attenuation[kBands];   // beam attenuation c = a_w + a_cdom + b
    float scattering[kBands];
    float weight[3][kBands];
    float weightSum[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < kBands; ++i) {
        const float lambda = kLambda0 + kLambdaStep * (float)i;
        const float cdom = cdom440 * std::exp(-0.014f * (lambda - 440.0f));
        // Particle scattering is only weakly wavelength dependent (~lambda^-0.7).
        scattering[i] = turbidity * std::pow(550.0f / lambda, 0.7f);
        attenuation[i] = kPureWaterAbsorption[i] + cdom + scattering[i];
        for (int c = 0; c < 3; ++c) {
            weight[c][i] = sensorResponse(c, lambda) * lampSpectrum(lambda);
            weightSum[c] += weight[c][i];
        }
    }

    auto integrate = [&](float distance) {
        glm::vec3 t(0.0f);
        for (int c = 0; c < 3; ++c) {
            float sum = 0.0f;
            for (int i = 0; i < kBands; ++i) sum += weight[c][i] * std::exp(-attenuation[i] * distance);
            t[c] = sum / weightSum[c];
        }
        return t;
    };

    std::vector<float> pixels((size_t)kLutSize * 4);
    for (int i = 0; i < kLutSize; ++i) {
        const float u = (float)i / (float)(kLutSize - 1);
        const float distance = kLutMaxDistance * u * u;
        m_table[i] = integrate(distance);
        pixels[(size_t)i * 4 + 0] = m_table[i].r;
        pixels[(size_t)i * 4 + 1] = m_table[i].g;
        pixels[(size_t)i * 4 + 2] = m_table[i].b;
        pixels[(size_t)i * 4 + 3] = 1.0f;
    }
    if (lut == 0) {
        glCreateTextures(GL_TEXTURE_2D, 1, &lut);
        glTextureStorage2D(lut, 1, GL_RGBA32F, kLutSize, 1);
        glTextureParameteri(lut, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(lut, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(lut, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(lut, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glTextureSubImage2D(lut, 0, 0, 0, kLutSize, 1, GL_RGBA, GL_FLOAT, pixels.data());

    // White balance: neutral for a white target at the working distance (out and back).
    const glm::vec3 atTarget = integrate(2.0f * std::max(0.0f, whiteBalanceDistance));
    whiteBalance = glm::vec3(atTarget.g) / glm::max(atTarget, glm::vec3(1e-6f));

    for (int c = 0; c < 3; ++c) {
        float sum = 0.0f;
        for (int i = 0; i < kBands; ++i) sum += weight[c][i] * scattering[i];
        scatter[c] = sum / weightSum[c];
    }
    const int laserBand = 25;   // 650 nm
    laserExtinction = attenuation[laserBand];

    const glm::vec3 t5 = integrate(5.0f), t15 = integrate(15.0f), t40 = integrate(40.0f);
    logger::info("water optics: b=%.4f 1/m, cdom=%.4f 1/m, WB @ %.1f m -> gains (%.2f %.2f %.2f)",
                 turbidity, cdom440, whiteBalanceDistance, whiteBalance.r, whiteBalance.g, whiteBalance.b);
    logger::info("  T(5 m)=(%.3f %.3f %.3f)  T(15 m)=(%.3f %.3f %.3f)  T(40 m)=(%.4f %.3f %.3f)",
                 t5.r, t5.g, t5.b, t15.r, t15.g, t15.b, t40.r, t40.g, t40.b);
    return true;
}

void Optics::destroy() {
    if (lut) { glDeleteTextures(1, &lut); lut = 0; }
    m_cdom = m_turbidity = m_wbDistance = -1.0f;
}

glm::vec3 Optics::whiteBalanceFor(float distance) const {
    const glm::vec3 atTarget = transmittance(2.0f * std::max(0.0f, distance));
    return glm::vec3(atTarget.g) / glm::max(atTarget, glm::vec3(1e-6f));
}

glm::vec3 Optics::transmittance(float distance) const {
    const float u = std::sqrt(clampf(distance / kLutMaxDistance, 0.0f, 1.0f)) * (float)(kLutSize - 1);
    const int i0 = std::min((int)u, kLutSize - 2);
    const float f = u - (float)i0;
    return glm::mix(m_table[i0], m_table[i0 + 1], f);
}

}  // namespace water
