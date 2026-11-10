#include "engine/log.hpp"
#include <cstdio>
#include <cstdarg>
#include <mutex>

namespace {
FILE* g_file = nullptr;
std::mutex g_mutex;

void writeLine(const char* tag, const char* fmt, va_list args) {
    char buffer[4096];
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    std::lock_guard<std::mutex> lock(g_mutex);
    std::printf("%s %s\n", tag, buffer);
    std::fflush(stdout);
    if (g_file) {
        std::fprintf(g_file, "%s %s\n", tag, buffer);
        std::fflush(g_file);
    }
}
}

namespace logger {
void init(const std::string& filePath) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) std::fclose(g_file);
    g_file = std::fopen(filePath.c_str(), "w");
}
void shutdown() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) { std::fclose(g_file); g_file = nullptr; }
}
void info(const char* fmt, ...) {
    va_list a; va_start(a, fmt); writeLine("[INFO ]", fmt, a); va_end(a);
}
void warn(const char* fmt, ...) {
    va_list a; va_start(a, fmt); writeLine("[WARN ]", fmt, a); va_end(a);
}
void error(const char* fmt, ...) {
    va_list a; va_start(a, fmt); writeLine("[ERROR]", fmt, a); va_end(a);
}
}
