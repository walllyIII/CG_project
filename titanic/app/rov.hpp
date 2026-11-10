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
    float depthHoldTarget = 0.0f;
    float headingHoldTarget = 0.0f;
};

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
    RovState m_state;
};
