#pragma once
#include <GLFW/glfw3.h>
#include <string>

struct WindowConfig {
    int width = 1600;
    int height = 900;
    const char* title = "TITANIC SURVEY - ROV HERCULES";
    bool visible = true;
    bool vsync = true;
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
private:
    GLFWwindow* m_window = nullptr;
};
