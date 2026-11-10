#include "app/rov.hpp"

#include "engine/log.hpp"
#include "engine/noise.hpp"

#include <cmath>

// -----------------------------------------------------------------------------
// Work-class ROV flight model (Hercules-class). The numbers are chosen for *feel*:
// a 1.8 t vehicle with roughly 1.5x added mass per axis, two thruster groups and a
// lot of water to push around. Integrated with semi-implicit Euler at the fixed
// 1/120 s step used by the App accumulator.
// -----------------------------------------------------------------------------
namespace {

constexpr float kSeaLevelY = 3804.6f;   // world Y of the sea surface

// --- hull + water ------------------------------------------------------------
// Effective mass (kg) per local axis: dry 1800 kg + added mass, surge 1.5x,
// sway 1.78x, heave 1.39x. Lateral motion is the heaviest axis for a boxy ROV.
constexpr glm::vec3 kEffectiveMass{2700.0f, 3200.0f, 2500.0f};
// Linear + quadratic drag per local axis (N per (m/s) and N per (m/s)^2). The
// linear term dominates at ROV speeds, which is why the vehicle glides to a stop.
constexpr glm::vec3 kLinearDrag{1200.0f, 1500.0f, 1100.0f};
constexpr glm::vec3 kQuadraticDrag{80.0f, 110.0f, 90.0f};

constexpr float kThrustHorizontal = 1400.0f;  // N, fore/aft + lateral thruster group
constexpr float kThrustVertical = 1350.0f;    // N, vertical thruster group
constexpr float kBoostThrust = 2.7f;          // Shift: thruster overdrive

// --- pilot speed governor ("real ROVs have a selectable speed limit") --------
constexpr float kMaxSpeed = 1.0f;             // m/s
constexpr float kBoostSpeed = 2.5f;           // m/s with Shift
constexpr float kGovernorResponse = 16.0f;    // 1/s, soft pull-back at the limit

// --- yaw (slow, heavy, water-damped) ----------------------------------------
constexpr float kYawRateMax = 0.45f;          // rad/s (~26 deg/s)
constexpr float kYawPerPixel = 0.0032f;       // rad of commanded heading per mouse px
constexpr float kYawArrowRate = 0.10f;        // rad/s while an arrow key is held
constexpr float kYawGainManual = 2.6f;        // 1/s: heading error -> yaw rate
constexpr float kYawGainHold = 3.6f;          // autopilot is stiffer while holding
constexpr float kYawResponse = 1.9f;          // 1/s angular inertia
constexpr float kYawQuadDrag = 0.55f;         // rotational water drag
constexpr float kYawSettleDeadband = 0.0026f; // rad (~0.15 deg)

// --- pitch (slower than yaw, self-levelling) --------------------------------
constexpr float kPitchRateMax = 0.24f;        // rad/s (~14 deg/s)
constexpr float kPitchPerPixel = 0.0022f;     // rad of aim per mouse px
constexpr float kPitchArrowRate = 0.07f;      // rad/s while an arrow key is held
constexpr float kPitchAimGain = 4.0f;         // 1/s: aim error -> pitch rate
constexpr float kPitchResponse = 2.4f;        // 1/s
constexpr float kPitchAimDecay = 1.7f;        // 1/s, CG/CB pendulum self-levelling
constexpr float kPitchLimit = 30.0f * kDegToRad;

// --- roll (passive self-righting, CG below CB) ------------------------------
constexpr float kRollRighting = 2.4f;         // rad/s^2 per rad
constexpr float kRollDamping = 2.2f;          // 1/s
constexpr float kRollCoupling = 0.035f;       // roll reaction to lateral thrust
constexpr float kRollLimit = 25.0f * kDegToRad;

// --- autopilots --------------------------------------------------------------
constexpr float kDepthHoldGain = 0.55f;       // 1/s, depth error -> climb rate
constexpr float kDepthHoldVyMax = 0.45f;      // m/s
constexpr float kDepthHoldResponse = 3.8f;    // normalized thrust per (m/s) rate error

// --- world limits ------------------------------------------------------------
constexpr float kSeabedClearance = 1.8f;      // m between camera and sediment
constexpr float kSurfaceClearance = 2.5f;     // m below the sea surface
constexpr float kWorldLimit = 185.0f;         // stay over the 400 x 400 m patch

float wrapAngle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

bool finite(float v) { return std::isfinite(v); }

}  // namespace

void Rov::init(const glm::vec3& position, float yawRadians, float pitchRadians) {
    m_state = RovState{};
    m_state.position = position;
    m_state.yaw = wrapAngle(yawRadians);
    m_state.pitch = clampf(pitchRadians, -kPitchLimit, kPitchLimit);
    m_state.depthHoldTarget = kSeaLevelY - position.y;
    m_state.headingHoldTarget = m_state.yaw;
    m_yawTarget = m_state.yaw;
    m_pitchTarget = 0.0f;
    m_previousState = m_state;
}

void Rov::setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees) {
    m_state = RovState{};
    m_state.position = position;
    m_state.yaw = wrapAngle(yawDegrees * kDegToRad);
    m_state.pitch = clampf(pitchDegrees * kDegToRad, -kPitchLimit, kPitchLimit);
    m_state.roll = 0.0f;
    m_state.depthHoldTarget = kSeaLevelY - position.y;
    m_state.headingHoldTarget = m_state.yaw;
    m_yawTarget = m_state.yaw;
    m_pitchTarget = 0.0f;
    m_previousState = m_state;
}

void Rov::toggleDepthHold() {
    m_state.depthHold = !m_state.depthHold;
    m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;
}

void Rov::toggleHeadingHold() {
    m_state.headingHold = !m_state.headingHold;
    m_state.headingHoldTarget = wrapAngle(m_state.yaw);
    m_yawTarget = wrapAngle(m_state.yaw);
}

void Rov::update(float dt, const Input& input) {
    if (!(dt > 0.0f)) return;
    dt = clampf(dt, 1.0f / 1000.0f, 1.0f / 30.0f);

    // Mouse look. GLFW deltas accumulate until consumed; consume them on the first
    // fixed substep of the frame so an 8-step catch-up cannot multiply the input.
    Input& mutableInput = const_cast<Input&>(input);
    const float mouseDX = mutableInput.mouseDeltaX();
    const float mouseDY = mutableInput.mouseDeltaY();
    mutableInput.consumeMouseDelta();

    const bool boost = input.down(GLFW_KEY_LEFT_SHIFT) || input.down(GLFW_KEY_RIGHT_SHIFT);
    const float thrustScale = boost ? kBoostThrust : 1.0f;
    const float speedLimit = boost ? kBoostSpeed : kMaxSpeed;

    // Pilot stick: WASD is in the camera frame, Space/LeftCtrl is pure heave.
    float fwdStick = (input.down(GLFW_KEY_W) ? 1.0f : 0.0f) - (input.down(GLFW_KEY_S) ? 1.0f : 0.0f);
    float rightStick = (input.down(GLFW_KEY_D) ? 1.0f : 0.0f) - (input.down(GLFW_KEY_A) ? 1.0f : 0.0f);
    float upStick = (input.down(GLFW_KEY_SPACE) ? 1.0f : 0.0f) -
                    (input.down(GLFW_KEY_LEFT_CONTROL) ? 1.0f : 0.0f);
    const float stickMagnitude = std::sqrt(fwdStick * fwdStick + rightStick * rightStick);
    if (stickMagnitude > 1.0f) {
        fwdStick /= stickMagnitude;
        rightStick /= stickMagnitude;
    }

    const glm::vec3 fwd = forward();
    const glm::vec3 rgt = right();

    // Depth hold: heave autopilot. Pressing Space/LeftCtrl jogs the setpoint and the
    // vehicle then holds wherever the pilot releases it (real ROV depth-hold habit).
    float verticalThrustScale = thrustScale;
    if (m_state.depthHold) {
        if (std::abs(upStick) > 0.01f) {
            m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;
        } else {
            const float clampedTarget = clampf(m_state.depthHoldTarget, 0.0f, kSeaLevelY - 4.0f);
            const float targetY = kSeaLevelY - clampedTarget;
            const float errY = targetY - m_state.position.y;
            const float desiredVy = clampf(errY * kDepthHoldGain, -kDepthHoldVyMax, kDepthHoldVyMax);
            const float vyErr = desiredVy - m_state.velocity.y;
            upStick = clampf(vyErr * kDepthHoldResponse, -1.0f, 1.0f);
            m_depthHoldVy = desiredVy;
            verticalThrustScale = 1.0f;   // no overdrive on the autopilot
        }
    }

    // Anisotropic drag in the vehicle frame, then thrust, then effective mass.
    const glm::vec3 velocityLocal(glm::dot(m_state.velocity, fwd),
                                  glm::dot(m_state.velocity, rgt),
                                  m_state.velocity.y);
    glm::vec3 thrustLocal(0.0f);
    thrustLocal.x = fwdStick * kThrustHorizontal * thrustScale;
    thrustLocal.y = rightStick * kThrustHorizontal * thrustScale;
    thrustLocal.z = upStick * kThrustVertical * verticalThrustScale;

    glm::vec3 accelLocal(0.0f);
    for (int i = 0; i < 3; ++i) {
        const float v = velocityLocal[i];
        const float drag = -(kLinearDrag[i] * v + kQuadraticDrag[i] * v * std::abs(v));
        accelLocal[i] = (thrustLocal[i] + drag) / kEffectiveMass[i];
    }

    const glm::vec3 accelWorld = fwd * accelLocal.x + rgt * accelLocal.y +
                                 glm::vec3(0.0f, 1.0f, 0.0f) * accelLocal.z;
    m_state.velocity += accelWorld * dt;

    // Pilot speed governor: the vehicle keeps accelerating until its speed limit and
    // is then softly held there (never a hard "invisible wall").
    float speed = glm::length(m_state.velocity);
    if (speed > speedLimit && speed > 1e-6f) {
        const float blend = 1.0f - std::exp(-dt * kGovernorResponse);
        const float governed = speed + (speedLimit - speed) * blend;
        m_state.velocity *= governed / speed;
    }
    m_state.position += m_state.velocity * dt;

    const float arrowYaw = (input.down(GLFW_KEY_RIGHT) ? 1.0f : 0.0f) -
                           (input.down(GLFW_KEY_LEFT) ? 1.0f : 0.0f);
    const float arrowPitch = (input.down(GLFW_KEY_UP) ? 1.0f : 0.0f) -
                             (input.down(GLFW_KEY_DOWN) ? 1.0f : 0.0f);
    updateAttitude(dt, mouseDX, mouseDY, arrowYaw, arrowPitch, accelLocal.y);

    applyWorldLimits();
    guardFiniteState();
    if (finite(m_state.position.x) && finite(m_state.position.y) && finite(m_state.position.z)) {
        m_previousState = m_state;   // last known good pose for the NaN guard
    }
}

void Rov::updateAttitude(float dt, float mouseDX, float mouseDY, float arrowYaw, float arrowPitch,
                         float lateralAccelLocal) {
    // --- yaw: the mouse is an angular *position* command, the hull slews into it ---
    const float yawPilotCommand = mouseDX * kYawPerPixel + arrowYaw * kYawArrowRate * dt;
    if (m_state.headingHold) {
        // Compass autopilot: the commanded heading is latched and actively held.
        m_state.headingHoldTarget = wrapAngle(m_state.headingHoldTarget + yawPilotCommand);
        m_yawTarget = m_state.headingHoldTarget;
        const float err = wrapAngle(m_state.headingHoldTarget - m_state.yaw);
        const float yawRateTarget = clampf(err * kYawGainHold, -kYawRateMax, kYawRateMax);
        float yawAccel = (yawRateTarget - m_state.yawRate) * kYawResponse;
        yawAccel -= kYawQuadDrag * m_state.yawRate * std::abs(m_state.yawRate);
        m_state.yawRate = clampf(m_state.yawRate + yawAccel * dt,
                                 -kYawRateMax * 1.5f, kYawRateMax * 1.5f);
        m_state.yaw = wrapAngle(m_state.yaw + m_state.yawRate * dt);
    } else {
        // Manual flight: aim where the mouse says; once the hull has settled on the
        // aim the target is released so the pilot feels the water, not a servo.
        m_yawTarget = wrapAngle(m_yawTarget + yawPilotCommand);
        const float err = wrapAngle(m_yawTarget - m_state.yaw);
        const float yawRateTarget = clampf(err * kYawGainManual, -kYawRateMax, kYawRateMax);
        float yawAccel = (yawRateTarget - m_state.yawRate) * kYawResponse;
        yawAccel -= kYawQuadDrag * m_state.yawRate * std::abs(m_state.yawRate);
        m_state.yawRate = clampf(m_state.yawRate + yawAccel * dt,
                                 -kYawRateMax * 1.5f, kYawRateMax * 1.5f);
        m_state.yaw = wrapAngle(m_state.yaw + m_state.yawRate * dt);
        if (std::abs(wrapAngle(m_yawTarget - m_state.yaw)) < kYawSettleDeadband &&
            std::abs(m_state.yawRate) < 0.02f) {
            m_yawTarget = m_state.yaw;
        }
    }

    // --- pitch: slower than yaw, and self-levelling (CG below CB) ---------------
    m_pitchTarget += -mouseDY * kPitchPerPixel + arrowPitch * kPitchArrowRate * dt;
    m_pitchTarget = clampf(m_pitchTarget, -kPitchLimit, kPitchLimit);
    const bool pitchPilotActive = std::abs(mouseDY) > 0.01f || std::abs(arrowPitch) > 0.01f;
    if (!pitchPilotActive) {
        // The pendulum pulls the camera aim back to level as soon as the mouse stops.
        m_pitchTarget *= std::exp(-dt * kPitchAimDecay);
        if (std::abs(m_pitchTarget) < 1e-4f) m_pitchTarget = 0.0f;
    }
    const float pitchRateTarget = clampf((m_pitchTarget - m_state.pitch) * kPitchAimGain,
                                         -kPitchRateMax, kPitchRateMax);
    float pitchAccel = (pitchRateTarget - m_state.pitchRate) * kPitchResponse;
    m_state.pitchRate = clampf(m_state.pitchRate + pitchAccel * dt,
                               -kPitchRateMax * 1.6f, kPitchRateMax * 1.6f);
    m_state.pitch += m_state.pitchRate * dt;
    if (std::abs(m_state.pitch) > kPitchLimit) {
        m_state.pitch = clampf(m_state.pitch, -kPitchLimit, kPitchLimit);
        m_state.pitchRate = 0.0f;
    }

    // --- roll: passive self-righting plus a small sway-thrust reaction ---------
    const float rollAccel = -kRollRighting * m_state.roll - kRollDamping * m_state.rollRate -
                            kRollCoupling * lateralAccelLocal;
    m_state.rollRate = clampf(m_state.rollRate + rollAccel * dt, -1.5f, 1.5f);
    m_state.roll += m_state.rollRate * dt;
    if (std::abs(m_state.roll) > kRollLimit) {
        m_state.roll = clampf(m_state.roll, -kRollLimit, kRollLimit);
        m_state.rollRate = 0.0f;
    }
}

void Rov::applyWorldLimits() {
    // Sediment: keep the camera (and the laser plane) clear of the seafloor.
    const float ground = noise::seabedHeight(m_state.position.x, m_state.position.z) +
                         kSeabedClearance;
    if (m_state.position.y < ground) {
        m_state.position.y = ground;
        if (m_state.velocity.y < 0.0f) m_state.velocity.y = 0.0f;
        m_state.velocity.y = std::max(m_state.velocity.y, 0.05f);
    }
    // Sea surface: do not breach.
    const float ceiling = kSeaLevelY - kSurfaceClearance;
    if (m_state.position.y > ceiling) {
        m_state.position.y = ceiling;
        if (m_state.velocity.y > 0.0f) m_state.velocity.y = 0.0f;
    }
    // Stay over the surveyed 400 x 400 m patch.
    if (m_state.position.x > kWorldLimit) {
        m_state.position.x = kWorldLimit;
        m_state.velocity.x = std::min(m_state.velocity.x, 0.0f);
    } else if (m_state.position.x < -kWorldLimit) {
        m_state.position.x = -kWorldLimit;
        m_state.velocity.x = std::max(m_state.velocity.x, 0.0f);
    }
    if (m_state.position.z > kWorldLimit) {
        m_state.position.z = kWorldLimit;
        m_state.velocity.z = std::min(m_state.velocity.z, 0.0f);
    } else if (m_state.position.z < -kWorldLimit) {
        m_state.position.z = -kWorldLimit;
        m_state.velocity.z = std::max(m_state.velocity.z, 0.0f);
    }
}

void Rov::guardFiniteState() {
    const bool bad = !finite(m_state.position.x) || !finite(m_state.position.y) ||
                     !finite(m_state.position.z) || !finite(m_state.velocity.x) ||
                     !finite(m_state.velocity.y) || !finite(m_state.velocity.z) ||
                     !finite(m_state.yaw) || !finite(m_state.pitch) || !finite(m_state.roll) ||
                     !finite(m_state.yawRate) || !finite(m_state.pitchRate) ||
                     !finite(m_state.rollRate) || !finite(m_state.depthHoldTarget) ||
                     !finite(m_state.headingHoldTarget) || !finite(m_yawTarget) ||
                     !finite(m_pitchTarget);
    if (!bad) return;
    logger::warn("ROV: non-finite state detected, restoring last known-good pose");
    m_state = m_previousState;
    m_state.velocity = glm::vec3(0.0f);
    m_state.yawRate = m_state.pitchRate = m_state.rollRate = 0.0f;
    m_yawTarget = m_state.yaw;
    m_pitchTarget = 0.0f;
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
    const float cp = std::cos(m_state.pitch);
    return glm::normalize(glm::vec3(std::sin(m_state.yaw) * cp,
                                    std::sin(m_state.pitch),
                                    -std::cos(m_state.yaw) * cp));
}

glm::vec3 Rov::right() const {
    const glm::vec3 f = forward();
    const glm::vec3 baseRight = glm::normalize(glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 baseUp = glm::normalize(glm::cross(baseRight, f));
    const float c = std::cos(m_state.roll);
    const float s = std::sin(m_state.roll);
    return glm::normalize(baseRight * c + baseUp * s);
}

glm::vec3 Rov::up() const {
    const glm::vec3 f = forward();
    const glm::vec3 baseRight = glm::normalize(glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 baseUp = glm::normalize(glm::cross(baseRight, f));
    const float c = std::cos(m_state.roll);
    const float s = std::sin(m_state.roll);
    return glm::normalize(-baseRight * s + baseUp * c);
}