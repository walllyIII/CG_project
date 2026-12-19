#pragma once
#include <string>
// Keep file paths UTF-8 between the command line, scene and renderer.
// Convert to native Windows strings only at the filesystem boundary.
namespace paths {
std::string fromEnv(const wchar_t* name);
const std::string& shaderDir();
const std::string& exeDir();
bool ensureDir(const std::string& path);
std::string join(const std::string& a, const std::string& b);
}
