#pragma once
#include <GLFW/glfw3.h>
#include <string>

struct WindowConfig {
    int width = 1600;
    int height = 900;
    const char* title = "TITANIC SURVEY - ROV HERCULES";
    bool visible = true;
    bool vsync = true;
    // Borderless window covering the whole monitor (the interactive default).
    // width/height are then only the size used when the pilot drops back to a window.
    bool fullscreen = false;
};

class Window {
public:
    bool init(const WindowConfig& cfg, std::string& error);
    void shutdown();
    GLFWwindow* handle() const { return m_window; }
    int framebufferWidth() const;
    int framebufferHeight() const;
    int windowWidth() const;
    int windowHeight() const;
    bool shouldClose() const;
    void pollEvents() const;
    void swapBuffers() const;
    double time() const;
    void setVsync(bool enabled);
    void setTitle(const std::string& title);
    void show();
    void hide();
    bool valid() const { return m_window != nullptr; }

    // Borderless fullscreen on the monitor the window currently sits on <-> centred window.
    void setFullscreen(bool fullscreen);
    void toggleFullscreen() { setFullscreen(!m_fullscreen); }
    bool fullscreen() const { return m_fullscreen; }
    bool focused() const;
    bool iconified() const;
    float contentScale() const;

private:
    GLFWmonitor* monitorUnderWindow() const;
    void centreOnMonitor(GLFWmonitor* monitor, int width, int height);

    GLFWwindow* m_window = nullptr;
    bool m_fullscreen = false;
    int m_windowedWidth = 1600;
    int m_windowedHeight = 900;
};
