#pragma once
#include <GLFW/glfw3.h>
#include <array>

// Keyboard/mouse state. Single global instance wired to GLFW callbacks by App.
class Input {
public:
    void attach(GLFWwindow* window);
    void detach();
    void newFrame();

    bool down(int key) const { return m_down[key] != 0; }
    bool pressed(int key) const { return m_pressed[key] != 0; }
    bool released(int key) const { return m_released[key] != 0; }

    float mouseDeltaX() const { return m_mouseDX; }
    float mouseDeltaY() const { return m_mouseDY; }
    void consumeMouseDelta() { m_mouseDX = 0.0f; m_mouseDY = 0.0f; }
    void setCursorCaptured(bool captured);
    bool cursorCaptured() const { return m_cursorCaptured; }

    static Input& instance();

private:
    void onKey(int key, int action, int mods);
    void onCursor(double x, double y);
    static void keyCallback(GLFWwindow*, int key, int scancode, int action, int mods);
    static void cursorCallback(GLFWwindow*, double x, double y);

    GLFWwindow* m_window = nullptr;
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_down{};
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_pressed{};
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_released{};
    float m_mouseDX = 0.0f;
    float m_mouseDY = 0.0f;
    double m_lastX = 0.0, m_lastY = 0.0;
    bool m_haveLast = false;
    bool m_cursorCaptured = false;
};
