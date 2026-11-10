#pragma once
#include "engine/math.hpp"
#include "engine/input.hpp"

// 6-DOF ROV flight model: mass/inertia, quadratic water drag, passive self-righting
// (centre of gravity below centre of buoyancy), depth hold (Z) and heading hold (X).
struct RovState {
    glm::vec3 position{0.0f, 7.0f, -30.0f};
    glm::vec3 velocity{0.0f};
    float yaw = kPi;          // heading; pi = facing +Z (toward the bow from the south)
    float pitch = 0.0f;
    float roll = 0.0f;
    float yawRate = 0.0f;
    float pitchRate = 0.0f;
    float rollRate = 0.0f;
    bool depthHold = false;
    bool headingHold = false;
    float depthHoldTarget = 0.0f;    // metres below the surface
    float headingHoldTarget = 0.0f;  // radians
};

// Work-class ROV (Hercules-class) flight model.
//   * 1800 kg dry, ~1.5x added mass: per-axis effective mass (surge/sway/heave) so
//     the vehicle feels heavy and direction-dependent.
//   * Thrusters: 1400 N horizontal / 1350 N vertical; Shift is a 2.7x overdrive.
//   * Linear + quadratic water drag per local axis: 0 -> 1 m/s takes ~2.6 s, coasting
//     from 1 m/s glides ~2 m over ~5 s before it creeps to rest.
//   * Pilot speed governor: 1.0 m/s (2.5 m/s with Shift) - the soft limit a real ROV
//     pilot dials in; the hull keeps accelerating until the governor pulls it back.
//   * Attitude is slow: yaw <= ~26 deg/s, pitch <= ~14 deg/s; mouse is angular
//     position control feeding a second-order slew, so the camera leans into turns.
//   * Passive self-righting: CG below CB keeps roll ~0 and the camera aim self-levels
//     (pitch target decays back to level when the mouse is released).
//   * Depth hold (Z) and heading hold (X) autopilots; pilot input on the same axis
//     re-trims the setpoint (jog, then hold) like a real ROV.
// Stable at the fixed 1/120 s step (all rate dynamics <= ~4 1/s); mouse deltas are
// consumed on the first substep so the 8-step catch-up cannot multiply the input.
class Rov {
public:
    void init(const glm::vec3& position, float yawRadians, float pitchRadians);
    void update(float dt, const Input& input);
    void setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees);
    Camera camera() const;
    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::vec3 up() const;
    const RovState& state() const { return m_state; }
    void toggleDepthHold();
    void toggleHeadingHold();
    float speed() const { return glm::length(m_state.velocity); }

private:
    void updateAttitude(float dt, float mouseDX, float mouseDY, float arrowYaw, float arrowPitch,
                        float lateralAccelLocal);
    void applyWorldLimits();
    void guardFiniteState();

    RovState m_state;
    RovState m_previousState;          // last known-good state, restored by the NaN guard
    float m_yawTarget = kPi;           // pilot-commanded heading (rad)
    float m_pitchTarget = 0.0f;        // pilot-commanded tilt (rad), self-levelling
    float m_depthHoldVy = 0.0f;        // last depth-hold climb rate command (diagnostics)
};
