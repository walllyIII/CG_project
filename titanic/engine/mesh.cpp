#include "engine/mesh.hpp"

namespace {
// Keep contiguous index ranges so equal-depth surfaces retain their draw order.
constexpr uint32_t kBatchIndices = 512 * 3;
}

void Mesh::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, GLenum mode) {
    destroy();
    m_mode = mode;
    if (vertices.empty() || indices.empty()) return;
    m_indexCount = (uint32_t)indices.size();
    static uint64_t nextUploadId = 0;  // GL uploads run on the render thread
    m_uploadId = ++nextUploadId;

    glm::vec3 lo = vertices.front().position, hi = lo;
    const bool partition = mode == GL_TRIANGLES && m_indexCount > 2 * kBatchIndices;
    const uint32_t stride = partition ? kBatchIndices : m_indexCount;
    for (uint32_t first = 0; first < m_indexCount; first += stride) {
        glm::vec3 a = vertices[indices[first]].position, b = a;
        bool seabed = false;
        const uint32_t end = std::min(m_indexCount, first + stride);
        for (uint32_t j = first; j < end; ++j) {
            const Vertex& v = vertices[indices[j]];
            a = glm::min(a, v.position);
            b = glm::max(b, v.position);
            seabed |= v.kind == surface_kind::kSeabed;
        }
        if (seabed) a.y -= 0.40f;  // maximum displacement in surface.vert
        if (partition) m_batches.push_back({(a + b) * 0.5f, (b - a) * 0.5f});
        lo = glm::min(lo, a);
        hi = glm::max(hi, b);
    }
    m_bounds = {(lo + hi) * 0.5f, (hi - lo) * 0.5f};

    glCreateVertexArrays(1, &m_vao);
    glCreateBuffers(1, &m_vbo);
    glCreateBuffers(1, &m_ebo);

    glNamedBufferData(m_vbo, (GLsizeiptr)(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);
    glNamedBufferData(m_ebo, (GLsizeiptr)(indices.size() * sizeof(uint32_t)), indices.data(), GL_STATIC_DRAW);

    glVertexArrayVertexBuffer(m_vao, 0, m_vbo, 0, sizeof(Vertex));
    glVertexArrayElementBuffer(m_vao, m_ebo);

    glEnableVertexArrayAttrib(m_vao, 0);
    glVertexArrayAttribFormat(m_vao, 0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, position));
    glVertexArrayAttribBinding(m_vao, 0, 0);
    glEnableVertexArrayAttrib(m_vao, 1);
    glVertexArrayAttribFormat(m_vao, 1, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, normal));
    glVertexArrayAttribBinding(m_vao, 1, 0);
    glEnableVertexArrayAttrib(m_vao, 2);
    glVertexArrayAttribFormat(m_vao, 2, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv));
    glVertexArrayAttribBinding(m_vao, 2, 0);
    glEnableVertexArrayAttrib(m_vao, 3);
    glVertexArrayAttribFormat(m_vao, 3, 1, GL_FLOAT, GL_FALSE, offsetof(Vertex, wear));
    glVertexArrayAttribBinding(m_vao, 3, 0);
    glEnableVertexArrayAttrib(m_vao, 4);
    glVertexArrayAttribFormat(m_vao, 4, 1, GL_FLOAT, GL_FALSE, offsetof(Vertex, kind));
    glVertexArrayAttribBinding(m_vao, 4, 0);
}

void Mesh::drawVisible(const glm::mat4& clipFromLocal) const {
    if (!valid()) return;
    // OpenGL clip inequalities -w <= x,y,z <= w, in mesh-local coordinates.
    const glm::mat4 r = glm::transpose(clipFromLocal);
    const glm::vec4 planes[] = {r[3]+r[0], r[3]-r[0], r[3]+r[1], r[3]-r[1], r[3]+r[2], r[3]-r[2]};
    auto outside = [](const glm::vec4& plane, const Bounds& box) {
        const glm::vec3 n(plane);
        return glm::dot(n, box.center) + plane.w + glm::dot(glm::abs(n), box.extent) < -0.0001f;
    };
    for (const auto& plane : planes) if (outside(plane, m_bounds)) return;
    glBindVertexArray(m_vao);
    uint32_t first = 0;
    auto drawUntil = [&](uint32_t end) {
        if (end > first) {
            glDrawElements(m_mode, (GLsizei)(end - first), GL_UNSIGNED_INT,
                           reinterpret_cast<const void*>((uintptr_t)first * sizeof(uint32_t)));
        }
    };
    // Merge adjacent visible batches into one draw. Small meshes use one draw.
    uint32_t offset = 0;
    for (const Bounds& box : m_batches) {
        for (const auto& plane : planes) {
            if (!outside(plane, box)) continue;
            drawUntil(offset);
            first = offset + kBatchIndices;
            break;
        }
        offset += kBatchIndices;
    }
    drawUntil(m_indexCount);
}

void Mesh::destroy() {
    if (m_ebo) { glDeleteBuffers(1, &m_ebo); m_ebo = 0; }
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    m_indexCount = 0;
    m_batches.clear();
}
