#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include <vector>
#include <cstdint>

// Interleaved vertex layout shared by every opaque mesh:
//   location 0: vec3 position
//   location 1: vec3 normal
//   location 2: vec2 uv
//   location 3: float wear   (0 = old dark scale, 1 = active orange corrosion)
//   location 4: float kind   (procedural material selector, see shaders/surface.frag)
namespace surface_kind {
constexpr float kSteel = 0.0f;      // generic corroded steel
constexpr float kHull = 1.0f;       // riveted shell plating (strakes, portholes)
constexpr float kSediment = 2.0f;   // sea floor
constexpr float kRusticle = 3.0f;   // uv.y = 0 at the root .. 1 at the tip, wear = per-strand random
constexpr float kDeck = 4.0f;       // silt-covered deck plating
constexpr float kRock = 5.0f;       // boulders, coal, debris
constexpr float kVoid = 6.0f;       // openings into the dark interior (hawse pipes, shafts)
constexpr float kEmissive = 8.0f;   // light-source surfaces (lamp lenses): shader outputs radiance directly
constexpr float kSeabed = 9.0f;     // chunked-LOD seabed: sediment shading + deformation displacement
constexpr float kSuit = 10.0f;      // ADS suit/gear: dark cloth+armour, damped response to the helmet lights
constexpr float kSuitAmber = 11.0f; // warm painted accents on the rig (tool housings, bezels)
}  // namespace surface_kind

struct Vertex {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};
    float wear = 0.0f;
    float kind = 0.0f;
};

class Mesh {
public:
    Mesh() = default;
    ~Mesh() { destroy(); }
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
                GLenum mode = GL_TRIANGLES);
    // Clip-space transform includes the model matrix. Both camera and shadow
    // passes use the same conservative bounds, with independent frusta.
    void drawVisible(const glm::mat4& clipFromLocal) const;
    uint64_t uploadId() const { return m_uploadId; }
    void destroy();
    uint32_t indexCount() const { return m_indexCount; }
    GLuint vao() const { return m_vao; }
    bool valid() const { return m_vao != 0 && m_indexCount > 0; }
    GLenum mode() const { return m_mode; }

private:
    struct Bounds {
        glm::vec3 center, extent;
    };
    Bounds m_bounds{};
    std::vector<Bounds> m_batches;
    uint64_t m_uploadId = 0;
    GLuint m_vao = 0, m_vbo = 0, m_ebo = 0;
    uint32_t m_indexCount = 0;
    GLenum m_mode = GL_TRIANGLES;
};
