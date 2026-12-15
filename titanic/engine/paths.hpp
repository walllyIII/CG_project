#pragma once
#include <string>
namespace paths {
const std::string& shaderDir();
const std::string& exeDir();
bool ensureDir(const std::string& path);
std::string join(const std::string& a, const std::string& b);
}
