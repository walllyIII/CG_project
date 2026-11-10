#include "scene/materials.hpp"
#include "engine/noise.hpp"
#include "engine/texture.hpp"
#include "engine/log.hpp"

#include <vector>
#include <cmath>

// PLACEHOLDER procedural materials (surface/materials agent replaces with richer maps).
namespace {
GLuint makeNoiseTexture(int size, glm::vec3 base, float variation, float seed) {
    std::vector<uint8_t> pixels((size_t)size * size * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float u = (float)x / (float)size;
            float v = (float)y / (float)size;
            float n = noise::fbm2(u * 8.0f + seed, v * 8.0f + seed * 1.7f, 5);
            float n2 = noise::fbm2(u * 32.0f + seed, v * 32.0f, 3);
            float k = 1.0f + variation * (n + 0.4f * n2);
            glm::vec3 c = glm::clamp(base * k, glm::vec3(0.0f), glm::vec3(1.0f));
            size_t i = ((size_t)y * size + x) * 4;
            pixels[i + 0] = (uint8_t)(c.r * 255.0f);
            pixels[i + 1] = (uint8_t)(c.g * 255.0f);
            pixels[i + 2] = (uint8_t)(c.b * 255.0f);
            pixels[i + 3] = 255;
        }
    }
    return tex::create2D(size, size, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data(), true, true);
}

GLuint makeFlatNormalTexture(int size) {
    std::vector<uint8_t> pixels((size_t)size * size * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float u = (float)x / (float)size, v = (float)y / (float)size;
            float nx = noise::fbm2(u * 24.0f, v * 24.0f, 3) * 0.5f;
            float ny = noise::fbm2(u * 24.0f + 7.3f, v * 24.0f, 3) * 0.5f;
            size_t i = ((size_t)y * size + x) * 4;
            pixels[i + 0] = (uint8_t)((nx * 0.5f + 0.5f) * 255.0f);
            pixels[i + 1] = (uint8_t)((ny * 0.5f + 0.5f) * 255.0f);
            pixels[i + 2] = 255;
            pixels[i + 3] = 255;
        }
    }
    return tex::create2D(size, size, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data(), true, true);
}
}

void MaterialLibrary::build() {
    destroy();
    const int size = 256;
    Material rust;
    rust.albedo = glm::vec3(0.28f, 0.16f, 0.09f);
    rust.roughness = 0.75f;
    rust.metallic = 0.0f;
    rust.albedoWorn = glm::vec3(0.56f, 0.57f, 0.58f);
    rust.roughnessWorn = 0.35f;
    rust.metallicWorn = 1.0f;
    rust.useWear = 1.0f;
    rust.tiling = glm::vec2(6.0f, 6.0f);
    rust.albedoTex = makeNoiseTexture(size, rust.albedo * 1.6f, 0.55f, 1.0f);
    rust.normalTex = makeFlatNormalTexture(size);
    rust.normalStrength = 0.7f;

    Material bare = rust;
    bare.albedo = glm::vec3(0.56f, 0.57f, 0.58f);
    bare.roughness = 0.35f;
    bare.metallic = 1.0f;
    bare.useWear = 0.0f;
    bare.albedoTex = makeNoiseTexture(size, bare.albedo, 0.2f, 4.0f);

    Material silt;
    silt.albedo = glm::vec3(0.35f, 0.32f, 0.28f);
    silt.roughness = 0.95f;
    silt.metallic = 0.0f;
    silt.triplanar = 1;
    silt.tiling = glm::vec2(0.5f, 0.5f);
    silt.albedoTex = makeNoiseTexture(size, silt.albedo * 1.4f, 0.5f, 7.0f);
    silt.normalTex = makeFlatNormalTexture(size);
    silt.normalStrength = 0.35f;

    m_materials = { rust, bare, silt };
    logger::info("materials: %zu procedural PBR materials", m_materials.size());
}

void MaterialLibrary::destroy() {
    for (Material& m : m_materials) {
        tex::destroy(m.albedoTex);
        tex::destroy(m.normalTex);
    }
    m_materials.clear();
}
