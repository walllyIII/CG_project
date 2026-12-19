#pragma once
#include "app/ads.hpp"
#include "app/cli.hpp"
#include "app/gameplay.hpp"
#include "app/rov.hpp"
#include "app/osd.hpp"
#include "app/views.hpp"
#include "engine/renderer.hpp"
#include "engine/window.hpp"
#include "engine/imgui_layer.hpp"
#include "scene/scene.hpp"

#include <memory>
#include <string>

class App {
public:
    int run(const Options& options);

private:
    bool init();
    void shutdown();
    void runInteractive();
    int runCapture();
    int runRecord();
    int runBenchmark();
    void setPathPose(int frame, int totalFrames);

    void applyEnvOverrides();
    void applyView(int index);
    void updateArgus(float dt, bool snap);
    bool holdStation() const;
    float probeRange(float maxRange) const;
    void renderFrame(float time, float dt, bool cameraCut, bool still, bool overlay);
    void fillOsd(OsdData& data, float time) const;

    // interactive
    PilotInput readPilot(bool keyboard);
    AdsInput readAds(bool keyboard);
    Camera activeCamera() const;
    void setActivePose(const glm::vec3& position, float yawDegrees, float pitchDegrees);
    void syncControllers(bool toFreecam);
    void handleHotkeys(bool keyboard);
    void visitObservation();
    void initSalvage();
    void stepDive(float dt, const AdsInput& input);
    void appendRecovery(const glm::mat4& gear,FrameInput& frame);
    int verifyDive(const std::string& route);
    int verifyDemo();
    int verifySupport(bool emergency,int hz);
    bool saveDiveFrame(const char* file);
    void setCaptured(bool captured);
    void toast(const char* fmt, ...);
    void drawUi(float dt);
    void drawPanel();
    void saveScreenshot();

    Options m_options;
    std::unique_ptr<Window> m_window;
    std::unique_ptr<ImGuiLayer> m_imgui;
    Renderer m_renderer;
    Scene m_scene;
    Rov m_rov;
    Ads m_ads;
    Gameplay m_gameplay;
    bool m_trackCase=false;
    bool m_logVisible=false;
    bool m_showTape=false;
    manifest::LockPose m_lockPose;
    struct Lift {
        int item=-1;
        manifest::Target clue=manifest::Target::None;
        static constexpr float end=2.16f;
        float age=end;
        glm::vec3 eye{},forward{};
    } m_lift;
    float m_guideSeconds=0.f;
    float m_onStation=0.f;
    float m_replenished=0.f;
    bool m_refit=false;
    bool m_freecam = false;          // F8: ROV free flight (does not affect gameplay state)
    bool m_gearVisible = true;       // first-person rig; off by default in capture/record
    Osd m_osd;
    RenderParams m_params;

    // Argus, the tow sled that hovers above and behind Hercules with the big lights.
    glm::vec3 m_argusPosition{0.0f, 20.0f, 0.0f};
    glm::vec3 m_argusTarget{0.0f};
    float m_subjectRange = 8.0f;     // smoothed range to whatever Hercules is looking at (m)

    bool m_panelVisible = false;
    bool m_hideHud = false;
    bool m_otherHudHidden = false; // each camera remembers its own overlay preference
    bool m_helpVisible = true;
    float m_helpTimer = 16.0f;       // the start-up help card hides itself
    bool m_timeFrozen = false;
    bool m_cameraCut = true;
    float m_time = 0.0f;
    float m_lightSepTarget = 0.16f;
    float m_fps = 0.0f;
    int m_viewIndex = 1;
    int m_pathShot = 0;   // 0 selects the original recording path
    int m_surveyShot = 0;
    float m_surveyElapsed = 0.f;
    size_t m_nextRoom = 0, m_nextPortal = 0;
    float m_renderScale = 1.0f;
    float m_pendingScale = 1.0f;
    float m_panelExposure = 1.0f;
    double m_nextExposureRead = 0.0;
    float m_mouseSensitivity = 0.0019f;   // radians per pixel of mouse travel
    bool m_invertY = false;
    std::string m_toast;
    float m_toastTimer = 0.0f;
    std::string m_hint;
};
