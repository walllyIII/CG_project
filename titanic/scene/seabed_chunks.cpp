#include "scene/seabed_chunks.hpp"
#include "scene/deformation.hpp"
#include "scene/geo.hpp"
#include "engine/log.hpp"
#include "engine/noise.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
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
// Chunks are rebuilt only when the resident ring shifts (the player crosses a 64 m
// chunk boundary) or when a chunk's LOD changes. Rebuilds are *progressive*: the height
// grid is filled row by row inside a small per-frame budget while the chunk keeps drawing
// its previous mesh, and the new mesh is uploaded only when complete - so a 66k-vertex
// LOD0 chunk never causes a one-frame hitch.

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
// previous mesh stays on screen until finishBuild() swaps the new one in.
struct PendingBuild {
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
void beginBuild(Chunk& ch, int lod) {
    auto pending = std::make_unique<PendingBuild>();
    pending->lod = lod;
    pending->cells = kLodCells[lod];
    pending->stride = pending->cells + 3;      // one halo vertex on every side
    pending->nextRow = 0;
    pending->height.assign((size_t)pending->stride * (size_t)pending->stride, 0.0f);
    ch.pending = std::move(pending);
    ch.dirty = true;
}

// Fills height rows until the deadline. Returns true when the whole grid is filled.
bool stepBuild(Chunk& ch, Clock::time_point deadline) {
    PendingBuild& p = *ch.pending;
    const float cell = kCellSize[p.lod];
    const float x0 = chunkMin(ch.cx);
    const float z0 = chunkMin(ch.cz);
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
void finishBuild(Chunk& ch) {
    PendingBuild& p = *ch.pending;
    const int n = p.cells;
    const int side = n + 1;
    const int stride = p.stride;
    const float cell = kCellSize[p.lod];
    const float x0 = chunkMin(ch.cx);
    const float z0 = chunkMin(ch.cz);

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

    ch.mesh.upload(mesh.vertices, mesh.indices);
    ch.triangles = (int)mesh.triangles();
    ch.lod = p.lod;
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
            if (ch->lod != lod) ch->dirty = true;
            if (ch->pending && ch->pending->lod != lod) {
                ch->pending.reset();     // LOD changed mid-build: restart at the new level
                ch->dirty = true;
            }
            desired.push_back(Desired{ch, lod, (float)ring * 1e6f + dist2});
        }
    }
    std::sort(desired.begin(), desired.end(),
              [](const Desired& a, const Desired& b) { return a.order < b.order; });

    // Progressive rebuilds: nearest chunks first, inside the frame budget. The first
    // update builds everything, so the legacy single sheet can be dropped at once.
    const Clock::time_point deadline =
        g_initialBuild ? start + std::chrono::milliseconds(4000)
                       : start + std::chrono::microseconds(kRebuildBudgetUs);
    for (Desired& d : desired) {
        Chunk& ch = *d.chunk;
        if (!ch.dirty) continue;
        if (!ch.pending) beginBuild(ch, d.lod);
        if (stepBuild(ch, deadline)) finishBuild(ch);
        if (!g_initialBuild && Clock::now() >= deadline) break;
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
    g_initialBuild = true;
    g_ready = false;
    g_listDirty = false;
    logger::info("seabed_chunks: %dx%d chunks of %.0f m around the focus, LOD %.2f / %.1f / %.0f / %.0f m, skirt %.1f m",
                 2 * kResidentRadius + 1, 2 * kResidentRadius + 1, (double)kChunkSize,
                 (double)kCellSize[0], (double)kCellSize[1], (double)kCellSize[2], (double)kCellSize[3],
                 (double)kSkirtDrop);
}

void destroy() {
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

}  // namespace seabed_chunks
