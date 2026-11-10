#pragma once
// Central OpenGL entry point: glad 4.6 core + error/debug helpers.
#include <glad/gl.h>
#include <cstdio>
#include <cstdint>
#include <string>

void checkGLError(const char* file, int line, const char* what);
void installGLDebugCallback();
std::string glErrorString(GLenum err);

#define GL_CHECK(expr) do { expr; checkGLError(__FILE__, __LINE__, #expr); } while (0)
