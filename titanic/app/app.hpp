#pragma once
#include "app/cli.hpp"
#include "app/rov.hpp"
#include "app/osd.hpp"
#include "app/views.hpp"
#include "engine/renderer.hpp"
#include "engine/window.hpp"
#include "engine/imgui_layer.hpp"
#include "engine/timer.hpp"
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

    void applyEnvOverrides();
    void drawFrame(const Camera& camera, float time, float dt, bool withOverlay);
    void fillOsd(OsdData& data, const Camera& camera, float nearDistanceMeters, float timeSeconds) const;
    void applyView(int index);
    void handleHotkeys();
    void drawUi();

    Options m_options;
    std::unique_ptr<Window> m_window;
    std::unique_ptr<ImGuiLayer> m_imgui;
    Renderer m_renderer;
    Scene m_scene;
    Rov m_rov;
    Osd m_osd;
    RenderParams m_params;
    Timer::Accumulator m_accum;

    bool m_imguiVisible = false;
    bool m_paused = false;
    float m_time = 0.0f;
    float m_lightSepTarget = 0.45f;
    float m_fps = 0.0f;
    int m_viewIndex = 1;
    float m_seaLevelY = 3804.6f;
};
