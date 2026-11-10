#include "app/rov.hpp"
#include "engine/noise.hpp"

// Skeleton flight model (app agent refines feel/tuning).
namespace {
constexpr float kMaxSpeed = 1.0f;          // m/s, real work-class ROV scale
constexpr float kBoostSpeed = 2.5f;        // demo boost (Shift)
constexpr float kSeaLevelY = 3804.6f;      // world Y of the sea surface (depth readout)
constexpr float kLinearDrag = 1.8f;
constexpr float kQuadraticDrag = 0.9f;
}

void Rov::init(const glm::vec3& position, float yawRadians, float pitchRadians) {
    m_state = RovState{};
    m_state.position = position;
    m_state.yaw = yawRadians;
    m_state.pitch = pitchRadians;
    m_state.depthHoldTarget = kSeaLevelY - position.y;
    m_state.headingHoldTarget = yawRadians;
}

void Rov::setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees) {
    m_state.position = position;
    m_state.yaw = yawDegrees * kDegToRad;
    m_state.pitch = pitchDegrees * kDegToRad;
    m_state.roll = 0.0f;
    m_state.velocity = glm::vec3(0.0f);
    m_state.yawRate = m_state.pitchRate = m_state.rollRate = 0.0f;
    m_state.depthHoldTarget = kSeaLevelY - position.y;
    m_state.headingHoldTarget = m_state.yaw;
}

void Rov::toggleDepthHold() {
    m_state.depthHold = !m_state.depthHold;
    if (m_state.depthHold) m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;
}
void Rov::toggleHeadingHold() {
    m_state.headingHold = !m_state.headingHold;
    if (m_state.headingHold) m_state.headingHoldTarget = m_state.yaw;
}

void Rov::update(float dt, const Input& input) {
    if (dt <= 0.0f) return;
    float boost = input.down(GLFW_KEY_LEFT_SHIFT) || input.down(GLFW_KEY_RIGHT_SHIFT) ? 1.0f : 0.0f;
    float maxSpeed = kMaxSpeed + boost * (kBoostSpeed - kMaxSpeed);
    float accel = 0.9f;

    float thrustF = (input.down(GLFW_KEY_W) ? 1.0f : 0.0f) - (input.down(GLFW_KEY_S) ? 1.0f : 0.0f);
    float thrustR = (input.down(GLFW_KEY_D) ? 1.0f : 0.0f) - (input.down(GLFW_KEY_A) ? 1.0f : 0.0f);
    float thrustU = (input.down(GLFW_KEY_SPACE) ? 1.0f : 0.0f) - (input.down(GLFW_KEY_LEFT_CONTROL) ? 1.0f : 0.0f);

    glm::vec3 fwd = forward();
    glm::vec3 rgt = right();
    glm::vec3 accelWorld = (fwd * thrustF + rgt * thrustR) * accel;
    if (std::abs(thrustU) > 0.0f) accelWorld.y += thrustU * accel;

    if (m_state.depthHold && std::abs(thrustU) < 0.01f) {
        float depth = kSeaLevelY - m_state.position.y;
        float error = m_state.depthHoldTarget - depth;
        accelWorld.y += clampf(error * 0.5f, -0.8f, 0.8f);
    }

    m_state.velocity += accelWorld * dt;
    float speed = glm::length(m_state.velocity);
    if (speed > 1e-5f) {
        glm::vec3 drag = -glm::normalize(m_state.velocity) * (kLinearDrag * speed + kQuadraticDrag * speed * speed) * 0.15f;
        m_state.velocity += drag * dt;
    }
    if (glm::length(m_state.velocity) > maxSpeed) {
        m_state.velocity = glm::normalize(m_state.velocity) * maxSpeed;
    }
    m_state.position += m_state.velocity * dt;

    // Mouse / arrow yaw + pitch, with hold modes damping rate to zero.
    float mouseYaw = input.mouseDeltaX() * 0.0016f;
    float mousePitch = -input.mouseDeltaY() * 0.0016f;
    m_state.yawRate = mouseYaw * 60.0f;
    m_state.pitchRate = mousePitch * 60.0f;
    m_state.yaw += m_state.yawRate * dt;
    m_state.pitch = clampf(m_state.pitch + m_state.pitchRate * dt, -80.0f * kDegToRad, 80.0f * kDegToRad);

    if (m_state.headingHold) {
        float error = m_state.headingHoldTarget - m_state.yaw;
        while (error > kPi) error -= 2.0f * kPi;
        while (error < -kPi) error += 2.0f * kPi;
        m_state.yaw += clampf(error * 1.5f, -0.5f, 0.5f) * dt;
    }

    // Passive self-righting (CG below CB) and pitch damping.
    m_state.roll = 0.0f;
    m_state.rollRate = 0.0f;
    m_state.pitch += (-m_state.pitch * 0.35f) * dt;

    // Keep the ROV out of the sediment and below the surface.
    float ground = noise::seabedHeight(m_state.position.x, m_state.position.z) + 0.6f;
    if (m_state.position.y < ground) {
        m_state.position.y = ground;
        m_state.velocity.y = std::max(0.0f, m_state.velocity.y);
    }
    float minY = -3795.0f + 5.0f;
    (void)minY;
}

Camera Rov::camera() const {
    Camera cam;
    cam.position = m_state.position;
    cam.yaw = m_state.yaw;
    cam.pitch = m_state.pitch;
    cam.roll = m_state.roll;
    return cam;
}

glm::vec3 Rov::forward() const {
    return glm::normalize(glm::vec3(std::sin(m_state.yaw) * std::cos(m_state.pitch),
                                    std::sin(m_state.pitch),
                                    -std::cos(m_state.yaw) * std::cos(m_state.pitch)));
}
glm::vec3 Rov::right() const {
    return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}
glm::vec3 Rov::up() const {
    return glm::normalize(glm::cross(right(), forward()));
}
