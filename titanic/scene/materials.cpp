#include "scene/materials.hpp"
#include "engine/noise.hpp"
#include "engine/texture.hpp"
#include "engine/log.hpp"

#include <cmath>
#include <vector>

// Tiling detail maps (1024^2 RGBA8, full mip chain, GL_REPEAT), generated from
// periodic value noise so they wrap without seams.
//
// Encoding contract with shaders/surface.frag:
//   albedoTex.rgb = 0.5 * modulation around 1.0 (the shader multiplies by 2), so
//                   the mean albedo is decided by the shader's procedural palette
//   albedoTex.a   = roughness detail, 0.5 = neutral
//   normalTex.rgb = tangent-space normal (+Z out)
//
// The maps carry NO man-made structure (plate seams, rivets, portholes are drawn
// procedurally in the shader at their true positions): they are sampled with a
// world-space triplanar projection at two scales, so they must look right at any
// orientation and magnification.

namespace {

constexpr int kSize = 1024;

inline float smoothstepf(float e0, float e1, float x) {
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }

// All texels on a row use the same two rows of random corners. Cache
// one period (including the wrap column/row) per octave and reuse the
// interpolation coefficients in both directions. The hash, sample
// positions, fade polynomial and evaluation order match the original.
struct Octave {
    struct Sample { int cell; float fade; };
    Sample axis[kSize];
    std::vector<float> values;
    int stride;

    explicit Octave(int n) : values((n+1)*(n+1)), stride(n+1) {
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i)
                values[j*stride+i] = noise::hash2i((i%n)+n*7, (j%n)+n*13);
        for (int i = 0; i < kSize; ++i) {
            const float x = ((float(i)+.5f)/kSize)*n;
            const int cell = int(x);
            const float u = x-float(cell);
            axis[i] = {cell, u*u*u*(u*(u*6.f-15.f)+10.f)};
        }
    }
    float operator()(int i, int j) const {
        const auto x=axis[i], y=axis[j];
        const auto* p=values.data()+y.cell*stride+x.cell;
        return mixf(mixf(p[0],p[1],x.fade),mixf(p[stride],p[stride+1],x.fade),y.fade);
    }
};

struct TileNoise {
    std::vector<Octave> octaves;
    TileNoise(int cells, int count) {
        octaves.reserve(count);
        for (int o=0; o<count; ++o) octaves.emplace_back(cells << o);
    }
    float operator()(int x, int y) const {
        float sum=0.f, amp=.5f, norm=0.f;
        for (const auto& field:octaves) {
            sum+=amp*(2.f*field(x,y)-1.f);
            norm+=amp;
            amp*=.5f;
        }
        return sum/norm;
    }
};

struct Texel {
    glm::vec3 albedo{1.0f};
    float height = 0.0f;     // millimetres
    float rough = 0.5f;
};

// Corrosion crust: blotchy oxide colours, blisters and tubercles, craters where the
// scale has flaked off, pitting.
std::vector<Texel> generateCorrosion() {
    std::vector<Texel> texels((size_t)kSize * kSize);
    const TileNoise tone(3,3), stain(7,4), island(19,4), fleck(56,3), grit(150,3), peel(30,3), scale(11,4), pore(90,3), wet(20,3);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float broad = tone(x,y);
            const float macro = stain(x,y);
            const float mid = island(x,y);
            const float fine = fleck(x,y);
            const float grain = grit(x,y);
            const float blister = smoothstepf(0.05f, 0.50f, peel(x,y) + 0.25f * macro);
            const float flake = smoothstepf(0.20f, 0.36f, scale(x,y) + 0.30f * fine);
            const float pit = smoothstepf(0.30f, 0.66f, pore(x,y)) *
                              smoothstepf(-0.25f, 0.35f, wet(x,y));

            Texel t;
            t.height = 9.0f * mid + 4.0f * fine + 1.6f * grain + 8.0f * blister - 4.5f * flake - 3.0f * pit;

            glm::vec3 col(1.0f);
            col *= 1.0f + 0.30f * broad + 0.26f * macro + 0.16f * mid + 0.09f * grain;
            const float orange = clampf(0.5f + 0.9f * mid + 0.5f * macro, 0.0f, 1.0f);
            col.r *= 0.90f + 0.24f * orange;
            col.g *= 0.95f + 0.11f * orange;
            col.b *= 1.05f - 0.20f * orange;
            col *= 1.0f + 0.22f * blister;           // tubercle tips are fresher, lighter oxide
            col *= 1.0f - 0.32f * flake;             // black magnetite under the lost scale
            col *= 1.0f - 0.38f * pit;
            t.albedo = col;
            t.rough = clampf(0.5f + 0.10f * grain + 0.16f * flake + 0.24f * pit - 0.10f * blister, 0.0f, 1.0f);
            texels[(size_t)y * kSize + x] = t;
        }
    }
    return texels;
}

// Abyssal ooze: soft lumps, grain, burrow pits with raised rims, scattered specks.
std::vector<Texel> generateSediment() {
    std::vector<Texel> texels((size_t)kSize * kSize);
    const TileNoise patches(5,3), bed(14,4), dune(44,3), silt(180,3);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const float patch = patches(x,y);
            const float lumps = bed(x,y);
            const float mid = dune(x,y);
            const float grain = silt(x,y);
            Texel t;
            t.height = 34.0f * lumps + 11.0f * mid + 2.2f * grain;
            glm::vec3 col(1.0f);
            col *= 1.0f + 0.13f * patch + 0.08f * lumps + 0.07f * mid + 0.09f * grain;
            const float warm = clampf(0.5f + 0.6f * patch + 0.3f * lumps, 0.0f, 1.0f);
            col.r *= 0.97f + 0.08f * warm;
            col.b *= 1.03f - 0.09f * warm;
            t.albedo = col;
            t.rough = clampf(0.5f + 0.08f * grain + 0.05f * patch, 0.0f, 1.0f);
            texels[(size_t)y * kSize + x] = t;
        }
    }

    // Bioturbation: burrow openings (dark pit, raised rim) and small debris specks.
    // Every splat wraps around the tile so the map still repeats seamlessly.
    const int kSplats = 260;
    for (int i = 0; i < kSplats; ++i) {
        const int cx = (int)(noise::hash1(i * 5 + 1) * (float)kSize);
        const int cy = (int)(noise::hash1(i * 5 + 2) * (float)kSize);
        const bool burrow = noise::hash1(i * 5 + 3) < 0.45f;
        const float radius = burrow ? 3.0f + 5.0f * noise::hash1(i * 5 + 4) : 1.2f + 2.6f * noise::hash1(i * 5 + 4);
        const float tone = noise::hash1(i * 5 + 5);
        const int reach = (int)(radius * 2.6f) + 1;
        for (int dy = -reach; dy <= reach; ++dy) {
            const int yy = ((cy + dy) % kSize + kSize) % kSize;
            for (int dx = -reach; dx <= reach; ++dx) {
                const int xx = ((cx + dx) % kSize + kSize) % kSize;
                const float d = std::sqrt((float)(dx * dx + dy * dy)) / radius;
                Texel& t = texels[(size_t)yy * kSize + xx];
                if (burrow) {
                    const float pit = std::exp(-d * d * 2.2f);
                    const float rim = std::exp(-(d - 1.25f) * (d - 1.25f) * 5.0f);
                    t.height += 9.0f * rim - 16.0f * pit;
                    t.albedo *= 1.0f - 0.55f * pit + 0.10f * rim;
                } else {
                    const float w = std::exp(-d * d * 1.6f);
                    t.height += 5.0f * w;
                    t.albedo *= tone < 0.7f ? 1.0f - 0.55f * w : 1.0f + 0.45f * w;   // coal / shell fragment
                }
            }
        }
    }
    return texels;
}

// Mean-normalises the modulation to 1.0 and encodes stored = 0.5 * modulation.
GLuint uploadAlbedo(std::vector<Texel>& texels, const char* name) {
    const size_t count = texels.size();
    for (int pass = 0; pass < 3; ++pass) {
        glm::dvec3 sum(0.0);
        for (const Texel& t : texels) sum += glm::dvec3(t.albedo);
        const glm::vec3 mean = glm::max(glm::vec3(sum / (double)count), glm::vec3(1e-6f));
        for (Texel& t : texels) t.albedo = glm::clamp(t.albedo / mean, glm::vec3(0.15f), glm::vec3(1.90f));
    }
    std::vector<uint8_t> rgba(count * 4);
    for (size_t i = 0; i < count; ++i) {
        const glm::vec3 m = texels[i].albedo;
        rgba[i * 4 + 0] = (uint8_t)clampf(m.r * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[i * 4 + 1] = (uint8_t)clampf(m.g * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[i * 4 + 2] = (uint8_t)clampf(m.b * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[i * 4 + 3] = (uint8_t)clampf(texels[i].rough * 255.0f + 0.5f, 0.0f, 255.0f);
    }
    logger::info("materials: %-10s detail albedo 1024^2 + mips", name);
    return tex::create2D(kSize, kSize, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data(), true, true);
}

GLuint uploadNormal(const std::vector<Texel>& texels, float tileMeters, const char* name) {
    std::vector<uint8_t> rgba(texels.size() * 4);
    const float invTexelMm = (float)kSize / (tileMeters * 1000.0f);   // heights are in mm
    for (int y = 0; y < kSize; ++y) {
        const int yPrev = (y + kSize - 1) % kSize;
        const int yNext = (y + 1) % kSize;
        for (int x = 0; x < kSize; ++x) {
            const int xPrev = (x + kSize - 1) % kSize;
            const int xNext = (x + 1) % kSize;
            const float dhdu = 0.5f * (texels[(size_t)y * kSize + xNext].height -
                                       texels[(size_t)y * kSize + xPrev].height) * invTexelMm;
            const float dhdv = 0.5f * (texels[(size_t)yNext * kSize + x].height -
                                       texels[(size_t)yPrev * kSize + x].height) * invTexelMm;
            const glm::vec3 n = glm::normalize(glm::vec3(-dhdu, -dhdv, 1.0f));
            const size_t o = ((size_t)y * kSize + x) * 4;
            rgba[o + 0] = (uint8_t)clampf((n.x * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 1] = (uint8_t)clampf((n.y * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 2] = (uint8_t)clampf((n.z * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 3] = 255;
        }
    }
    logger::info("materials: %-10s detail normal 1024^2 + mips, tile %.1f m", name, tileMeters);
    return tex::create2D(kSize, kSize, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data(), true, true);
}

void enableAnisotropy(GLuint texture) {
    if (!texture) return;
    float maxAniso = 1.0f;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
    glTextureParameterf(texture, GL_TEXTURE_MAX_ANISOTROPY, std::min(8.0f, maxAniso));
}

}  // namespace

void MaterialLibrary::build() {
    destroy();
    const float tileMeters = 4.0f;

    std::vector<Texel> corrosionTexels = generateCorrosion();
    std::vector<Texel> sedimentTexels = generateSediment();

    Material corrosion;
    corrosion.tiling = 1.0f / tileMeters;
    corrosion.albedoTex = uploadAlbedo(corrosionTexels, "corrosion");
    corrosion.normalTex = uploadNormal(corrosionTexels, tileMeters, "corrosion");

    Material sediment;
    sediment.tiling = 1.0f / tileMeters;
    sediment.albedoTex = uploadAlbedo(sedimentTexels, "sediment");
    sediment.normalTex = uploadNormal(sedimentTexels, tileMeters, "sediment");

    m_materials = {corrosion, sediment};
    loadSurveyMaps();
    for (Material& m : m_materials) {
        enableAnisotropy(m.albedoTex);
        enableAnisotropy(m.normalTex);
    }
}

void MaterialLibrary::destroy() {
    tex::destroy(m_surface);
    tex::destroy(m_relief);
    for (Material& m : m_materials) {
        tex::destroy(m.albedoTex);
        tex::destroy(m.normalTex);
    }
    m_materials.clear();
}
