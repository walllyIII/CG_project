#pragma once
#include <GLFW/glfw3.h>
#include <array>
#include <vector>

// Keyboard/mouse state. Single global instance wired to GLFW callbacks by App.
// The callbacks are installed BEFORE Dear ImGui's, so ImGui chains to them and both
// layers see every event; App decides who is allowed to act on it.
class Input {
public:
    void attach(GLFWwindow* window);
    void detach();
    void newFrame();

    bool down(int key) const { return m_down[key] != 0; }
    bool pressed(int key) const { return m_pressed[key] != 0; }
    bool released(int key) const { return m_released[key] != 0; }

    // Preserve order and repeats of separate keypresses in a single frame.
    const std::vector<int>& presses() const { return m_presses; }

    bool mouseDown(int button) const { return m_mouseDown[button] != 0; }
    bool mousePressed(int button) const { return m_mousePressed[button] != 0; }

    // Accumulated since the last consume*() call (so a frame that runs zero
    // simulation steps cannot lose input).
    float mouseDeltaX() const { return m_mouseDX; }
    float mouseDeltaY() const { return m_mouseDY; }
    void consumeMouseDelta() { m_mouseDX = 0.0f; m_mouseDY = 0.0f; }
    float scrollDelta() const { return m_scroll; }
    void consumeScroll() { m_scroll = 0.0f; }

    void setCursorCaptured(bool captured);
    bool cursorCaptured() const { return m_cursorCaptured; }
    bool focusLost() const { return m_focusLost; }

    static Input& instance();

private:
    void onKey(int key, int action, int mods);
    void onCursor(double x, double y);
    void onMouseButton(int button, int action);
    void onScroll(double dy);
    void onFocus(bool focused);
    static void keyCallback(GLFWwindow*, int key, int scancode, int action, int mods);
    static void cursorCallback(GLFWwindow*, double x, double y);
    static void mouseButtonCallback(GLFWwindow*, int button, int action, int mods);
    static void scrollCallback(GLFWwindow*, double dx, double dy);
    static void focusCallback(GLFWwindow*, int focused);

    GLFWwindow* m_window = nullptr;
    std::vector<int> m_presses;
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_down{};
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_pressed{};
    std::array<unsigned char, GLFW_KEY_LAST + 1> m_released{};
    std::array<unsigned char, GLFW_MOUSE_BUTTON_LAST + 1> m_mouseDown{};
    std::array<unsigned char, GLFW_MOUSE_BUTTON_LAST + 1> m_mousePressed{};
    float m_mouseDX = 0.0f;
    float m_mouseDY = 0.0f;
    float m_scroll = 0.0f;
    double m_lastX = 0.0, m_lastY = 0.0;
    bool m_haveLast = false;
    bool m_cursorCaptured = false;
    bool m_focusLost = false;
};
