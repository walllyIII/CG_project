#include "engine/paths.hpp"
#include "engine/log.hpp"
#include <windows.h>
#include <cstdlib>
#include <string>

namespace {

bool dirExists(const std::string& path) {
    DWORD attrs = GetFileAttributesA(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

}

namespace paths {

std::string join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '\\' || last == '/') return a + b;
    return a + "\\" + b;
}

bool ensureDir(const std::string& path) {
    std::string p = path;
    if (p.empty()) return false;
    for (char& c : p) {
        if (c == '/') c = '\\';
    }
    // Create each parent component, then the leaf.
    size_t pos = 0;
    while ((pos = p.find('\\', pos + 1)) != std::string::npos) {
        std::string sub = p.substr(0, pos);
        if (sub.size() == 2 && sub[1] == ':') continue;
        CreateDirectoryA(sub.c_str(), nullptr);
    }
    CreateDirectoryA(p.c_str(), nullptr);
    return dirExists(p);
}

const std::string& exeDir() {
    static std::string dir = [] {
        char buffer[MAX_PATH] = {};
        DWORD n = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
        std::string s(buffer, n);
        size_t cut = s.find_last_of("\\/");
        return cut == std::string::npos ? std::string(".") : s.substr(0, cut);
    }();
    return dir;
}

const std::string& shaderDir() {
    static std::string dir = [] {
        const std::string exe = exeDir();
        const char* env = std::getenv("TITANIC_SHADERS");
        const std::string candidates[] = {
            env ? std::string(env) : std::string(),
#ifdef TITANIC_SHADER_DIR
            std::string(TITANIC_SHADER_DIR),   // this build tree: R reloads what you edit
#endif
            join(exe, "shaders"),              // shipped layout: titanic.exe + shaders\\
            join(exe, "..\\titanic\\shaders"),
            join(exe, "..\\..\\titanic\\shaders"),
        };
        for (const auto& c : candidates) {
            if (!c.empty() && dirExists(c)) {
                logger::info("shaders     : %s", c.c_str());
                return c;
            }
        }
        // Shipped without its shaders: say exactly what is missing and where it was
        // looked for, because the next message is a wall of "cannot read ..." lines.
        logger::error("------------------------------------------------------------");
        logger::error("GLSL shaders not found. This build loads them at run time, so");
        logger::error("the folder \"shaders\" must sit NEXT TO titanic.exe:");
        logger::error("    <any folder>\\titanic.exe");
        logger::error("    <any folder>\\shaders\\*.vert .frag .glsl");
        logger::error("searched:");
        for (const auto& c : candidates) {
            if (!c.empty()) logger::error("    %s", c.c_str());
        }
        logger::error("------------------------------------------------------------");
        return join(exe, "shaders");
    }();
    return dir;
}

}
