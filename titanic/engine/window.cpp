#include "engine/window.hpp"
#include "engine/gl.hpp"
#include "engine/log.hpp"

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
    glfwWindowHint(GLFW_VISIBLE, cfg.visible ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);
    glfwWindowHint(GLFW_STENCIL_BITS, 0);

    m_window = glfwCreateWindow(cfg.width, cfg.height, cfg.title, nullptr, nullptr);
    if (!m_window) {
        error = "glfwCreateWindow() failed (GL 4.6 core unavailable?)";
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(m_window);
    glfwSwapInterval(cfg.vsync ? 1 : 0);

    int version = gladLoadGL((GLADloadfunc)glfwGetProcAddress);
    if (!version) {
        error = "gladLoadGL() failed";
        return false;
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
    logger::info("window      : size=%dx%d framebuffer=%dx%d", winW, winH, fbW, fbH);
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
