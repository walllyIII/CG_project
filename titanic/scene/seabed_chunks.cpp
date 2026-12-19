#include "scene/seabed_chunks.hpp"
#include "scene/startup.hpp"
#include <atomic>
#include "scene/deformation.hpp"
#include "scene/geo.hpp"
#include "engine/log.hpp"
#include "engine/noise.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <array>
#include <future>
#include <cstdlib>
#include <thread>
#include <unordered_map>
#include <vector>

// W2/M6: chunked sediment sea floor around the player.
//
// 7 x 7 chunks of 64 m stay resident around the focus point. Each chunk picks one of
// four LODs (0.25 / 0.5 / 1 / 2 m cells) from its Chebyshev ring index, and carries a
// 0.5 m skirt on all four edges so LOD boundaries never crack. Vertex height comes from
// noise::seabedHeight only: the sledge/deformation heightfield (scene/deformation.hpp)
// is applied as vertex displacement in surface.vert by the Lead; heightAt() below is the
// CPU mirror of the same ground for collision, so feet and render never disagree.
//
// Initial residency is synchronous. When a boundary is crossed, at most
// two CPU jobs compute replacement heights, normals, indices and skirts.
// The GL thread polls completed work, keeps the old level until the swap
// and never retires an in-flight job by destroying its future.

namespace seabed_chunks {
namespace {

constexpr float kChunkSize = 64.0f;
constexpr float kHalfChunk = 0.5f * kChunkSize;
constexpr int kResidentRadius = 3;                 // 7 x 7 chunks around the focus
constexpr float kDrawDistance = 224.0f;            // never draw a chunk further than this
constexpr float kSkirtDrop = 0.5f;                 // skirt depth, hides LOD cracks
constexpr int kLodCount = 4;
constexpr int kLodCells[kLodCount] = {256, 128, 64, 32};        // cells across a 64 m chunk
constexpr float kCellSize[kLodCount] = {0.25f, 0.5f, 1.0f, 2.0f};
constexpr float kSeabedKind = surface_kind::kSeabed;   // 9: sediment shading + deformation displacement
constexpr int kMaterial = material_id::kSediment;
constexpr int kRebuildBudgetUs = 2600;             // progressive rebuild budget per update

using Clock = std::chrono::steady_clock;

// One chunk being rebuilt: the height grid is filled row by row over several frames, the
// previous mesh stays on screen until publish() swaps the new one in.
struct PendingBuild {
    int cx = 0, cz = 0;
    int lod = -1;
    int cells = 0;          // cells per side
    int stride = 0;         // cells + 3 (one halo vertex each side, for normals)
    int nextRow = 0;
    std::vector<float> height;
};

struct Chunk {
    int cx = 0, cz = 0;
    int lod = -1;                       // LOD of the mesh currently uploaded, -1 = none
    Mesh mesh;
    int triangles = 0;
    bool draw = true;
    bool dirty = true;
    std::unique_ptr<PendingBuild> pending;
};

std::unordered_map<uint64_t, std::unique_ptr<Chunk>> g_chunks;
std::vector<DrawItem> g_items;
unsigned g_revision = 0;
bool g_ready = false;
bool g_initialBuild = true;
bool g_listDirty = false;

uint64_t chunkKey(int cx, int cz) {
    return ((uint64_t)(uint32_t)cx << 32) | (uint64_t)(uint32_t)cz;
}
float chunkMin(int c) { return (float)c * kChunkSize - kHalfChunk; }

// ---------------------------------------------------------------------------
// progressive build: fill the height grid a row at a time
// ---------------------------------------------------------------------------
std::unique_ptr<PendingBuild> newGrid(int cx, int cz, int lod) {
    auto pending = std::make_unique<PendingBuild>();
    pending->cx = cx;
    pending->cz = cz;
    pending->lod = lod;
    pending->cells = kLodCells[lod];
    pending->stride = pending->cells + 3;      // one halo vertex on every side
    pending->nextRow = 0;
    pending->height.assign((size_t)pending->stride * (size_t)pending->stride, 0.0f);
    return pending;
}

// Fills height rows until the deadline. Returns true when the whole grid is filled.
bool stepBuild(PendingBuild& p, Clock::time_point deadline) {
    const float cell = kCellSize[p.lod];
    const float x0 = chunkMin(p.cx);
    const float z0 = chunkMin(p.cz);
    const int stride = p.stride;
    while (p.nextRow < stride) {
        const int i = p.nextRow;
        const float z = z0 + ((float)i - 1.0f) * cell;
        float* row = p.height.data() + (size_t)i * (size_t)stride;
        for (int j = 0; j < stride; ++j) {
            const float x = x0 + ((float)j - 1.0f) * cell;
            row[j] = noise::seabedHeight(x, z);      // GPU adds the deformation displacement
        }
        ++p.nextRow;
        if (Clock::now() >= deadline) break;
    }
    return p.nextRow >= stride;
}

// Builds the mesh from the completed height grid: vertices with finite-difference normals,
// one skirt ring per chunk edge, then upload and swap.
MeshData makeMesh(const PendingBuild& p) {
    const int n = p.cells;
    const int side = n + 1;
    const int stride = p.stride;
    const float cell = kCellSize[p.lod];
    const float x0 = chunkMin(p.cx);
    const float z0 = chunkMin(p.cz);

    MeshData mesh;
    mesh.vertices.reserve((size_t)side * (size_t)side + (size_t)4 * (size_t)side);
    mesh.indices.reserve((size_t)n * (size_t)n * 6 + (size_t)n * 24);

    for (int iz = 0; iz <= n; ++iz) {
        const float z = z0 + (float)iz * cell;
        for (int ix = 0; ix <= n; ++ix) {
            const float x = x0 + (float)ix * cell;
            const size_t hi = (size_t)iz + 1;
            const size_t hj = (size_t)ix + 1;
            const float* base = p.height.data();
            const float* row = base + hi * (size_t)stride;
            const float hL = row[hj - 1];
            const float hR = row[hj + 1];
            const float hD = base[(size_t)stride * (size_t)(hi - 1) + hj];
            const float hU = base[(size_t)stride * (size_t)(hi + 1) + hj];
            Vertex v;
            v.position = glm::vec3(x, row[hj], z);
            v.normal = glm::normalize(glm::vec3(hL - hR, 2.0f * cell, hD - hU));
            v.uv = glm::vec2(x, z);   // world metres; the shader triplanars from world pos
            v.wear = 0.0f;
            v.kind = kSeabedKind;
            mesh.vertices.push_back(v);
        }
    }
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            // An intact hold wall separates the silt *inside* the hold
            // from the open seabed. All LODs skip cells intersecting the
            // closed box at stations 40..60. Its own floor, crates and
            // sediment are drawn by interior_cargo, below sea-floor level.
            const float x=x0+ix*cell, z=z0+iz*cell;
            if (x<5.8f && x+cell>-5.8f && z<54.21f && z+cell>33.79f) continue;
            const uint32_t i0 = (uint32_t)(iz * side + ix);
            const uint32_t i1 = i0 + 1u;
            const uint32_t i2 = i0 + (uint32_t)side;
            const uint32_t i3 = i2 + 1u;
            // CCW seen from +Y: front-face culling keeps the top surface visible.
            mesh.indices.insert(mesh.indices.end(), {i0, i2, i1, i1, i2, i3});
        }
    }

    // Skirts: duplicate each edge row 0.5 m lower and join it with quads facing outward, so
    // a crack against a coarser neighbour always has a wall behind it. Four strips only.
    mesh.kind = kSeabedKind;
    auto emitSkirt = [&](const std::vector<uint32_t>& top, const glm::vec3& outward) {
        std::vector<uint32_t> bottom(top.size());
        for (size_t k = 0; k < top.size(); ++k) {
            Vertex v = mesh.vertices[top[k]];
            v.position.y -= kSkirtDrop;
            v.normal = outward;
            bottom[k] = (uint32_t)mesh.vertices.size();
            mesh.vertices.push_back(v);
        }
        for (size_t k = 0; k + 1 < top.size(); ++k) {
            geo::quadFacing(mesh, mesh.vertices[top[k]], mesh.vertices[top[k + 1]],
                            mesh.vertices[bottom[k + 1]], mesh.vertices[bottom[k]], outward);
        }
    };
    std::vector<uint32_t> edge;
    edge.resize((size_t)side);
    for (int ix = 0; ix <= n; ++ix) edge[(size_t)ix] = (uint32_t)ix;                       // z min
    emitSkirt(edge, glm::vec3(0.0f, 0.0f, -1.0f));
    for (int ix = 0; ix <= n; ++ix) edge[(size_t)ix] = (uint32_t)(n * side + ix);          // z max
    emitSkirt(edge, glm::vec3(0.0f, 0.0f, 1.0f));
    for (int iz = 0; iz <= n; ++iz) edge[(size_t)iz] = (uint32_t)(iz * side);              // x min
    emitSkirt(edge, glm::vec3(-1.0f, 0.0f, 0.0f));
    for (int iz = 0; iz <= n; ++iz) edge[(size_t)iz] = (uint32_t)(iz * side + n);          // x max
    emitSkirt(edge, glm::vec3(1.0f, 0.0f, 0.0f));

    return mesh;
}

Mesh::Staged stage(MeshData&& mesh) {
    return Mesh::stage(std::move(mesh.vertices),std::move(mesh.indices));
}

void publish(Chunk& ch, int lod, Mesh::Staged&& mesh) {
    ch.triangles = int(mesh.triangles());
    ch.mesh.upload(std::move(mesh));
    ch.lod = lod;
    ch.dirty = false;
    ch.pending.reset();
    g_listDirty = true;
}

// ---------------------------------------------------------------------------
// resident set / LOD selection
// ---------------------------------------------------------------------------
struct Desired {
    Chunk* chunk = nullptr;
    int lod = 0;
    float order = 0.0f;     // sort key: ring first, then squared distance
};

// Jobs never own a Chunk pointer, GL object or reference to the resident set.
// Even teleporting and immediately returning cannot install a stale LOD.
MeshData bake(int x, int z, int lod) {
    auto grid = newGrid(x,z,lod);
    stepBuild(*grid, Clock::time_point::max());
    return makeMesh(*grid);
}
struct Job {
    int x=0, z=0, lod=-1;
    std::future<Mesh::Staged> result;
    bool matches(const Chunk& c, int level) const {
        return result.valid() && x==c.cx && z==c.cz && lod==level;
    }
};
std::array<Job,2> jobs;
int workers=0;
int workerCount() {
    const auto cores = std::thread::hardware_concurrency();
    int n = cores<2 ? 0 : cores<6 ? 1 : 2;
    if(const auto* arg=std::getenv("TITANIC_STREAM_THREADS"))
        if(arg[0]>='0' && arg[0]<='2' && !arg[1]) n=arg[0]-'0';
    return n;
}
// The initial 7x7 set must be complete before the first frame. Visit
// near tiles first, write to disjoint slots, then publish in draw order.
void primeGrid(const std::vector<Desired>& targets) {
    std::vector<Mesh::Staged> meshes(targets.size());
    std::atomic<size_t> next{0};
    auto buildNext=[&] {
        for (;;) {
            const size_t i=next.fetch_add(1,std::memory_order_relaxed);
            if(i>=targets.size())return;
            const auto& d=targets[i];
            meshes[i]=stage(bake(d.chunk->cx,d.chunk->cz,d.lod));
        }
    };
    std::vector<std::future<void>> jobsAtStart;
    for(unsigned i=0;i<startup::workers();++i)
        jobsAtStart.push_back(startup::prepare(i,buildNext));
    buildNext();
    for(auto& done:jobsAtStart)done.get();
    for(size_t i=0;i<targets.size();++i) {
        const auto& d=targets[i];
        publish(*d.chunk,d.lod,std::move(meshes[i]));
        meshes[i]={};
    }
}
void receive(const std::vector<Desired>& targets,Clock::time_point deadline) {
    for(auto& job:jobs) {
        if(!job.result.valid() ||
           job.result.wait_for(std::chrono::seconds(0))!=std::future_status::ready)continue;
        // Check today's coordinates and level before consuming the future.
        Chunk* match=nullptr;
        for(const auto& d:targets) {
            if(d.chunk->dirty && job.matches(*d.chunk,d.lod)) {
                match=d.chunk;
                break;
            }
        }
        try {
            auto mesh=job.result.get();
            if(match)publish(*match,job.lod,std::move(mesh));
        } catch(const std::exception& e) {
            logger::warn("seabed CPU job: %s. Resuming progressive builds.",e.what());
            workers=0;
        }
        if(Clock::now()>=deadline)break;
    }
}
bool queueBuild(const Chunk& ch,int lod) {
    for(const auto& job:jobs)if(job.matches(ch,lod))return true;
    for(int i=0;i<workers;++i) {
        auto& job=jobs[size_t(i)];
        if(job.result.valid())continue;
        job.x=ch.cx;job.z=ch.cz;job.lod=lod;
        try {
            job.result=std::async(std::launch::async,[](int x,int z,int level) {
                return stage(bake(x,z,level));
            },ch.cx,ch.cz,lod);
        } catch(const std::system_error& e) {
            logger::warn("seabed worker: %s. Resuming progressive builds.",e.what());
            workers=0;
            return false;
        }
        return true;
    }
    return workers>0; // both slots busy: defer this request until the next frame
}

void rebuildItems() {
    g_items.clear();
    std::vector<uint64_t> keys;
    keys.reserve(g_chunks.size());
    for (const auto& entry : g_chunks) keys.push_back(entry.first);
    std::sort(keys.begin(), keys.end());
    for (uint64_t key : keys) {
        Chunk& ch = *g_chunks[key];
        if (ch.lod < 0 || !ch.mesh.valid() || !ch.draw) continue;
        g_items.push_back(DrawItem{&ch.mesh, glm::mat4(1.0f), kMaterial, false});
    }
    g_listDirty = false;
    ++g_revision;   // LOD swaps bump this even when the item count is unchanged
}

}  // namespace

// ---------------------------------------------------------------------------
// per-frame streaming (public: called every frame by Scene)
// ---------------------------------------------------------------------------
void update(const glm::vec3& focus) {
    const Clock::time_point start = Clock::now();
    const int c0x = (int)std::floor((focus.x + kHalfChunk) / kChunkSize);
    const int c0z = (int)std::floor((focus.z + kHalfChunk) / kChunkSize);

    // Drop chunks that fell out of the 7 x 7 window; their GL meshes go with them.
    {
        std::vector<uint64_t> dead;
        for (const auto& entry : g_chunks) {
            const Chunk& ch = *entry.second;
            if (std::abs(ch.cx - c0x) > kResidentRadius || std::abs(ch.cz - c0z) > kResidentRadius) {
                dead.push_back(entry.first);
            }
        }
        for (uint64_t key : dead) {
            g_chunks.erase(key);
            g_listDirty = true;
        }
    }

    // Desired resident set: ring 0 -> LOD0, ring 1 -> LOD1, ring 2 -> LOD2, ring 3 -> LOD3.
    std::vector<Desired> desired;
    desired.reserve((size_t)(2 * kResidentRadius + 1) * (size_t)(2 * kResidentRadius + 1));
    for (int dz = -kResidentRadius; dz <= kResidentRadius; ++dz) {
        for (int dx = -kResidentRadius; dx <= kResidentRadius; ++dx) {
            const int cx = c0x + dx;
            const int cz = c0z + dz;
            const int ring = std::max(std::abs(dx), std::abs(dz));
            const int lod = std::min(ring, kLodCount - 1);
            const float minX = chunkMin(cx);
            const float minZ = chunkMin(cz);
            // Nearest-point distance to the focus: only used for the far cull.
            const float ddx = std::max(0.0f, std::max(minX - focus.x, focus.x - (minX + kChunkSize)));
            const float ddz = std::max(0.0f, std::max(minZ - focus.z, focus.z - (minZ + kChunkSize)));
            const float dist2 = ddx * ddx + ddz * ddz;
            const bool draw = dist2 <= kDrawDistance * kDrawDistance;
            const uint64_t key = chunkKey(cx, cz);
            auto it = g_chunks.find(key);
            Chunk* ch = nullptr;
            if (it == g_chunks.end()) {
                auto owned = std::make_unique<Chunk>();
                ch = owned.get();
                ch->cx = cx;
                ch->cz = cz;
                ch->lod = -1;
                ch->dirty = true;
                g_chunks.emplace(key, std::move(owned));
                g_listDirty = true;
            } else {
                ch = it->second.get();
            }
            if (ch->draw != draw) {
                ch->draw = draw;
                g_listDirty = true;
            }
            ch->dirty = ch->lod != lod;
            if (ch->pending && ch->pending->lod != lod) {
                ch->pending.reset();     // The previous mesh may already match again.
            }
            desired.push_back(Desired{ch, lod, (float)ring * 1e6f + dist2});
        }
    }
    std::sort(desired.begin(), desired.end(),
              [](const Desired& a, const Desired& b) { return a.order < b.order; });

    if(g_initialBuild && workers>0 && startup::workers()>0)primeGrid(desired);

    // On a large camera cut, seed newly exposed *near* tiles with a
    // coarse mesh. Normal movement only adds distant cells in ring 3.
    if(!g_initialBuild)for(const auto& d:desired) {
        Chunk& ch=*d.chunk;
        if(ch.lod<0 && d.lod<=1) {
            publish(ch,kLodCount-1,stage(bake(ch.cx,ch.cz,kLodCount-1)));
            ch.dirty=true;
        }
    }
    const auto deadline = g_initialBuild ? Clock::time_point::max()
                                          : start+std::chrono::microseconds(kRebuildBudgetUs);
    receive(desired, deadline);
    for(const auto& d:desired) {
        Chunk& ch=*d.chunk;
        if(!ch.dirty)continue;
        if(!g_initialBuild && queueBuild(ch,d.lod))continue;
        // First update and low-core fallback. A synchronous job is allowed
        // to span frames if a worker could not be started.
        if(Clock::now()>=deadline)break;
        if(!ch.pending)ch.pending=newGrid(ch.cx,ch.cz,d.lod);
        if(stepBuild(*ch.pending,deadline))publish(ch,d.lod,stage(makeMesh(*ch.pending)));
    }
    g_initialBuild = false;

    if (g_listDirty) rebuildItems();

    // ready() = the chunk mesh has replaced the legacy sheet (all resident chunks built).
    if (!g_ready) {
        bool complete = !g_items.empty();
        for (const Desired& d : desired) {
            if (d.chunk->lod != d.lod) {
                complete = false;
                break;
            }
        }
        if (complete) {
            g_ready = true;
            g_revision++;
            int counts[kLodCount] = {0, 0, 0, 0};
            int tris = 0;
            for (const auto& entry : g_chunks) {
                const Chunk& ch = *entry.second;
                if (ch.lod >= 0) ++counts[ch.lod];
                tris += ch.triangles;
            }
            logger::info("seabed_chunks: %zu chunks resident, %d tris (LOD0 %d / LOD1 %d / LOD2 %d / LOD3 %d)",
                         g_chunks.size(), tris, counts[0], counts[1], counts[2], counts[3]);
        }
    }
}

// ---------------------------------------------------------------------------
// rest of the public API
// ---------------------------------------------------------------------------
void build() {
    destroy();
    workers=workerCount();
    logger::info("seabed_chunks: %d CPU streaming slots",workers);
    g_initialBuild = true;
    g_ready = false;
    g_listDirty = false;
    logger::info("seabed_chunks: %dx%d chunks of %.0f m around the focus, LOD %.2f / %.1f / %.0f / %.0f m, skirt %.1f m",
                 2 * kResidentRadius + 1, 2 * kResidentRadius + 1, (double)kChunkSize,
                 (double)kCellSize[0], (double)kCellSize[1], (double)kCellSize[2], (double)kCellSize[3],
                 (double)kSkirtDrop);
}

void destroy() {
    for(auto& job:jobs)job=Job{}; // join outstanding jobs only at shutdown
    g_chunks.clear();      // Mesh destructors free the GL buffers
    g_items.clear();
    g_ready = false;
    g_initialBuild = true;
    g_listDirty = false;
    ++g_revision;
}

const std::vector<DrawItem>& items() { return g_items; }

unsigned revision() { return g_revision; }

float heightAt(float x, float z) {
    // CPU side of the ground: identical to collision::groundHeight (deformation module).
    return deformation::heightAt(x, z);
}

bool ready() { return g_ready; }

// Deliberately churn the resident window faster than a large grid can
// finish. Run only on request, with a real GL context, after scene build.
bool verifyStreaming() {
    const glm::vec3 a(19,13,95.87f), b(19,13,96.16f), c(-90,3,400);
    const glm::vec3 route[]={a,b,a,b,c,a,c,{-19,7,-165},b,a,b};
    int checks=0;
    for(auto point:route) {
        update(point);
        int cx=int(std::floor((point.x+kHalfChunk)/kChunkSize));
        int cz=int(std::floor((point.z+kHalfChunk)/kChunkSize));
        for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i) {
            auto p=g_chunks.find(chunkKey(cx+i,cz+j));
            if(p==g_chunks.end() || !p->second->mesh.valid())return false;
            ++checks;
        }
    }
    auto end=Clock::now()+std::chrono::seconds(15);
    for(;;) {
        update(b);
        bool finished=true;
        for(const auto& p:g_chunks)if(p.second->dirty)finished=false;
        for(const auto& job:jobs)if(job.result.valid())finished=false;
        if(finished)break;
        if(Clock::now()>end)return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    size_t vertices=0, triangles=0;
    for(const auto& p:g_chunks) {
        const Chunk& ch=*p.second;
        const int lod=std::max(std::abs(ch.cx),std::abs(ch.cz-2));
        if(ch.lod!=lod || !ch.mesh.valid() || ch.pending)return false;
        // Compare the published VBO and EBO with a synchronous reconstruction.
        const auto expected=bake(ch.cx,ch.cz,lod);
        if(ch.mesh.indexCount()!=expected.indices.size())return false;
        std::vector<Vertex> v(expected.vertices.size());
        std::vector<uint32_t> idx(expected.indices.size());
        GLint vb=0,eb=0;
        glGetVertexArrayIndexediv(ch.mesh.vao(),0,GL_VERTEX_BINDING_BUFFER,&vb);
        glGetVertexArrayiv(ch.mesh.vao(),GL_ELEMENT_ARRAY_BUFFER_BINDING,&eb);
        if(!vb || !eb)return false;
        glGetNamedBufferSubData(GLuint(vb),0,GLsizeiptr(v.size()*sizeof(Vertex)),v.data());
        glGetNamedBufferSubData(GLuint(eb),0,GLsizeiptr(idx.size()*sizeof(uint32_t)),idx.data());
        if(idx!=expected.indices)return false;
        for(size_t j=0;j<v.size();++j) {
            const auto& e=expected.vertices[j];
            if(v[j].position!=e.position || v[j].normal!=e.normal || v[j].uv!=e.uv ||
               v[j].wear!=e.wear || v[j].kind!=e.kind)return false;
        }
        vertices+=v.size();triangles+=idx.size()/3;
    }
    if(g_chunks.size()!=49 || !g_ready || glGetError()!=GL_NO_ERROR)return false;
    logger::info("[route] SUCCESS streaming: %d slots, %d near tiles, %zu settled grids, %zu vertices, %zu triangles",
                 workers,checks,g_chunks.size(),vertices,triangles);
    return true;
}


}  // namespace seabed_chunks
