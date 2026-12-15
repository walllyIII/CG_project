#pragma once
#include "engine/mesh.hpp"
#include <vector>
#include <cstdint>

// CPU-side mesh produced by the procedural builders, uploaded once at scene build.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    // Material selector stamped on every vertex emitted from now on (surface_kind::*).
    float kind = 0.0f;
    void addTriangle(const Vertex& a, const Vertex& b, const Vertex& c) {
        uint32_t base = (uint32_t)vertices.size();
        vertices.push_back(a);
        vertices.push_back(b);
        vertices.push_back(c);
        for (uint32_t i = base; i < base + 3; ++i) vertices[i].kind = kind;
        indices.push_back(base);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
    }
    void addQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
        uint32_t base = (uint32_t)vertices.size();
        vertices.push_back(a); vertices.push_back(b);
        vertices.push_back(c); vertices.push_back(d);
        for (uint32_t i = base; i < base + 4; ++i) vertices[i].kind = kind;
        indices.push_back(base); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base); indices.push_back(base + 2); indices.push_back(base + 3);
    }
    size_t triangles() const { return indices.size() / 3; }
    // Appends another mesh (indices rebased); the other mesh keeps its own kinds.
    void append(const MeshData& other) {
        const uint32_t base = (uint32_t)vertices.size();
        vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
        indices.reserve(indices.size() + other.indices.size());
        for (uint32_t index : other.indices) indices.push_back(base + index);
    }
};
