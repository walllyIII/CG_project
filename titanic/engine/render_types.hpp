#pragma once
#include "engine/math.hpp"

// -----------------------------------------------------------------------------
// Shared render types. Units: metres, scene-linear radiometric units chosen so
// that ONE ROV lamp gives an irradiance of 1.0 on a surface 3 m away on its axis
// (radiant intensity 9). Absolute scale is irrelevant: the camera meters the scene
// and sets its own exposure, exactly like the real vehicle's video chain.
// -----------------------------------------------------------------------------

constexpr int kMaxLights = 6;          // 0/1 Argus key, 2/3 Argus side, 4/5 helmet lamps (5 = hand lamp)
constexpr int kShadowMapSize = 2048;

struct SpotLight {
    glm::vec3 position{0.0f};
    glm::vec3 direction{0.0f, 0.0f, 1.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};   // shadow frustum axes (uv.x / uv.y directions)
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 intensity{0.0f};     // on-axis radiant intensity (RGB), 0 = off
    float cosInner = 0.9f;         // full intensity inside this half-angle
    float cosOuter = 0.75f;        // zero outside this half-angle
    float nearZ = 0.25f;           // shadow frustum
    float farZ = 60.0f;
    float tanHalfFov = 1.0f;       // of the (square) shadow frustum
    float sourceRadius = 0.08f;    // emitter radius in metres, drives PCSS penumbrae
    bool enabled = true;
    float shadowStrength = 1.0f;   // 0 = this light has no shadow layer (cheap wide filler)
    glm::mat4 viewProj{1.0f};
};

struct FrameInput {
    Camera camera;
    glm::vec3 rovPosition{0.0f};
    glm::vec3 rovForward{0.0f, 0.0f, 1.0f};
    glm::vec3 rovRight{1.0f, 0.0f, 0.0f};
    glm::vec3 rovUp{0.0f, 1.0f, 0.0f};
    // Argus (the tow-sled hovering above Hercules) carries the big overhead lights.
    glm::vec3 argusPosition{0.0f, 20.0f, 0.0f};
    glm::vec3 argusTarget{0.0f, 0.0f, 0.0f};
    // ADS lamp rig (v2 6.1): battery-coupled dimmer / colour temperature, plus the
    // aimable hand-held lamp (frame 5).
    float lampDim = 1.0f;
    float lampTempK = 6500.0f;
    bool handLampOn = false;
    glm::vec3 handLampDir{0.0f, 0.0f, -1.0f};
    float dofFocusOverride = -1.0f;   // dev: >0 forces the DOF focus distance (m)
    float time = 0.0f;
    float dt = 1.0f / 60.0f;
    int width = 0;
    int height = 0;
    bool cameraCut = false;   // teleport / first frame: drop temporal history, snap exposure
    bool still = false;       // offline still: converge the temporal filter to a true average
    bool rovRig = false;     // independent arm geometry for the ROV and the diving suit
    bool interactive = false; // allow stale range samples instead of stalling the GPU queue
};

struct RenderParams {
    // --- lights ---------------------------------------------------------------
    bool lightsOn = true;            // the two ROV lamps
    bool argusOn = true;             // overhead Argus flood
    bool surveyOn = true;            // layered oxide and sediment scan maps
    float lampIntensity = 5.6f;      // per lamp, see units above
    bool lampAuto = true;            // the pilot aid that dims the lamps when nothing is in their reach
    float lampDimmer = 1.0f;         // 0..1, set by the app every frame (1 = full power)
    float argusIntensity = 900.0f;   // a bank of HMI heads, far brighter than the vehicle lamps
    float lightSeparation = 0.16f;   // lateral offset of each helmet lamp from the lens (m)
    float lampRise = 0.87f;          // how far above the lens the lamp bar sits with the outriggers out (m)
    float lampInnerDeg = 22.0f;      // beam: full intensity inside this half-angle ...
    float lampOuterDeg = 38.0f;      // ... and nothing outside this one
    float argusInnerDeg = 14.0f;     // Argus flood beam: a pool of light around the subject, darkness beyond
    float argusOuterDeg = 41.0f;
    bool shadowsOn = true;

    // --- water ----------------------------------------------------------------
    float turbidity = 0.0036f;        // effective particle scattering coefficient b (1/m)
    float cdom = 0.010f;             // dissolved organics absorption at 440 nm (1/m)
    float whiteBalanceDistance = 3.0f;   // the camera is white-balanced for a target at this range
    bool wbAuto = true;              // auto white balance: follow the light that is actually on the subject
    float wbNear = 1.5f;             // ... lamp-lit close work
    float wbFar = 2.15f;              // ... Argus-lit wide shots (long, blue light paths)
    bool fogOn = true;               // volumetric single scattering
    bool snowOn = true;              // marine snow particles
    float snowAmount = 1.0f;

    // --- camera ---------------------------------------------------------------
    bool autoExposure = true;
    float exposureComp = -0.43f;       // EV added on top of the metered exposure
    float manualEV = 5.0f;           // used when autoExposure is off: exposure = 2^EV
    float maxGain = 40.0f;           // auto exposure never amplifies more than this (open water stays dark)
    int tonemapper = 1;              // 0 = AgX, 1 = ACES (Hill fit)
    bool tonemapOn = true;           // off = plain exposure + display gamma (debug)
    bool taaOn = true;
    bool bloomOn = true;
    float bloomStrength = 0.027f;    // fraction of the image energy spread by lens glare
    bool lensOn = true;              // dome-port barrel distortion + lateral chromatic aberration
    bool vignetteOn = true;
    bool grainOn = false;             // gain-dependent sensor noise
    bool laserOn = true;             // twin scaling lasers, 10 cm apart, drawn in-world
    bool decalsOn = true;            // W6 deferred decals (rust/silt/drag/footprints); TITANIC_DECAL=0
    bool siltOn = true;              // GPU particles: silt clouds / dust / bubbles (v2 9.4); TITANIC_SILT=0

    // --- ambient occlusion (W6) -----------------------------------------------
    bool aoOn = true;                // GTAO pass (TITANIC_AO=0 for A/B comparisons)
    float aoStrength = 0.98f;        // 0 = off, 1 = full AO product
    float aoRadius = 1.25f;           // world-space horizon search radius (m)

    // --- depth of field (W6) ---------------------------------------------------
    bool dofOn = true;               // auto: only kicks in during close work (focus < ~3.5 m)
    float dofFocusDistance = 0.0f;   // manual focus override (m); 0 = use the range under the reticle
    float dofAperture = 1.0f;        // blur scale (aperture of the virtual lens)
    float dofMaxCoc = 14.0f;         // maximum circle of confusion in full-res pixels

    // --- filmic grade (W6) -----------------------------------------------------
    bool gradeOn = true;
    float gradeLift = 0.010f;        // raises the black point gently (lift)
    float gradeGamma = 1.0f;         // mid-tone contrast (gamma)
    float gradeGain = 1.0f;          // overall gain
    float gradeTemperature = 0.0f;   // -1 cool ... +1 warm (amber/teal axis)
    float gradeSplit = 1.0f;         // teal shadows / amber highlights split-tone amount

    // --- screen-space reflections (W6) -----------------------------------------
    bool ssrOn = true;               // G-buffer SSR on wet/low-roughness surfaces (TITANIC_SSR=0 for A/B)
    float ssrStrength = 0.24f;        // reflection intensity (Fresnel-weighted)
    float ssrMaxRoughness = 0.75f;   // upper bound of the soft wetness mask (silt/sediment >=0.95 stays dry)

    // --- lens flare (W6) -------------------------------------------------------
    bool flareOn = true;
    float flareStrength = 0.035f;    // hexagonal ghosts when a lamp shines into the lens

    int debugView = 0;               // 0 = final, 1 = albedo, 2 = normals, 3 = shadow/lighting only
};
