#include "engine/mesh.hpp"
#include "engine/log.hpp"
#include <array>
#include <cstdlib>
#include <map>

namespace {
// Keep contiguous index ranges so equal-depth surfaces retain their draw order.
constexpr uint32_t kBatchIndices = 512 * 3;
}

void Mesh::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, GLenum mode, float cellSize) {
    destroy();
    m_mode = mode;
    if (vertices.empty() || indices.empty()) return;
    m_indexCount = (uint32_t)indices.size();
    static uint64_t nextUploadId = 0;  // GL uploads run on the render thread
    m_uploadId = ++nextUploadId;

    glm::vec3 boundsMin = vertices[indices.front()].position, boundsMax = boundsMin;
    std::vector<uint32_t> ordered;
    auto seal = [&](const uint32_t* src,size_t count,uint32_t first) {
        glm::vec3 lo(1e20f), hi(-1e20f);
        for(size_t i=0; i<count; ++i) {
            auto p=vertices[src[i]].position;
            lo=glm::min(lo,p); hi=glm::max(hi,p);
        }
        boundsMin = glm::min(boundsMin, lo);
        boundsMax = glm::max(boundsMax, hi);
        // Also covers the 40 cm seabed deformation and swimming tail displacement.
        m_cells.push_back({(lo+hi)*.5f,(hi-lo)*.5f+glm::vec3(.48f),first,uint32_t(count)});
    };
    if(cellSize>0 && mode==GL_TRIANGLES && indices.size()%3==0) {
        std::map<std::array<int,3>,std::vector<uint32_t>> bins;
        for(size_t i=0;i<indices.size();i+=3) {
            auto centroid=(vertices[indices[i]].position+vertices[indices[i+1]].position+
                           vertices[indices[i+2]].position)/(cellSize*3.f);
            auto p=glm::ivec3(glm::floor(centroid));
            auto& bin=bins[{p.z,p.x,p.y}];
            bin.insert(bin.end(),indices.data()+i,indices.data()+i+3);
        }
        ordered.reserve(indices.size());
        for(const auto& b:bins) {
            const auto& bin=b.second;
            seal(bin.data(),bin.size(),uint32_t(ordered.size()));
            ordered.insert(ordered.end(),bin.begin(),bin.end());
        }
        logger::info("visibility: %zu cells, %zu triangles",m_cells.size(),ordered.size()/3);
    } else {
        // Preserve the submit order of the team's 512-triangle batches on
        // unbinned meshes (rooms, streamed seabed and dynamic objects).
        const uint32_t stride = mode == GL_TRIANGLES && m_indexCount > 2 * kBatchIndices
                              ? kBatchIndices : m_indexCount;
        for (uint32_t first = 0; first < m_indexCount; first += stride)
            seal(indices.data() + first, std::min(stride, m_indexCount - first), first);
    }
    m_bounds = {(boundsMin + boundsMax) * .5f, (boundsMax - boundsMin) * .5f + glm::vec3(.48f), 0, m_indexCount};
    glCreateVertexArrays(1, &m_vao);
    glCreateBuffers(1, &m_vbo);
    glCreateBuffers(1, &m_ebo);

    glNamedBufferData(m_vbo, (GLsizeiptr)(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);
    glNamedBufferData(m_ebo, (GLsizeiptr)(indices.size() * sizeof(uint32_t)), ordered.empty()?indices.data():ordered.data(), GL_STATIC_DRAW);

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

void Mesh::draw() const {
    if (!valid()) return;
    glBindVertexArray(m_vao);
    glDrawElements(m_mode, (GLsizei)m_indexCount, GL_UNSIGNED_INT, nullptr);
}

void Mesh::drawVisible(const glm::mat4& localToClip) const {
    if (!valid()) return;
    static const bool bypass=[] {
        const char* e=std::getenv("TITANIC_CULL");
        return e && e[0]=='0';
    }();
    if (bypass || m_cells.empty()) { draw();return; }
    // OpenGL clip half-spaces in object space, valid for lamp views too.
    glm::mat4 rows=glm::transpose(localToClip);
    std::array<glm::vec4,6> planes;
    for(int axis=0;axis<3;++axis) {
        planes[axis*2]=rows[3]+rows[axis];
        planes[axis*2+1]=rows[3]-rows[axis];
    }
    auto visible=[&](const Cell& cell) {
        for(const auto& p:planes) {
            if(glm::dot(glm::vec3(p),cell.center)+p.w+glm::dot(glm::abs(glm::vec3(p)),cell.half)<-1e-4f)
                return false;
        }
        return true;
    };
    if (!visible(m_bounds)) return;
    if (m_cells.size()==1) {
        draw();
        return;
    }
    // Gather consecutive runs into a single submission for this mesh.
    thread_local std::vector<const void*> offsets;
    thread_local std::vector<GLsizei> counts;
    offsets.clear(); counts.clear();
    uint32_t end=0;
    for (const auto& cell:m_cells) {
        if(!visible(cell)) continue;
        if (!counts.empty() && cell.first==end) counts.back()+=GLsizei(cell.count);
        else {
            offsets.push_back(reinterpret_cast<const void*>(uintptr_t(cell.first)*sizeof(uint32_t)));
            counts.push_back(GLsizei(cell.count));
        }
        end=cell.first+cell.count;
    }
    if(!counts.empty()) {
        glBindVertexArray(m_vao);
        glMultiDrawElements(m_mode,counts.data(),GL_UNSIGNED_INT,offsets.data(),GLsizei(counts.size()));
    }
}

void Mesh::destroy() {
    m_cells.clear();
    if (m_ebo) { glDeleteBuffers(1, &m_ebo); m_ebo = 0; }
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    m_indexCount = 0;
    m_uploadId = 0;
}
