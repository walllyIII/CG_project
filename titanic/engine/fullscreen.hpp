#pragma once
#include "engine/gl.hpp"

// Fullscreen triangle generated from gl_VertexID (no vertex buffer needed).
class FullscreenTriangle {
public:
    void create();
    void destroy();
    void draw() const;
private:
    GLuint m_vao = 0;
};
