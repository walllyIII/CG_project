#include "engine/imgui_layer.hpp"
#include "engine/log.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

bool ImGuiLayer::init(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::StyleColorsDark();
    if (!ImGui_ImplGlfw_InitForOpenGL(window, false)) {
        logger::error("ImGui: GLFW backend init failed");
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 460 core")) {
        logger::error("ImGui: OpenGL3 backend init failed");
        return false;
    }
    m_ready = true;
    logger::info("ImGui ready (F1 toggles the debug panel)");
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
