#include "app/rov.hpp"

#include "engine/log.hpp"
#include "engine/noise.hpp"
#include "scene/hull.hpp"
#include "scene/well_contact.hpp"
#include "scene/slide.hpp"
#include "scene/collision.hpp"
#include "scene/case_collision.hpp"
#include "scene/break_plant.hpp"

#include <cmath>

// -----------------------------------------------------------------------------
// Work-class ROV flight model. Semi-implicit Euler, sub-stepped at <= 1/120 s.
// -----------------------------------------------------------------------------
namespace {

constexpr float kSeaLevelY = 3804.6f;   // world Y of the sea surface
constexpr float kMaxSubstep = 1.0f / 120.0f;

// --- translation ---------------------------------------------------------------
// Thrust is expressed as the acceleration it gives the (dry + added) mass, so the
// numbers read directly as "feel": 1.5 m/s^2 gets the vehicle to cruise speed in
// about a second. Drag = v * (kLinearDrag + kQuadDrag * |v|): the linear term
// dominates at ROV speeds, which is what makes it glide to a stop instead of
// stopping dead. Terminal speeds: gear 1 -> 1.15 m/s, Shift -> 2.5 m/s,
// top gear + Shift -> ~5 m/s (enough to cross the 140 m bow section in half a minute).
constexpr float kThrustAccelHorizontal = 1.50f;   // m/s^2 at gear 1
constexpr float kThrustAccelVertical = 1.25f;     // m/s^2 at gear 1
constexpr float kBoostFactor = 3.0f;              // Shift
constexpr float kPrecisionFactor = 0.25f;         // Alt
constexpr float kLinearDrag = 0.90f;              // 1/s
constexpr float kQuadDrag = 0.35f;                // 1/m
constexpr float kGearMin = 0.25f;
constexpr float kGearMax = 4.0f;
constexpr float kGearStep = 1.25f;                // one wheel notch

// --- camera head ---------------------------------------------------------------
constexpr float kLookResponse = 22.0f;            // 1/s servo bandwidth (~45 ms lag)
constexpr float kArrowYawRate = 0.90f;            // rad/s while an arrow key is held
constexpr float kArrowPitchRate = 0.70f;
constexpr float kPitchLimit = 85.0f * kDegToRad;
constexpr float kFovWide = 55.0f * kDegToRad;
constexpr float kFovZoom = 24.0f * kDegToRad;     // RMB: ~2.4x optical zoom
constexpr float kZoomResponse = 6.0f;             // 1/s

// --- autopilot -----------------------------------------------------------------
constexpr float kDepthHoldGain = 1.6f;            // 1/s, depth error -> climb rate
constexpr float kDepthHoldVyMax = 0.6f;           // m/s

// --- world limits --------------------------------------------------------------
constexpr float kSeabedClearance = 0.85f;         // m between camera and sediment
constexpr float kSurfaceClearance = 2.5f;         // m below the sea surface
constexpr float kWorldLimit = 185.0f;             // stay over the 400 x 400 m patch
constexpr float kHullMargin = 0.70f;              // vehicle half-size around the camera

float wrapAngle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

bool finite(float v) { return std::isfinite(v); }

// Is the point inside the wreck solid, inflated by the vehicle margin?
bool insideHull(const glm::vec3& p) {
    if(well::contact(p).inside>-.32f)return true;
    float floor;
    if (collision::roomFloorAt(p,floor)) return false;
    if (p.z>136.f && p.z<149.f && p.y<13.f &&
        break_plant::contact(p).inside>-kHullMargin) return true;
    if(p.y<10.f && p.z>68.f && p.z<146.f && slide::contact(p).inside>-kHullMargin)return true;
    if(p.y>16.f && p.z>64.f && p.z<126.f && deck_remains::contact(p).inside>-kHullMargin)return true;
    return hull::shape::insideSolid(p,kHullMargin);
}

// Push a penetrating point out along the cheapest axis and return the outward
// direction (zero vector when the point was not inside).
glm::vec3 resolveHull(glm::vec3& p) {
    if (!insideHull(p)) return glm::vec3(0.0f);
    const glm::vec3 dirs[6] = {
        glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0,-1,0)};
    float bestT = 1e9f;
    glm::vec3 bestDir(0.0f, 1.0f, 0.0f);
    for (const glm::vec3& d : dirs) {
        if(d.y<0.f && well::contact(p).inside<=-.32f)continue;
        // march out until free, then bisect the exit point
        float lo = 0.0f, hi = -1.0f;
        for (float t = 0.12f; t <= 6.0f; t += 0.12f) {
            if (!insideHull(p + d * t)) { hi = t; break; }
            lo = t;
        }
        if (hi < 0.0f) continue;
        for (int i = 0; i < 10; ++i) {
            const float mid = 0.5f * (lo + hi);
            if (insideHull(p + d * mid)) lo = mid; else hi = mid;
        }
        if (hi < bestT) { bestT = hi; bestDir = d; }
    }
    if (bestT > 1e8f) bestT = 0.5f;   // deep inside (teleported): float up and out
    p += bestDir * (bestT + 1e-3f);
    return bestDir;
}

}  // namespace

void Rov::init(const glm::vec3& position, float yawRadians, float pitchRadians) {
    m_state = RovState{};
    m_state.position = position;
    m_state.yaw = wrapAngle(yawRadians);
    m_state.pitch = clampf(pitchRadians, -kPitchLimit, kPitchLimit);
    m_state.depthHoldTarget = kSeaLevelY - position.y;
    m_yawTarget = m_state.yaw;
    m_pitchTarget = m_state.pitch;
    m_fovTarget = kFovWide;
    m_thrustFraction = 0.0f;
    m_previousState = m_state;
}

void Rov::setPose(const glm::vec3& position, float yawDegrees, float pitchDegrees, bool zoom) {
    const float gear = m_state.gear;
    const bool depthHold = m_state.depthHold;
    init(position, yawDegrees * kDegToRad, pitchDegrees * kDegToRad);
    m_state.gear = gear;
    m_state.depthHold = depthHold;
    m_state.depthHoldTarget = kSeaLevelY - position.y;   // the autopilot holds the new depth
    if (zoom) m_state.fovY = m_fovTarget = kFovZoom;
    m_previousState = m_state;
}

void Rov::toggleDepthHold() {
    m_state.depthHold = !m_state.depthHold;
    m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;
}

void Rov::levelCamera() {
    m_pitchTarget = 0.0f;
}

void Rov::adjustGear(float notches) {
    if (notches == 0.0f) return;
    m_state.gear = clampf(m_state.gear * std::pow(kGearStep, notches), kGearMin, kGearMax);
}

void Rov::update(float dt, const PilotInput& pilot) {
    if (!(dt > 0.0f)) return;
    dt = std::min(dt, 0.25f);   // a debugger pause / window drag must not launch the vehicle

    // The mouse is an angular *position* command: apply it once, whole, before the
    // sub-steps. Zoomed in, the same hand motion turns the head proportionally less.
    const float zoomScale = m_state.fovY / kFovWide;
    m_yawTarget = wrapAngle(m_yawTarget + pilot.lookYaw * zoomScale);
    m_pitchTarget = clampf(m_pitchTarget + pilot.lookPitch * zoomScale, -kPitchLimit, kPitchLimit);
    m_fovTarget = pilot.zoom ? kFovZoom : kFovWide;

    const int steps = std::max(1, (int)std::ceil(dt / kMaxSubstep));
    const float h = dt / (float)steps;
    for (int i = 0; i < steps; ++i) step(h, pilot);

    guardFiniteState();
    if (finite(m_state.position.x) && finite(m_state.position.y) && finite(m_state.position.z)) {
        m_previousState = m_state;   // last known good pose for the NaN guard
    }
}

void Rov::step(float dt, const PilotInput& pilot) {
    // --- camera head -----------------------------------------------------------
    const float zoomScale = m_state.fovY / kFovWide;
    m_yawTarget = wrapAngle(m_yawTarget + pilot.yawKeys * kArrowYawRate * zoomScale * dt);
    m_pitchTarget = clampf(m_pitchTarget + pilot.pitchKeys * kArrowPitchRate * zoomScale * dt,
                           -kPitchLimit, kPitchLimit);
    const float follow = 1.0f - std::exp(-kLookResponse * dt);
    m_state.yaw = wrapAngle(m_state.yaw + wrapAngle(m_yawTarget - m_state.yaw) * follow);
    m_state.pitch += (m_pitchTarget - m_state.pitch) * follow;
    m_state.roll = 0.0f;
    m_state.fovY += (m_fovTarget - m_state.fovY) * (1.0f - std::exp(-kZoomResponse * dt));

    // --- thrust ----------------------------------------------------------------
    float surge = clampf(pilot.surge, -1.0f, 1.0f);
    float sway = clampf(pilot.sway, -1.0f, 1.0f);
    float heave = clampf(pilot.heave, -1.0f, 1.0f);
    const float planar = std::sqrt(surge * surge + sway * sway);
    if (planar > 1.0f) { surge /= planar; sway /= planar; }

    float gain = m_state.gear;
    if (pilot.boost) gain *= kBoostFactor;
    if (pilot.precision) gain *= kPrecisionFactor;

    const glm::vec3 viewFwd = forward();
    const glm::vec3 levelFwd(std::sin(m_state.yaw), 0.0f, -std::cos(m_state.yaw));
    const glm::vec3 levelRight(std::cos(m_state.yaw), 0.0f, std::sin(m_state.yaw));
    const glm::vec3 worldUp(0.0f, 1.0f, 0.0f);

    // Free flight: W/S along the view axis. Depth hold: W/S along the level heading.
    const glm::vec3 surgeAxis = m_state.depthHold ? levelFwd : viewFwd;
    glm::vec3 accel = (surgeAxis * surge + levelRight * sway) * (kThrustAccelHorizontal * gain) +
                      worldUp * (heave * kThrustAccelVertical * gain);

    if (m_state.depthHold) {
        if (std::abs(heave) > 0.01f) {
            m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;   // jog, then hold
        } else {
            const float targetY = kSeaLevelY - m_state.depthHoldTarget;
            const float wantVy = clampf((targetY - m_state.position.y) * kDepthHoldGain,
                                        -kDepthHoldVyMax, kDepthHoldVyMax);
            accel.y += clampf((wantVy - m_state.velocity.y) * 4.0f,
                              -kThrustAccelVertical, kThrustAccelVertical);
        }
    }
    m_thrustFraction = clampf(glm::length(glm::vec3(surge, sway, heave)) * gain / kGearMax, 0.0f, 1.0f);

    // --- water drag + integration (semi-implicit: drag uses the pre-step speed) --
    const float speed = glm::length(m_state.velocity);
    const float dragRate = kLinearDrag + kQuadDrag * speed;
    m_state.velocity += accel * dt;
    m_state.velocity /= (1.0f + dragRate * dt);
    if (planar < 0.01f && std::abs(heave) < 0.01f && glm::length(m_state.velocity) < 0.004f) {
        m_state.velocity = glm::vec3(0.0f);   // station keeping: no endless creep
    }
    m_state.position += m_state.velocity * dt;

    applyWorldLimits();
}

void Rov::applyWorldLimits() {
    // Sediment: keep the camera (and the lamps) clear of the seafloor.
    float floor=0.f;
    const auto& p=m_state.position;
    if (!collision::roomFloorAt(p,floor)) {
        const float bed=noise::seabedHeight(p.x,p.z);
        floor=std::max(bed,break_plant::siltTop(p.x,p.z,bed-.23f));
    }
    const float ground=floor+kSeabedClearance;
    if (m_state.position.y < ground) {
        m_state.position.y = ground;
        if (m_state.velocity.y < 0.0f) m_state.velocity.y = 0.0f;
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
    // The wreck is solid: slide along the plating instead of flying through it.
    glm::vec3 fixtureBase=m_state.position-glm::vec3(0,.21f,0);
    const bool fixture=manifest::resolveFixtures(fixtureBase,m_state.velocity,.21f,.42f);
    if(fixture)m_state.position=fixtureBase+glm::vec3(0,.21f,0);
    const glm::vec3 pushDir = resolveHull(m_state.position);
    m_state.touchingHull = fixture || glm::dot(pushDir, pushDir) > 0.0f;
    if (m_state.touchingHull) {
        const float into = glm::dot(m_state.velocity, pushDir);
        if (into < 0.0f) m_state.velocity -= pushDir * into;   // kill the inward component
        if (m_state.depthHold) m_state.depthHoldTarget = kSeaLevelY - m_state.position.y;
    }
}

void Rov::guardFiniteState() {
    const bool bad = !finite(m_state.position.x) || !finite(m_state.position.y) ||
                     !finite(m_state.position.z) || !finite(m_state.velocity.x) ||
                     !finite(m_state.velocity.y) || !finite(m_state.velocity.z) ||
                     !finite(m_state.yaw) || !finite(m_state.pitch) || !finite(m_state.fovY) ||
                     !finite(m_state.depthHoldTarget) || !finite(m_yawTarget) ||
                     !finite(m_pitchTarget);
    if (!bad) return;
    logger::warn("ROV: non-finite state detected, restoring last known-good pose");
    const float gear = m_state.gear;
    m_state = m_previousState;
    m_state.gear = finite(gear) ? gear : 1.0f;
    m_state.velocity = glm::vec3(0.0f);
    m_yawTarget = m_state.yaw;
    m_pitchTarget = m_state.pitch;
    m_fovTarget = kFovWide;
}

Camera Rov::camera() const {
    Camera cam;
    cam.position = m_state.position;
    cam.yaw = m_state.yaw;
    cam.pitch = m_state.pitch;
    cam.roll = m_state.roll;
    cam.fovY = m_state.fovY;
    return cam;
}

glm::vec3 Rov::forward() const {
    const float cp = std::cos(m_state.pitch);
    return glm::normalize(glm::vec3(std::sin(m_state.yaw) * cp,
                                    std::sin(m_state.pitch),
                                    -std::cos(m_state.yaw) * cp));
}

glm::vec3 Rov::right() const {
    return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 Rov::up() const {
    return glm::normalize(glm::cross(right(), forward()));
}
