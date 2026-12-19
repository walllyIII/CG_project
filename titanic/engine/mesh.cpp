#include "engine/mesh.hpp"
#include "engine/log.hpp"
#include <array>
#include <cstdlib>
#include <map>
#include <utility>
#include <algorithm>

namespace {
// Keep contiguous index ranges so equal-depth surfaces retain their draw order.
constexpr uint32_t kBatchIndices = 512 * 3;
}

// Most cells are rigid. Only scrolling fish tails and the sediment
// displacement field can move beyond the CPU-side vertex bounds.
void Mesh::Bounds::seal(const std::vector<Vertex>& vertices, const uint32_t* src, uint32_t count, uint32_t first) {
    glm::vec3 lo(1e20f), hi(-1e20f);
    glm::vec3 pad(.003f);
    for(uint32_t i=0; i<count; ++i) {
        const auto& v=vertices[src[i]];
        lo=glm::min(lo,v.position); hi=glm::max(hi,v.position);
        if(v.kind==surface_kind::kSeabed || v.kind>=32.f) pad.y=.48f;
        if(v.kind==surface_kind::kBio) {
            float t=std::max(0.f,.34f-v.position.z);
            pad.x=std::max(pad.x,.125f*t*t+.003f);
        }
    }
    cells.push_back({(lo+hi)*.5f,(hi-lo)*.5f+pad,first,count});
}

void Mesh::Bounds::finish() {
    if(cells.empty()) {all={};return;}
    glm::vec3 lo(1e20f),hi(-1e20f);
    for(const auto& c:cells) {
        lo=glm::min(lo,c.center-c.half);
        hi=glm::max(hi,c.center+c.half);
    }
    all={(hi+lo)*.5f,(hi-lo)*.5f+glm::vec3(.001f),0,cells.back().first+cells.back().count};
}
void Mesh::Bounds::batches(const std::vector<Vertex>& vertices,const std::vector<uint32_t>& indices,GLenum mode) {
    cells.clear();
    const auto count=uint32_t(indices.size());
    if(!count || vertices.empty()){all={};return;}
    const uint32_t stride=mode==GL_TRIANGLES && count>2*kBatchIndices ? kBatchIndices : count;
    cells.reserve((count+stride-1)/stride);
    for(uint32_t first=0;first<count;first+=stride)
        seal(vertices,indices.data()+first,std::min(stride,count-first),first);
    finish();
}

Mesh::Staged Mesh::stage(std::vector<Vertex>&& vertices,std::vector<uint32_t>&& indices) {
    Staged data;
    data.vertices=std::move(vertices);
    data.indices=std::move(indices);
    data.bounds.batches(data.vertices,data.indices,GL_TRIANGLES);
    return data;
}
void Mesh::upload(Staged&& data) {
    destroy();
    m_bounds=std::move(data.bounds);
    uploadBuffers(data.vertices,data.indices,GL_TRIANGLES);
}
void Mesh::upload(const std::vector<Vertex>& vertices,const std::vector<uint32_t>& indices,GLenum mode,float cellSize) {
    destroy();
    if(vertices.empty() || indices.empty())return;
    if(cellSize>0 && mode==GL_TRIANGLES && indices.size()%3==0) {
        std::map<std::array<int,3>,std::vector<uint32_t>> bins;
        for(size_t i=0;i<indices.size();i+=3) {
            auto centroid=(vertices[indices[i]].position+vertices[indices[i+1]].position+
                           vertices[indices[i+2]].position)/(cellSize*3.f);
            auto p=glm::ivec3(glm::floor(centroid));
            auto& bin=bins[{p.z,p.x,p.y}];
            bin.insert(bin.end(),indices.data()+i,indices.data()+i+3);
        }
        std::vector<uint32_t> ordered;
        ordered.reserve(indices.size());
        for(const auto& b:bins) {
            const auto& bin=b.second;
            m_bounds.seal(vertices,bin.data(),uint32_t(bin.size()),uint32_t(ordered.size()));
            ordered.insert(ordered.end(),bin.begin(),bin.end());
        }
        logger::info("visibility: %zu cells, %zu triangles",m_bounds.cells.size(),ordered.size()/3);
        m_bounds.finish();
        uploadBuffers(vertices,ordered,mode);
    } else {
        m_bounds.batches(vertices,indices,mode);
        uploadBuffers(vertices,indices,mode);
    }
}

void Mesh::uploadBuffers(const std::vector<Vertex>& vertices,const std::vector<uint32_t>& indices,GLenum mode) {
    m_mode = mode;
    if (vertices.empty() || indices.empty()) return;
    m_indexCount = (uint32_t)indices.size();
    static uint64_t nextUploadId = 0;  // GL uploads run on the render thread
    m_uploadId = ++nextUploadId;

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

void Mesh::draw() const {
    if (!valid()) return;
    glBindVertexArray(m_vao);
    glDrawElements(m_mode, (GLsizei)m_indexCount, GL_UNSIGNED_INT, nullptr);
}

void Mesh::select(const glm::mat4& localToClip,Ranges& out) const {
    out.offsets.clear();
    out.counts.clear();
    out.full=false;
    if(!valid())return;
    static const bool bypass=[] {
        const char* e=std::getenv("TITANIC_CULL");
        return e && e[0]=='0';
    }();
    if (bypass || m_bounds.cells.empty()) {out.full=true;return; }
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
    if(!visible(m_bounds.all))return;
    if(m_bounds.cells.size()==1) {out.full=true;return;}
    auto& counts=out.counts;
    auto& offsets=out.offsets;
    uint32_t end=0;
    for (const auto& cell:m_bounds.cells) {
        if(!visible(cell)) continue;
        if (!counts.empty() && cell.first==end) counts.back()+=GLsizei(cell.count);
        else {
            offsets.push_back(reinterpret_cast<const void*>(uintptr_t(cell.first)*sizeof(uint32_t)));
            counts.push_back(GLsizei(cell.count));
        }
        end=cell.first+cell.count;
    }
    if(counts.size()==1 && uint32_t(counts.front())==m_indexCount)out.full=true;
}

void Mesh::draw(const Ranges& ranges) const {
    if(ranges.full)draw();
    else if(!ranges.counts.empty()) {
        glBindVertexArray(m_vao);
        glMultiDrawElements(m_mode,ranges.counts.data(),GL_UNSIGNED_INT,
                            ranges.offsets.data(),GLsizei(ranges.counts.size()));
    }
}

void Mesh::drawVisible(const glm::mat4& localToClip) const {
    thread_local Ranges scratch;
    select(localToClip,scratch);
    draw(scratch);
}

void Mesh::destroy() {
    m_bounds.cells.clear();
    m_bounds.all={};
    if (m_ebo) { glDeleteBuffers(1, &m_ebo); m_ebo = 0; }
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    m_indexCount = 0;
    m_uploadId = 0;
}
