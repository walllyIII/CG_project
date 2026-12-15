#include "engine/framebuffer.hpp"
#include "engine/log.hpp"

void Framebuffer::create() {
    if (!fbo) glCreateFramebuffers(1, &fbo);
}

void Framebuffer::destroy() {
    if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
}

void Framebuffer::attachColor(GLuint texture, int index) {
    glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0 + index, texture, 0);
    GLenum drawBuffer = GL_COLOR_ATTACHMENT0 + index;
    glNamedFramebufferDrawBuffers(fbo, 1, &drawBuffer);
}

void Framebuffer::attachDepth(GLuint texture) {
    glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, texture, 0);
}

bool Framebuffer::complete(const char* name) const {
    GLenum status = glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        logger::error("framebuffer '%s' incomplete: 0x%04x", name ? name : "?", status);
        return false;
    }
    return true;
}

void Framebuffer::bindForDraw() const {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
}

void Framebuffer::bindForRead() const {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
}

void bindDefaultFramebuffer() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void setViewport(int x, int y, int width, int height) {
    glViewport(x, y, width, height);
}
