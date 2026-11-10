#pragma once
#include <GLFW/glfw3.h>

// Thin Dear ImGui (docking branch) wrapper. The debug panel itself lives in App.
class ImGuiLayer {
public:
    bool init(GLFWwindow* window);
    void shutdown();
    void beginFrame();
    void endFrame();       // renders draw data into the currently bound framebuffer
    bool ready() const { return m_ready; }
    bool wantsMouse() const;
private:
    bool m_ready = false;
};
