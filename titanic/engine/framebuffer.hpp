#pragma once
#include "engine/gl.hpp"
#include <string>

struct Framebuffer {
    GLuint fbo = 0;
    int width = 0;
    int height = 0;

    void create();
    void destroy();
    void attachColor(GLuint texture, int index = 0);
    void attachDepth(GLuint texture);
    bool complete(const char* name) const;
    void bindForDraw() const;
    void bindForRead() const;
};

void bindDefaultFramebuffer();
void setViewport(int x, int y, int width, int height);
