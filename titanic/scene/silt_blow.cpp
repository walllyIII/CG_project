#include "scene/silt_blow.hpp"
#include "engine/log.hpp"
#include "engine/particles.hpp"
#include "scene/collision.hpp"
#include "scene/deformation.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

// W4 water-jet digging. See the header for the contract: the renderer only has to call
// particles::update()/draw(); this module owns the raycast, the crater, the cloud burst
// and the "an artifact is now exposed" events.
namespace silt_blow {
namespace {

constexpr int kMaxArtifacts = 16;
constexpr float kJetRange = 3.2f;         // metres of reach (callback path uses 4.0 like the old App hook)
constexpr float kDigRadius = 0.55f;       // crater radius (m)
constexpr float kDigRate = 0.34f;         // metres of sediment removed per second
constexpr float kMaxDigDepth = 0.40f;     // v2 cap (deformation also clamps at 0.40)
constexpr float kToolInterval = 0.12f;    // ADS tool cadence, for the callback path
constexpr float kHeadOffset = 0.55f;      // jet nozzle ahead of the lens
constexpr float kExposeSeconds = 1.2f;    // jet-on-item fallback for interior silt sheets

struct State {
    std::vector<Artifact> artifacts;
    std::vector<glm::vec3> revealedEvents;
    std::vector<const char*> revealedNames;
    int pendingEvent = 0;

    bool haveTarget = false;
    bool digging = false;
    glm::vec3 target{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec3 digCenter{0.0f};        // where the current crater is being deepened
    float digDepth = 0.0f;            // current crater depth
    float flow = 0.0f;                // ramped 0..1 (frame path)
    float time = 0.0f;
    uint32_t seed = 1u;
    int lastSiltBurst = 0;
};
State g;

float rampf(float target, float current, float rate, float dt) {
    const float d = target - current;
    const float step = rate * dt;
    if (std::abs(d) <= step) return target;
    return current + (d < 0.0f ? -step : step);
}

bool isSedimentHit(const glm::vec3& point, const glm::vec3& normal) {
    float floor;
    if (normal.y < 0.55f || collision::roomFloorAt(point,floor)) return false;
    return point.y <= deformation::heightAt(point.x, point.z) + 0.55f;
}

// Items inside the wreck are buried in static silt sheets that are not part of the
// deformation field, so the jet also targets an unrevealed artifact lying close to the
// spray ray. Holding the jet on it for kExposeSeconds uncovers it - this is what makes
// "blow the silt away, then grab it" work for the bell / nameplate / coil inside rooms.
bool artifactNearRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist, glm::vec3& out) {
    const Artifact* best = nullptr;
    float bestT = maxDist;
    for (const Artifact& a : g.artifacts) {
        if (a.revealed) continue;
        const glm::vec3 d = a.position - origin;
        const float t = glm::dot(d, dir);
        if (t < 0.2f || t > maxDist) continue;
        if (glm::length(d - dir * t) > std::min(.75f,a.radius)) continue;
        const float distance=glm::length(d);
        if (collision::raycast(origin,d/distance,distance-.08f,nullptr)>0.f) continue;
        if (t < bestT) { bestT = t; best = &a; }
    }
    if (!best) return false;
    out = best->position;
    return true;
}

// Make the crater deeper at the current spot and let the cloud out.
void carveAndBlow(const glm::vec3& origin, const glm::vec3& point, const glm::vec3& normal, float flow) {
    const float moved = glm::length(point - g.digCenter);
    if (moved > 0.45f) g.digDepth = 0.0f;
    g.digCenter = point;
    g.digDepth = std::min(kMaxDigDepth, g.digDepth + kDigRate * kToolInterval * flow);
    deformation::brushGpu(point.x, point.z, kDigRadius, g.digDepth, 1.0f);
    deformation::uploadIfDirty();

    const int silt = 8;
    particles::spawnSilt(point, normal, kDigRadius * 1.15f, 0.55f + 0.45f * flow, silt, g.seed);
    particles::spawnSilt(point + glm::vec3(0.0f, 0.14f, 0.0f), normal, kDigRadius * 0.6f, 0.5f, 3, g.seed + 1u);
    particles::spawnBubble(point, glm::vec3(0.0f, 0.25f, 0.0f), 0.018f, 1, g.seed + 2u);
    particles::spawnJetStream(origin, point, 4, g.seed + 3u);
    g.lastSiltBurst = silt + 3;
}

void revealCheck(float dt,bool directHit=false) {
    if (!g.haveTarget || g.flow <= 0.05f) return;
    for (Artifact& a : g.artifacts) {
        if (a.revealed) continue;
        const glm::vec3 d=a.position-g.target;
        // Interior deposits have no deformable terrain. They require a
        // direct, visibility-tested jet hit on this particular item.
        float floor=0.f;
        const bool interior=collision::roomFloorAt(a.position,floor);
        if(interior && (!directHit || glm::dot(d,d)>1.e-8f))continue;
        // A cloud in the same XZ column on another deck reveals nothing.
        if(std::abs(d.y)>.43f)continue;
        if (glm::dot(d, d) > a.radius * a.radius) continue;
        // Primary rule: enough sediment has been carved away. Fallback: holding the jet on
        // the item's footprint for kExposeSeconds also uncovers it (needed for items buried
        // in the static interior sediment sheets, which do not displace with the field).
        a.exposure += dt;
        const bool carved=!interior &&
            deformation::sample(a.position.x,a.position.z)+1e-4f>=a.revealDepth;
        if (!carved && a.exposure < kExposeSeconds) continue;
        a.revealed = true;
        g.revealedEvents.push_back(a.position);
        g.revealedNames.push_back(a.name);
        ++g.pendingEvent;
        if (collision::roomFloorAt(a.position,floor))
            particles::spawnDust(a.position,glm::vec3(.4f,.7f,0),.22f,6,g.seed+101u);
        else
            particles::spawnSilt(a.position+glm::vec3(0,.10f,0),glm::vec3(0,1,0),.5f,.9f,8,g.seed+101u);
        particles::spawnBubble(a.position, glm::vec3(0.0f, 0.3f, 0.0f), 0.02f, 3, g.seed + 202u);
        logger::info("silt_blow: artifact exposed -> '%s'", a.name);
    }
}

}  // namespace

void reset() {
    g.artifacts.clear();
    g.revealedEvents.clear();
    g.revealedNames.clear();
    g.pendingEvent = 0;
    g.haveTarget = false;
    g.digging = false;
    g.digCenter = glm::vec3(0.0f);
    g.digDepth = 0.0f;
    g.flow = 0.0f;
    g.time = 0.0f;
    g.seed = 1u;
    g.lastSiltBurst = 0;
}

void registerArtifact(const char* name, const glm::vec3& position, float radius, float revealDepth) {
    if ((int)g.artifacts.size() >= kMaxArtifacts) {
        logger::warn("silt_blow: artifact registry full, dropping '%s'", name ? name : "?");
        return;
    }
    Artifact a;
    a.name = name ? name : "";
    a.position = position;
    a.radius = std::max(0.2f, radius);
    a.revealDepth = std::max(0.02f, revealDepth);
    g.artifacts.push_back(a);
}

float clearing(const std::string& name) {
    for(const auto& item:g.artifacts)if(name==item.name)
        return item.revealed?1.f:glm::clamp(item.exposure/kExposeSeconds,0.f,.995f);
    return 1.f;
}
int artifactCount() { return (int)g.artifacts.size(); }
const Artifact* artifacts() { return g.artifacts.data(); }
int revealedArtifactCount() {
    int n = 0;
    for (const Artifact& a : g.artifacts) n += a.revealed ? 1 : 0;
    return n;
}

bool consumeRevealEvent(glm::vec3& outPosition, const char*& outName) {
    if (g.pendingEvent <= 0 || g.revealedEvents.empty()) return false;
    --g.pendingEvent;
    outPosition = g.revealedEvents.back();
    outName = g.revealedNames.back();
    g.revealedEvents.pop_back();
    g.revealedNames.pop_back();
    return true;
}

bool jetImpact(const glm::vec3& origin, const glm::vec3& dirIn) {
    ++g.seed;
    glm::vec3 dir = dirIn;
    if (glm::length(dir) < 1.0e-5f) dir = glm::vec3(0.0f, 0.0f, -1.0f);
    dir = glm::normalize(dir);
    g.flow = 1.0f;
    g.haveTarget = false;
    g.digging = false;
    g.lastSiltBurst = 0;

    glm::vec3 n(0.0f, 1.0f, 0.0f);
    const float hit = collision::raycast(origin, dir, 4.0f, &n);
    glm::vec3 artifactPoint(0.0f);
    // Resolve the near target first even if the stream would hit the desk
    // or floor behind it. artifactNearRay rejects occluded targets.
    if (artifactNearRay(origin,dir,4.f,artifactPoint)) {
            g.haveTarget = true;
            g.target = artifactPoint;
            g.normal = glm::vec3(0.0f, 1.0f, 0.0f);
            // Thin accretion on a dial dislodges as small flakes. Reserving
            // the long-lived plume for bottom sediment keeps the lock visible.
            particles::spawnDust(artifactPoint,glm::vec3(-.59f,.86f,.06f),.21f,3,g.seed);
            particles::spawnJetStream(origin, artifactPoint, 2, g.seed + 9u);
            particles::spawnDust(g.target,glm::vec3(.72f,.31f,0),.37f,2,g.seed+97u);
            particles::spawnBubble(g.target,glm::vec3(0,.12f,0)-dir*.05f,.012f,1,g.seed+39u);
            revealCheck(kToolInterval,true);
            return true;
    }
    if(hit<=0.f) {
        particles::spawnJetStream(origin, origin + dir * 3.0f, 2, g.seed);
        return false;
    }
    const glm::vec3 p = origin + dir * hit;
    g.haveTarget = true;
    g.target = p;
    g.normal = n;
    if (isSedimentHit(p, n)) {
        g.digging = true;
        carveAndBlow(origin, p, n, 1.0f);
        revealCheck(kToolInterval);
        return true;
    }
    g.digDepth = 0.0f;
    particles::spawnDust(p, n, 0.6f, 4, g.seed);
    particles::spawnJetStream(origin, p, 2, g.seed + 1u);
    if ((g.seed % 5u) == 0u) particles::spawnBubble(p, glm::vec3(0.0f, 0.2f, 0.0f), 0.02f, 1, g.seed + 2u);
    return true;
}

void footstep(const glm::vec3& footWorld) {
    particles::footstepDust(footWorld, glm::vec3(0.0f, 0.0f, 1.0f), 0.8f);
}

void update(float dt, const Inputs& in) {
    dt = std::min(std::max(dt, 0.0f), 0.1f);
    g.time += dt;
    ++g.seed;
    g.flow = rampf(in.jetOn ? 1.0f : 0.0f, g.flow, 6.0f, dt);
    g.digging = false;
    g.haveTarget = false;
    g.lastSiltBurst = 0;

    glm::vec3 forward = in.cameraForward;
    if (glm::length(forward) < 1.0e-5f) forward = glm::vec3(0.0f, 0.0f, -1.0f);
    forward = glm::normalize(forward);
    glm::vec3 up = in.cameraUp;
    if (glm::length(up) < 1.0e-5f) up = glm::vec3(0.0f, 1.0f, 0.0f);
    up = glm::normalize(up);

    if (g.flow > 0.05f) {
        glm::vec3 n(0.0f, 1.0f, 0.0f);
        const float hit = collision::raycast(in.cameraPos, forward, kJetRange, &n);
        glm::vec3 nearest(0);
        if(artifactNearRay(in.cameraPos,forward,kJetRange,nearest)) {
            g.haveTarget=true;
            g.target=nearest;
            g.normal=glm::vec3(0,1,0);
            particles::spawnDust(nearest,up,.38f,3,g.seed);
            particles::spawnJetStream(in.cameraPos+forward*kHeadOffset,nearest,2,g.seed+6u);
            revealCheck(dt,true);
        } else if (hit > 0.0f && hit <= kJetRange) {
            g.haveTarget = true;
            g.target = in.cameraPos + forward * hit;
            g.normal = n;
            const glm::vec3 nozzle = in.cameraPos + forward * std::min(kHeadOffset, hit * 0.5f) - up * 0.18f;
            if (isSedimentHit(g.target, n)) {
                g.digging = true;
                // continuous path: depth grows with real dt, not the tool cadence
                const float moved = glm::length(g.target - g.digCenter);
                if (moved > 0.45f) g.digDepth = 0.0f;
                g.digCenter = g.target;
                g.digDepth = std::min(kMaxDigDepth, g.digDepth + kDigRate * dt * g.flow);
                deformation::brushGpu(g.target.x, g.target.z, kDigRadius, g.digDepth, 1.0f);
                deformation::uploadIfDirty();
                const int silt = 6;
                particles::spawnSilt(g.target, n, kDigRadius * 1.1f, 0.55f + 0.45f * g.flow, silt, g.seed);
                particles::spawnSilt(g.target + glm::vec3(0.0f, 0.12f, 0.0f), n, kDigRadius * 0.6f, 0.5f, 3,
                                     g.seed + 1u);
                particles::spawnJetStream(nozzle, g.target, 3, g.seed + 2u);
                if ((g.seed % 9u) == 0u) particles::spawnBubble(nozzle, forward * 0.4f, 0.02f, 1, g.seed + 3u);
                g.lastSiltBurst = silt + 3;
                revealCheck(dt);
            } else {
                g.digDepth = 0.0f;
                particles::spawnDust(g.target, n, 0.5f, 3, g.seed);
                particles::spawnJetStream(nozzle, g.target, 2, g.seed + 2u);
            }
        } else {
            g.digDepth = 0.0f;
            const glm::vec3 nozzle = in.cameraPos + forward * kHeadOffset - up * 0.18f;
            particles::spawnJetStream(nozzle,nozzle+forward*2.4f,2,g.seed+4u);
        }
    } else {
        g.digDepth = 0.0f;
    }

    if (in.stepNow) particles::footstepDust(in.footWorld, in.moveDir, std::max(0.2f, in.stepStrength));
}

bool haveTarget() { return g.haveTarget; }
glm::vec3 targetPoint() { return g.target; }
glm::vec3 targetNormal() { return g.normal; }
float jetFlow() { return g.flow; }
bool digging() { return g.digging; }
int liveSiltBursted() { return g.lastSiltBurst; }

}  // namespace silt_blow