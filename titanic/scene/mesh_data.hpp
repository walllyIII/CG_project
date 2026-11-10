#pragma once
#include "engine/mesh.hpp"
#include <vector>
#include <cstdint>

// CPU-side mesh produced by the procedural builders, uploaded once at scene build.
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void addTriangle(const Vertex& a, const Vertex& b, const Vertex& c) {
        uint32_t base = (uint32_t)vertices.size();
        vertices.push_back(a);
        vertices.push_back(b);
        vertices.push_back(c);
        indices.push_back(base);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
    }
    void addQuad(const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
        uint32_t base = (uint32_t)vertices.size();
        vertices.push_back(a); vertices.push_back(b);
        vertices.push_back(c); vertices.push_back(d);
        indices.push_back(base); indices.push_back(base + 1); indices.push_back(base + 2);
        indices.push_back(base); indices.push_back(base + 2); indices.push_back(base + 3);
    }
    size_t triangles() const { return indices.size() / 3; }
};
