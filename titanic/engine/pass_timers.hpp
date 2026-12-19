#pragma once

#include <glad/gl.h>
#include <array>
#include <cstddef>
#include <cstdint>

// Opt-in, synchronous benchmark only. All timestamps precede the benchmark's
// existing glFinish; the interactive renderer never allocates query objects.
class PassTimers {
public:
    enum Boundary : size_t {
        Start, Shadows, Depth, Surfaces, Decals, Occlusion,
        Reflections, Water, History, Particles, Camera, Count
    };
    using Sample = std::array<double, Count - 1>;
    static constexpr const char* columns =
        ",shadow_ms,prepass_ms,surface_ms,range_decals_ms,ao_ms,ssr_ms,water_ms,taa_ms,particles_ms,post_ms";

    bool begin() {
        if (m_active) return true;
        GLint bits = 0;
        glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &bits);
        if (bits < 32) return false;
        m_mask = bits >= 64 ? UINT64_MAX : (uint64_t(1) << bits) - 1;
        glCreateQueries(GL_TIMESTAMP, Count, m_queries.data());
        m_active = true;
        return true;
    }
    void mark(Boundary i) const {
        if (m_active) glQueryCounter(m_queries[i], GL_TIMESTAMP);
    }
    Sample read() const {
        Sample out{};
        GLuint64 prev = 0;
        for (size_t i = 0; i < Count; ++i) {
            GLuint64 now = 0;
            glGetQueryObjectui64v(m_queries[i], GL_QUERY_RESULT, &now);
            if (i) out[i - 1] = double((now - prev) & m_mask) * 1e-6;
            prev = now;
        }
        return out;
    }
    void end() {
        if (m_active) glDeleteQueries(Count, m_queries.data());
        m_active = false;
    }
private:
    std::array<GLuint, Count> m_queries{};
    uint64_t m_mask = 0;
    bool m_active = false;
};
