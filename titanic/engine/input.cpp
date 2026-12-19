#include "engine/input.hpp"

Input& Input::instance() {
    static Input input;
    return input;
}

void Input::attach(GLFWwindow* window) {
    m_window = window;
    m_down.fill(0);
    m_pressed.fill(0);
    m_released.fill(0);
    m_mouseDown.fill(0);
    m_mousePressed.fill(0);
    glfwSetWindowUserPointer(window, this);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetWindowFocusCallback(window, focusCallback);
    setCursorCaptured(false);
}

void Input::detach() {
    m_window = nullptr;
}

void Input::newFrame() {
    m_presses.clear();
    m_pressed.fill(0);
    m_released.fill(0);
    m_mousePressed.fill(0);
    m_focusLost = false;
    if (!m_cursorCaptured) { m_mouseDX = 0.0f; m_mouseDY = 0.0f; }
}

void Input::onKey(int key, int action, int mods) {
    (void)mods;
    if (key < 0 || key > GLFW_KEY_LAST) return;
    if (action == GLFW_PRESS) {
        m_presses.push_back(key);
        m_down[key] = 1;
        m_pressed[key] = 1;
    } else if (action == GLFW_RELEASE) {
        m_down[key] = 0;
        m_released[key] = 1;
    }
}

void Input::onCursor(double x, double y) {
    if (m_cursorCaptured && m_haveLast) {
        m_mouseDX += (float)(x - m_lastX);
        m_mouseDY += (float)(y - m_lastY);
    }
    m_lastX = x;
    m_lastY = y;
    m_haveLast = true;
}

void Input::onMouseButton(int button, int action) {
    if (button < 0 || button > GLFW_MOUSE_BUTTON_LAST) return;
    if (action == GLFW_PRESS) {
        m_mouseDown[button] = 1;
        m_mousePressed[button] = 1;
    } else if (action == GLFW_RELEASE) {
        m_mouseDown[button] = 0;
    }
}

void Input::onScroll(double dy) {
    m_scroll += (float)dy;
}

void Input::onFocus(bool focused) {
    if (focused) return;
    // Alt-tab / click on another window: no key-up events will arrive, so drop
    // every held key or the vehicle keeps thrusting forever.
    m_down.fill(0);
    m_mouseDown.fill(0);
    m_focusLost = true;
}

void Input::setCursorCaptured(bool captured) {
    m_cursorCaptured = captured;
    m_haveLast = false;
    m_mouseDX = 0.0f;
    m_mouseDY = 0.0f;
    if (m_window) {
        // Raw mouse motion stays OFF on purpose: the look sensitivity then follows the
        // pointer speed the pilot already tuned in Windows (mouse or touchpad), instead
        // of depending on the sensor DPI of whatever device is plugged in.
        glfwSetInputMode(m_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }
}

void Input::keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode;
    Input* self = (Input*)glfwGetWindowUserPointer(window);
    if (self) self->onKey(key, action, mods);
}

void Input::cursorCallback(GLFWwindow* window, double x, double y) {
    Input* self = (Input*)glfwGetWindowUserPointer(window);
    if (self) self->onCursor(x, y);
}

void Input::mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    Input* self = (Input*)glfwGetWindowUserPointer(window);
    if (self) self->onMouseButton(button, action);
}

void Input::scrollCallback(GLFWwindow* window, double dx, double dy) {
    (void)dx;
    Input* self = (Input*)glfwGetWindowUserPointer(window);
    if (self) self->onScroll(dy);
}

void Input::focusCallback(GLFWwindow* window, int focused) {
    Input* self = (Input*)glfwGetWindowUserPointer(window);
    if (self) self->onFocus(focused != 0);
}
