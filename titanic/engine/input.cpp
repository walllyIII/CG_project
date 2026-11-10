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
    glfwSetWindowUserPointer(window, this);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCursorPosCallback(window, cursorCallback);
    setCursorCaptured(false);
}

void Input::detach() {
    m_window = nullptr;
}

void Input::newFrame() {
    m_pressed.fill(0);
    m_released.fill(0);
    if (!m_cursorCaptured) { m_mouseDX = 0.0f; m_mouseDY = 0.0f; }
}

void Input::onKey(int key, int action, int mods) {
    (void)mods;
    if (key < 0 || key > GLFW_KEY_LAST) return;
    if (action == GLFW_PRESS) {
        m_down[key] = 1;
        m_pressed[key] = 1;
    } else if (action == GLFW_RELEASE) {
        m_down[key] = 0;
        m_released[key] = 1;
    }
}

void Input::onCursor(double x, double y) {
    if (m_cursorCaptured) {
        if (m_haveLast) {
            m_mouseDX += (float)(x - m_lastX);
            m_mouseDY += (float)(y - m_lastY);
        }
        m_lastX = x;
        m_lastY = y;
        m_haveLast = true;
    } else {
        m_lastX = x;
        m_lastY = y;
        m_haveLast = true;
    }
}

void Input::setCursorCaptured(bool captured) {
    m_cursorCaptured = captured;
    m_haveLast = false;
    if (m_window) {
        glfwSetInputMode(m_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        if (captured && glfwRawMouseMotionSupported()) {
            glfwSetInputMode(m_window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
        }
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
