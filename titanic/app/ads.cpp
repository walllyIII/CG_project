#include "app/ads.hpp"

#include "engine/noise.hpp"
#include "scene/collision.hpp"
#include "scene/ads_gear.hpp"
#include "scene/deformation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

// =============================================================================
// ADS-12 "EXOSUIT" first-person controller (v2 M3).
//
// Contract with the App / collision system:
//   * AdsState.position is the FEET position (bottom of the capsule).  camera() adds
//     the 1.72 m eye height plus the gait bob / sway, so the App can draw the helmet.
//   * collision::resolveCapsule / groundHeight are all called with feet positions.
//   * update() takes the frame dt and sub-steps the simulation at <= 1/120 s, so the
//     feel is identical at 30/60/240 FPS. Mouse look is applied once per frame (not
//     per sub-step) so fast frame rates cannot multiply the input.
//
// Physics (v2 7.1): 420 kg effective mass, 60 N negative buoyancy, four 300 N thruster
// groups, linear 1.2 + quadratic 0.5 drag, 0.6 m x 2.1 m capsule.
//   * walking: 0.7 m/s (1.25x with Shift), 0.85 s per step, +-3 cm head bob, lateral
//     sway, footstep callback per footfall, <=35 deg walkable slope, steeper slides.
//   * swimming: automatic 0.4 s thruster spool, 0.9 m/s (1.8x with Shift), auto hover
//     (depth hold) when the vertical stick is released.
// =============================================================================
namespace {

constexpr float kSeaLevelY = 3804.6f;

// --- body --------------------------------------------------------------------
constexpr float kEyeHeight = Ads::eyeHeight();
constexpr float kCapsuleRadius = 0.60f;
constexpr float kCapsuleHeight = 2.10f;
constexpr float kStepHeight = 0.35f;

constexpr float kMass = 420.0f;                 // kg, added water mass included
constexpr float kNetWeight = 60.0f;             // N downward (weight - buoyancy)
constexpr float kWeightAccel = kNetWeight / kMass;

// --- thrusters ---------------------------------------------------------------
constexpr float kThrustPerGroup = 300.0f;       // N each, four vector groups
constexpr float kThrustCruise = 700.0f;         // N budget in cruise (thrusters held back)
constexpr float kThrustBoost = 1500.0f;         // N all four groups + overdrive (Shift)

// --- drag (acceleration coefficients: a = -(kLin v + kQuad v|v|)) ------------
constexpr float kLinearDrag = 1.2f;             // 1/s
constexpr float kQuadraticDrag = 0.5f;          // 1/m

// --- walking -----------------------------------------------------------------
constexpr float kWalkSpeed = 0.7f;              // m/s
constexpr float kWalkBoost = 1.25f;             // Shift
constexpr float kWalkAccel = 3.6f;              // m/s^2, heavy but responsive
constexpr float kStepSeconds = 0.85f;
constexpr float kBobAmplitude = 0.03f;          // +-3 cm
constexpr float kSwayAmplitude = 0.022f;
constexpr float kRollAmplitude = 0.6f * kDegToRad;
constexpr float kSlopeAngle = 35.0f * kDegToRad;
constexpr float kSlopeLimit = 0.7002075f;       // tan(35 deg)

// --- swimming ----------------------------------------------------------------
constexpr float kSwimSpeed = 0.9f;              // m/s
constexpr float kSwimBoost = 1.8f;              // Shift
constexpr float kSwimVertical = 0.55f;          // m/s
constexpr float kSwimVerticalBoost = 1.0f;
constexpr float kSwimResponse = 3.2f;           // 1/s velocity-controller gain
constexpr float kThrusterRiseSeconds = 0.40f;
constexpr float kHoverGain = 1.6f;              // depth-hold P gain on climb rate
constexpr float kHoverRateMax = 0.45f;

// --- life support (v2 9.2) ---------------------------------------------------
constexpr float kOxygenSeconds = 48.0f * 60.0f;
constexpr float kBatteryAvionics = 1.0f / 4200.0f;   // per second
constexpr float kBatteryLamps = 1.0f / 6000.0f;
constexpr float kBatteryThrust = 1.0f / 2600.0f;
constexpr float kLowOxygenSeconds = 8.0f * 60.0f;
constexpr float kLowBatteryFraction = 0.20f;

constexpr float kHandLampReturnSeconds = 0.35f;
constexpr float kToolInterval = 0.12f;
constexpr float kScanSeconds = 2.0f;
constexpr float kScanCooldown = 2.6f;

glm::vec3 horizontalOf(const glm::vec3& v) {
    glm::vec3 h(v.x, 0.0f, v.z);
    const float l = glm::length(h);
    return l > 1e-6f ? h / l : glm::vec3(0.0f, 0.0f, -1.0f);
}

glm::vec3 clampLength(const glm::vec3& v, float maxLen) {
    const float l = glm::length(v);
    return (l > maxLen && l > 1e-6f) ? v * (maxLen / l) : v;
}

float approachZero(float value, float amount) {
    if (value > amount) return value - amount;
    if (value < -amount) return value + amount;
    return 0.0f;
}

bool allFinite(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Dev overrides (HUD stills / QA): TITANIC_O2 = life support seconds, TITANIC_BAT = 0..1.
void applyDevOverrides(AdsState& state) {
    if (const char* o2 = std::getenv("TITANIC_O2")) {
        const float seconds = std::strtof(o2, nullptr);
        if (seconds > 0.0f) state.oxygenSeconds = std::min(seconds, 48.0f * 60.0f);
    }
    if (const char* bat = std::getenv("TITANIC_BAT")) {
        const float fraction = std::strtof(bat, nullptr);
        if (fraction > 0.0f) state.battery = clampf(fraction, 0.0f, 1.0f);
    }
}

}  // namespace

void Ads::init(const glm::vec3& position, float yawRadians, float pitchRadians) {
    m_initialized=true;
    m_state = AdsState{};
    m_state.position = position;
    m_state.yaw = yawRadians;
    m_state.pitch = pitchRadians;
    m_yawTarget = yawRadians;
    m_pitchTarget = pitchRadians;
    m_handLampYaw = 0.0f;
    m_handLampPitch = 0.0f;
    m_scanCooldown = 0.0f;
    m_toolCooldown = 0.0f;

    // Free-exploration mode (presentations / screenshots) can freeze the resource clocks.
    const char* infinite = std::getenv("TITANIC_INFINITE");
    m_infiniteResources = infinite && infinite[0] != '0';
    // Dev switch: TITANIC_GEAR=0 hides the first-person rig (captures that need a clean
    // world view for visual verification by anyone else in the team).
    const char* gear = std::getenv("TITANIC_GEAR");
    m_gearVisible = !(gear && gear[0] == '0');

    // Settle onto the ground if spawned inside it: the collision solver owns the
    // sediment + wreck top, the controller only needs feet on it.
    float ground = collision::groundHeight(m_state.position);
    if (m_state.position.y <= ground + 0.02f) {
        m_state.position.y = ground;
        m_state.mode = AdsMode::Walking;
        m_state.onGround = true;
    } else {
        m_state.mode = AdsMode::Swimming;
        m_state.onGround = false;
    }
    m_holdDepthY = m_state.position.y;
    m_lastGoodPosition = m_state.position;
    m_state.oxygenSeconds = kOxygenSeconds;
    m_state.battery = 1.0f;
    m_state.lampDim = 1.0f;
    m_state.lampTempK = 6500.0f;
    m_state.altitudeM = m_state.position.y - ground;
    m_state.depthM = kSeaLevelY - (m_state.position.y + kEyeHeight);
    m_state.fovY = 62.0f * kDegToRad;

    applyDevOverrides(m_state);
}

void Ads::setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees) {
    if(!m_initialized) { init(position,yawDegrees*kDegToRad,pitchDegrees*kDegToRad);return; }
    AdsState keep = m_state;   // keep resources / scan state across teleports
    const float scan=m_scanCooldown,tool=m_toolCooldown;
    init(position, yawDegrees * kDegToRad, pitchDegrees * kDegToRad);
    m_scanCooldown=scan;
    m_toolCooldown=tool;
    m_state.oxygenSeconds = keep.oxygenSeconds;
    m_state.battery = keep.battery;
    m_state.lowOxygen=keep.lowOxygen;
    m_state.lowBattery=keep.lowBattery;
    m_state.rescueCountdown=keep.rescueCountdown;
    m_state.rescueSeconds=keep.rescueSeconds;
    m_state.rescued=keep.rescued;
    m_state.missionFailed=keep.missionFailed;
    m_state.scanTimer=keep.scanTimer;
    m_state.scanPulseId = keep.scanPulseId;
    m_state.lampDim = keep.lampDim;
    m_state.lampTempK = keep.lampTempK;
}

void Ads::refit() {
    m_state.battery=1.f;
    m_state.oxygenSeconds=kOxygenSeconds;
    m_state.lampDim=1.f;
    m_state.lampTempK=6500.f;
    m_state.lowBattery=m_state.lowOxygen=false;
    m_state.missionFailed=m_state.rescueCountdown=false;
    m_state.rescueSeconds=0.f;
}

void Ads::levelCamera() {
    m_pitchTarget = 0.0f;
}

glm::vec3 Ads::forward() const {
    return glm::normalize(glm::vec3(std::sin(m_state.yaw) * std::cos(m_state.pitch), std::sin(m_state.pitch),
                                    -std::cos(m_state.yaw) * std::cos(m_state.pitch)));
}

glm::vec3 Ads::right() const {
    return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 Ads::up() const {
    return glm::normalize(glm::cross(right(), forward()));
}

void Ads::update(float dt, const AdsInput& input) {
    if (!(dt > 0.0f) || m_state.missionFailed) return;
    m_state.rescued=false;
    const float frameDt = std::min(dt, 0.10f);

    // --- look input, applied ONCE per frame ------------------------------------
    // Holding MMB decouples the hand lamp: the mouse then aims the lamp and the head
    // stays where it is (v2 7.4).
    if (input.lightAim) {
        m_handLampYaw = clampf(m_handLampYaw + input.lookYaw, -1.15f, 1.15f);
        m_handLampPitch = clampf(m_handLampPitch + input.lookPitch, -0.95f, 0.95f);
    } else {
        m_yawTarget += input.lookYaw;
        m_pitchTarget = clampf(m_pitchTarget + input.lookPitch, -85.0f * kDegToRad, 85.0f * kDegToRad);
        // the lamp springs back to the head when the pilot lets go of the aim key
        const float back = 1.0f - std::exp(-frameDt / kHandLampReturnSeconds);
        m_handLampYaw -= m_handLampYaw * back;
        m_handLampPitch -= m_handLampPitch * back;
    }
    m_yawTarget += input.yawKeys * 1.35f * frameDt;
    m_pitchTarget = clampf(m_pitchTarget + input.pitchKeys * 1.05f * frameDt, -85.0f * kDegToRad,
                           85.0f * kDegToRad);
    m_state.handLampAim = input.lightAim;
    m_state.handLampYawPitch = glm::vec2(m_handLampYaw, m_handLampPitch);

    // --- sub-stepped simulation (<= 1/120 s) ------------------------------------
    const int steps = std::max(1, (int)std::ceil(frameDt / (1.0f / 120.0f)));
    const float h = frameDt / (float)steps;
    for (int i = 0; i < steps && !m_state.missionFailed; ++i) step(h, input);

    // --- guards: never let a NaN poison the camera ------------------------------
    if (!allFinite(m_state.position) || !allFinite(m_state.velocity) || !std::isfinite(m_state.yaw) ||
        !std::isfinite(m_state.pitch)) {
        m_state.position = m_lastGoodPosition;
        m_state.velocity = glm::vec3(0.0f);
        m_state.yaw = m_yawTarget = kPi;
        m_state.pitch = m_pitchTarget = 0.0f;
    } else {
        m_lastGoodPosition = m_state.position;
    }
    if (!(m_state.oxygenSeconds >= 0.0f)) m_state.oxygenSeconds = 0.0f;
    m_state.battery = clampf(m_state.battery, 0.0f, 1.0f);
    m_state.speed = glm::length(m_state.velocity);
    m_state.oxygenSeconds = std::min(m_state.oxygenSeconds, kOxygenSeconds);

    if(!m_state.missionFailed)updatePresentation(frameDt, input);
}

void Ads::step(float dt, const AdsInput& input) {
    // --- head servo (50 ms, same weight as the ROV camera head) -----------------
    {
        const float k = 1.0f - std::exp(-dt / 0.05f);
        m_state.yaw += (m_yawTarget - m_state.yaw) * k;
        m_state.pitch += (m_pitchTarget - m_state.pitch) * k;
    }

    const glm::vec3 feet = m_state.position;
    // W3: the ground query is y-aware, so inside a carved interior it is the room floor
    // (scene/collision.hpp) instead of the deck above the room.
    const float ground = collision::groundHeight(feet);
    const float above = feet.y - ground;
    const glm::vec3 fwdH = horizontalOf(forward());
    const glm::vec3 rightH = horizontalOf(right());

    // --- automatic walk / swim selection (v2 7.2, no key needed) ----------------
    {
        const bool wantSwim = input.swim || above > 0.30f;
        if (m_state.mode == AdsMode::Walking) {
            if (wantSwim) {
                m_state.mode = AdsMode::Swimming;
                m_thrusterRise = 0.0f;
                m_holdDepthY = m_state.position.y;
            }
        } else {
            const bool touchdown = !input.swim && above <= 0.009f && m_state.velocity.y <= 0.20f;
            if (touchdown) {
                m_state.mode = AdsMode::Walking;
                m_state.onGround = true;
                m_state.velocity.y = 0.0f;
            }
        }
    }

    if (m_state.mode == AdsMode::Walking) {
        // ======================= WALKING ======================================
        m_state.onGround = true;
        m_state.velocity.y = 0.0f;
        m_thrusterRise = 0.0f;

        glm::vec3 wish = fwdH * input.moveForward + rightH * input.moveRight;
        const float wishLen = glm::length(wish);
        if (wishLen > 1.0f) wish /= wishLen;

        // Ground slope: <=35 deg walkable, steeper slides back down.
        const float e = 0.45f;
        const float hx = (collision::groundHeight(glm::vec3(feet.x + e, feet.y, feet.z)) -
                          collision::groundHeight(glm::vec3(feet.x - e, feet.y, feet.z))) / (2.0f * e);
        const float hz = (collision::groundHeight(glm::vec3(feet.x, feet.y, feet.z + e)) -
                          collision::groundHeight(glm::vec3(feet.x, feet.y, feet.z - e))) / (2.0f * e);
        const float slope = std::sqrt(hx * hx + hz * hz);
        glm::vec3 slideAccel(0.0f);
        // A very large sample delta is the discontinuity across a hatch
        // or deck edge, not a slope under the boots. Let the wall solver
        // handle it instead of generating a sideways kick from the void.
        if (slope > kSlopeLimit && slope < 1.8f) {
            const glm::vec3 uphill = glm::vec3(hx, 0.0f, hz) / slope;
            // no uphill control: keep only the downhill part of the wish
            const float up = glm::dot(wish, uphill);
            if (up > 0.0f) wish -= uphill * up;
            wish *= 0.45f;
            const float angle = std::atan(slope);
            const float excess = std::sin(angle) - std::sin(kSlopeAngle);
            slideAccel = -uphill * (9.81f * excess);
        }

        // Turn the walk speed into a target velocity and approach it heavily.
        float speedTarget = kWalkSpeed * (input.boost ? kWalkBoost : 1.0f);
        if (slope > kSlopeLimit) speedTarget *= 0.45f;
        const glm::vec3 target = wish * speedTarget;
        glm::vec3 horizontalVel(m_state.velocity.x, 0.0f, m_state.velocity.z);
        horizontalVel += (target - horizontalVel) * clampf(kWalkAccel * dt / std::max(0.15f, speedTarget), 0.0f, 1.0f);
        horizontalVel += slideAccel * dt;
        m_state.velocity.x = horizontalVel.x;
        m_state.velocity.z = horizontalVel.z;

        m_state.position.x += m_state.velocity.x * dt;
        m_state.position.z += m_state.velocity.z * dt;

        // Stick to the ground / climb the step, or step off an edge.
        const float newGround = collision::groundHeight(m_state.position);
        const float rise = newGround - m_state.position.y;
        // The cabin sill opens onto deep water. Beyond the last support,
        // keep the current height and let the thrusters catch the suit.
        if (rise < -.60f) {
            m_state.mode = AdsMode::Swimming;
            m_state.onGround = false;
            m_state.velocity.y = std::min(m_state.velocity.y, -0.15f);
            m_thrusterRise = 0.0f;
            m_holdDepthY = m_state.position.y;
        } else if (rise <= kStepHeight) {
            m_state.position.y = newGround;
            m_state.velocity.y = 0.0f;
        } else {
            // too tall to step: block the horizontal move (the collision solver also
            // would, but stopping here keeps the feet planted instead of sliding up)
            m_state.position.x = feet.x;
            m_state.position.z = feet.z;
            m_state.position.y = feet.y;
            m_state.velocity.x = 0.0f;
            m_state.velocity.z = 0.0f;
        }
    } else {
        // ======================= SWIMMING ====================================
        m_state.onGround = false;
        m_thrusterRise = std::min(1.0f, m_thrusterRise + dt / kThrusterRiseSeconds);
        const float thrustBudget = (input.boost ? kThrustBoost : kThrustCruise) * m_thrusterRise;
        const float accelMax = thrustBudget / kMass;   // m/s^2 the thrusters can produce

        glm::vec3 wish = forward() * input.moveForward + right() * input.moveRight;
        const float wishLen = glm::length(wish);
        if (wishLen > 1.0f) wish /= wishLen;
        const float speed = input.boost ? kSwimBoost : kSwimSpeed;
        glm::vec3 velocityTarget = wish * speed;

        const bool verticalInput = std::abs(input.moveUp) > 0.05f;
        if (verticalInput) {
            velocityTarget.y = input.moveUp * (input.boost ? kSwimVerticalBoost : kSwimVertical);
            m_holdDepthY = m_state.position.y;
        } else {
            // Auto hover (v2 7.2): hold the depth the pilot released the stick at.
            velocityTarget.y = clampf((m_holdDepthY - m_state.position.y) * kHoverGain, -kHoverRateMax,
                                      kHoverRateMax);
        }

        // Thrusters: a velocity controller, authority-limited by the thrust budget.
        glm::vec3 thrust = clampLength((velocityTarget - m_state.velocity) * kSwimResponse, accelMax);
        m_thrusterFraction = accelMax > 1e-5f ? glm::length(thrust) / accelMax : 0.0f;
        const glm::vec3 drag = -(kLinearDrag * m_state.velocity +
                                 kQuadraticDrag * m_state.velocity * glm::length(m_state.velocity));
        const glm::vec3 accel = thrust + drag + glm::vec3(0.0f, -kWeightAccel, 0.0f);
        m_state.velocity += accel * dt;
        m_state.velocity = clampLength(m_state.velocity, 3.0f);
        m_state.position += m_state.velocity * dt;
    }

    // --- collision: sediment heightfield + wreck SDF (capsule, feet at position) ---
    collision::resolveCapsule(m_state.position, m_state.velocity, kCapsuleRadius, kCapsuleHeight,
                              kStepHeight, dt);
    if (m_state.mode == AdsMode::Walking) {
        const float settled = collision::groundHeight(m_state.position);
        if (std::fabs(m_state.position.y - settled) < 0.25f) {
            m_state.position.y = settled;
            if (m_state.velocity.y < 0.0f) m_state.velocity.y = 0.0f;
        }
    }

    // --- world limits -----------------------------------------------------------
    const float ceiling = kSeaLevelY - 6.0f;   // never breach the surface from below
    if (m_state.position.y > ceiling) {
        m_state.position.y = ceiling;
        if (m_state.velocity.y > 0.0f) m_state.velocity.y = 0.0f;
    }

    // --- life support & battery (v2 9.2) ---------------------------------------
    if (!m_infiniteResources) {
        m_state.oxygenSeconds = std::max(0.0f, m_state.oxygenSeconds - dt);
        const float drain = kBatteryAvionics + (m_workLights?kBatteryLamps:0.f) +
                            kBatteryThrust * (m_state.mode == AdsMode::Swimming ? m_thrusterFraction : 0.15f);
        m_state.battery = std::max(0.0f, m_state.battery - drain * dt);
    }
    m_state.lowOxygen = m_state.oxygenSeconds < kLowOxygenSeconds;
    m_state.lowBattery = m_state.battery < kLowBatteryFraction;
    // Battery-coupled lighting: dimmer and warmer as the pack sags (amber 4200 K).
    if (m_state.battery >= kLowBatteryFraction) {
        m_state.lampDim = 1.0f;
        m_state.lampTempK = 6500.0f;
    } else {
        const float t = clampf(m_state.battery / kLowBatteryFraction, 0.0f, 1.0f);
        m_state.lampDim = 0.35f + 0.65f * t;
        m_state.lampTempK = 4200.0f + 2300.0f * t;
    }

    // Emergency reserve. Use the same helmet-to-hook range as the collection handoff.
    if (!m_state.rescued && !m_state.missionFailed && !m_infiniteResources) {
        const bool depleted = m_state.oxygenSeconds <= 0.0f || m_state.battery <= 0.0f;
        if (depleted) {
            if (!m_state.rescueCountdown) {
                m_state.rescueCountdown = true;
                m_state.rescueSeconds = 0.0f;
            }
            m_state.rescueSeconds += dt;
            if (m_rescuePoint.y > -1.0e8f &&
                glm::length(camera().position - m_rescuePoint) < dockRadius) {
                refit();
                m_state.rescued = true;
            } else if (m_state.rescueSeconds >= reserveSeconds) {
                m_state.missionFailed = true;
            }
        }
    }

    // --- presentation numbers ---------------------------------------------------
    const float groundNow = collision::groundHeight(m_state.position);
    m_state.altitudeM = m_state.position.y - groundNow;
    m_state.depthM = kSeaLevelY - (m_state.position.y + kEyeHeight);
    m_state.speed = glm::length(m_state.velocity);
}

void Ads::updatePresentation(float dt, const AdsInput& input) {
    // --- gait: one footfall every 0.85 s while walking --------------------------
    const float planarSpeed = std::sqrt(m_state.velocity.x * m_state.velocity.x +
                                        m_state.velocity.z * m_state.velocity.z);
    if (m_state.mode == AdsMode::Walking && planarSpeed > 0.06f) {
        m_stepAccumulator += dt * clampf(planarSpeed / kWalkSpeed, 0.55f, 1.35f);
        while (m_stepAccumulator >= kStepSeconds) {
            m_stepAccumulator -= kStepSeconds;
            m_stepParity = -m_stepParity;
            ++m_state.gaitStep;
            // The foot lands slightly to the side of the body; the App turns this into
            // silt particles + a footprint in the deformation height field.
            const glm::vec3 rightH = horizontalOf(right());
            const glm::vec3 foot = m_state.position + rightH * (0.13f * m_stepParity);
            glm::vec3 planted(foot.x, collision::groundHeight(foot), foot.z);
            if (onFootstep) onFootstep(planted, 0.16f);
        }
    } else {
        m_state.gaitPhase = 0.0f;
    }
    m_state.gaitPhase = m_stepAccumulator / kStepSeconds;
    m_bobPhase += dt;

    // --- scan pulse (Q, 2 s sonar ping) ----------------------------------------
    m_scanCooldown = std::max(0.0f, m_scanCooldown - dt);
    if (m_state.scanTimer > 0.0f) m_state.scanTimer = std::max(0.0f, m_state.scanTimer - dt);
    if (input.scan && m_scanCooldown <= 0.0f) {
        m_state.scanTimer = kScanSeconds;
        ++m_state.scanPulseId;
        m_scanCooldown = kScanCooldown;
    }

    // --- silt blower (RMB): the left tool fires a jet of water ------------------
    m_toolCooldown = std::max(0.0f, m_toolCooldown - dt);
    if (input.zoom) {
        if (m_toolCooldown <= 0.0f && onToolImpact) {
            const Camera cam = camera();
            const glm::vec3 aim = glm::normalize(cam.forward() + cam.right() * std::tan(m_handLampYaw) +
                                                 cam.up() * std::tan(m_handLampPitch));
            const glm::vec3 tool=glm::vec3(glm::inverse(cam.view())*glm::vec4(ads_gear::nozzle(),1.f));
            // Keep the jet on this side of walls even at point-blank range.
            const glm::vec3 neck=tool-cam.position;
            if(collision::raycast(cam.position,neck,glm::length(neck),nullptr)<=0.f)
                onToolImpact(tool,glm::normalize(cam.position+aim*1.9f-tool));
            m_toolCooldown = kToolInterval;
        }
    }

}

Camera Ads::camera() const {
    Camera cam;
    float bob = 0.0f;
    float sway = 0.0f;
    float roll = 0.0f;
    if (m_state.mode == AdsMode::Walking) {
        const float phase = m_state.gaitPhase * kPi;                 // 0..pi across one step
        bob = -kBobAmplitude * std::cos(2.0f * phase);               // +-3 cm, two dips per step pair
        sway = kSwayAmplitude * std::sin(phase) * m_stepParity;
        roll = kRollAmplitude * std::sin(phase) * m_stepParity;
    } else {
        // idle hover: a slow breathing bob, so the camera never feels frozen
        bob = 0.008f * std::sin(m_bobPhase * 1.1f);
        roll = 0.15f * kDegToRad * std::sin(m_bobPhase * 0.7f);
    }
    const glm::vec3 rightH = horizontalOf(right());
    cam.position = m_state.position + glm::vec3(0.0f, kEyeHeight + bob, 0.0f) + rightH * sway;
    cam.yaw = m_state.yaw;
    cam.pitch = m_state.pitch;
    cam.roll = roll;
    cam.fovY = m_state.fovY;
    return cam;
}

glm::mat4 Ads::gearTransform() const {
    if (!m_gearVisible) {
        // Dev toggle: collapse the rig to a sub-millimetre speck far below the seabed
        // (a zero matrix makes the renderer's normal/shadow maths divide by zero and
        // crashes, so this is the safe way to hide it).
        return glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -8000.0f, 0.0f)),
                          glm::vec3(1.0e-4f));
    }
    // Camera-to-world: the rig is authored in camera space (origin = eye, -Z forward).
    // Built from the same basis the camera view uses, plus the roll about the view axis.
    const Camera cam = camera();
    const glm::vec3 f = cam.forward();
    const glm::vec3 s = cam.right();
    const glm::vec3 u = glm::cross(s, f);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(s, 0.0f);
    m[1] = glm::vec4(u, 0.0f);
    m[2] = glm::vec4(-f, 0.0f);
    m[3] = glm::vec4(cam.position, 1.0f);
    if (std::abs(cam.roll) > 1e-6f) m = m * glm::rotate(glm::mat4(1.0f), cam.roll, glm::vec3(0.0f, 0.0f, 1.0f));
    return m;
}