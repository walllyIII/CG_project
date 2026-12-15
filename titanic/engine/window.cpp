#include "engine/window.hpp"
#include "engine/gl.hpp"
#include "engine/log.hpp"

#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <imm.h>

#include <algorithm>
#include <cstdio>

static void glfwErrorCallback(int code, const char* description) {
    logger::error("[GLFW] error %d: %s", code, description);
}

bool Window::init(const WindowConfig& cfg, std::string& error) {
    glfwSetErrorCallback(glfwErrorCallback);
    if (!glfwInit()) {
        error = "glfwInit() failed";
        return false;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    // Always created hidden: the window is placed (centred / borderless fullscreen)
    // first and only then shown, so it never flashes at the wrong size.
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_FALSE);

    m_windowedWidth = cfg.width;
    m_windowedHeight = cfg.height;
    GLFWmonitor* primary = glfwGetPrimaryMonitor();
    if (cfg.visible && primary) {
        // A visible window must fit the desktop work area (title bar + taskbar), or
        // Windows silently shrinks/offsets it. Offscreen modes keep the exact size.
        int wx = 0, wy = 0, ww = 0, wh = 0;
        glfwGetMonitorWorkarea(primary, &wx, &wy, &ww, &wh);
        if (ww > 0 && wh > 0) {
            const float fit = std::min({1.0f, 0.94f * (float)ww / (float)m_windowedWidth,
                                        0.90f * (float)wh / (float)m_windowedHeight});
            m_windowedWidth = std::max(640, (int)((float)m_windowedWidth * fit));
            m_windowedHeight = std::max(360, (int)((float)m_windowedHeight * fit));
        }
    }

    m_window = glfwCreateWindow(m_windowedWidth, m_windowedHeight, cfg.title, nullptr, nullptr);
    if (!m_window) {
        error = "glfwCreateWindow() failed (GL 4.6 core unavailable?)";
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(m_window);
    glfwSwapInterval(cfg.vsync ? 1 : 0);

    // Chinese/Japanese/Korean input methods swallow letter keys before GLFW sees them
    // (GLFW drops every WM_KEYDOWN the IME marks as VK_PROCESSKEY), which makes WASD
    // dead and turns Shift into the IME language toggle. This is a flight sim, not a
    // text field: detach the input context from the window.
    if (HWND hwnd = glfwGetWin32Window(m_window)) {
        ImmAssociateContext(hwnd, nullptr);
        logger::info("window      : IME detached (keyboard goes straight to the pilot controls)");
    }

    int version = gladLoadGL((GLADloadfunc)glfwGetProcAddress);
    if (!version) {
        error = "gladLoadGL() failed";
        return false;
    }

    if (cfg.visible) {
        if (cfg.fullscreen) {
            setFullscreen(true);
        } else {
            centreOnMonitor(primary, m_windowedWidth, m_windowedHeight);
        }
        glfwShowWindow(m_window);
        glfwFocusWindow(m_window);
    }

    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    const char* vendor = (const char*)glGetString(GL_VENDOR);
    const char* renderer = (const char*)glGetString(GL_RENDERER);
    const char* glVersion = (const char*)glGetString(GL_VERSION);
    const char* glslVersion = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    logger::info("--------------------------------------------------------------");
    logger::info("TITANIC ROV renderer startup");
    logger::info("GL_VENDOR   : %s", vendor ? vendor : "?");
    logger::info("GL_RENDERER : %s", renderer ? renderer : "?");
    logger::info("GL_VERSION  : %s", glVersion ? glVersion : "?");
    logger::info("GLSL        : %s", glslVersion ? glslVersion : "?");
    logger::info("GL context  : %d.%d core profile (glad loader ok)", major, minor);

    GLint maxTex = 0, maxFboW = 0, maxFboH = 0, maxSamples = 0, maxUBO = 0, maxAttr = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    glGetIntegerv(GL_MAX_FRAMEBUFFER_WIDTH, &maxFboW);
    glGetIntegerv(GL_MAX_FRAMEBUFFER_HEIGHT, &maxFboH);
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &maxUBO);
    glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxAttr);
    logger::info("limits      : MAX_TEXTURE_SIZE=%d MAX_FRAMEBUFFER=%dx%d MAX_SAMPLES=%d MAX_UBO=%d MAX_ATTRIBS=%d",
              maxTex, maxFboW, maxFboH, maxSamples, maxUBO, maxAttr);
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(m_window, &fbW, &fbH);
    int winW = 0, winH = 0;
    glfwGetWindowSize(m_window, &winW, &winH);
    logger::info("window      : size=%dx%d framebuffer=%dx%d %s", winW, winH, fbW, fbH,
                 !cfg.visible ? "(offscreen)" : (m_fullscreen ? "(borderless fullscreen)" : "(windowed)"));
    logger::info("--------------------------------------------------------------");

    if (major < 4 || (major == 4 && minor < 6)) {
        error = "OpenGL 4.6 core profile required";
        return false;
    }
    installGLDebugCallback();
    return true;
}

void Window::shutdown() {
    if (m_window) {
        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }
    glfwTerminate();
}

GLFWmonitor* Window::monitorUnderWindow() const {
    GLFWmonitor* best = glfwGetPrimaryMonitor();
    if (!m_window) return best;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    glfwGetWindowPos(m_window, &wx, &wy);
    glfwGetWindowSize(m_window, &ww, &wh);
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    long bestOverlap = -1;
    for (int i = 0; i < count; ++i) {
        const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
        if (!mode) continue;
        int mx = 0, my = 0;
        glfwGetMonitorPos(monitors[i], &mx, &my);
        const long ox = std::max(0, std::min(wx + ww, mx + mode->width) - std::max(wx, mx));
        const long oy = std::max(0, std::min(wy + wh, my + mode->height) - std::max(wy, my));
        if (ox * oy > bestOverlap) {
            bestOverlap = ox * oy;
            best = monitors[i];
        }
    }
    return best;
}

void Window::centreOnMonitor(GLFWmonitor* monitor, int width, int height) {
    if (!m_window) return;
    if (!monitor) monitor = glfwGetPrimaryMonitor();
    glfwSetWindowSize(m_window, width, height);
    if (!monitor) return;
    int wx = 0, wy = 0, ww = 0, wh = 0;
    glfwGetMonitorWorkarea(monitor, &wx, &wy, &ww, &wh);
    int left = 0, top = 0, right = 0, bottom = 0;
    glfwGetWindowFrameSize(m_window, &left, &top, &right, &bottom);
    const int x = wx + std::max(0, (ww - width) / 2);
    const int y = wy + std::max(top, (wh - height + top - bottom) / 2);
    glfwSetWindowPos(m_window, x, y);
}

void Window::setFullscreen(bool fullscreen) {
    if (!m_window) return;
    GLFWmonitor* monitor = monitorUnderWindow();
    if (fullscreen) {
        if (!m_fullscreen) glfwGetWindowSize(m_window, &m_windowedWidth, &m_windowedHeight);
        const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        if (!mode) return;
        int mx = 0, my = 0;
        glfwGetMonitorPos(monitor, &mx, &my);
        // Borderless window covering the monitor: no display-mode switch, alt-tab and
        // a second screen keep working, and the cursor cannot escape while captured.
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowPos(m_window, mx, my);
        glfwSetWindowSize(m_window, mode->width, mode->height);
        m_fullscreen = true;
    } else {
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_TRUE);
        m_fullscreen = false;
        centreOnMonitor(monitor, m_windowedWidth, m_windowedHeight);
    }
}

bool Window::focused() const {
    return m_window && glfwGetWindowAttrib(m_window, GLFW_FOCUSED) != 0;
}

bool Window::iconified() const {
    return m_window && glfwGetWindowAttrib(m_window, GLFW_ICONIFIED) != 0;
}

float Window::contentScale() const {
    float sx = 1.0f, sy = 1.0f;
    if (m_window) glfwGetWindowContentScale(m_window, &sx, &sy);
    return std::max(1.0f, std::max(sx, sy));
}

int Window::framebufferWidth() const {
    int w = 0, h = 0;
    if (m_window) glfwGetFramebufferSize(m_window, &w, &h);
    return w;
}
int Window::framebufferHeight() const {
    int w = 0, h = 0;
    if (m_window) glfwGetFramebufferSize(m_window, &w, &h);
    return h;
}
int Window::windowWidth() const {
    int w = 0, h = 0;
    if (m_window) glfwGetWindowSize(m_window, &w, &h);
    return w;
}
int Window::windowHeight() const {
    int w = 0, h = 0;
    if (m_window) glfwGetWindowSize(m_window, &w, &h);
    return h;
}
bool Window::shouldClose() const { return m_window ? glfwWindowShouldClose(m_window) != 0 : true; }
void Window::pollEvents() const { glfwPollEvents(); }
void Window::swapBuffers() const { if (m_window) glfwSwapBuffers(m_window); }
double Window::time() const { return glfwGetTime(); }
void Window::setVsync(bool enabled) { if (m_window) glfwSwapInterval(enabled ? 1 : 0); }
void Window::setTitle(const std::string& title) { if (m_window) glfwSetWindowTitle(m_window, title.c_str()); }
void Window::show() { if (m_window) glfwShowWindow(m_window); }
void Window::hide() { if (m_window) glfwHideWindow(m_window); }
