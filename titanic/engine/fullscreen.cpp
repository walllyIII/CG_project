#include "engine/fullscreen.hpp"

void FullscreenTriangle::create() {
    if (!m_vao) glCreateVertexArrays(1, &m_vao);
}

void FullscreenTriangle::destroy() {
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
}

void FullscreenTriangle::draw() const {
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
