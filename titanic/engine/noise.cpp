#include "engine/noise.hpp"
#include <cmath>

namespace noise {

namespace {
inline float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline float lerp(float a, float b, float t) { return a + t * (b - a); }
}

float hash1(int x) {
    uint32_t h = (uint32_t)x * 0x27d4eb2du;
    h ^= h >> 15;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return (float)(h & 0x00ffffffu) / (float)0x01000000u;
}

float hash2i(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0x00ffffffu) / (float)0x01000000u;
}

float value2(float x, float y) {
    int xi = (int)std::floor(x);
    int yi = (int)std::floor(y);
    float xf = x - (float)xi;
    float yf = y - (float)yi;
    float u = fade(xf);
    float v = fade(yf);
    float a = hash2i(xi, yi);
    float b = hash2i(xi + 1, yi);
    float c = hash2i(xi, yi + 1);
    float d = hash2i(xi + 1, yi + 1);
    return lerp(lerp(a, b, u), lerp(c, d, u), v);
}

float value3(const glm::vec3& p) {
    int xi = (int)std::floor(p.x), yi = (int)std::floor(p.y), zi = (int)std::floor(p.z);
    float xf = p.x - (float)xi, yf = p.y - (float)yi, zf = p.z - (float)zi;
    float u = fade(xf), v = fade(yf), w = fade(zf);
    auto h = [](int x, int y, int z) {
        uint32_t hh = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
        hh = (hh ^ (hh >> 13)) * 1274126177u;
        hh ^= hh >> 16;
        return (float)(hh & 0x00ffffffu) / (float)0x01000000u;
    };
    float c000 = h(xi, yi, zi), c100 = h(xi + 1, yi, zi);
    float c010 = h(xi, yi + 1, zi), c110 = h(xi + 1, yi + 1, zi);
    float c001 = h(xi, yi, zi + 1), c101 = h(xi + 1, yi, zi + 1);
    float c011 = h(xi, yi + 1, zi + 1), c111 = h(xi + 1, yi + 1, zi + 1);
    float x00 = lerp(c000, c100, u), x10 = lerp(c010, c110, u);
    float x01 = lerp(c001, c101, u), x11 = lerp(c011, c111, u);
    return lerp(lerp(x00, x10, v), lerp(x01, x11, v), w);
}

float fbm2(float x, float y, int octaves, float lacunarity, float gain) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * (value2(x * freq, y * freq) * 2.0f - 1.0f);
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

float fbm3(const glm::vec3& p, int octaves, float lacunarity, float gain) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * (value3(p * freq) * 2.0f - 1.0f);
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

float ridged2(float x, float y, int octaves) {
    float sum = 0.0f, amp = 0.5f, freq = 1.0f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0f - std::abs(value2(x * freq, y * freq) * 2.0f - 1.0f);
        sum += amp * n * n;
        norm += amp;
        freq *= 2.0f;
        amp *= 0.5f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

namespace {
// Half breadth of the bow where it enters the mud (hull::shape::halfWidthAt at y ~ 4.5 m),
// repeated here so the engine layer does not depend on the scene description.
float hullHalfAtMud(float s) {
    const float t = s - 0.65f;
    if (t <= 0.0f) return 0.0f;
    const float waterline = 14.1f * std::pow(1.0f - std::exp(-t / 34.0f), 1.6f);
    const float deck = 14.1f * (1.0f - std::exp(-t / 24.0f));
    return waterline + (deck - waterline) * 0.19f;
}
}  // namespace

// --- Scene-scale height field ---------------------------------------------
// Sediment plain, amplitude +/-1.5 m, features 20-60 m, plus the impact mound
// around the buried bow (radius ~60 m). All units metres. Bow at origin.
float seabedHeight(float x, float z) {
    float h = 1.5f * fbm2(x * 0.033f + 11.3f, z * 0.033f + 4.7f, 5, 2.0f, 0.5f);
    h += 0.35f * fbm2(x * 0.21f + 2.1f, z * 0.21f + 9.9f, 3, 2.0f, 0.5f);
    // Hummocky mud: metre-scale lumps and hollows, decimetre-scale texture.
    h += 0.11f * fbm2(x * 0.83f + 31.7f, z * 0.83f + 17.2f, 3, 2.1f, 0.5f);

    // The wall of mud the bow pushed up when it ploughed in: highest against the
    // plating, ragged along its length, gone a few metres out.
    {
        const float s = z + 6.0f;                 // metres aft of the stem head
        float distance;
        if (s < 0.65f) distance = std::sqrt(x * x + (0.65f - s) * (0.65f - s));
        else distance = std::abs(x) - hullHalfAtMud(std::min(s, 140.0f));
        const float ragged = fbm2(s * 0.23f + 5.0f, x > 0.0f ? 3.7f : 8.9f, 3, 2.0f, 0.5f);
        const float lumps = fbm2(x * 0.55f + 7.0f, z * 0.55f + 3.0f, 2, 2.0f, 0.5f);
        const float aft = std::max(s, 0.0f) / 55.0f;
        const float fade = 0.30f + 0.70f * std::exp(-aft * aft);
        const float reach = 2.2f + 1.0f * ragged;
        h += (0.80f + 0.55f * ragged + 0.35f * lumps) * fade * std::exp(-std::max(distance, 0.0f) / reach);
    }

    // Impact mound: bow ploughs into the sediment, material piles up fore and aft.
    // The mound is centred aft of the stem so the stem head keeps the v2 line
    // ("艏柱顶端高出海床约 12 m"): the general sediment at the stem stays low and the
    // broken forefoot remains buried 15 m.
    glm::vec2 bowCentre(0.0f, 22.0f);
    float d = glm::length(glm::vec2(x, z) - bowCentre);
    float mound = 2.8f * std::exp(-(d * d) / (2.0f * 34.0f * 34.0f));
    // Fore/aft asymmetric ridge along the hull centreline.
    float ridge = 1.35f * std::exp(-(x * x) / (2.0f * 15.0f * 15.0f)) * std::exp(-std::pow((z - 40.0f) / 50.0f, 2.0f));
    // Radial scours/furrows left by the impact.
    float furrow = 0.45f * std::sin(d * 0.55f + 1.7f) * std::exp(-(d * d) / (2.0f * 55.0f * 55.0f));
    return h + mound + ridge + furrow;
}

}
