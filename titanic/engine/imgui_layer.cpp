#include "engine/imgui_layer.hpp"
#include "engine/log.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <fstream>

namespace {
bool fileExists(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return (bool)f;
}
}  // namespace

bool ImGuiLayer::init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;   // no imgui.ini litter next to the exe / in the repo
    ImGui::StyleColorsDark();

    // High-DPI laptop panels (2560x1600 @ 150 %): scale widgets and text with the
    // monitor content scale, and prefer a real TTF over the 13 px bitmap default.
    m_scale = std::max(1.0f, ImGui_ImplGlfw_GetContentScaleForWindow(window));
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(m_scale);
    style.FontScaleDpi = m_scale;
    style.WindowRounding = 4.0f * m_scale;
    style.FrameRounding = 2.0f * m_scale;
    const char* fonts[] = {"C:\\Windows\\Fonts\\consola.ttf", "C:\\Windows\\Fonts\\segoeui.ttf"};
    for (const char* path : fonts) {
        if (fileExists(path) && io.Fonts->AddFontFromFileTTF(path, 15.0f)) break;
    }

    // install_callbacks = true: ImGui hooks the GLFW callbacks and chains to the ones
    // Input::attach() installed earlier. (With `false` the panel never received a
    // single mouse or keyboard event - it could be shown but not operated.)
    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        logger::error("ImGui: GLFW backend init failed");
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        logger::error("ImGui: OpenGL3 backend init failed");
        return false;
    }
    m_ready = true;
    logger::info("ImGui ready (ui scale %.2f; F1 toggles the debug panel)", m_scale);
    return true;
}

void ImGuiLayer::shutdown() {
    if (!m_ready) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    m_ready = false;
}

void ImGuiLayer::beginFrame() {
    if (!m_ready) return;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::endFrame() {
    if (!m_ready) return;
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool ImGuiLayer::wantsMouse() const {
    if (!m_ready) return false;
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::wantsKeyboard() const {
    if (!m_ready) return false;
    return ImGui::GetIO().WantTextInput;
}

void ImGuiLayer::setMouseEnabled(bool enabled) {
    if (!m_ready) return;
    ImGuiIO& io = ImGui::GetIO();
    if (enabled) io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
}
