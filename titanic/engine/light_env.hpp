#pragma once
#include "engine/gl.hpp"
#include "engine/render_types.hpp"
#include "engine/shader.hpp"

// Everything a shader that includes shaders/common.glsl needs to evaluate the lamp
// rig: light parameters, the shadow depth array (bound twice: once through a
// compare sampler for hardware PCF, once raw for the PCSS blocker search) and the
// spectral water transmittance table.
struct LightEnv {
    static constexpr int kUnitShadowCompare = 8;
    static constexpr int kUnitShadowRaw = 9;
    static constexpr int kUnitWaterLut = 10;

    const SpotLight* lights = nullptr;   // kMaxLights entries
    GLuint shadowArray = 0;
    GLuint compareSampler = 0;
    GLuint rawSampler = 0;
    GLuint waterLut = 0;
    bool shadowsOn = true;

    // Call after shader.use().
    void bind(Shader& shader) const;
};
