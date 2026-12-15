#include "engine/texture.hpp"
#include "engine/log.hpp"

namespace tex {

GLuint create2D(int width, int height, GLenum internalFormat, GLenum format, GLenum type,
                const void* data, bool mipmaps, bool repeat) {
    GLuint texture = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    int levels = 1;
    if (mipmaps) {
        int m = (width > height ? width : height);
        while (m > 1) { m >>= 1; ++levels; }
    }
    glTextureStorage2D(texture, levels, internalFormat, width, height);
    if (data) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(texture, 0, 0, 0, width, height, format, type, data);
    }
    GLenum minFilter = mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR;
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, minFilter);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLenum wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, wrap);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, wrap);
    if (mipmaps) glGenerateTextureMipmap(texture);
    return texture;
}

GLuint createDepth2D(int width, int height, bool borderWhite) {
    GLuint texture = 0;
    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    glTextureStorage2D(texture, 1, GL_DEPTH_COMPONENT32F, width, height);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    if (borderWhite) {
        glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        glTextureParameterfv(texture, GL_TEXTURE_BORDER_COLOR, border);
    } else {
        glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    return texture;
}

void setFilter(GLuint texture, GLenum minFilter, GLenum magFilter) {
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, minFilter);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, magFilter);
}

void setWrap(GLuint texture, GLenum wrapR, GLenum wrapS, GLenum wrapT) {
    glTextureParameteri(texture, GL_TEXTURE_WRAP_R, wrapR);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, wrapS);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, wrapT);
}

void destroy(GLuint& texture) {
    if (texture) { glDeleteTextures(1, &texture); texture = 0; }
}

}
