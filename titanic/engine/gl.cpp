#include "engine/gl.hpp"
#include "engine/log.hpp"
#include <cstring>

std::string glErrorString(GLenum err) {
    switch (err) {
        case GL_NO_ERROR: return "GL_NO_ERROR";
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
        case GL_STACK_UNDERFLOW: return "GL_STACK_UNDERFLOW";
        case GL_STACK_OVERFLOW: return "GL_STACK_OVERFLOW";
        default: return "GL_UNKNOWN_ERROR(" + std::to_string((int)err) + ")";
    }
}

void checkGLError(const char* file, int line, const char* what) {
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        logger::error("[GL] %s at %s:%d -> %s", what, file, line, glErrorString(err).c_str());
    }
}

static void GLAPIENTRY debugCallback(GLenum source, GLenum type, GLuint id, GLenum severity,
                                   GLsizei length, const GLchar* message, const void* userParam) {
    (void)source; (void)type; (void)id; (void)length; (void)userParam;
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    if (severity == GL_DEBUG_SEVERITY_LOW) return; // release: HIGH/MEDIUM only
    const char* text = message ? message : "(null)";
    // Driver performance hints are not GL errors; keep them out of the error channel.
    if (std::strstr(text, "performance warning") || std::strstr(text, "Program/shader state")) {
        logger::info("[GL DEBUG][perf] %s", text);
        return;
    }
    const char* sev = (severity == GL_DEBUG_SEVERITY_HIGH) ? "HIGH" : "MEDIUM";
    logger::error("[GL DEBUG][%s] %s", sev, text);
}

void installGLDebugCallback() {
    GLint flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (flags & GL_CONTEXT_FLAG_DEBUG_BIT) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugCallback, nullptr);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_LOW, 0, nullptr, GL_FALSE);
        logger::info("[GL] debug output callback installed (HIGH/MEDIUM reported)");
    } else {
        logger::warn("[GL] no debug context available; GL_DEBUG_OUTPUT not installed");
    }
}
