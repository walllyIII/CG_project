#pragma once
#include <string>
#include <cstdarg>

namespace logger {
void init(const std::string& filePath);
void shutdown();
void info(const char* fmt, ...);
void warn(const char* fmt, ...);
void error(const char* fmt, ...);
}
