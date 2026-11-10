#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include <vector>
#include <cstdint>

// Interleaved vertex layout shared by every opaque mesh:
//   location 0: vec3 position
//   location 1: vec3 normal
//   location 2: vec2 uv
//   location 3: float wear   (0 = intact paint, 1 = bare steel / heavy damage)
struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    float wear = 0.0f;
};

class Mesh {
public:
    Mesh() = default;
    ~Mesh() { destroy(); }
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
                GLenum mode = GL_TRIANGLES);
    void draw() const;
    void destroy();
    uint32_t indexCount() const { return m_indexCount; }
    GLuint vao() const { return m_vao; }
    bool valid() const { return m_vao != 0 && m_indexCount > 0; }
    GLenum mode() const { return m_mode; }

private:
    GLuint m_vao = 0, m_vbo = 0, m_ebo = 0;
    uint32_t m_indexCount = 0;
    GLenum m_mode = GL_TRIANGLES;
};
