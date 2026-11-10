#pragma once
#include "engine/math.hpp"
#include "engine/gl.hpp"
#include <array>

// Two ROV LED spot lights (6500 K), mounted at +/- lightSeparation from the camera plane.
struct SpotLight {
    glm::vec3 position{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    glm::vec3 color{1.0f, 0.98f, 0.95f};   // linear, includes intensity
    glm::vec3 linearColor{1.0f, 0.98f, 0.95f};
    float intensity = 70.0f;               // calibrated: albedo 0.2 lambert at 5 m -> mid grey
    float cosInner = std::cos(40.0f * kDegToRad);
    float cosOuter = std::cos(60.0f * kDegToRad);
    float range = 90.0f;
    bool castShadow = true;
    glm::mat4 viewProj{1.0f};
    GLuint shadowTex = 0;
};

struct FrameInput {
    Camera camera;
    glm::vec3 rovPosition{0.0f};
    glm::vec3 rovForward{0.0f, 0.0f, 1.0f};
    glm::vec3 rovRight{1.0f, 0.0f, 0.0f};
    float time = 0.0f;
    float dt = 0.0f;
    int width = 0;
    int height = 0;
};

// Everything ImGui / hotkeys can touch. Defaults are the teaser calibration.
struct RenderParams {
    // exposure / post
    float exposureEV = 0.0f;
    float bloomStrength = 0.04f;
    bool tonemapOn = true;
    bool bloomOn = true;
    bool vignetteOn = true;
    bool grainOn = true;

    // lights
    bool lightsOn = true;
    float lightIntensity = 70.0f;
    float lightSeparation = 0.45f;       // metres; B key animates 0.45 <-> 1.20
    bool shadowsOn = true;
    float lightColorTemperature = 6500.0f;

    // water optics (Pope & Fry 1997 / Smith & Baker 1981, m^-1, R/G/B at 650/550/450 nm)
    glm::vec3 sigmaAbsorption{0.340f, 0.0638f, 0.0145f};
    glm::vec3 sigmaMolecular{0.0010f, 0.0019f, 0.0045f};
    // Turbidity = suspended-particulate scattering (m^-1). The brief's default 0.08 m^-1
    // is a coastal/near-bottom value that limits visibility to < 10 m, which contradicts the
    // reference Nautilus/Magellan footage (wreck readable at 15-20 m in clear deep water).
    // 0.004 m^-1 = thin near-bottom nepheloid layer at the wreck site; pure-water absorption
    // (Pope & Fry) is unchanged, so red still dies in ~3 m and blue carries 40+ m.
    // The ImGui slider still exposes the full 0..1 range; the report documents the deviation.
    float turbidity = 0.004f;
    // TTHG phase function (Petzold g ~ 0.924; split keeps the back-scatter lobe)
    float g1 = 0.85f;
    float g2 = -0.30f;
    float phaseW = 0.93f;
    float fogDensityScale = 1.0f;

    // features
    bool fogOn = true;
    bool snowOn = true;
    bool laserOn = true;
    bool debugShadowMap = false;

    glm::vec3 sigmaScattering() const {
        return sigmaMolecular + glm::vec3(turbidity);
    }
    glm::vec3 sigmaExtinction() const {
        return sigmaAbsorption + sigmaScattering();
    }
};
