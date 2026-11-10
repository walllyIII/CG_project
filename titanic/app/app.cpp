#include "app/app.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"
#include "engine/noise.hpp"
#include "engine/texture.hpp"

#include "stb_image_write.h"
#include "imgui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::string parentDirOf(const std::string& path) {
    size_t cut = path.find_last_of("\\/");
    return cut == std::string::npos ? std::string() : path.substr(0, cut);
}

bool writePngFile(const std::string& path, int width, int height, const std::vector<uint8_t>& rgba) {
    int wideLen = MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, nullptr, 0);
    std::wstring widePath(wideLen > 0 ? wideLen - 1 : 0, L'\0');
    MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, widePath.data(), wideLen);
    FILE* file = _wfopen(widePath.c_str(), L"wb");
    if (!file) {
        logger::error("cannot open PNG for writing: %s", path.c_str());
        return false;
    }
    auto writeFunc = [](void* context, void* data, int size) {
        std::fwrite(data, 1, (size_t)size, (FILE*)context);
    };
    int ok = stbi_write_png_to_func(writeFunc, file, width, height, 4, rgba.data(), width * 4);
    std::fclose(file);
    return ok != 0;
}

std::string joinPath(const std::string& a, const std::string& b) {
    return paths::join(a, b);
}

// Simulated mission clock: the OSD date (2026-11-12, proposal day) is fixed and the
// time-of-day advances with simulation time, so a 25 s clip shows a 25 s clock. The
// spec's sample OSD line (2026-11-12 04:17:33 UTC) is the epoch.
constexpr double kMissionEpochSeconds = 4.0 * 3600.0 + 17.0 * 60.0 + 33.0;

double percentile(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return 0.0;
    size_t index = (size_t)std::min((double)sorted.size() - 1.0, std::max(0.0, p * 0.01 * (double)sorted.size()));
    return sorted[index];
}

}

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
    WindowConfig cfg;
    cfg.width = m_options.width;
    cfg.height = m_options.height;
    // TITANIC_HIDDEN=1 runs the interactive loop with a hidden window (dev smoke test).
    const char* hiddenEnv = std::getenv("TITANIC_HIDDEN");
    bool forceHidden = hiddenEnv != nullptr && std::string(hiddenEnv) == "1";
    cfg.visible = (m_options.mode == Options::Mode::Interactive) && !forceHidden;
    cfg.vsync = (m_options.mode == Options::Mode::Interactive) ? (m_options.vsync != 0) : false;

    m_window = std::make_unique<Window>();
    std::string error;
    if (!m_window->init(cfg, error)) {
        logger::error("window/GL init failed: %s", error.c_str());
        return false;
    }
    Input::instance().attach(m_window->handle());

    int renderWidth = m_options.width;
    int renderHeight = m_options.height;
    if (m_options.mode == Options::Mode::Interactive) {
        renderWidth = m_window->framebufferWidth();
        renderHeight = m_window->framebufferHeight();
    }
    if (renderWidth <= 0 || renderHeight <= 0) { renderWidth = 64; renderHeight = 64; }

    if (!m_renderer.init(renderWidth, renderHeight)) {
        logger::error("renderer init failed");
        return false;
    }
    m_scene.build();
    m_osd.init();
    m_accum.step = 1.0 / 120.0;

    ViewPose start = fixedView(1);
    m_rov.init(start.position, start.yawDeg * kDegToRad, start.pitchDeg * kDegToRad);
    m_lightSepTarget = start.lightSeparation;
    m_params.lightSeparation = start.lightSeparation;
    m_params.exposureEV = start.exposureEV;
    m_params.laserOn = true;

    if (m_options.mode == Options::Mode::Interactive) {
        m_imgui = std::make_unique<ImGuiLayer>();
        if (!m_imgui->init(m_window->handle())) {
            logger::warn("ImGui unavailable; continuing without debug panel");
            m_imgui.reset();
        }
        // TITANIC_UI=1 starts with the debug panel open (dev smoke test).
        const char* uiEnv = std::getenv("TITANIC_UI");
        m_imguiVisible = uiEnv != nullptr && std::string(uiEnv) == "1";
        Input::instance().setCursorCaptured(!m_imguiVisible);
    }
    applyEnvOverrides();
    logger::info("app initialised: mode=%d view=%d render=%dx%d",
              (int)m_options.mode, m_options.view, renderWidth, renderHeight);
    return true;
}

void App::shutdown() {
    if (m_imgui) {
        m_imgui->shutdown();
        m_imgui.reset();
    }
    m_osd.shutdown();
    m_scene.destroy();
    m_renderer.shutdown();
    Input::instance().detach();
    if (m_window) m_window->shutdown();
    m_window.reset();
}

// Dev-only diagnostics: TITANIC_FOG=0, TITANIC_SNOW=0, TITANIC_SHADOWS=0, TITANIC_LIGHTS=0,
// TITANIC_EV=<float>, TITANIC_LIGHTI=<float>, TITANIC_TURB=<float>. Applied after every
// view-pose assignment so captures can be inspected with individual passes disabled.
void App::applyEnvOverrides() {
    auto flag = [](const char* name, bool& target) {
        const char* value = std::getenv(name);
        if (value) target = std::string(value) != "0";
    };
    auto number = [](const char* name, float& target) {
        const char* value = std::getenv(name);
        if (value) target = std::strtof(value, nullptr);
    };
    flag("TITANIC_FOG", m_params.fogOn);
    flag("TITANIC_SNOW", m_params.snowOn);
    flag("TITANIC_SHADOWS", m_params.shadowsOn);
    flag("TITANIC_LIGHTS", m_params.lightsOn);
    flag("TITANIC_BLOOM", m_params.bloomOn);
    number("TITANIC_EV", m_params.exposureEV);
    number("TITANIC_LIGHTI", m_params.lightIntensity);
    number("TITANIC_TURB", m_params.turbidity);
    number("TITANIC_SEP", m_params.lightSeparation);
}

void App::drawFrame(const Camera& camera, float time, float dt, bool withOverlay) {
    FrameInput frame;
    frame.camera = camera;
    frame.rovPosition = camera.position;
    frame.rovForward = camera.forward();
    frame.rovRight = camera.right();
    frame.time = time;
    frame.dt = dt;
    frame.width = m_renderer.width();
    frame.height = m_renderer.height();
    m_renderer.render(frame, m_scene, m_params);

    if (withOverlay) {
        float nearDistance = m_params.laserOn ? m_renderer.readCenterDepthMeters() : 0.0f;
        m_renderer.beginOverlay();
        OsdData data;
        fillOsd(data, camera, nearDistance, time);
        m_osd.render(data);
        if (m_imguiVisible && m_imgui) {
            drawUi();
            m_imgui->endFrame();
        }
        m_renderer.endOverlay();
    }
}

void App::fillOsd(OsdData& data, const Camera& camera, float nearDistanceMeters, float timeSeconds) const {
    data.depthMeters = m_seaLevelY - camera.position.y;
    data.altitudeMeters = std::max(0.0f, camera.position.y - noise::seabedHeight(camera.position.x, camera.position.z));
    data.headingDeg = std::fmod(camera.yaw * kRadToDeg + 360.0f, 360.0f);
    data.pitchDeg = camera.pitch * kRadToDeg;
    data.rollDeg = camera.roll * kRadToDeg;
    data.lightsOn = m_params.lightsOn ? 2 : 0;
    data.lightPercent = 85.0f;
    data.secondsOfDayUtc = kMissionEpochSeconds + (double)timeSeconds;
    data.depthHold = m_rov.state().depthHold;
    data.headingHold = m_rov.state().headingHold;
    data.speedMetersPerSecond = m_rov.speed();
    data.laserOn = m_params.laserOn;
    data.laserDistanceMeters = nearDistanceMeters > 0.1f ? nearDistanceMeters : 4.0f;
    data.cameraPosition = camera.position;
    data.cameraForward = camera.forward();
    data.cameraRight = camera.right();
    data.screenWidth = m_renderer.width();
    data.screenHeight = m_renderer.height();
    data.timeSeconds = timeSeconds;
    data.thrustPercent = (int)std::min(100.0f, m_rov.speed() / 2.5f * 100.0f);
}

void App::applyView(int index) {
    if (index < 0 || index > 3) return;
    ViewPose pose = fixedView(index);
    m_rov.setPose(pose.position, pose.yawDeg, pose.pitchDeg);
    m_params.lightSeparation = pose.lightSeparation;
    m_lightSepTarget = pose.lightSeparation;
    m_params.exposureEV = pose.exposureEV;
    m_viewIndex = index;
    applyEnvOverrides();
    logger::info("view %d (%s): pos=(%.1f %.1f %.1f) yaw=%.1f pitch=%.1f lightSep=%.2f ev=%.2f",
              index, pose.name, pose.position.x, pose.position.y, pose.position.z,
              pose.yawDeg, pose.pitchDeg, pose.lightSeparation, pose.exposureEV);
}

void App::handleHotkeys() {
    Input& input = Input::instance();
    if (input.pressed(GLFW_KEY_F1)) {
        m_imguiVisible = !m_imguiVisible;
        Input::instance().setCursorCaptured(!m_imguiVisible);
        logger::info("ImGui debug panel %s", m_imguiVisible ? "shown" : "hidden");
    }
    if (input.pressed(GLFW_KEY_ESCAPE)) {
        if (m_imguiVisible) {
            m_imguiVisible = false;
            Input::instance().setCursorCaptured(true);
        } else {
            glfwSetWindowShouldClose(m_window->handle(), GLFW_TRUE);
        }
    }
    if (input.pressed(GLFW_KEY_R)) m_renderer.reloadShaders();
    if (input.pressed(GLFW_KEY_L)) {
        m_params.lightsOn = !m_params.lightsOn;
        logger::info("lights %s", m_params.lightsOn ? "ON" : "OFF");
    }
    if (input.pressed(GLFW_KEY_B)) {
        m_lightSepTarget = (m_lightSepTarget > 0.8f) ? 0.45f : 1.20f;
        logger::info("light separation -> %.2f m", m_lightSepTarget);
    }
    if (input.pressed(GLFW_KEY_V)) { m_params.fogOn = !m_params.fogOn; logger::info("volumetric fog %s", m_params.fogOn ? "ON" : "OFF"); }
    if (input.pressed(GLFW_KEY_N)) { m_params.snowOn = !m_params.snowOn; logger::info("marine snow %s", m_params.snowOn ? "ON" : "OFF"); }
    if (input.pressed(GLFW_KEY_H)) { m_params.shadowsOn = !m_params.shadowsOn; logger::info("shadows %s", m_params.shadowsOn ? "ON" : "OFF"); }
    if (input.pressed(GLFW_KEY_T)) { m_params.tonemapOn = !m_params.tonemapOn; logger::info("tonemap %s", m_params.tonemapOn ? "ON" : "OFF"); }
    if (input.pressed(GLFW_KEY_P)) { m_paused = !m_paused; logger::info("time %s", m_paused ? "PAUSED" : "RUNNING"); }
    if (input.pressed(GLFW_KEY_Z)) { m_rov.toggleDepthHold(); logger::info("depth hold %s", m_rov.state().depthHold ? "ON" : "OFF"); }
    if (input.pressed(GLFW_KEY_X)) { m_rov.toggleHeadingHold(); logger::info("heading hold %s", m_rov.state().headingHold ? "ON" : "OFF"); }
    for (int i = 0; i < 4; ++i) {
        if (input.pressed(GLFW_KEY_1 + i)) applyView(i);
    }
}

void App::drawUi() {
    ImGui::SetNextWindowPos(ImVec2(24.0f, 24.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400.0f, 760.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("TITANIC ROV // teaser debug");
    ImGui::Text("FPS %.1f  (%.2f ms)  %dx%d", m_fps, m_fps > 0.01f ? 1000.0f / m_fps : 0.0f,
                m_renderer.width(), m_renderer.height());
    ImGui::Text("triangles %d  view %d", m_scene.triangleCount(), m_viewIndex);
    ImGui::Text("depth %.1f m  alt %.1f m  hdg %.0f", m_seaLevelY - m_renderer.camera().position.y,
                std::max(0.0f, m_renderer.camera().position.y - noise::seabedHeight(m_renderer.camera().position.x,
                                                                                    m_renderer.camera().position.z)),
                std::fmod(m_renderer.camera().yaw * kRadToDeg + 360.0f, 360.0f));
    ImGui::Separator();
    ImGui::SliderFloat("Exposure EV", &m_params.exposureEV, -5.0f, 5.0f, "%.2f");
    ImGui::SliderFloat("Bloom strength", &m_params.bloomStrength, 0.0f, 0.3f, "%.3f");
    ImGui::SliderFloat("Light intensity", &m_params.lightIntensity, 5.0f, 300.0f, "%.1f");
    ImGui::SliderFloat("Light separation (m)", &m_params.lightSeparation, 0.0f, 1.4f, "%.2f");
    if (ImGui::SliderFloat("Turbidity", &m_params.turbidity, 0.0f, 1.0f, "%.3f")) {
        m_lightSepTarget = m_params.lightSeparation;
    }
    ImGui::SliderFloat("HG g1", &m_params.g1, 0.0f, 0.98f, "%.3f");
    ImGui::SliderFloat("HG g2", &m_params.g2, -0.9f, 0.0f, "%.3f");
    ImGui::SliderFloat("HG weight", &m_params.phaseW, 0.5f, 1.0f, "%.3f");
    ImGui::SliderFloat("Fog density", &m_params.fogDensityScale, 0.0f, 4.0f, "%.2f");
    ImGui::Separator();
    ImGui::Checkbox("Lights", &m_params.lightsOn);
    ImGui::Checkbox("Shadows", &m_params.shadowsOn);
    ImGui::Checkbox("Volumetric fog", &m_params.fogOn);
    ImGui::Checkbox("Marine snow", &m_params.snowOn);
    ImGui::Checkbox("Tone mapping", &m_params.tonemapOn);
    ImGui::Checkbox("Bloom", &m_params.bloomOn);
    ImGui::Checkbox("Vignette", &m_params.vignetteOn);
    ImGui::Checkbox("Grain", &m_params.grainOn);
    ImGui::Checkbox("Laser dots", &m_params.laserOn);
    ImGui::Separator();
    for (int i = 0; i < 4; ++i) {
        char label[64];
        std::snprintf(label, sizeof(label), "View %d: %s", i, fixedView(i).name);
        if (i > 0) ImGui::SameLine();
        if (ImGui::Button(label)) applyView(i);
    }
    if (ImGui::Button("Hot-reload shaders (R)")) m_renderer.reloadShaders();
    ImGui::End();
}

void App::runInteractive() {
    Input& input = Input::instance();
    double last = m_window->time();
    double fpsTimer = last;
    int frameCounter = 0;
    int fbw = m_window->framebufferWidth();
    int fbh = m_window->framebufferHeight();

    while (!m_window->shouldClose()) {
        // Clear the edge-triggered key flags BEFORE polling: pollEvents dispatch fills
        // pressed/released, which handleHotkeys() then consumes this same frame.
        input.newFrame();
        m_window->pollEvents();
        double now = m_window->time();
        float dt = (float)std::min(now - last, 0.1);
        last = now;

        if (m_imguiVisible && m_imgui) m_imgui->beginFrame();
        handleHotkeys();

        if (!m_paused) {
            m_time += dt;
            int steps = m_accum.steps(dt);
            for (int i = 0; i < steps; ++i) {
                m_rov.update((float)m_accum.step, input);
            }
        }
        float delta = m_lightSepTarget - m_params.lightSeparation;
        float rate = 0.9f * dt;
        if (std::abs(delta) <= rate) m_params.lightSeparation = m_lightSepTarget;
        else m_params.lightSeparation += (delta > 0.0f ? rate : -rate);

        fbw = m_window->framebufferWidth();
        fbh = m_window->framebufferHeight();
        if (fbw > 0 && fbh > 0) m_renderer.resize(fbw, fbh);

        Camera camera = m_rov.camera();
        drawFrame(camera, m_time, dt, true);
        m_renderer.blitToScreen(fbw, fbh);
        m_window->swapBuffers();

        ++frameCounter;
        if (now - fpsTimer >= 0.5) {
            m_fps = (float)(frameCounter / (now - fpsTimer));
            frameCounter = 0;
            fpsTimer = now;
            char title[256];
            std::snprintf(title, sizeof(title), "TITANIC SURVEY - ROV HERCULES  |  %dx%d  |  %.1f FPS  |  F1 debug  R reload",
                          m_renderer.width(), m_renderer.height(), m_fps);
            m_window->setTitle(title);
        }
    }
}

int App::runCapture() {
    ViewPose pose = fixedView(m_options.view);
    m_rov.setPose(pose.position, pose.yawDeg, pose.pitchDeg);
    m_params.lightSeparation = pose.lightSeparation;
    m_params.exposureEV = pose.exposureEV;
    m_params.laserOn = true;
    applyEnvOverrides();

    // Dev-only: TITANIC_CAM="x,y,z,yawDeg,pitchDeg" overrides the fixed view for diagnostics.
    const char* camEnv = std::getenv("TITANIC_CAM");
    if (camEnv) {
        float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f;
        if (std::sscanf(camEnv, "%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch) == 5) {
            m_rov.setPose(glm::vec3(x, y, z), yaw, pitch);
            logger::info("TITANIC_CAM override: pos=(%.1f %.1f %.1f) yaw=%.1f pitch=%.1f", x, y, z, yaw, pitch);
        }
    }
    Camera camera = m_rov.camera();

    // Two warm-up frames so every pipeline has been exercised before the readback.
    // Simulation time 0 => OSD mission clock reads 2026-11-12 04:17:33 UTC.
    for (int i = 0; i < 2; ++i) {
        drawFrame(camera, 0.016f * (float)i, 0.016f, true);
    }
    std::vector<uint8_t> pixels;
    m_renderer.captureRGBA8(pixels);

    std::string parent = parentDirOf(m_options.outputPath);
    if (!parent.empty()) paths::ensureDir(parent);
    if (!writePngFile(m_options.outputPath, m_renderer.width(), m_renderer.height(), pixels)) {
        logger::error("capture failed: %s", m_options.outputPath.c_str());
        return 1;
    }
    logger::info("capture OK: %s  %dx%d  view=%d (%s)  lightSep=%.2f",
              m_options.outputPath.c_str(), m_renderer.width(), m_renderer.height(),
              m_options.view, pose.name, pose.lightSeparation);
    return 0;
}

int App::runRecord() {
    if (!paths::ensureDir(m_options.outputPath)) {
        logger::error("cannot create record directory: %s", m_options.outputPath.c_str());
        return 1;
    }
    int totalFrames = m_options.seconds * m_options.fps;
    std::vector<uint8_t> pixels;
    bool ok = true;
    logger::info("record: %d frames -> %s (%dx%d @ %d fps)", totalFrames, m_options.outputPath.c_str(),
              m_renderer.width(), m_renderer.height(), m_options.fps);

    for (int i = 0; i < totalFrames; ++i) {
        float t = (float)i / (float)m_options.fps;
        float u = totalFrames > 1 ? (float)i / (float)(totalFrames - 1) : 0.0f;
        ViewPose pose = recordPathPose(u, t);
        m_rov.setPose(pose.position, pose.yawDeg, pose.pitchDeg);
        m_params.lightSeparation = pose.lightSeparation;
        m_params.exposureEV = pose.exposureEV;
        applyEnvOverrides();
        Camera camera = m_rov.camera();
        drawFrame(camera, t, 1.0f / (float)m_options.fps, true);
        m_renderer.captureRGBA8(pixels);

        char file[1024];
        std::snprintf(file, sizeof(file), "%s/frame_%05d.png", m_options.outputPath.c_str(), i);
        if (!writePngFile(file, m_renderer.width(), m_renderer.height(), pixels)) {
            logger::error("record failed at frame %d (%s)", i, file);
            ok = false;
            break;
        }
        if (i % 60 == 0) logger::info("record: %d / %d", i, totalFrames);
    }
    if (!ok) return 1;

    std::string pattern = joinPath(m_options.outputPath, "frame_%05d.png");
    std::string mp4 = joinPath(m_options.outputPath, "titanic_teaser.mp4");
    std::string command = "ffmpeg -y -hide_banner -loglevel error -framerate " + std::to_string(m_options.fps) +
                          " -i \"" + pattern + "\" -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p \"" +
                          mp4 + "\"";
    logger::info("ffmpeg: %s", command.c_str());
    int rc = std::system(command.c_str());
    if (rc == 0) {
        logger::info("record OK: %s + %s", m_options.outputPath.c_str(), mp4.c_str());
    } else {
        logger::warn("ffmpeg encode failed (exit %d); PNG sequence left in %s", rc, m_options.outputPath.c_str());
    }
    return 0;
}

int App::runBenchmark() {
    ViewPose pose = fixedView(m_options.view);
    m_rov.setPose(pose.position, pose.yawDeg, pose.pitchDeg);
    m_params.lightSeparation = pose.lightSeparation;
    m_params.exposureEV = pose.exposureEV;
    m_params.laserOn = false; // avoid a per-frame depth readback in the benchmark
    applyEnvOverrides();
    Camera camera = m_rov.camera();
    m_window->setVsync(false);

    for (int i = 0; i < m_options.warmup; ++i) {
        drawFrame(camera, 10.0f + 0.016f * (float)i, 0.016f, false);
    }
    glFinish();

    std::vector<double> samples;
    samples.reserve((size_t)m_options.frames);
    double tStart = wallSeconds();
    for (int i = 0; i < m_options.frames; ++i) {
        double t0 = wallSeconds();
        drawFrame(camera, 10.0f + 0.016f * (float)(m_options.warmup + i), 0.016f, false);
        glFinish();
        double t1 = wallSeconds();
        samples.push_back((t1 - t0) * 1000.0);
    }
    double total = wallSeconds() - tStart;
    double averageFps = m_options.frames / total;

    std::vector<double> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0.0;
    for (double v : samples) sum += v;
    double avgMs = sum / (double)samples.size();
    double p50 = percentile(sorted, 50.0);
    double p95 = percentile(sorted, 95.0);
    double p99 = percentile(sorted, 99.0);
    double maxMs = sorted.empty() ? 0.0 : sorted.back();

    std::string parent = parentDirOf(m_options.outputPath);
    if (!parent.empty()) paths::ensureDir(parent);
    std::ofstream csv(m_options.outputPath, std::ios::out | std::ios::trunc);
    if (!csv) {
        logger::error("cannot write benchmark csv: %s", m_options.outputPath.c_str());
        return 1;
    }
    csv << "# titanic teaser benchmark; wall clock, vsync off, glFinish per frame\n";
    csv << "# resolution=" << m_options.width << "x" << m_options.height
        << " frames=" << m_options.frames << " warmup=" << m_options.warmup
        << " view=" << m_options.view << "\n";
    csv << "# scene=" << m_scene.triangleCount() << " triangles\n";
    csv << "frame,ms\n";
    for (int i = 0; i < (int)samples.size(); ++i) csv << i << "," << samples[(size_t)i] << "\n";
    csv << "# mean_ms=" << avgMs << "\n";
    csv << "# p50_ms=" << p50 << "\n";
    csv << "# p95_ms=" << p95 << "\n";
    csv << "# p99_ms=" << p99 << "\n";
    csv << "# max_ms=" << maxMs << "\n";
    csv << "# total_seconds=" << total << "\n";
    csv << "# average_fps=" << averageFps << "\n";
    csv.close();

    logger::info("benchmark: %dx%d frames=%d warmup=%d", m_options.width, m_options.height,
              m_options.frames, m_options.warmup);
    logger::info("  average FPS = %.2f (frames / wall-clock seconds)", averageFps);
    logger::info("  mean %.3f ms | p50 %.3f | p95 %.3f | p99 %.3f | max %.3f",
              avgMs, p50, p95, p99, maxMs);
    logger::info("  csv: %s", m_options.outputPath.c_str());
    checkGLError("benchmark", 0, "end");
    return 0;
}
