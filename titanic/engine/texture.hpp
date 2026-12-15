#pragma once
#include "engine/gl.hpp"
#include <cstdint>

namespace tex {
// DSA texture creation helpers. All textures are GL_TEXTURE_2D.
GLuint create2D(int width, int height, GLenum internalFormat, GLenum format, GLenum type,
                const void* data, bool mipmaps = true, bool repeat = false);
GLuint createDepth2D(int width, int height, bool borderWhite = false);
void setFilter(GLuint texture, GLenum minFilter, GLenum magFilter);
void setWrap(GLuint texture, GLenum wrapR, GLenum wrapS, GLenum wrapT);
void destroy(GLuint& texture);
}
