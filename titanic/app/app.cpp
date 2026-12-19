#include "app/app.hpp"
#include "app/frame_pacer.hpp"
#include "app/guidance.hpp"
#include "app/recorder.hpp"
#include "engine/input.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"
#include "engine/noise.hpp"
#include "engine/timer.hpp"
#include "engine/shader.hpp"
#include "scene/collision.hpp"
#include "scene/case_collision.hpp"
#include "scene/break_plant.hpp"
#include "scene/deformation.hpp"
#include "scene/fauna.hpp"
#include "scene/silt_blow.hpp"
#include "scene/hull.hpp"
#include "scene/well_contact.hpp"
#include "scene/slide.hpp"

#include "stb_image_write.h"
#include "imgui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr float kSeaLevelY = 3804.6f;                 // world Y of the sea surface
constexpr float kLampsOut = 0.85f;                    // lamps on their outriggers (m from the lens)
constexpr float kLampsIn = 0.12f;                     // lamps beside the lens: backscatter demo
constexpr double kMissionEpochSeconds = 4.0 * 3600.0 + 17.0 * 60.0 + 33.0;   // OSD clock at t = 0
constexpr float kStillTime = 12.0f;                   // simulation time used for stills
constexpr int kStillSamples = 32;                     // temporal samples accumulated per still

std::string parentDirOf(const std::string& path) {
    const size_t cut = path.find_last_of("\\/");
    return cut == std::string::npos ? std::string() : path.substr(0, cut);
}

bool writePngFile(const std::string& path, int width, int height, const std::vector<uint8_t>& rgba) {
    FILE* file = _wfopen(std::filesystem::u8path(path).c_str(), L"wb");
    if (!file) {
        logger::error("cannot open PNG for writing: %s", path.c_str());
        return false;
    }
    auto writeFunc = [](void* context, void* data, int size) {
        std::fwrite(data, 1, (size_t)size, (FILE*)context);
    };
    const int ok = stbi_write_png_to_func(writeFunc, file, width, height, 4, rgba.data(), width * 4);
    const bool wrote = !std::ferror(file);
    return std::fclose(file)==0 && wrote && ok!=0;
}

double percentile(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return 0.0;
    const size_t index = (size_t)std::min((double)sorted.size() - 1.0, std::max(0.0, p * 0.01 * (double)sorted.size()));
    return sorted[index];
}

bool envFlag(const char* name, bool& target) {
    const char* value = std::getenv(name);
    if (!value) return false;
    target = std::string(value) != "0";
    return true;
}

bool envNumber(const char* name, float& target) {
    const char* value = std::getenv(name);
    if (!value) return false;
    target = std::strtof(value, nullptr);
    return true;
}

}  // namespace

int App::run(const Options& options) {
    m_options = options;
    if (!init()) {
        shutdown();
        return 1;
    }
    int rc = 0;
    switch (options.mode) {
        case Options::Mode::Interactive: runInteractive(); break;
        case Options::Mode::Capture: rc = runCapture(); break;
        case Options::Mode::Record: rc = runRecord(); break;
        case Options::Mode::Benchmark: rc = runBenchmark(); break;
    }
    shutdown();
    return rc;
}

bool App::init() {
    const bool interactive = m_options.mode == Options::Mode::Interactive;
    bool hidden = false;
    envFlag("TITANIC_HIDDEN", hidden);   // dev smoke test: interactive loop without a visible window

    WindowConfig cfg;
    cfg.width = m_options.width;
    cfg.height = m_options.height;
    cfg.visible = interactive && !hidden;
    cfg.vsync = interactive && m_options.vsync != 0;
    cfg.fullscreen = interactive && !m_options.windowed;

    m_window = std::make_unique<Window>();
    std::string error;
    if (!m_window->init(cfg, error)) {
        logger::error("window/GL init failed: %s", error.c_str());
        return false;
    }
    Input::instance().attach(m_window->handle());
    Shader::setBalanced(m_options.balanced);
    logger::info("sampling profile: %s", m_options.balanced ? "balanced" : "full");

    m_renderScale = m_options.scale;
    int renderWidth = m_options.width;
    int renderHeight = m_options.height;
    if (interactive && !m_options.scaleGiven && m_window->framebufferHeight() > 1440) {
        // The image is tuned for 1440p at 60 FPS; on taller panels render at 1440 lines
        // and let the presentation pass scale up (F1 -> Render scale changes it live).
        m_renderScale = std::max(0.5f, 1440.0f / (float)m_window->framebufferHeight());
        logger::info("render scale %.2f (display is %d lines tall)", m_renderScale, m_window->framebufferHeight());
    }
    m_pendingScale = m_renderScale;
    if (interactive) {
        renderWidth = (int)std::lround((float)m_window->framebufferWidth() * m_renderScale);
        renderHeight = (int)std::lround((float)m_window->framebufferHeight() * m_renderScale);
    }
    renderWidth = std::max(64, renderWidth);
    renderHeight = std::max(64, renderHeight);

    if (!m_renderer.init(renderWidth, renderHeight)) {
        logger::error("renderer init failed");
        return false;
    }
    deformation::init();
    if (const char* dig=std::getenv("TITANIC_DIG"); dig && *dig && *dig!='0') {
        // Dev: pre-dug silt craters (water-jet test without interactive input).
        deformation::brush(11.2f, -26.0f, 1.7f, 0.40f, 1.0f);
        deformation::brush(13.6f, -29.2f, 1.1f, 0.30f, 1.0f);
        deformation::brush(9.2f, -30.5f, 2.0f, 0.26f, 0.8f);
        deformation::brush(12.2f, -23.4f, 0.8f, 0.18f, 1.0f);
        logger::info("deformation: dev craters brushed (TITANIC_DIG)");
    }
    m_scene.build();
    initSalvage();
    m_osd.init();

    if (interactive) {
        m_imgui = std::make_unique<ImGuiLayer>();
        if (!m_imgui->init(m_window->handle())) {
            logger::warn("ImGui unavailable; continuing without the settings panel");
            m_imgui.reset();
        }
        envFlag("TITANIC_UI", m_panelVisible);   // dev smoke test: start with the panel open
    }

    // Dev: TITANIC_FREECAM=1 starts in the ROV free camera (interior verification captures).
    envFlag("TITANIC_NOHUD", m_hideHud);
    if (m_hideHud) m_helpVisible = false;
    bool freecamEnv = false;
    if (rovOnly(m_options.view) || (envFlag("TITANIC_FREECAM", freecamEnv) && freecamEnv)) {
        m_freecam = true;
        syncControllers(true);
    }
    // Captures and recordings hide the first-person rig unless explicitly asked for
    // (TITANIC_GEAR=1); interactive play shows it.
    if (m_options.mode != Options::Mode::Interactive) {
        bool gearEnv = false;
        m_gearVisible = envFlag("TITANIC_GEAR", gearEnv) ? gearEnv : false;
    }
    // Footfalls leave real footprints in the R16F deformation field; the silt puff
    // particle burst is wired in when the W4 particle system lands.
    m_ads.onFootstep = [](const glm::vec3& foot, float radius) {
        float roomFloor;
        if(!collision::roomFloorAt(foot,roomFloor) && foot.y<=deformation::heightAt(foot.x,foot.z)+.15f){
            deformation::footprint(foot, radius, 0.05f);
            deformation::uploadIfDirty();
        }
        silt_blow::footstep(foot);
    };
    // W4 water jet (v2 9.4): silt_blow raycasts, carves the R16F sediment (max 0.4 m) and
    // spawns the dense suspended cloud through the unified GPU particle system.
    m_ads.onToolImpact = [](const glm::vec3& origin, const glm::vec3& dir) { silt_blow::jetImpact(origin, dir); };

    float shot = 0.0f;
    if (rovOnly(m_options.view)) m_pathShot=m_options.view;
    else if (envNumber("TITANIC_TOUR", shot) && shot >= 1.0f && shot <= float(kCabinLast) &&
             shot == std::floor(shot)) m_pathShot = int(shot);
    applyView(m_options.view);
    if (!m_freecam) {
        m_helpVisible=false;
        m_trackCase=m_options.view==26 || m_options.view==25;
        m_gameplay.update(0.f,activeCamera(),false,false,false);
    }
    bool tour=false;
    if(interactive && m_freecam && !rovOnly(m_viewIndex) && envFlag("TITANIC_FLYBY",tour) && tour)
        m_surveyShot=(isCabinShot(m_viewIndex) || m_viewIndex==kFractureShot ||
                      m_viewIndex==kPromenadeShot || m_viewIndex==kRiftShot)?m_viewIndex:1;
    logger::info("app initialised: mode=%d view=%d render=%dx%d", (int)m_options.mode, m_options.view,
                 renderWidth, renderHeight);
    return true;
}

void App::initSalvage() {
    manifest::setDoorContact(0.f);
    m_lockPose={};
    m_refit=false;
    m_replenished=m_onStation=0.f;
    for(int i=0;i<m_scene.pickupCount();++i)m_scene.setPickupVisible(i,true);
    m_gameplay.init(m_scene);
    silt_blow::reset();
    // W4: only the genuinely silt-buried items need the water jet first (v2 9.4 wants at
    // least three mainline artifacts to be uncovered by blowing). The deck binnacle stays
    // reachable, the safe door has a separate silt layer.
    const char* buriedNames[] = {"Ship's Bell", "Boiler Nameplate", "Marconi Coil"};
    for (int i = 0; i < m_scene.pickupCount(); ++i) {
        const PickupInfo& info = m_scene.pickupInfo(i);
        bool buried = false;
        for (const char* name : buriedNames) {
            if (info.name == name) buried = true;
        }
        if (buried) silt_blow::registerArtifact(info.name.c_str(), info.position, info.radius * 1.6f, 0.12f);
    }
    silt_blow::registerArtifact("Safe lock",manifest::lock,.42f,.12f);
    m_gameplay.setRevealRule([](const std::string& name) {
        const silt_blow::Artifact* list = silt_blow::artifacts();
        for (int i = 0; i < silt_blow::artifactCount(); ++i) {
            if (name == list[i].name) return list[i].revealed;
        }
        return true;   // not registered as buried
    });
}

void App::shutdown() {
    if (m_imgui) {
        m_imgui->shutdown();
        m_imgui.reset();
    }
    m_osd.shutdown();
    m_scene.destroy();
    deformation::shutdown();
    m_renderer.shutdown();
    Input::instance().detach();
    if (m_window) m_window->shutdown();
    m_window.reset();
}

// Dev diagnostics, applied after every view change so captures can be inspected with
// individual passes disabled:
//   TITANIC_FOG / SNOW / SHADOWS / LIGHTS / ARGUS / BLOOM / TAA / GRAIN / LENS = 0|1
//   TITANIC_EV (exposure compensation), TITANIC_LIGHTI, TITANIC_ARGUSI, TITANIC_TURB,
//   TITANIC_SEP, TITANIC_DEBUG (debug view index), TITANIC_TONEMAP (0 AgX, 1 ACES)
void App::applyEnvOverrides() {
    envFlag("TITANIC_SURVEY", m_params.surveyOn);
    envFlag("TITANIC_FOG", m_params.fogOn);
    envFlag("TITANIC_SNOW", m_params.snowOn);
    envFlag("TITANIC_SHADOWS", m_params.shadowsOn);
    envFlag("TITANIC_LIGHTS", m_params.lightsOn);
    envFlag("TITANIC_ARGUS", m_params.argusOn);
    envFlag("TITANIC_LAMPAUTO", m_params.lampAuto);
    envFlag("TITANIC_BLOOM", m_params.bloomOn);
    envFlag("TITANIC_TAA", m_params.taaOn);
    envFlag("TITANIC_GRAIN", m_params.grainOn);
    envFlag("TITANIC_LENS", m_params.lensOn);
    envFlag("TITANIC_LASER", m_params.laserOn);
    envNumber("TITANIC_EV", m_params.exposureComp);
    if (envNumber("TITANIC_LOCK_EV", m_params.manualEV)) m_params.autoExposure = false;
    envNumber("TITANIC_LIGHTI", m_params.lampIntensity);
    envNumber("TITANIC_LAMPRISE", m_params.lampRise);
    envNumber("TITANIC_LAMPINNER", m_params.lampInnerDeg);
    envNumber("TITANIC_LAMPOUTER", m_params.lampOuterDeg);
    envNumber("TITANIC_ARGUSINNER", m_params.argusInnerDeg);
    envNumber("TITANIC_ARGUSOUTER", m_params.argusOuterDeg);
    envNumber("TITANIC_ARGUSI", m_params.argusIntensity);
    envNumber("TITANIC_TURB", m_params.turbidity);
    envNumber("TITANIC_CDOM", m_params.cdom);
    envNumber("TITANIC_MAXGAIN", m_params.maxGain);
    if (envNumber("TITANIC_WB", m_params.whiteBalanceDistance)) m_params.wbAuto = false;
    envFlag("TITANIC_WBAUTO", m_params.wbAuto);
    envNumber("TITANIC_WBFAR", m_params.wbFar);
    envNumber("TITANIC_BLOOMS", m_params.bloomStrength);
    envNumber("TITANIC_SNOWAMT", m_params.snowAmount);
    envFlag("TITANIC_AO", m_params.aoOn);
    envNumber("TITANIC_AO_STRENGTH", m_params.aoStrength);
    envNumber("TITANIC_AO_RADIUS", m_params.aoRadius);
    envFlag("TITANIC_DECAL", m_params.decalsOn);
    envFlag("TITANIC_SILT", m_params.siltOn);
    envFlag("TITANIC_DOF", m_params.dofOn);
    envNumber("TITANIC_DOF_APERTURE", m_params.dofAperture);
    envFlag("TITANIC_GRADE", m_params.gradeOn);
    envNumber("TITANIC_GRADE_TEMP", m_params.gradeTemperature);
    envFlag("TITANIC_FLARE", m_params.flareOn);
    envFlag("TITANIC_SSR", m_params.ssrOn);
    envNumber("TITANIC_SSR_STRENGTH", m_params.ssrStrength);
    envNumber("TITANIC_SSR_MAXROUGH", m_params.ssrMaxRoughness);
    if (envNumber("TITANIC_SEP", m_params.lightSeparation)) m_lightSepTarget = m_params.lightSeparation;
    float number = 0.0f;
    if (envNumber("TITANIC_DEBUG", number)) m_params.debugView = (int)number;
    if (envNumber("TITANIC_TONEMAP", number)) m_params.tonemapper = (int)number;
}

void App::applyView(int index) {
    if (index < 0 || index >= kViewCount) return;
    // Never move the mission's hand-off or refill point for a photo stop.
    if (rovOnly(index) && (!m_freecam || holdStation())) {
        toast("ARGONAUT on station - finish the rendezvous before surveying");
        return;
    }
    m_surveyShot = 0;
    m_lift=Lift{};
    const ViewPose pose = fixedView(index);
    if (rovOnly(index)) {
        m_surveyShot=index;
        m_surveyElapsed=0.f;
        m_rov.setPose(pose.position,pose.yawDeg,pose.pitchDeg,index==kStandOffShot);
    } else setActivePose(pose.position, pose.yawDeg, pose.pitchDeg);
    if(index>=21 && !m_freecam) m_ads.setPose(pose.position-glm::vec3(0,Ads::eyeHeight(),0),pose.yawDeg,pose.pitchDeg);
    const bool closeLamps = index == 3 || index == 9;
    m_params.lightSeparation = closeLamps ? kLampsIn : (m_freecam ? kLampsOut : 0.16f);
    m_lightSepTarget = m_params.lightSeparation;
    m_viewIndex = index;
    m_cameraCut = true;
    applyEnvOverrides();
    updateArgus(0.0f, true);
    logger::info("view %d (%s): pos=(%.1f %.1f %.1f) yaw=%.1f pitch=%.1f", index, pose.name, pose.position.x,
                 pose.position.y, pose.position.z, pose.yawDeg, pose.pitchDeg);
}

// Range (m) along the view axis to the wreck or the seabed, from the analytic scene
// description: no GPU read-back, so it is valid on the very first frame after a cut.
float App::probeRange(float maxRange) const {
    const Camera cam = activeCamera();
    const glm::vec3 origin = cam.position;
    const glm::vec3 direction = cam.forward();
    glm::vec3 normal;
    const float hit=well::ray(origin,direction,maxRange,normal);
    if(hit>0.f)maxRange=std::min(maxRange,std::max(.5f,hit));
    for (float t = 0.5f; t < maxRange; t += 0.25f) {
        const glm::vec3 p = origin + direction * t;
        float floor;
        if(collision::roomFloorAt(p,floor)) {
            if(p.y<floor) return t;
            continue;
        }
        if (p.y < noise::seabedHeight(p.x, p.z) || hull::shape::insideSolid(p, 0.0f)) return t;
        if (p.y<10.f && p.z>68.f && p.z<146.f && slide::contact(p).inside>=0.f) return t;
        if (p.z>144.f && p.z<149.f && p.y<13.f && break_plant::contact(p).inside>=0.f) return t;
    }
    return maxRange;
}

bool App::holdStation() const {
    return m_gameplay.awaitingPickup() || m_onStation>0.f || m_refit || m_ads.state().rescueCountdown;
}

// The light plan, flown by the two vehicles together.
//
// Argus hovers high over the water BETWEEN Hercules and whatever Hercules is looking
// at, with its HMI bank pointed at the subject. Light that arrives from far off the
// lens axis is the only way to see more than a few metres under water: it lights the
// subject without lighting the water between the subject and the lens. Argus is a
// heavy sled on a cable, so it follows lazily, and it never descends into the wreck.
//
// Hercules' own lamps only help within about 8 m: beyond that the light they put on
// the subject is weaker than the light they scatter straight back into the lens, so
// the lamp dimmer backs them off (as a pilot would) and lets Argus carry the shot.
void App::updateArgus(float dt, bool snap) {
    const Camera cam = activeCamera();
    const glm::vec3 levelForward(std::sin(cam.yaw), 0.0f, -std::cos(cam.yaw));
    const glm::vec3 viewForward = cam.forward();

    const float probed = probeRange(18.0f);
    if (snap) m_subjectRange = probed;
    else m_subjectRange += (probed - m_subjectRange) * (1.0f - std::exp(-dt / 0.45f));
    const float range = clampf(m_subjectRange, 3.0f, 16.0f);

    float dimFar = 0.12f, dimNear = 3.1f, dimEnd = 8.5f;
    envNumber("TITANIC_LAMPFAR", dimFar);    // dev: dimmer floor and ramp
    envNumber("TITANIC_LAMPNEAR", dimNear);
    envNumber("TITANIC_LAMPEND", dimEnd);
    float wantDimmer = 1.0f;
    if (m_params.lampAuto) {
        const float t = clampf((m_subjectRange - dimNear) / std::max(0.1f, dimEnd - dimNear), 0.0f, 1.0f);
        wantDimmer = 1.0f + (dimFar - 1.0f) * t * t * (3.0f - 2.0f * t);
    }
    // At the fracture, the overhanging decks shield the tube sheets from
    // the high lamp. Keep the light sled aft and let the ROV fill the gap.
    // Blend by position AND aim so turning away restores the usual light plan.
    const float bay = m_freecam ? glm::smoothstep(144.f,151.f,cam.position.z) *
        (1.f-glm::smoothstep(157.f,173.f,cam.position.z)) *
        (1.f-glm::smoothstep(9.f,19.f,std::abs(cam.position.x))) *
        (1.f-glm::smoothstep(10.f,17.f,cam.position.y)) *
        glm::smoothstep(.23f,.88f,-viewForward.z) : 0.f;
    if (m_params.lampAuto) wantDimmer=std::max(wantDimmer,.56f*bay);
    float floor;
    if (m_params.lampAuto && collision::roomFloorAt(cam.position,floor))
        wantDimmer=std::max(wantDimmer,.64f);
    if (snap) m_params.lampDimmer = wantDimmer;
    else m_params.lampDimmer += (wantDimmer - m_params.lampDimmer) * (1.0f - std::exp(-dt / 0.6f));

    // Auto white balance. Close in, the lamps light the subject over a short path and the
    // camera balances for that. In a wide shot the light has come a long way down from
    // Argus and is very blue; the camera takes part of that cast out again (not all of it:
    // the water should still look like water).
    if (m_params.wbAuto) {
        const float t = clampf((m_subjectRange - dimNear) / std::max(0.1f, dimEnd - dimNear), 0.0f, 1.0f);
        const float wantWb = m_params.wbNear + (m_params.wbFar - m_params.wbNear) * t * t * (3.0f - 2.0f * t);
        if (snap) m_params.whiteBalanceDistance = wantWb;
        else m_params.whiteBalanceDistance += (wantWb - m_params.whiteBalanceDistance) * (1.0f - std::exp(-dt / 1.2f));
    }

    // Hold station for the hand-off. Following the diver overhead would
    // keep moving the recovery point out of the 6 m interaction range.
    if (holdStation()) return;

    // In a long-lens shot, a lamp halfway to a range probe clamped at 16 m
    // lights the intervening water. Park the actual light rig over the bow.
    // The hold-station check above always wins for an active dive rendezvous.
    if (m_freecam && m_surveyShot==kStandOffShot) {
        m_argusPosition=kStandOffLamp;
        m_argusTarget=kStandOffAim;
        return;
    }
    float height = 7.7f, lead = 0.5f;
    envNumber("TITANIC_ARGUSH", height);     // dev: placement experiments
    envNumber("TITANIC_ARGUSLEAD", lead);
    lead *= 1.f - .76f*bay;
    // Stay to port of the well on the run past the foremast. Rake across
    // the bent plates, then hold above No. 3 instead of following the ROV
    // down through the roof. The recovery station has priority above.
    const float wellPass=m_freecam ?
        glm::smoothstep(25.f,32.f,cam.position.z)*(1.f-glm::smoothstep(52.f,59.f,cam.position.z))*
        (1.f-glm::smoothstep(10.4f,16.f,std::abs(cam.position.x)))*
        (1.f-glm::smoothstep(19.f,26.f,cam.position.y)) : 0.f;
    const glm::vec3 subject = cam.position + viewForward * range;
    const float brow=glm::smoothstep(38.f,44.f,cam.position.z)*
                     glm::smoothstep(-.19f,.14f,viewForward.y)*glm::smoothstep(.4f,.8f,viewForward.z);
    lead+=(.18f-.28f*brow)*wellPass*glm::smoothstep(4.f,14.f,range);
    const float horizontal = range * std::sqrt(std::max(0.0f, 1.0f - viewForward.y * viewForward.y));
    glm::vec3 wantPosition = cam.position + levelForward * (lead * horizontal);
    wantPosition.y = std::max(cam.position.y, subject.y) + height;
    if (wellPass>0.f) {
        const float under=1.f-glm::smoothstep(8.3f,13.8f,cam.position.y);
        const float rake=glm::smoothstep(2.f,10.f,range);
        glm::vec3 over=wantPosition;
        over.x-=(2.4f-1.41f*brow)*rake+.51f;
        over.y=std::max(18.6f,over.y+(.41f+1.19f*brow)*rake);
        over.z=std::min(51.5f,over.z);
        const float along=glm::smoothstep(43.3f,48.7f,cam.position.z);
        const glm::vec3 hover(1.25f,18.6f,glm::mix(42.9f,49.2f,along));
        wantPosition=glm::mix(wantPosition,glm::mix(over,hover,under),wellPass);
    }
    const glm::vec3 wantTarget = subject;

    using namespace hull::shape;
    // With a clear view of the bay, fly the sled outside the last
    // overhang instead of popping up onto the deck when the ROV moves in.
    if (m_freecam && cam.position.z>144.f && cam.position.z<161.f) {
        const float w=glm::smoothstep(144.f,148.f,cam.position.z)*
                      (1.f-glm::smoothstep(12.f,19.f,std::abs(cam.position.x)))*
                      (1.f-glm::smoothstep(11.f,18.f,cam.position.y))*
                      (1.f-glm::smoothstep(158.f,161.f,cam.position.z));
        wantPosition.z=glm::mix(wantPosition.z,std::max(152.8f,wantPosition.z),w);
    }
    const float station = wantPosition.z - kZ0;
    if (station > -6.0f && station < kLength + 7.5f) {
        const float sc = clampf(station, 0.5f, kLength);
        const float halfBeam = halfWidthAt(sc, wellTop(sc)) + 5.0f;
        if (std::abs(wantPosition.x) < halfBeam) {
            const float clearance=std::max(wantPosition.y,solidTop(sc,wantPosition.x)+5.f);
            const float leave=glm::smoothstep(kLength+6.f,kLength+7.5f,station);
            wantPosition.y=glm::mix(clearance,wantPosition.y,leave);
        }
    }
    wantPosition.y = std::max(wantPosition.y, noise::seabedHeight(wantPosition.x, wantPosition.z) + 6.0f);

    if (snap) {
        m_argusPosition = wantPosition;
        m_argusTarget = wantTarget;
    } else {
        const float kp = 1.0f - std::exp(-dt / 1.6f);
        const float kt = 1.0f - std::exp(-dt / 0.7f);
        m_argusPosition += (wantPosition - m_argusPosition) * kp;
        m_argusTarget += (wantTarget - m_argusTarget) * kt;
    }
}

void App::renderFrame(float time, float dt, bool cameraCut, bool still, bool overlay) {
    FrameInput frame;
    const Camera cam = activeCamera();
    frame.camera = cam;
    frame.rovPosition = cam.position;
    frame.rovForward = cam.forward();
    frame.rovRight = cam.right();
    frame.rovUp = cam.up();
    frame.argusPosition = m_argusPosition;
    frame.rovRig = m_freecam;
    frame.lampDim = m_params.lampDimmer;
    frame.argusTarget = m_argusTarget;
    frame.time = time;
    frame.dt = dt;
    frame.width = m_renderer.width();
    frame.height = m_renderer.height();
    frame.cameraCut = cameraCut;
    frame.still = still;
    frame.interactive = m_options.mode == Options::Mode::Interactive;
    {
        static float dofFocus = -1.0f;
        static bool dofParsed = false;
        if (!dofParsed) { envNumber("TITANIC_FOCUS", dofFocus); dofParsed = true; }
        frame.dofFocusOverride = dofFocus;
    }
    if (!m_freecam) {
        const AdsState& ads = m_ads.state();
        // Battery dimmer x the pilot-aid auto dimmer (helmet lamps near the lens cause
        // backscatter at range, so they back off exactly like the ROV lamps did).
        frame.lampDim = clampf(ads.lampDim * m_params.lampDimmer, 0.0f, 1.0f);
        frame.lampTempK = ads.lampTempK;
        frame.handLampOn = ads.handLampAim;
        // Hand lamp aims relative to the head (MMB + mouse); fall back to the gaze.
        const float lampYaw = ads.handLampYawPitch.x;
        const float lampPitch = ads.handLampYawPitch.y;
        frame.handLampDir = glm::normalize(cam.forward() + cam.right() * std::tan(lampYaw) +
                                           cam.up() * std::tan(lampPitch));
    }


    // The carrier holds a level heading over the wreck. Its light bank
    // tracks the subject independently so the entire sub does not roll
    // 90 degrees whenever a diver turns beneath it.
    {
        const glm::vec3 position = m_argusPosition;
        const glm::vec3 forward=glm::normalize(glm::vec3(-.29f,-.061f,-1.f));
        const glm::vec3 upHint(0,1,0);
        const glm::vec3 right = glm::normalize(glm::cross(upHint, -forward));
        const glm::vec3 up = glm::cross(-forward, right);
        glm::mat4 model(1.0f);
        model[0] = glm::vec4(right, 0.0f);
        model[1] = glm::vec4(up, 0.0f);
        model[2] = glm::vec4(-forward, 0.0f);
        model[3] = glm::vec4(position, 1.0f);
        m_scene.setArgusTransform(model);
    }
    // First-person rig rides the camera; hidden in the F8 free-flight camera.
    // The camera and life support pause at the dials. Keep their physical
    // counterparts in motion while the overlay is accepting digits.
    const auto& trail=m_gameplay.trail();
    const float follow=1.f-std::exp(-dt*14.f);
    for(int i=0;i<3;++i) {
        const char digit=trail.unlocked()?manifest::code[i]:
            i<int(trail.digits().size()) ? trail.digits()[size_t(i)] : '0';
        float& value=m_lockPose.dial[size_t(i)];
        value+=std::remainder(float(digit-'0')-value,10.f)*follow;
    }
    m_lockPose.inserted=trail.outerOpen();
    if(m_lockPose.inserted)m_lockPose.turned+=follow*(1.f-m_lockPose.turned);
    m_scene.setCaseState(trail.hasKey(),trail.recovered(),silt_blow::clearing("Safe lock"),
                         trail.openAmount(),m_lockPose);
    for(int i=0;i<m_gameplay.total();++i)
        m_scene.setResidue(i,1.f-silt_blow::clearing(m_gameplay.item(i).name));
    const auto gear=m_ads.gearTransform();
    m_scene.setGearTransform(gear);
    m_scene.setGearVisible(m_gearVisible && !m_freecam);
    m_scene.update(cam.position);
    deformation::uploadIfDirty();
    fauna::update((still || m_timeFrozen) ? 0.0f : frame.dt, time, cam.position, cam.forward());
    m_scene.setDynamicItems(fauna::items());
    if(!m_freecam && m_gearVisible && m_ads.gearVisible())appendRecovery(gear,frame);

    {
        static bool trace = false;
        static bool traceParsed = false;
        static int traceFrame = 0;
        if (!traceParsed) { envFlag("TITANIC_TRACE", trace); traceParsed = true; }
        if (trace && traceFrame < 3) logger::info("trace: renderFrame %d begin (chunks update pending)", traceFrame);
        if (trace && traceFrame < 3) ++traceFrame;
    }
    m_renderer.render(frame, m_scene, m_params);

    if (overlay && (!m_hideHud || m_gameplay.trail().entering() || m_logVisible ||
                    (!m_freecam && (m_ads.state().missionFailed || m_ads.state().rescueCountdown)))) {
        m_renderer.beginOverlay();
        OsdData data;
        fillOsd(data, time);
        m_osd.render(data);
        m_renderer.endOverlay();
    }
}

void App::fillOsd(OsdData& data, float time) const {
    const Camera cam = activeCamera();
    data.depthMeters = kSeaLevelY - cam.position.y;
    float bed;
    if (!collision::roomFloorAt(cam.position,bed)) {
        const float x=cam.position.x,z=cam.position.z;
        bed=deformation::heightAt(x,z);
        bed=std::max(bed,break_plant::siltTop(x,z,bed-.23f));
    }
    data.altitudeMeters = std::max(0.0f,cam.position.y-bed);
    data.headingDeg = std::fmod(cam.yaw * kRadToDeg + 720.0f, 360.0f);
    data.pitchDeg = cam.pitch * kRadToDeg;
    data.rangeMeters = m_renderer.centerRangeMeters();
    data.lampsOn = m_params.lightsOn;
    data.lampPercent = (int)std::lround(100.0f * (m_params.lampDimmer * (m_freecam ? 1.0f : m_ads.state().lampDim)));
    data.argusOn = m_params.argusOn;
    data.secondsOfDayUtc = kMissionEpochSeconds + (double)time;
    data.reticle = m_params.debugView == 0;
    data.hint = m_hint.empty() ? nullptr : m_hint.c_str();
    data.screenWidth = m_renderer.width();
    data.screenHeight = m_renderer.height();

    const AdsState& ads = m_ads.state();
    data.adsHud = !m_freecam;
    data.freecam = m_freecam;
    data.taskLine = m_gameplay.objective();
    data.taskProgress = m_gameplay.progress();
    if (!m_freecam) {
        const auto& trail=m_gameplay.trail();
        data.caseActive=m_trackCase;
        data.caseSteps=int(trail.hasKey())+int(trail.hasTape())+int(trail.unlocked())+
                       int(trail.recovered())+int(trail.delivered());
        if(!m_freecam && m_lift.age<Lift::end)data.reticle=false;
        data.guidedDemo=m_options.guidedDemo;
        data.logVisible=m_logVisible;
        data.combination=trail.entering();
        if (data.logVisible || data.combination) data.evidence=trail.log();
        if (data.combination) {
            data.rejected=trail.rejected();
            data.tapeHint=m_showTape && trail.hasTape() ? manifest::code : nullptr;
            data.inputDigits=trail.digits();
        }
        data.taskLine=m_trackCase ? trail.objective() : m_gameplay.objective();
        data.hint=nullptr;
        data.action=m_gameplay.prompt();
        data.news=m_gameplay.lastMessage();
        if (trail.unlocked() && trail.openAmount()>=1.f && !trail.recovered()) data.news=nullptr;
        if(trail.unlocked() && trail.openAmount()<1.f) {
            data.action="UNLOCKED  /  STAND CLEAR";
            data.news=nullptr;
        }
        if (trail.focused()==manifest::Target::Safe) data.exposureProgress=silt_blow::clearing("Safe lock");
        else if(m_gameplay.focusedItem()>=0)
            data.exposureProgress=silt_blow::clearing(m_gameplay.item(m_gameplay.focusedItem()).name);
        const bool resupply=m_refit || ads.rescueCountdown;
        if(resupply) {
            data.action=data.news=nullptr;
            data.taskLine=ads.rescueCountdown?"EMERGENCY  /  RETURN TO ARGONAUT":
                          "REFIT  /  APPROACH ARGONAUT   I TO CANCEL";
            data.reserve=ads.rescueCountdown?std::max(0.f,Ads::reserveSeconds-ads.rescueSeconds):-1.f;
        } else if(m_replenished>0.f && !data.news && !data.action) {
            data.news="ARGONAUT  /  SCRUBBER AND BATTERY REPLACED";
        }
        data.diveEnded=ads.missionFailed;
        const auto goal=diveBearing(m_gameplay,m_trackCase,cam.position,m_argusPosition,resupply);
        if (goal.label && !data.action && !data.news && !data.combination && !data.logVisible) {
            const glm::vec3 v=goal.position-cam.position;
            data.range=glm::length(v);
            data.rise=v.y;
            data.waypoint=goal.label;
            data.pointing=resupply || m_guideSeconds>0.f;
            const float dx=std::hypot(v.x,v.z);
            data.headingError=dx>.24f ? std::remainder(std::atan2(v.x,-v.z)-cam.yaw,2.f*kPi) : 0.f;
            // Project with the unjittered lens, including helmet roll. Behind the
            // camera use the shortest yaw turn, never an inverted projection.
            const float ratio=float(data.screenWidth)/float(std::max(1,data.screenHeight));
            const auto clip=cam.proj(ratio)*cam.view()*glm::vec4(goal.position,1.f);
            if(clip.w>cam.nearZ) data.projected=glm::vec2(clip.x,-clip.y)/clip.w;
            else if(dx>.24f) data.projected={std::copysign(2.f,data.headingError),0.f};
            else data.projected={0.f,-std::copysign(2.f,v.y)};
        }
        data.walking = ads.mode == AdsMode::Walking;
        data.oxygen = clampf(ads.oxygenSeconds / (48.0f * 60.0f), 0.0f, 1.0f);
        data.battery = clampf(ads.battery, 0.0f, 1.0f);
        data.lowOxygen = ads.lowOxygen;
        data.lowBattery = ads.lowBattery;
        data.scanProgress = ads.scanTimer > 0.0f ? 1.0f - ads.scanTimer / 2.0f : 0.0f;
        data.breathePhase = std::fmod((float)time * 0.25f, 1.0f);
        data.speedMetersPerSecond = ads.speed;
        data.depthHold = ads.mode == AdsMode::Swimming;
        data.gear = 1.0f;
    } else {
        const RovState& state = m_rov.state();
        data.walking = false;
        data.speedMetersPerSecond = m_rov.speed();
        data.depthHold = state.depthHold;
        data.gear = state.gear;
        data.oxygen = 1.0f;
        data.battery = 1.0f;
    }
}

// ---------------------------------------------------------------------------
// interactive
// ---------------------------------------------------------------------------

void App::setCaptured(bool captured) {
    Input& input = Input::instance();
    if (input.cursorCaptured() == captured) return;
    input.setCursorCaptured(captured);
}

void App::toast(const char* fmt, ...) {
    char buffer[256];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    m_toast = buffer;
    m_toastTimer = 1.8f;
    logger::info("%s", buffer);
}

PilotInput App::readPilot(bool keyboard) {
    Input& input = Input::instance();
    PilotInput pilot;
    if (keyboard) {
        auto axis = [&](bool positive, bool negative) { return (positive ? 1.0f : 0.0f) - (negative ? 1.0f : 0.0f); };
        pilot.surge = axis(input.down(GLFW_KEY_W), input.down(GLFW_KEY_S));
        pilot.sway = axis(input.down(GLFW_KEY_D), input.down(GLFW_KEY_A));
        pilot.heave = axis(input.down(GLFW_KEY_SPACE) || input.down(GLFW_KEY_E),
                           input.down(GLFW_KEY_LEFT_CONTROL) || input.down(GLFW_KEY_Q) || input.down(GLFW_KEY_C));
        pilot.yawKeys = axis(input.down(GLFW_KEY_RIGHT), input.down(GLFW_KEY_LEFT));
        pilot.pitchKeys = axis(input.down(GLFW_KEY_UP), input.down(GLFW_KEY_DOWN));
        pilot.boost = input.down(GLFW_KEY_LEFT_SHIFT) || input.down(GLFW_KEY_RIGHT_SHIFT);
        pilot.precision = input.down(GLFW_KEY_LEFT_ALT) || input.down(GLFW_KEY_RIGHT_ALT);
    }
    if (input.cursorCaptured()) {
        pilot.lookYaw = input.mouseDeltaX() * m_mouseSensitivity;
        pilot.lookPitch = input.mouseDeltaY() * m_mouseSensitivity * (m_invertY ? 1.0f : -1.0f);
        pilot.zoom = input.mouseDown(GLFW_MOUSE_BUTTON_RIGHT);
        const float notches = input.scrollDelta();
        if (notches != 0.0f) {
            m_rov.adjustGear(notches);
            toast("THRUSTER GAIN x%.2f", m_rov.state().gear);
        }
    }
    input.consumeMouseDelta();
    input.consumeScroll();
    return pilot;
}

Camera App::activeCamera() const { return m_freecam ? m_rov.camera() : m_ads.camera(); }

void App::setActivePose(const glm::vec3& position, float yawDegrees, float pitchDegrees) {
    m_rov.setPose(position, yawDegrees, pitchDegrees);
    m_ads.setPose(position, yawDegrees, pitchDegrees);
}

void App::syncControllers(bool toFreecam) {
    const Camera cam = toFreecam ? m_ads.camera() : m_rov.camera();
    m_rov.setPose(cam.position, cam.yaw * kRadToDeg, cam.pitch * kRadToDeg);
    if(!toFreecam) m_ads.setPose(cam.position-glm::vec3(0,Ads::eyeHeight(),0), cam.yaw * kRadToDeg, cam.pitch * kRadToDeg);
}

AdsInput App::readAds(bool keyboard) {
    Input& input = Input::instance();
    AdsInput ads;
    if (keyboard) {
        auto axis = [&](bool positive, bool negative) { return (positive ? 1.0f : 0.0f) - (negative ? 1.0f : 0.0f); };
        ads.moveForward = axis(input.down(GLFW_KEY_W), input.down(GLFW_KEY_S));
        ads.moveRight = axis(input.down(GLFW_KEY_D), input.down(GLFW_KEY_A));
        ads.moveUp = axis(input.down(GLFW_KEY_SPACE),
                          input.down(GLFW_KEY_LEFT_CONTROL) || input.down(GLFW_KEY_C));
        ads.yawKeys = axis(input.down(GLFW_KEY_RIGHT), input.down(GLFW_KEY_LEFT));
        ads.pitchKeys = axis(input.down(GLFW_KEY_UP), input.down(GLFW_KEY_DOWN));
        ads.boost = input.down(GLFW_KEY_LEFT_SHIFT) || input.down(GLFW_KEY_RIGHT_SHIFT);
        ads.swim = input.down(GLFW_KEY_SPACE);
        ads.interact = input.pressed(GLFW_KEY_E);
        ads.scan = input.pressed(GLFW_KEY_Q);
    }
    if (input.cursorCaptured()) {
        ads.lookYaw = input.mouseDeltaX() * m_mouseSensitivity;
        ads.lookPitch = input.mouseDeltaY() * m_mouseSensitivity * (m_invertY ? 1.0f : -1.0f);
        ads.lightAim = input.mouseDown(GLFW_MOUSE_BUTTON_MIDDLE);
        ads.zoom = input.mouseDown(GLFW_MOUSE_BUTTON_RIGHT);
    }
    input.consumeMouseDelta();
    input.consumeScroll();
    return ads;
}

void App::visitObservation() {
    if(!m_options.guidedDemo || m_gameplay.trail().entering() || m_ads.state().missionFailed) return;
    using V=glm::vec3;
    using manifest::Target;
    V eye,aim;
    const auto tender=[&]{
        // Start 8 m away. The pilot must still close the final gap.
        eye=m_argusPosition+V(-1.45f,1.92f,-7.7f);
        aim=m_argusPosition;
    };
    if(m_trackCase){
        switch(m_gameplay.trail().next()){
        case Target::Tag: eye=fixedView(26).position;aim=manifest::tag;break;
        case Target::Key: eye={8.98f,16.11f,114.919f};aim=manifest::key;break;
        case Target::Tape:eye={-1.49f,22.91f,132.38f};aim=manifest::tape;break;
        case Target::Safe:eye={3.047f,-.235f,50.792f};aim=manifest::lock;break;
        case Target::Jewel:eye={3.159f,-.31f,50.871f};aim=manifest::pendant;break;
        case Target::Tender:tender();break;
        default:return;
        }
    } else {
        if(m_gameplay.complete()) return;
        int i=0;
        while(i<4 && m_gameplay.collectedAt(i))++i;
        if(i==4)tender();
        else {
            constexpr V stops[]={{.55f,18.52f,87.55f},{.75f,10.12f,121.f},
                                 {1.40f,22.82f,132.99f},{-3.f,24.02f,136.62f}};
            eye=stops[i]; aim=m_gameplay.item(i).position;
        }
    }
    const V d=aim-eye;
    m_ads.setPose(eye-V(0,Ads::eyeHeight(),0),std::atan2(d.x,-d.z)*kRadToDeg,
                  std::atan2(d.y,std::hypot(d.x,d.z))*kRadToDeg);
    m_logVisible=false;
    m_helpVisible=false;
    m_viewIndex=-1;
    m_cameraCut=true;
    m_lift=Lift{};
    m_guideSeconds=6.f;
    updateArgus(0.f,true);
    logger::info("demo: F3 observation (%.2f, %.2f, %.2f), salvage %d/4",eye.x,eye.y,eye.z,m_gameplay.collected());
}

void App::stepDive(float dt,const AdsInput& input) {
    auto& trail=m_gameplay.trail();
    if(trail.entering() || m_ads.state().missionFailed) return;
    m_ads.setWorkLights(m_params.lightsOn && m_params.lampIntensity>0.f);
    m_ads.setRescuePoint(m_argusPosition);
    m_ads.update(dt,input);
    if(m_ads.state().missionFailed) return;
    const auto cam=activeCamera();
    const auto previous=trail.next();
    const auto main=m_gameplay.collected();
    const bool hadKey=trail.hasKey(),hadJewel=trail.recovered();
    m_lift.age+=dt;
    if(m_lift.age<Lift::end && (glm::length(cam.position-m_lift.eye)>.53f ||
        glm::dot(cam.forward(),m_lift.forward)<.77f))m_lift=Lift{};
    const bool atHook=glm::length(cam.position-m_argusPosition)<Ads::dockRadius;
    const bool service=(m_refit && atHook) || m_ads.state().rescued;
    m_replenished=service?4.f:std::max(0.f,m_replenished-dt);
    if(service) {
        if(!m_ads.state().rescued)m_ads.refit();
        m_refit=false;
        logger::info("ARGONAUT: scrubber and battery replaced");
    }
    m_onStation=service || (atHook && m_gameplay.awaitingPickup()) ? 7.f : std::max(0.f,m_onStation-dt);
    const bool allow=input.interact && !m_refit && !m_ads.state().rescueCountdown;
    m_gameplay.update(dt,cam,allow,input.scan,atHook);
    if (m_gameplay.justChanged()) {
        for (int i=0;i<m_scene.pickupCount();++i)
            m_scene.setPickupVisible(i,!m_gameplay.collectedAt(i));
    }
    if (input.interact) {
        using manifest::Target;
        if (!hadKey && trail.hasKey())m_lift={-1,Target::Key,0.f,cam.position,cam.forward()};
        if (!hadJewel && trail.recovered())m_lift={-1,Target::Jewel,0.f,cam.position,cam.forward()};
        if (main!=m_gameplay.collected())
            m_lift={m_gameplay.lastPickup(),Target::None,0.f,cam.position,cam.forward()};
    }
    if (allow && (previous!=trail.next() || trail.focused()!=manifest::Target::None)) m_trackCase=true;
    if (main!=m_gameplay.collected()) m_trackCase=false;
    const bool changed=previous!=trail.next() || main!=m_gameplay.collected() || service;
    m_guideSeconds=changed || input.scan ? 10.f : std::max(0.f,m_guideSeconds-dt);
    if (trail.entering()) { m_helpVisible=false; m_logVisible=false; m_showTape=false; }
    glm::vec3 pos;
    const char* name=nullptr;
    while(silt_blow::consumeRevealEvent(pos,name))
        logger::info("silt_blow: exposed '%s' at (%.2f %.2f %.2f)",name?name:"?",pos.x,pos.y,pos.z);
}

void App::handleHotkeys(bool keyboard) {
    Input& input = Input::instance();

    if(!m_freecam && m_ads.state().missionFailed) {
        if(input.pressed(GLFW_KEY_ESCAPE))glfwSetWindowShouldClose(m_window->handle(),GLFW_TRUE);
        if(input.pressed(GLFW_KEY_F12))saveScreenshot();
        if(input.pressed(GLFW_KEY_ENTER) || input.pressed(GLFW_KEY_KP_ENTER)) {
            initSalvage();
            m_ads.refit();
            applyView(rovOnly(m_options.view) ? 1 : m_options.view);
            m_trackCase=m_options.view==26 || m_options.view==25;
            m_guideSeconds=10.f;
            m_helpVisible=m_logVisible=m_showTape=m_hideHud=false;
            m_gameplay.update(0.f,activeCamera(),false,false,false);
            setCaptured(true);
        }
        return;
    }
    auto& pad=m_gameplay.trail();
    if (pad.entering()) {
        for(int key:input.presses()) {
            if(!pad.entering()) break;
            if(key>=GLFW_KEY_0 && key<=GLFW_KEY_9) pad.press(key-GLFW_KEY_0);
            if(key>=GLFW_KEY_KP_0 && key<=GLFW_KEY_KP_9) pad.press(key-GLFW_KEY_KP_0);
            if(key==GLFW_KEY_J) m_showTape=!m_showTape;
            if(key==GLFW_KEY_ESCAPE) pad.press(manifest::Trail::Cancel);
            if(key==GLFW_KEY_BACKSPACE) pad.press(manifest::Trail::Erase);
            if(key==GLFW_KEY_ENTER || key==GLFW_KEY_KP_ENTER) pad.press(manifest::Trail::Accept);
        }
        return;
    }
    if (m_logVisible) {
        if (input.pressed(GLFW_KEY_F)) {
            m_trackCase=!m_trackCase;
            m_guideSeconds=9.f;
            m_logVisible=false;
        } else if (input.pressed(GLFW_KEY_ESCAPE) || input.pressed(GLFW_KEY_J)) m_logVisible=false;
        if (input.pressed(GLFW_KEY_F12)) saveScreenshot();
        return;
    }

    // Esc closes the panel, releases the mouse, then quits.
    if (input.pressed(GLFW_KEY_ESCAPE)) {
        if (m_panelVisible) {
            m_panelVisible = false;
            setCaptured(true);
        } else if (input.cursorCaptured()) {
            setCaptured(false);
        } else {
            glfwSetWindowShouldClose(m_window->handle(), GLFW_TRUE);
        }
    }
    if(!m_freecam && m_ads.state().rescueCountdown) return;
    if (input.pressed(GLFW_KEY_F1) || (keyboard && input.pressed(GLFW_KEY_TAB))) {
        m_panelVisible = !m_panelVisible;
        setCaptured(!m_panelVisible);
    }
    if (input.pressed(GLFW_KEY_F2)) {
        m_helpVisible = !m_helpVisible;
        m_helpTimer = m_helpVisible ? 1.0e9f : 0.0f;
    }
    if (input.pressed(GLFW_KEY_F8)) {
        m_surveyShot = 0;
        m_logVisible=false;
        m_lift=Lift{};
        m_freecam = !m_freecam;
        std::swap(m_hideHud,m_otherHudHidden);
        m_helpVisible=false;
        if (!m_freecam) m_guideSeconds=10.f;
        m_params.debugView=0;
        syncControllers(m_freecam);
        m_lightSepTarget = m_freecam ? kLampsOut : 0.16f;
        toast(m_freecam ? "FREECAM - ROV FLIGHT (F8)" : "ADS PILOT MODE (F8)");
        m_cameraCut = true;
    }
    if (input.pressed(GLFW_KEY_F11)) {
        m_window->toggleFullscreen();
        m_cameraCut = true;
    }
    if (input.pressed(GLFW_KEY_F12)) saveScreenshot();
    constexpr int debugKeys[] = {GLFW_KEY_F5, GLFW_KEY_F6, GLFW_KEY_F7, GLFW_KEY_F9};
    for (int i = 0; i < 4; ++i) {
        if (input.pressed(debugKeys[i])) {
            m_cameraCut = true;
            m_params.debugView = i;
            const char* names[4] = {"FINAL IMAGE", "DEBUG: ALBEDO", "DEBUG: NORMALS", "DEBUG: DIRECT LIGHT + SHADOWS"};
            toast("%s", names[i]);
        }
    }
    if (!keyboard) return;

    if (m_panelVisible) return;
    if(!m_freecam && !m_options.guidedDemo && input.pressed(GLFW_KEY_I)) {
        m_refit=!m_refit;
        m_guideSeconds=10.f;
        m_hideHud=false;
        return;
    }
    if (m_options.guidedDemo && !m_freecam && input.pressed(GLFW_KEY_F3)) {
        visitObservation();
        input.consumeMouseDelta();
        return;
    }
    if (!m_freecam && input.pressed(GLFW_KEY_F)) {
        m_trackCase=!m_trackCase;
        m_guideSeconds=9.f;
        m_logVisible=false;
    }
    if (!m_freecam && input.pressed(GLFW_KEY_J)) {
        m_helpVisible=false;
        m_logVisible=true;
        return;
    }
    if (input.pressed(GLFW_KEY_J) && m_freecam) {
        applyView((m_viewIndex<21 || m_viewIndex>=kCabinLast) ? 21 : m_viewIndex+1);
        toast("ROOM %d/5  %s",m_viewIndex-20,fixedView(m_viewIndex).name);
    }
    if (input.pressed(GLFW_KEY_I) && m_freecam && !m_scene.rooms().empty()) {
        m_surveyShot=0;
        m_viewIndex=-1;
        const auto& rooms=m_scene.rooms();
        const auto& room=rooms[m_nextRoom%rooms.size()];
        const glm::vec4* portal=m_nextPortal ? room.otherPortals[m_nextPortal-1].data() : room.portal;
        const int hatch=m_nextPortal?3:2;
        if (++m_nextPortal>room.otherPortals.size()) {
            m_nextPortal=0;
            ++m_nextRoom;
        }
        glm::vec3 centre(0);
        for(int j=0;j<4;++j) centre+=.25f*glm::vec3(portal[j]);
        const auto d=(room.boundsMin+room.boundsMax)*.5f-centre;
        const float yaw=glm::length(glm::vec2(d.x,d.z))>.25f ? std::atan2(d.x,-d.z)*kRadToDeg : 180.f;
        if(room.roomId==4)setActivePose(centre+glm::vec3(3.15f,0,0),-90.f,-2.f);
        else setActivePose(centre+glm::vec3(0,2.37f,0),yaw,-69.f);
        m_cameraCut=true;
        m_lightSepTarget=kLampsOut;
        if(room.roomId==4)toast("B-64   W through the side breach");
        else if(room.roomId==1)toast("CARGO %d   Q descends, E ascends",hatch);
        else toast("PORTAL %s   Q descends, E ascends",room.name);
        logger::info("ROV: portal %s, centre %.2f %.2f %.2f",room.name,centre.x,centre.y,centre.z);
    }
    if (m_freecam && input.pressed(GLFW_KEY_F4)) {
        if (m_surveyShot==kStandOffShot) m_surveyShot=0;
        else applyView(kStandOffShot);
        return;
    }
    if (m_freecam && (input.pressed(GLFW_KEY_Y) || input.pressed(GLFW_KEY_U) ||
                      input.pressed(GLFW_KEY_HOME) || input.pressed(GLFW_KEY_F10) ||
                      input.pressed(GLFW_KEY_END) || input.pressed(GLFW_KEY_PAGE_DOWN) ||
                      input.pressed(GLFW_KEY_PAGE_UP))) {
        const bool promenade=input.pressed(GLFW_KEY_HOME);
        const bool cabin=input.pressed(GLFW_KEY_U);
        const bool fracture=input.pressed(GLFW_KEY_F10);
        const int start=input.pressed(GLFW_KEY_PAGE_UP)?kKeelShot:
                        input.pressed(GLFW_KEY_PAGE_DOWN)?kRelicShot:
                        input.pressed(GLFW_KEY_END)?kRiftShot:promenade?kPromenadeShot:
                        fracture?kFractureShot:cabin?kCabinFirst:1;
        const bool sameTour=m_surveyShot==start || (cabin && isCabinShot(m_surveyShot)) ||
                            (start==1 && m_surveyShot>0 && m_surveyShot<=kSurveyShots);
        m_surveyShot=sameTour ? 0 : start;
        if (m_surveyShot) m_viewIndex=start==1?19:start;
        m_surveyElapsed=0.f;
        m_cameraCut=true;
        m_lightSepTarget=kLampsOut;
    }
    if (input.pressed(GLFW_KEY_O)) {
        m_hideHud = !m_hideHud;
        m_helpVisible = false;
        m_toastTimer = 0.f;
    }
    if (input.pressed(GLFW_KEY_M)) {
        m_params.surveyOn = !m_params.surveyOn;
        m_cameraCut = true;
        toast(m_params.surveyOn && m_scene.materials().surveyColor() ? "CC0 SCAN LAYERS" : "PROCEDURAL MATERIALS");
    }
    if (input.pressed(GLFW_KEY_0)) {
        applyView((m_viewIndex<15 || m_viewIndex>=20) ? 15 : m_viewIndex+1);
        toast("BOW SURVEY %d/6  %s",m_viewIndex-14,fixedView(m_viewIndex).name);
    }
    if (input.pressed(GLFW_KEY_R)) {
        m_renderer.reloadShaders();
        toast("SHADERS RELOADED");
    }
    if (input.pressed(GLFW_KEY_K)) {
        m_params.laserOn=!m_params.laserOn;
        m_cameraCut=true;
        toast("SCALING LASERS %s",m_params.laserOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_L)) {
        m_params.lightsOn = !m_params.lightsOn;
        toast("WORK LAMPS %s", m_params.lightsOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_G)) {
        m_params.argusOn = !m_params.argusOn;
        toast("ARGUS FLOOD %s", m_params.argusOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_B)) {
        const bool out = m_lightSepTarget > 0.5f;
        m_lightSepTarget = out ? kLampsIn : kLampsOut;
        toast(out ? "LAMPS BESIDE THE LENS (BACKSCATTER)" : "LAMPS ON OUTRIGGERS");
    }
    if (input.pressed(GLFW_KEY_V)) {
        m_params.fogOn = !m_params.fogOn;
        toast("VOLUMETRIC SCATTERING %s", m_params.fogOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_N)) {
        m_params.snowOn = !m_params.snowOn;
        toast("MARINE SNOW %s", m_params.snowOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_H)) {
        m_params.shadowsOn = !m_params.shadowsOn;
        toast("SHADOWS %s", m_params.shadowsOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_T)) {
        m_params.tonemapper = (m_params.tonemapper + 1) % 2;
        toast("TONE MAPPING: %s", m_params.tonemapper == 0 ? "AgX" : "ACES");
    }
    if (input.pressed(GLFW_KEY_P)) {
        m_timeFrozen = !m_timeFrozen;
        toast(m_timeFrozen ? "WATER FROZEN" : "WATER RUNNING");
    }
    if (input.pressed(GLFW_KEY_Z)) {
        m_rov.toggleDepthHold();
        toast("DEPTH HOLD %s", m_rov.state().depthHold ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_X)) {
        if(m_freecam)m_rov.levelCamera();
        else m_ads.levelCamera();
        toast("CAMERA LEVEL");
    }
    if (input.pressed(GLFW_KEY_EQUAL) || input.pressed(GLFW_KEY_KP_ADD)) {
        m_params.exposureComp = std::min(4.0f, m_params.exposureComp + 0.25f);
        toast("EXPOSURE %+.2f EV", m_params.exposureComp);
    }
    if (input.pressed(GLFW_KEY_MINUS) || input.pressed(GLFW_KEY_KP_SUBTRACT)) {
        m_params.exposureComp = std::max(-4.0f, m_params.exposureComp - 0.25f);
        toast("EXPOSURE %+.2f EV", m_params.exposureComp);
    }
    if (input.pressed(GLFW_KEY_BACKSPACE)) {
        m_params.exposureComp = RenderParams{}.exposureComp;
        toast("EXPOSURE AUTO");
    }
    // Only the physical digit row. Beyond 9 GLFW tokens include '=' and letters.
    for (int i = 0; i < 9; ++i) {
        if (input.pressed(GLFW_KEY_1 + i)) {
            applyView(i);
            toast("CAMERA PRESET %d: %s", i + 1, fixedView(i).name);
        }
    }
}

void App::saveScreenshot() {
    std::vector<uint8_t> pixels;
    m_renderer.captureRGBA8(pixels);
    const std::string dir = paths::join(paths::exeDir(), "screenshots");
    if(!paths::ensureDir(dir)) {
        toast("CANNOT CREATE SCREENSHOT DIRECTORY");
        return;
    }
    char name[96];
    const std::time_t now = std::time(nullptr);
    std::strftime(name, sizeof(name), "titanic_%Y%m%d_%H%M%S.png", std::localtime(&now));
    const std::string stem=std::filesystem::path(name).stem().string();
    std::string path=paths::join(dir,name);
    std::error_code error;
    for (int i=1;std::filesystem::exists(std::filesystem::u8path(path),error);++i) {
        std::snprintf(name,sizeof(name),"%s_%d.png",stem.c_str(),i);
        path=paths::join(dir,name);
    }
    if (writePngFile(path, m_renderer.width(), m_renderer.height(), pixels)) {
        logger::info("screenshot saved: screenshots/%s", name);
        toast("SCREENSHOT SAVED: screenshots/%s", name);
    } else {
        toast("SCREENSHOT FAILED");
    }
}

void App::drawPanel() {
    const float s = m_imgui->scale();
    ImGui::SetNextWindowPos(ImVec2(18.0f * s, 150.0f * s), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400.0f * s, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.86f);
    if (!ImGui::Begin("DSV ARGONAUT  //  systems", &m_panelVisible, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }
    ImGui::Text("%.1f FPS  (%.2f ms)   %d x %d   %d k triangles", m_fps, m_fps > 0.01f ? 1000.0f / m_fps : 0.0f,
                m_renderer.width(), m_renderer.height(), m_scene.triangleCount() / 1000);
    // Reading the exposure texture synchronises the GPU. Sample it only
    // while the panel is visible and at a readable refresh rate.
    const double now = m_window->time();
    if (now >= m_nextExposureRead) {
        m_panelExposure = m_renderer.currentExposure();
        m_nextExposureRead = now + 0.5;
    }
    ImGui::Text("camera gain x%.1f   range %.2f m", m_panelExposure, m_renderer.centerRangeMeters());

    ImGui::SeparatorText("Camera presets");
    for (int i = 0; i < kViewCount; ++i) {
        if (rovOnly(i) && !m_freecam) continue;
        if (i % 3 != 0) ImGui::SameLine();
        char label[64];
        std::snprintf(label, sizeof(label), "%d %s", i + 1, fixedView(i).name);
        if (ImGui::Button(label)) applyView(i);
    }

    if (ImGui::Checkbox("CC0 scan layers (M)",&m_params.surveyOn)) m_cameraCut=true;
    ImGui::SameLine();
    ImGui::Checkbox("Hide HUD (O)",&m_hideHud);
    ImGui::SeparatorText("Lights");
    ImGui::Checkbox("Work lamps (L)", &m_params.lightsOn);
    ImGui::SameLine();
    ImGui::Checkbox("Argus flood (G)", &m_params.argusOn);
    ImGui::SameLine();
    ImGui::Checkbox("Shadows (H)", &m_params.shadowsOn);
    ImGui::Checkbox("Auto dimmer and close-range ROV arms", &m_params.lampAuto);
    ImGui::SliderFloat("Lamp intensity", &m_params.lampIntensity, 1.0f, 40.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Argus intensity", &m_params.argusIntensity, 10.0f, 1500.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    if (ImGui::SliderFloat("Lamp offset from lens (m)", &m_params.lightSeparation, 0.05f, 1.5f, "%.2f")) {
        m_lightSepTarget = m_params.lightSeparation;
    }

    ImGui::SeparatorText("Water");
    ImGui::Checkbox("Volumetric scattering (V)", &m_params.fogOn);
    ImGui::SameLine();
    ImGui::Checkbox("Marine snow (N)", &m_params.snowOn);
    ImGui::SliderFloat("Turbidity b (1/m)", &m_params.turbidity, 0.0f, 0.06f, "%.4f");
    ImGui::SliderFloat("Dissolved organics (1/m)", &m_params.cdom, 0.0f, 0.08f, "%.3f");
    ImGui::Checkbox("Auto white balance", &m_params.wbAuto);
    if (m_params.wbAuto) {
        ImGui::SameLine();
        ImGui::TextDisabled("(balanced for %.1f m)", m_params.whiteBalanceDistance);
    } else {
        ImGui::SliderFloat("White balance range (m)", &m_params.whiteBalanceDistance, 0.0f, 10.0f, "%.1f");
    }
    ImGui::SliderFloat("Snow amount", &m_params.snowAmount, 0.0f, 3.0f, "%.2f");

    ImGui::SeparatorText("Camera");
    ImGui::Checkbox("Auto exposure", &m_params.autoExposure);
    if (m_params.autoExposure) {
        ImGui::SliderFloat("Exposure compensation (EV)", &m_params.exposureComp, -4.0f, 4.0f, "%+.2f");
        ImGui::SliderFloat("Max camera gain", &m_params.maxGain, 4.0f, 400.0f, "x%.0f", ImGuiSliderFlags_Logarithmic);
    } else {
        ImGui::SliderFloat("Manual exposure (EV)", &m_params.manualEV, -4.0f, 12.0f, "%.2f");
    }
    ImGui::Combo("Tone mapping (T)", &m_params.tonemapper, "AgX\0ACES\0");
    ImGui::Checkbox("Temporal AA", &m_params.taaOn);
    ImGui::SameLine();
    ImGui::Checkbox("Lens glare", &m_params.bloomOn);
    ImGui::SameLine();
    ImGui::Checkbox("Lens distortion", &m_params.lensOn);
    ImGui::Checkbox("Vignette", &m_params.vignetteOn);
    ImGui::SameLine();
    ImGui::Checkbox("Sensor noise", &m_params.grainOn);
    ImGui::SameLine();
    ImGui::Checkbox("Scaling lasers", &m_params.laserOn);
    ImGui::SliderFloat("Glare strength", &m_params.bloomStrength, 0.0f, 0.2f, "%.3f");
    ImGui::Combo("View (F5-F7, F9)", &m_params.debugView, "Final image\0Albedo\0Normals\0Direct light + shadows\0");

    ImGui::SeparatorText("Pilot");
    float sensitivity = m_mouseSensitivity * 1000.0f;
    if (ImGui::SliderFloat("Mouse sensitivity", &sensitivity, 0.4f, 6.0f, "%.2f")) m_mouseSensitivity = sensitivity / 1000.0f;
    ImGui::Checkbox("Invert mouse Y", &m_invertY);
    ImGui::SliderFloat("Render scale", &m_pendingScale, 0.25f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemActive()) ImGui::SetTooltip("release to apply (%.2f)", m_pendingScale);
    else m_renderScale = m_pendingScale;
    if (ImGui::Button("Reload shaders (R)")) m_renderer.reloadShaders();
    ImGui::SameLine();
    if (ImGui::Button("Screenshot (F12)")) saveScreenshot();
    ImGui::End();
}

void App::drawUi(float dt) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float s = m_imgui->scale();
    const ImGuiWindowFlags cardFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                       ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                       ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;
    const bool captured = Input::instance().cursorCaptured();

    if (m_helpTimer < 1.0e8f) m_helpTimer -= dt;
    if (m_helpVisible && m_helpTimer <= 0.0f) m_helpVisible = false;
    if (m_helpVisible) {
        ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + 18.0f * s, viewport->Pos.y + viewport->Size.y - 18.0f * s),
                                ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.66f);
        if (ImGui::Begin("##help", nullptr, cardFlags)) {
            ImGui::TextUnformatted("WRECKLIGHT   /   PILOT CONTROLS");
            ImGui::Separator();
            ImGui::TextUnformatted(
                "Mouse          look around (camera head)\n"
                "W / S          thrust forward / back, along the view\n"
                "A / D          slide left / right\n"
                "Space / Ctrl   ascend / descend      suit: E recover, Q scan\n"
                "Shift          thruster boost   Alt        fine control\n"
                "ROV: Q / E  down / up   RMB  zoom    wheel  thruster gain\n"
                "ROV: F4  45m   Y  bow   U  cabins   F10  fracture   I  hatch   J  room\n"
                "Home  promenade   End  ascent   PgDn  B-64 key   PgUp  mast to hold\n"
                "Suit: F  track salvage / B-64   J  dive log   Q  bearing   E  inspect\n"
                "Suit: I  refit   L  lights    MMB  aim work lamp    RMB  clear silt\n"
                "Z  depth hold    X  level the camera    K  scaling lasers\n"
                "\n"
                "L  work lamps     G  Argus flood     B  lamps beside the lens (backscatter)\n"
                "V  scattering     N  marine snow     H  shadows      T  AgX / ACES\n"
                "1-9  presets    0  cycle bow    - / =  exposure    F5/6/7/9  debug\n"
                "F8  free camera / suit    M  scan layers    O  HUD     P  pause tour/time\n"
                "F1 or Tab  systems panel     F12  screenshot     F11  fullscreen\n"
                "Esc  release the mouse (again: quit)          F2  show / hide this card");
        }
        ImGui::End();
    }

    if (!captured && !m_panelVisible) {
        ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + 0.5f * viewport->Size.x, viewport->Pos.y + 0.62f * viewport->Size.y),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.72f);
        if (ImGui::Begin("##released", nullptr, cardFlags)) {
            ImGui::TextUnformatted("MOUSE RELEASED   -   click in the view to fly   -   Esc to quit");
        }
        ImGui::End();
    }

    if (m_toastTimer > 0.0f && !m_hideHud) {
        m_toastTimer -= dt;
        ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + 0.5f * viewport->Size.x, viewport->Pos.y + 0.80f * viewport->Size.y),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.55f * std::min(1.0f, m_toastTimer / 0.35f));
        if (ImGui::Begin("##toast", nullptr, cardFlags)) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::min(1.0f, m_toastTimer / 0.35f));
            ImGui::TextUnformatted(m_toast.c_str());
            ImGui::PopStyleVar();
        }
        ImGui::End();
    }

    if (m_panelVisible) drawPanel();
}

void App::runInteractive() {
    Input& input = Input::instance();
    // Hold the entry pose while the driver specializes its first draws.
    // Do this once before starting the tour clock, never on user input or
    // when looping. Don't advance the mission, update inputs or swap buffers.
    if (m_freecam && (m_surveyShot == kRelicShot || m_surveyShot == kKeelShot)) {
        const double begin = m_window->time();
        for (int i = 0; i < 4; ++i)
            renderFrame(m_time, 1.0f / 60.0f, i == 0, false, false);
        m_cameraCut = false;
        glFinish();
        logger::info("ROV: settled opening pose in %.1f ms before movement",
                     1000.0 * (m_window->time() - begin));
    }
    double last = m_window->time();
    double fpsTimer = last;
    int frameCounter = 0;
    m_hint = "F2 CONTROLS";

    // Start flying straight away; the panel (F1) is the only thing that needs a cursor.
    bool hidden=false;
    envFlag("TITANIC_HIDDEN",hidden);
    float smokeFrames=0;
    int framesDone=0;
    if(hidden) envNumber("TITANIC_SMOKE_FRAMES",smokeFrames);
    FramePacer pacer(m_options.limitFps);
    if (m_options.limitFps) logger::info("interactive frame limit: %d FPS", m_options.limitFps);
    bool trackIntervals = false;
    std::vector<double> intervals; // recorded only for opt-in hidden smoke tests
    if (smokeFrames > 0 && envFlag("TITANIC_SMOKE_TIMING", trackIntervals) && trackIntervals)
        intervals.reserve(static_cast<size_t>(std::min(100000.f, smokeFrames)));
    setCaptured(!m_panelVisible && !hidden);

    // Dev: TITANIC_INPUTLOG=1 prints once a second what the input layer received and
    // what the vehicle did with it (the interactive smoke test reads this).
    bool inputLog = false;
    envFlag("TITANIC_INPUTLOG", inputLog);
    double inputLogTimer = last;
    float loggedMouse = 0.0f;
    int loggedKeys = 0;

    while (!m_window->shouldClose()) {
        if (m_options.limitFps) pacer.wait(m_window->time());
        // Clear the edge-triggered flags BEFORE polling: the callbacks fill them and
        // handleHotkeys() consumes them this same frame.
        input.newFrame();
        m_window->pollEvents();
        const double now = m_window->time();
        if (trackIntervals && framesDone > 0) intervals.push_back((now - last) * 1000.0);
        const float dt = (float)std::min(std::max(now - last, 1.0e-4), 0.1);
        last = now;

        if (m_window->iconified()) {
            Sleep(50);
            continue;
        }
        if (input.focusLost()) setCaptured(false);

        const bool ui = m_imgui && m_imgui->ready();
        if (ui) {
            m_imgui->setMouseEnabled(!input.cursorCaptured());
            m_imgui->beginFrame();
        }
        const bool typing = ui && m_imgui->wantsKeyboard();
        const bool mouseOnUi = ui && !input.cursorCaptured() && m_imgui->wantsMouse();
        if (!input.cursorCaptured() && !mouseOnUi && input.mousePressed(GLFW_MOUSE_BUTTON_LEFT)) {
            setCaptured(true);
            m_panelVisible = false;
        }

        if (inputLog) {
            loggedMouse += std::abs(input.mouseDeltaX()) + std::abs(input.mouseDeltaY());
            for (int key : {GLFW_KEY_W, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_SPACE, GLFW_KEY_Q, GLFW_KEY_E}) {
                if (input.pressed(key)) ++loggedKeys;
            }
            if (now - inputLogTimer >= 1.0) {
                const Camera cam = activeCamera();
                const RovState& st = m_rov.state();
                logger::info("input: captured=%d typing=%d keyPresses=%d held(W%d A%d S%d D%d) mouse=%.0f px | pos=(%.2f %.2f %.2f) "
                             "yaw=%.1f pitch=%.1f speed=%.2f m/s fps=%.0f",
                             input.cursorCaptured() ? 1 : 0, typing ? 1 : 0, loggedKeys, input.down(GLFW_KEY_W) ? 1 : 0,
                             input.down(GLFW_KEY_A) ? 1 : 0, input.down(GLFW_KEY_S) ? 1 : 0, input.down(GLFW_KEY_D) ? 1 : 0,
                             loggedMouse, cam.position.x, cam.position.y, cam.position.z, cam.yaw * kRadToDeg,
                             cam.pitch * kRadToDeg, m_rov.speed(), m_fps);
                inputLogTimer = now;
                loggedMouse = 0.0f;
                loggedKeys = 0;
            }
        }

        const bool usingLock=m_gameplay.trail().entering();
        handleHotkeys(!typing);
        if (m_surveyShot && (input.down(GLFW_KEY_W) || input.down(GLFW_KEY_S) ||
            input.down(GLFW_KEY_A) || input.down(GLFW_KEY_D) ||
            input.down(GLFW_KEY_Q) || input.down(GLFW_KEY_E) || input.down(GLFW_KEY_C) ||
            input.down(GLFW_KEY_LEFT_CONTROL) || input.down(GLFW_KEY_SPACE))) m_surveyShot=0;
        if (m_freecam && m_surveyShot) {
            readPilot(false);  // discard accumulated mouse deltas
            const bool cabin=isCabinShot(m_surveyShot);
            const bool remote=m_surveyShot==kStandOffShot;
            const float duration=tourSeconds(m_surveyShot);
            if(m_surveyElapsed>=duration) {
                m_surveyElapsed-=duration;
                m_surveyShot=nextTourShot(m_surveyShot);
                if (!remote) m_cameraCut=true; // the 45 m track is a seamless loop
            }
            if(cabin) m_viewIndex=m_surveyShot;
            const float t=m_surveyElapsed/duration;
            const auto pose=tourPose(m_surveyShot,t);
            m_rov.setPose(pose.position,pose.yawDeg,pose.pitchDeg,remote);
            if(!m_timeFrozen && !m_panelVisible) m_surveyElapsed+=dt;
        } else if (m_freecam) {
            m_rov.update(dt, readPilot(!typing));
        } else {
            const bool paused=usingLock || m_panelVisible || m_logVisible || typing;
            const AdsInput adsInput = readAds(!paused);
            if (!paused) stepDive(dt,adsInput);
        }
        if (!m_timeFrozen) m_time += dt;

        // Lamp outriggers swing in / out at a finite rate.
        const float delta = m_lightSepTarget - m_params.lightSeparation;
        const float rate = 0.9f * dt;
        if (std::abs(delta) <= rate) m_params.lightSeparation = m_lightSepTarget;
        else m_params.lightSeparation += delta > 0.0f ? rate : -rate;

        const int fbw = m_window->framebufferWidth();
        const int fbh = m_window->framebufferHeight();
        if (fbw <= 0 || fbh <= 0) {
            if (ui) ImGui::EndFrame();
            Sleep(20);
            continue;
        }
        const int renderWidth = std::max(64, (int)std::lround((float)fbw * m_renderScale));
        const int renderHeight = std::max(64, (int)std::lround((float)fbh * m_renderScale));
        if (renderWidth != m_renderer.width() || renderHeight != m_renderer.height()) {
            m_renderer.resize(renderWidth, renderHeight);
            m_cameraCut = true;
        }

        updateArgus(dt, m_cameraCut);
        renderFrame(m_time, dt, m_cameraCut, false, true);
        m_cameraCut = false;

        m_renderer.blitToScreen(fbw, fbh);
        if (ui) {
            // The UI is drawn at native resolution on top of the presented image, so it
            // stays crisp at any render scale and never ends up in screenshots.
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, fbw, fbh);
            drawUi(dt);
            m_imgui->endFrame();
        }
        m_window->swapBuffers();
        if(smokeFrames>0 && ++framesDone>=smokeFrames) {
            if (trackIntervals) {
                for (size_t i = 0; i < intervals.size(); ++i)
                    logger::info("smoke-interval: %zu,%.5f", i + 1, intervals[i]);
            }
            bool screenshot=false;
            if(envFlag("TITANIC_SMOKE_SCREENSHOT",screenshot) && screenshot) saveScreenshot();
            checkGLError("smoke",framesDone,"interactive");
            const auto cam=activeCamera();
            logger::info("interactive smoke OK: %d frames, freecam=%d hud=%d survey shot=%d position=(%.3f,%.3f,%.3f)",
                         framesDone,int(m_freecam),int(!m_hideHud),m_surveyShot,
                         cam.position.x,cam.position.y,cam.position.z);
            break;
        }

        ++frameCounter;
        if (now - fpsTimer >= 0.5) {
            m_fps = (float)(frameCounter / (now - fpsTimer));
            frameCounter = 0;
            fpsTimer = now;
            char title[256];
            std::snprintf(title, sizeof(title), "ABYSS SALVAGE - DSV ARGONAUT  |  %dx%d  |  %.0f FPS  |  F2 controls",
                          m_renderer.width(), m_renderer.height(), m_fps);
            m_window->setTitle(title);
        }
    }
}

// ---------------------------------------------------------------------------
// offline modes
// ---------------------------------------------------------------------------

bool App::saveDiveFrame(const char* file) {
    std::vector<uint8_t> pixels;
    m_renderer.captureRGBA8(pixels);
    return writePngFile(paths::join(m_options.outputPath,file),m_renderer.width(),m_renderer.height(),pixels);
}

int App::runCapture() {
    // Dev: TITANIC_CAM="x,y,z,yawDeg,pitchDeg" overrides the preset.
    if (const char* camEnv = std::getenv("TITANIC_CAM")) {
        float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f;
        if (std::sscanf(camEnv, "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) == 5) {
            setActivePose(glm::vec3(x, y, z), yaw, pitch);
            updateArgus(0.0f, true);
            logger::info("TITANIC_CAM override: pos=(%.1f %.1f %.1f) yaw=%.1f pitch=%.1f", x, y, z, yaw, pitch);
        }
    }
    if (const char* route=std::getenv("WL_VERIFY_ROUTE"); route && *route) return verifyDive(route);
    // Headless interaction probe. Positions the camera near each object
    // and checks the hook distance. Does not test traversal between rooms.
    bool autoplay = false;
    if (envFlag("TITANIC_AUTOPLAY", autoplay) && autoplay) {
        auto revealedByName = [](const std::string& name) {
            const silt_blow::Artifact* list = silt_blow::artifacts();
            for (int i = 0; i < silt_blow::artifactCount(); ++i) {
                if (name == list[i].name) return list[i].revealed;
            }
            return true;
        };
        Camera cam;
        int reached = 0;
        int sprayed = 0;
        for (int i = 0; i < m_gameplay.total() && i < 4; ++i) {
            const Gameplay::Item& item = m_gameplay.item(i);
            const glm::vec3 inspection[]={{.55f,18.52f,87.55f},{.75f,10.12f,121.f},
                                          {1.40f,22.82f,132.99f},{-3.f,24.02f,136.62f}};
            // 1) Blast the silt away (W4 rule: buried items are not reachable before this).
            {
                Camera sprayCam;
                sprayCam.position = inspection[i];
                glm::vec3 aim = glm::normalize(item.position - sprayCam.position);
                sprayCam.yaw = std::atan2(aim.x, -aim.z);
                sprayCam.pitch = std::asin(glm::clamp(aim.y, -1.0f, 1.0f));
                silt_blow::Inputs jet;
                jet.cameraPos = sprayCam.position;
                jet.cameraForward = aim;
                jet.cameraUp = glm::vec3(0.0f, 1.0f, 0.0f);
                jet.jetOn = true;
                for (int k = 0; k < 130; ++k) silt_blow::update(1.0f / 60.0f, jet);
                glm::vec3 revealPos(0.0f);
                const char* revealName = nullptr;
                while (silt_blow::consumeRevealEvent(revealPos, revealName)) {}
                if (revealedByName(item.name)) ++sprayed;
                logger::info("autoplay: jet on '%s' -> revealed=%d", item.name.c_str(),
                             revealedByName(item.name) ? 1 : 0);
            }
            // 2) Claw it.
            cam.position = inspection[i];
            glm::vec3 fwd = glm::normalize(item.position - cam.position);
            cam.yaw = std::atan2(fwd.x, -fwd.z);
            cam.pitch = std::asin(glm::clamp(fwd.y, -1.0f, 1.0f));
            m_gameplay.update(1.0f / 60.0f, cam, true, false, false);
            const bool ok = m_gameplay.collectedAt(i);
            reached += ok ? 1 : 0;
            logger::info("autoplay: %-18s collected=%d", item.name.c_str(), ok ? 1 : 0);
        }
        cam.position = m_argusPosition + glm::vec3(0.0f, 0.0f, 2.0f);
        m_gameplay.update(1.0f / 60.0f, cam, false, false,glm::length(cam.position-m_argusPosition)<6.f);
        logger::info("autoplay: %d/4 artifacts, %d revealed by jet, basket hooked=%d, objective='%s'", reached,
                     sprayed, m_gameplay.complete() ? 1 : 0, m_gameplay.objective());
    }

    // Let the ADS settle before a still: in interactive play the controller runs every
    // frame, so a capture of view 12/13 must pre-roll it with zero input to land on the
    // seabed / settle the gait and life-support values.
    if (!m_freecam) {
        for (int i = 0; i < 180; ++i) {
            stepDive(1.0f / 60.0f, AdsInput{});
            updateArgus(1.0f / 60.0f, i == 0);
        }
        m_cameraCut = true;
    }

    // Dev: fire the water jet for a moment so a still can show the silt cloud + crater.
    bool jetTest = false;
    if (envFlag("TITANIC_JETTEST", jetTest) && jetTest && !m_freecam) {
        const Camera cam = activeCamera();
        const glm::vec3 dir = glm::normalize(cam.forward() + glm::vec3(0.0f, -0.55f, 0.0f));
        for (int i = 0; i < 90; ++i) silt_blow::jetImpact(cam.position, dir);
        logger::info("silt_blow: dev jet test fired (90 impacts)");
    }

    float samplesEnv = (float)kStillSamples;
    envNumber("TITANIC_SAMPLES", samplesEnv);
    const int samples = std::max(1, (int)samplesEnv);

    // A still is the average of `samples` jittered frames: every stochastic effect
    // (soft shadows, volumetric dither, sub-pixel coverage) converges.
    for (int i = 0; i < samples; ++i) {
        renderFrame(kStillTime, 1.0f / 60.0f, i == 0, true, i == samples - 1);
    }
    std::vector<uint8_t> pixels;
    m_renderer.captureRGBA8(pixels);

    const std::string parent = parentDirOf(m_options.outputPath);
    if (!parent.empty()) paths::ensureDir(parent);
    if (!writePngFile(m_options.outputPath, m_renderer.width(), m_renderer.height(), pixels)) {
        logger::error("capture failed: %s", m_options.outputPath.c_str());
        return 1;
    }
    logger::info("capture OK: %s  %dx%d  view=%d (%s)  %d samples  camera gain x%.1f  range %.2f m",
                 m_options.outputPath.c_str(), m_renderer.width(), m_renderer.height(), m_options.view,
                 fixedView(m_options.view).name, samples, m_renderer.currentExposure(),
                 m_renderer.centerRangeMeters());
    checkGLError("capture", 0, "end");
    return 0;
}

int App::runRecord() {
    if (!paths::ensureDir(m_options.outputPath)) {
        logger::error("cannot create record directory: %s", m_options.outputPath.c_str());
        return 1;
    }
    VideoRecorder video;
    if(m_options.videoOnly && !video.open(m_options.outputPath,m_renderer.width(),m_renderer.height(),m_options.fps))
        return 1;
    const int totalFrames = m_options.seconds * m_options.fps;
    const float dt = 1.0f / (float)m_options.fps;
    std::vector<uint8_t> pixels;
    logger::info("record: %d frames -> %s (%dx%d @ %d fps)", totalFrames, m_options.outputPath.c_str(),
                 m_renderer.width(), m_renderer.height(), m_options.fps);

    // Pre-roll on the first pose so the temporal history, Argus and the exposure
    // meter are settled before frame 0.
    setPathPose(0, totalFrames);
    updateArgus(0.0f, true);
    for (int i = 0; i < 24; ++i) renderFrame(0.0f, dt, i == 0, false, false);

    for (int i = 0; i < totalFrames; ++i) {
        setPathPose(i, totalFrames);
        updateArgus(dt, false);
        renderFrame((float)i * dt, dt, false, false, true);
        m_renderer.captureRGBA8(pixels);
        if(m_options.videoOnly) {
            if(!video.append(pixels))return 1;
        } else {
            char name[32];
            std::snprintf(name, sizeof(name), "frame_%05d.png", i);
            const auto file=paths::join(m_options.outputPath,name);
            if (!writePngFile(file, m_renderer.width(), m_renderer.height(), pixels)) {
                logger::error("record failed at frame %d (%s)", i, file.c_str());
                return 1;
            }
        }
        if (i % 60 == 0) logger::info("record: %d / %d", i, totalFrames);
    }

    if(m_options.videoOnly)return video.finish()?0:1;
    const std::string mp4 = paths::join(m_options.outputPath, "titanic_teaser.mp4");
    // Use the output folder as the child's working directory. The FFmpeg
    // sequence parser never sees '%' in a folder name. The explicit frame
    // count keeps a shorter second take from including stale frames.
    const auto dir=std::filesystem::u8path(m_options.outputPath);
    std::wstring args=L"ffmpeg.exe -y -hide_banner -loglevel error -framerate " +
        std::to_wstring(m_options.fps) + L" -i frame_%05d.png -frames:v " +
        std::to_wstring(totalFrames) +
        L" -c:v libx264 -preset medium -crf 17 -pix_fmt yuv420p titanic_teaser.mp4";
    logger::info("ffmpeg: %d frames at %d fps -> %s", totalFrames, m_options.fps, mp4.c_str());
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    DWORD rc=1;
    if (CreateProcessW(nullptr,args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                       nullptr,dir.c_str(),&startup,&child)) {
        if (WaitForSingleObject(child.hProcess,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(child.hProcess,&rc);
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    } else rc=GetLastError();
    if (rc == 0) logger::info("record OK: %s", mp4.c_str());
    else logger::warn("ffmpeg encode failed (exit %lu), PNG sequence left in %s", rc, m_options.outputPath.c_str());
    return 0;
}

void App::setPathPose(int frame, int totalFrames) {
    // Exclude the duplicate endpoint when exporting a seamless oscillation.
    if (m_pathShot==kStandOffShot) {
        const ViewPose p=standOffPose(float(frame)/float(std::max(1,totalFrames)));
        m_rov.setPose(p.position,p.yawDeg,p.pitchDeg,true);
        m_params.lightSeparation=p.lightSeparation;
        return;
    }
    const float u = totalFrames > 1 ? (float)frame / (float)(totalFrames - 1) : 0.0f;
    // The benchmark and recorder must see the same pose and light rig.
    const ViewPose p = m_pathShot ? tourPose(m_pathShot,u) : recordPathPose(u);
    if (m_freecam) m_rov.setPose(p.position, p.yawDeg, p.pitchDeg);
    else setActivePose(p.position, p.yawDeg, p.pitchDeg);
    m_params.lightSeparation = m_freecam && m_pathShot == 0 ? kLampsOut : p.lightSeparation;
}

int App::runBenchmark() {
    m_window->setVsync(false);
    const float dt = 1.0f / 60.0f;

    if (m_options.benchmarkPath) {
        setPathPose(0, m_options.frames);
        updateArgus(0.0f, true);
    }
    for (int i = 0; i < m_options.warmup; ++i) renderFrame(10.0f + dt * (float)i, dt, i == 0, false, false);
    glFinish();

    std::vector<double> samples;
    samples.reserve((size_t)m_options.frames);
    std::vector<PassTimers::Sample> gpu;
    if (m_options.gpuTimings) {
        if (!m_renderer.passTimers().begin()) {
            logger::error("GPU timestamp queries are not available");
            return 1;
        }
        gpu.reserve((size_t)m_options.frames);
    }
    const double tStart = wallSeconds();
    for (int i = 0; i < m_options.frames; ++i) {
        const double t0 = wallSeconds();
        if (m_options.benchmarkPath) {
            setPathPose(i, m_options.frames);
            updateArgus(dt, false);
        }
        renderFrame(10.0f + dt * (float)(m_options.warmup + i), dt, i == 0 && !m_options.warmup, false, false);
        glFinish();
        samples.push_back((wallSeconds() - t0) * 1000.0);
        if (m_options.gpuTimings) gpu.push_back(m_renderer.passTimers().read());
    }
    const double total = wallSeconds() - tStart;
    m_renderer.passTimers().end();
    const double averageFps = m_options.frames / total;

    std::vector<double> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0.0;
    for (double v : samples) sum += v;
    const double avgMs = sum / (double)samples.size();
    const double p50 = percentile(sorted, 50.0);
    const double p95 = percentile(sorted, 95.0);
    const double p99 = percentile(sorted, 99.0);
    const double maxMs = sorted.empty() ? 0.0 : sorted.back();

    const std::string parent = parentDirOf(m_options.outputPath);
    if (!parent.empty()) paths::ensureDir(parent);
    std::ofstream csv(std::filesystem::u8path(m_options.outputPath), std::ios::out | std::ios::trunc);
    if (!csv) {
        logger::error("cannot write benchmark csv: %s", m_options.outputPath.c_str());
        return 1;
    }
    csv << "# titanic benchmark; wall clock, vsync off, glFinish per frame\n";
    csv << "# resolution=" << m_renderer.width() << "x" << m_renderer.height() << " frames=" << m_options.frames
        << " warmup=" << m_options.warmup << " view=" << (m_options.benchmarkPath ? "path" : std::to_string(m_options.view)) << "\n";
    csv << "# scene=" << m_scene.triangleCount() << " triangles\n";
    csv << "# sampling=" << (m_options.balanced ? "balanced" : "full")
        << " preset=" << m_options.view << " tour=" << m_pathShot << "\n";
    csv << "frame,ms";
    if (!gpu.empty()) csv << PassTimers::columns;
    csv << "\n";
    for (size_t i = 0; i < samples.size(); ++i) {
        csv << i << "," << samples[i];
        if (!gpu.empty()) for (double ms : gpu[i]) csv << ',' << ms;
        csv << '\n';
    }
    csv << "# mean_ms=" << avgMs << "\n";
    csv << "# p50_ms=" << p50 << "\n";
    csv << "# p95_ms=" << p95 << "\n";
    csv << "# p99_ms=" << p99 << "\n";
    csv << "# max_ms=" << maxMs << "\n";
    csv << "# total_seconds=" << total << "\n";
    csv << "# average_fps=" << averageFps << "\n";
    csv.close();

    logger::info("benchmark: %dx%d frames=%d warmup=%d view=%s", m_renderer.width(), m_renderer.height(),
                 m_options.frames, m_options.warmup, m_options.benchmarkPath ? "path" : fixedView(m_options.view).name);
    logger::info("  average FPS = %.2f (frames / wall-clock seconds)", averageFps);
    logger::info("  mean %.3f ms | p50 %.3f | p95 %.3f | p99 %.3f | max %.3f", avgMs, p50, p95, p99, maxMs);
    logger::info("  csv: %s", m_options.outputPath.c_str());
    checkGLError("benchmark", 0, "end");
    return 0;
}
