#pragma once
#include "engine/math.hpp"

// What the pilot asked for this frame, already decoded from keyboard/mouse by App
// (the flight model itself never touches the input layer).
struct PilotInput {
    float surge = 0.0f;      // W/S   : -1 .. 1 along the camera axis
    float sway = 0.0f;       // A/D   : -1 .. 1 to starboard
    float heave = 0.0f;      // Space/E up, Ctrl/Q/C down : -1 .. 1 along world up
    float lookYaw = 0.0f;    // radians of heading change requested this frame (mouse)
    float lookPitch = 0.0f;  // radians of tilt change requested this frame (mouse)
    float yawKeys = 0.0f;    // arrow keys, -1 .. 1 (rate command)
    float pitchKeys = 0.0f;
    bool boost = false;      // Shift : thruster overdrive
    bool precision = false;  // Alt   : fine positioning (quarter thrust)
    bool zoom = false;       // RMB   : camera zoom
};

struct RovState {
    glm::vec3 position{0.0f, 7.0f, -30.0f};
    glm::vec3 velocity{0.0f};
    float yaw = kPi;          // heading; pi = facing +Z (toward the bow from the south)
    float pitch = 0.0f;
    float roll = 0.0f;
    bool depthHold = false;   // Z: W/S stay level, depth autopilot holds the altitude
    bool headingHold = false; // kept for the OSD annunciator (unused by the new model)
    float depthHoldTarget = 0.0f;    // metres below the surface
    float gear = 1.0f;        // mouse-wheel thruster gain, 0.25 .. 4
    float fovY = 55.0f * kDegToRad;
    bool touchingHull = false;
};

// Work-class ROV flight model (Hercules-class), tuned to be *flyable*:
//   * the camera head follows the mouse directly (a ~50 ms servo lag gives it weight,
//     but it goes exactly where it is pointed and stays there - no self-centring);
//   * translation has real inertia: thrust accelerates the vehicle, linear + quadratic
//     water drag bleeds the speed off, so it coasts for about a second after the key is
//     released and never stops dead;
//   * W/S fly along the view axis (free-flight). With depth hold (Z) the vehicle keeps
//     its depth and W/S/A/D only move it horizontally - the survey mode;
//   * mouse wheel = thruster gain ("gear"), Shift = overdrive, Alt = fine positioning;
//   * the vehicle cannot enter the sediment or the wreck: an analytic model of the bow
//     section pushes it back out and lets it slide along the plating.
// update() accepts any frame dt and sub-steps internally at <= 1/120 s, so the feel is
// identical at 30, 60 or 240 FPS and no input is ever dropped.
class Rov {
public:
    void init(const glm::vec3& position, float yawRadians, float pitchRadians);
    void update(float dt, const PilotInput& pilot);
    void setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees, bool zoom = false);
    Camera camera() const;
    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;
    const RovState& state() const { return m_state; }
    void toggleDepthHold();
    void levelCamera();
    void adjustGear(float notches);
    float speed() const { return glm::length(m_state.velocity); }
    float thrustFraction() const { return m_thrustFraction; }

private:
    void step(float dt, const PilotInput& pilot);
    void applyWorldLimits();
    void guardFiniteState();

    RovState m_state;
    RovState m_previousState;          // last known-good state, restored by the NaN guard
    float m_yawTarget = kPi;           // where the pilot is pointing the camera head
    float m_pitchTarget = 0.0f;
    float m_fovTarget = 55.0f * kDegToRad;
    float m_thrustFraction = 0.0f;
};
