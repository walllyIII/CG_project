#pragma once

#include "engine/texture.hpp"
#include <cmath>
#include <cstdint>
#include <vector>

// Cache only the random *corners*. The fade curve and all octave, streak
// and domain-warp logic still run in world space. The GPU filters the four
// or eight neighbouring values in one lookup. No mip interpolation here:
// derivatives can be invalid in divergent material branches.
namespace material_noise {
inline float fract(float x) { return x - std::floor(x); }

inline float coord(int i, int side, int origin) {
    return fract(float(i >= side + origin ? i - side : i) * 0.1031f);
}

inline void init(GLuint& plane, GLuint& volume) {
    // Match hash12/13 in noise.glsl over the low-frequency part of the
    // wreck. Signed x,y and a longer positive z span cover the long hull.
    constexpr int n = 1024, xy = 128, depth = 256;
    const auto setup = [](GLuint tex) {
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_R, GL_REPEAT);
    };
    glCreateTextures(GL_TEXTURE_2D, 1, &plane);
    glTextureStorage2D(plane, 1, GL_R16, n, n);
    setup(plane);
    {
        std::vector<uint16_t> values(n*n);
        for (int j = 0; j < n; ++j) {
            const float y = coord(j, n, -n/2);
            for (int i = 0; i < n; ++i) {
                const float x = coord(i, n, -n/2);
                const float d = x*(y + 33.33f) + y*(x + 33.33f) + x*(x + 33.33f);
                const float h = fract(((x+d)+(y+d))*(x+d));
                values[j*n+i] = uint16_t(h*65535.f + .5f);
            }
        }
        glTextureSubImage2D(plane, 0, 0, 0, n, n, GL_RED, GL_UNSIGNED_SHORT, values.data());
    }
    glCreateTextures(GL_TEXTURE_3D, 1, &volume);
    glTextureStorage3D(volume, 1, GL_R8, xy, xy, depth);
    setup(volume);
    std::vector<uint8_t> voxels(xy*xy*depth);
    for (int k = 0; k < depth; ++k) {
        const float z = coord(k, depth, -32);
        for (int j = 0; j < xy; ++j) {
            const float y = coord(j, xy, -xy/2);
            for (int i = 0; i < xy; ++i) {
                const float x = coord(i, xy, -xy/2);
                const float d = x*(z + 31.32f) + y*(y + 31.32f) + z*(x + 31.32f);
                const float h = fract(((x+d)+(y+d))*(z+d));
                voxels[(k*xy+j)*xy+i] = uint8_t(h*255.f + .5f);
            }
        }
    }
    glTextureSubImage3D(volume, 0, 0, 0, 0, xy, xy, depth, GL_RED, GL_UNSIGNED_BYTE, voxels.data());
}
} // namespace material_noise
