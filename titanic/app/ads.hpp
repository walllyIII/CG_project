#pragma once
#include "engine/math.hpp"

#include <functional>

// What the pilot asked for this frame (the simulation never reads the keyboard itself).
struct AdsInput {
    float moveForward = 0.0f;   // W/S  -1..1 along the view axis (horizontal component when walking)
    float moveRight = 0.0f;     // A/D  -1..1
    float moveUp = 0.0f;        // Space / C (swim) -1..1 world up
    float lookYaw = 0.0f;       // radians requested this frame (mouse)
    float lookPitch = 0.0f;
    float yawKeys = 0.0f;       // arrow keys, -1..1 rate command
    float pitchKeys = 0.0f;
    bool boost = false;         // Shift: thruster overdrive (swim) / brisker walk
    bool swim = false;          // Space held: request thruster swimming
    bool interact = false;      // E
    bool scan = false;          // Q (edge-triggered)
    bool lightAim = false;      // MMB held: mouse aims the hand lamp instead of the head
    bool zoom = false;          // RMB: silt blower in the pressure suit
};

enum class AdsMode { Walking, Swimming };

struct AdsState {
    glm::vec3 position{0.0f, 8.0f, -30.0f};
    glm::vec3 velocity{0.0f};
    float yaw = kPi;
    float pitch = 0.0f;
    float roll = 0.0f;
    AdsMode mode = AdsMode::Swimming;
    bool onGround = false;
    float fovY = 62.0f * kDegToRad;

    // life support (v2 9.2) - exposed early so the HUD/lights can consume them in W2
    float oxygenSeconds = 48.0f * 60.0f;
    float battery = 1.0f;
    float lampDim = 1.0f;        // 0.35 .. 1.0, battery-coupled
    float lampTempK = 6500.0f;   // 6500 -> 4200 K, battery-coupled
    bool lowOxygen = false;
    bool lowBattery = false;

    // presentation
    float gaitPhase = 0.0f;
    int gaitStep = 0;
    float stepTimer = 0.0f;
    float altitudeM = 0.0f;
    float depthM = 3798.6f;
    float speed = 0.0f;
    float scanTimer = 0.0f;      // 2 s sonar pulse
    int scanPulseId = 0;
    bool handLampAim = false;    // MMB: lamp decoupled from the head
    glm::vec2 handLampYawPitch{0.0f, 0.0f};   // lamp direction relative to the head

    // Rescue state (v2 9.2). When either resource is
    // empty the pilot has 10 s to get back to the ARGONAUT, then the dive is lost.
    bool rescueCountdown = false;
    float rescueSeconds = 0.0f;
    bool rescued = false;       // true on the frame the tender swaps life support
    bool missionFailed = false;
};

// First-person ADS-12 exosuit controller (v2 M3). Walking (0.7 m/s, heavy gait) and
// swimming (thrusters, 0.9 / 1.8 m/s) switch automatically; collision against the wreck
// goes through scene/collision.hpp.
class Ads {
public:
    void init(const glm::vec3& position, float yawRadians, float pitchRadians);
    void setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees);
    void update(float dt, const AdsInput& input);
    void levelCamera();
    Camera camera() const;
    glm::mat4 gearTransform() const;      // world matrix of the camera-space first-person rig

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;
    const AdsState& state() const { return m_state; }
    static constexpr float eyeHeight() { return 1.72f; }

    // Called on every footfall (App routes it to silt particles + deformation footprints).
    std::function<void(const glm::vec3& footWorldPosition, float radius)> onFootstep;
    // Called when the hand lamp should throw a silt cloud (W4 silt blower).
    std::function<void(const glm::vec3& origin, const glm::vec3& dir)> onToolImpact;

    // The App may tell the controller where the ARGONAUT is so the rescue countdown can
    // succeed (v2 9.2: get back within 10 s). Optional; -1e9 y means "unknown".
    void setRescuePoint(const glm::vec3& argusWorld) { m_rescuePoint = argusWorld; }
    void refit();
    void setWorkLights(bool enabled) { m_workLights=enabled; }
    static constexpr float dockRadius=6.f;
    static constexpr float reserveSeconds=10.f;
    // Free-exploration mode: life support / battery do not drain (demo & screenshots).
    void setInfiniteResources(bool infinite) { m_infiniteResources = infinite; }
    // Hide the first-person rig (set by TITANIC_GEAR=0; also useful for dev captures).
    void setGearVisible(bool visible) { m_gearVisible = visible; }
    bool gearVisible() const { return m_gearVisible; }

private:
    void step(float dt, const AdsInput& input);
    void updatePresentation(float dt, const AdsInput& input);

    AdsState m_state;
    glm::vec3 m_eye{0.0f, 1.72f, 0.0f};
    glm::vec3 m_lastGoodPosition{0.0f, 8.0f, -30.0f};
    glm::vec3 m_rescuePoint{0.0f, -1.0e9f, 0.0f};
    float m_yawTarget = kPi;
    float m_pitchTarget = 0.0f;
    float m_bobPhase = 0.0f;
    float m_stepAccumulator = 0.0f;
    float m_stepParity = 1.0f;        // +1 / -1 alternating foot
    float m_thrusterRise = 0.0f;      // 0.4 s spool-up
    float m_scanCooldown = 0.0f;
    float m_handLampYaw = 0.0f;       // lamp aim relative to the head (rad)
    float m_handLampPitch = 0.0f;
    float m_toolCooldown = 0.0f;      // silt blower cadence
    float m_thrusterFraction = 0.0f;  // 0..1, for HUD/audio hooks
    float m_holdDepthY = 0.0f;        // swimming auto depth hold target (feet Y)
    bool m_workLights=true;
    bool m_initialized=false;
    bool m_infiniteResources = false;
    bool m_gearVisible = true;
    bool m_hadWalkContact = false;
};
