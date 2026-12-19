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
constexpr float kBio = 7.0f;        // small shoaling fish
constexpr float kEmissive = 8.0f;   // light-source surfaces (lamp lenses): shader outputs radiance directly
constexpr float kSeabed = 9.0f;     // chunked-LOD seabed: sediment shading + deformation displacement
constexpr float kSuit = 10.0f;      // ADS suit/gear: dark cloth+armour, damped response to the helmet lights
constexpr float kAnchor = 15.0f;    // granular cast iron under dense dark oxides
constexpr float kBrass = 19.0f;     // worked brass with exposed highlights
constexpr float kEnamel = 20.0f;    // chips and salt on porcelain
constexpr float kGarnet = 21.0f;    // dark faceted stone
constexpr float kLinen = 22.0f;     // heavy eroded textile or paper
constexpr float kMirror = 23.0f;    // silvering lost under the glass
constexpr float kSubHull = 24.0f;   // painted shell of the active recovery vehicle
constexpr float kSubFrame = 25.0f;  // marine hardware and pressure hoses
constexpr float kSubTrim = 26.0f;   // yellow warning paint
constexpr float kSubLens = 27.0f;   // navigation markers
constexpr float kPromenade = 28.0f; // liner side plating, steel with broken paint and run-off
constexpr float kKeyMetal = 30.0f;  // cut brass in the dish, hand and safe
constexpr float kLining = 31.0f;    // steel within a recess, wear controls the surviving finish
constexpr float kScale = 29.0f;     // eroded iron, uv.y runs from the root to the outer lobe
constexpr float kFurnace = 18.0f;   // distorted iron, UV in metres on the exposed boiler face
constexpr float kBronze = 17.0f;    // non-ferrous castings, instrument rims and coils
constexpr float kRail = 16.0f;      // narrow, fragile tubing
constexpr float kDrift = 13.0f;     // exposed pockets of silt on deck
constexpr float kTimber = 14.0f;    // splintered boards
constexpr float kShackle = 12.0f;   // dark cast iron, recessed tubes and chain links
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
                GLenum mode = GL_TRIANGLES, float cellSize = 0.f);

    // A worker may stage CPU-only buffers. It cannot create GL names. Moving
    // the buffers together keeps the visibility data bound to its index order.
    class Staged;
    static Staged stage(std::vector<Vertex>&& vertices, std::vector<uint32_t>&& indices);
    void upload(Staged&& data);

    // Ranges belong to one mesh, model and frustum in this frame. Reuse
    // the same selection for both the depth and colour passes.
    struct Ranges {
        std::vector<const void*> offsets;
        std::vector<GLsizei> counts;
        bool full = false;
        bool empty() const { return !full && counts.empty(); }
    };
    void draw() const;
    void select(const glm::mat4& localToClip, Ranges& out) const;
    void draw(const Ranges& ranges) const;
    void drawVisible(const glm::mat4& localToClip) const;
    uint64_t uploadId() const { return m_uploadId; }
    void destroy();
    uint32_t indexCount() const { return m_indexCount; }
    GLuint vao() const { return m_vao; }
    bool valid() const { return m_vao != 0 && m_indexCount > 0; }
    GLenum mode() const { return m_mode; }

private:
    struct Cell {
        glm::vec3 center, half;
        uint32_t first, count;
    };
    struct Bounds {
        std::vector<Cell> cells;
        Cell all{};
        void seal(const std::vector<Vertex>& vertices, const uint32_t* src, uint32_t count, uint32_t first);
        void batches(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, GLenum mode);
        void finish();
    };
    void uploadBuffers(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, GLenum mode);
    Bounds m_bounds;
    uint64_t m_uploadId = 0;
    GLuint m_vao = 0, m_vbo = 0, m_ebo = 0;
    uint32_t m_indexCount = 0;
    GLenum m_mode = GL_TRIANGLES;
};

class Mesh::Staged {
    friend class Mesh;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Bounds bounds;
public:
    size_t triangles() const { return indices.size()/3; }
};
