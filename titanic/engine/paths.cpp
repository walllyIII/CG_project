#include "engine/paths.hpp"
#include "engine/log.hpp"
#include <windows.h>
#include <filesystem>
#include <cstdlib>
#include <string>

namespace {

bool dirExists(const std::string& path) {
    std::error_code error;
    return std::filesystem::is_directory(std::filesystem::u8path(path),error);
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
    if(path.empty()) return false;
    std::error_code error;
    const auto dir=std::filesystem::u8path(path);
    return std::filesystem::create_directories(dir,error) || std::filesystem::is_directory(dir,error);
}

const std::string& exeDir() {
    static const std::string dir = [] {
        std::wstring file(MAX_PATH,L'\0');
        for (;;) {
            const DWORD n=GetModuleFileNameW(nullptr,file.data(),static_cast<DWORD>(file.size()));
            if (!n) return std::string(".");
            if (n<file.size()) {
                file.resize(n);
                return std::filesystem::path(file).parent_path().u8string();
            }
            if (file.size()>=32768) return std::string(".");
            file.resize(file.size()*2);
        }
    }();
    return dir;
}

std::string fromEnv(const wchar_t* name) {
    const auto* value=_wgetenv(name);
    return value && *value ? std::filesystem::path(value).u8string() : std::string();
}

const std::string& shaderDir() {
    static std::string dir = [] {
        const std::string exe = exeDir();
        // Hot-reload in the usual CMake build layouts without embedding
        // a path to the developer's checkout in the shipped executable.
        const auto buildShaders=[](const std::string& root) -> std::string {
            std::error_code ec;
            const auto cache=std::filesystem::u8path(join(root,"CMakeCache.txt"));
            if (!std::filesystem::is_regular_file(cache,ec)) return {};
            return join(root, "..\\titanic\\shaders");
        };
        const std::string candidates[] = {
            fromEnv(L"TITANIC_SHADERS"),
            buildShaders(exe),
            buildShaders(join(exe,"..")),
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
