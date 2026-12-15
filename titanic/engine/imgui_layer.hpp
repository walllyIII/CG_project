#pragma once
#include <GLFW/glfw3.h>

// Thin Dear ImGui (docking branch) wrapper. The debug panel and the pilot help
// card live in App; this only owns the context, the backends and the DPI scale.
class ImGuiLayer {
public:
    bool init(GLFWwindow* window);
    void shutdown();
    void beginFrame();
    void endFrame();       // renders draw data into the currently bound framebuffer
    bool ready() const { return m_ready; }
    bool wantsMouse() const;
    bool wantsKeyboard() const;
    // While the cursor is captured for mouse-look ImGui must ignore the mouse
    // (otherwise invisible hover/click events keep hitting the panel).
    void setMouseEnabled(bool enabled);
    float scale() const { return m_scale; }
private:
    bool m_ready = false;
    float m_scale = 1.0f;
};
