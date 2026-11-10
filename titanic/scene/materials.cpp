#include "scene/materials.hpp"
#include "engine/noise.hpp"
#include "engine/texture.hpp"
#include "engine/log.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// Procedural PBR material maps for the T-48 teaser. Nothing is downloaded: every
// albedo / normal map is generated on the CPU from tileable value noise, then
// uploaded as 1024^2 RGBA8 with a full mip chain and GL_REPEAT.
//
// Encoding contract with shaders/surface.frag (both files are owned together):
//   * albedoTex.rgb = 0.5 * (modulation around 1.0).  The shader multiplies by
//     kAlbedoDecode = 2, so the *average* modulation is exactly 1 and the
//     physically-specified albedo on the Material struct is the true mean albedo.
//   * albedoTex.a   = detail roughness mask, 0.5 = neutral; shader maps it to
//     uRoughness * (0.78 + 0.44 * a) so pits/cavities are rougher, polished
//     rivets/scratches are smoother.
//   * normalTex.rgb = tangent-space normal, OpenGL convention (+Y = +V, +Z out).
//   * normalTex.a   = exposed-steel flake mask (used only when uUseWear > 0).
//
// Texture coverage: corroded steel 4 m (2x2 plates -> 2 m plate pitch, 256 px/m),
// bare steel 2 m, sediment 4 m (13 current ripples per tile, ~0.31 m wavelength).
//
// Set TITANIC_DUMP_MATERIALS=1 to write matdump_*.ppm previews next to the cwd.

namespace {

constexpr int kSize = 1024;
constexpr float kTwoPi = 6.28318530718f;

inline float smoothstepf(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }

// ---------------------------------------------------------------------------
// Tileable noise. All lattice periods are integers, so every octave wraps
// exactly over the [0,1) tile: no seams at texture borders.
// ---------------------------------------------------------------------------

float pvalue(float x, float y, int periodX, int periodY) {
    int xi = (int)std::floor(x);
    int yi = (int)std::floor(y);
    float xf = x - (float)xi;
    float yf = y - (float)yi;
    float fx = xf * xf * xf * (xf * (xf * 6.0f - 15.0f) + 10.0f);
    float fy = yf * yf * yf * (yf * (yf * 6.0f - 15.0f) + 10.0f);
    auto h = [&](int i, int j) {
        int ii = i % periodX;
        if (ii < 0) ii += periodX;
        int jj = j % periodY;
        if (jj < 0) jj += periodY;
        return noise::hash2i(ii, jj);
    };
    float a = h(xi, yi);
    float b = h(xi + 1, yi);
    float c = h(xi, yi + 1);
    float d = h(xi + 1, yi + 1);
    return mixf(mixf(a, b, fx), mixf(c, d, fx), fy);
}

// x,y in [0,1) tile space; cellsX x cellsY integer lattice cells per tile.
float pfbm(float x, float y, int cellsX, int cellsY, int octaves, float gain) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int px = cellsX, py = cellsY;
    float fx = (float)cellsX, fy = (float)cellsY;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * (2.0f * pvalue(x * fx, y * fy, px, py) - 1.0f);
        norm += amp;
        fx *= 2.0f;
        fy *= 2.0f;
        px *= 2;
        py *= 2;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}
inline float pfbm(float x, float y, int cells, int octaves) {
    return pfbm(x, y, cells, cells, octaves, 0.5f);
}
inline float pfbm(float x, float y, int cells, int octaves, float gain) {
    return pfbm(x, y, cells, cells, octaves, gain);
}

// Distance (in pixels) from p to the nearest line of the set {offset + k*period}.
float distToLines(float p, float period, float offset) {
    float m = std::fmod(p - offset, period);
    if (m < 0.0f) m += period;
    return std::min(m, period - m);
}

// ---------------------------------------------------------------------------
// Shared texel container. height is in millimetres (a 4 m tile at 1024 px means
// one texel is ~3.9 mm, so millimetre heights give sane normal slopes).
// ---------------------------------------------------------------------------
struct Texel {
    glm::vec3 albedo{1.0f};
    float height = 0.0f;
    float rough = 0.5f;
    float extra = 0.0f;
};

// ---------------------------------------------------------------------------
// Material 0: corroded riveted hull steel. 4 m tile = 2x2 plates of 2 m.
// ---------------------------------------------------------------------------
std::vector<Texel> generateRust() {
    std::vector<Texel> texels((size_t)kSize * kSize);
    const float seamPitch = 512.0f;      // 2 m in pixels
    const float rivetOffset = 14.0f;     // 5.5 cm from the plate edge
    const float rivetPitch = 46.0f;      // 18 cm between rivet centres
    const float rivetSigma = 4.2f;

    for (int y = 0; y < kSize; ++y) {
        const float v = ((float)y + 0.5f) / (float)kSize;
        const float py = (float)y + 0.5f;
        for (int x = 0; x < kSize; ++x) {
            const float u = ((float)x + 0.5f) / (float)kSize;
            const float px = (float)x + 0.5f;

            Texel t;

            // --- plate layout -------------------------------------------------
            const int plateX = (int)(u * 2.0f);
            const int plateY = (int)(v * 2.0f);
            const float plateHash = noise::hash2i(plateX + 17, plateY + 131);
            const float lx = u * 2.0f - (float)plateX;   // 0..1 inside plate
            const float ly = v * 2.0f - (float)plateY;
            const float pillow = (1.0f - (2.0f * lx - 1.0f) * (2.0f * lx - 1.0f)) *
                                 (1.0f - (2.0f * ly - 1.0f) * (2.0f * ly - 1.0f));

            // --- noise fields -------------------------------------------------
            const float broad = pfbm(u, v, 2, 3);
            const float macro = pfbm(u, v, 4, 5);
            const float macro2 = pfbm(u, v, 13, 4);
            const float fine = pfbm(u, v, 48, 3);
            const float grain = pfbm(u, v, 120, 3);
            const float big = pfbm(u, v, 9, 4);

            // rust flaked off in small patches (few cm): sparse chips of missing
            // scale, not camouflage blotches
            float flake = smoothstepf(0.30f, 0.62f, big + 0.30f * fine);
            flake *= 0.62f;
            // small corrosion pits
            float pit = smoothstepf(0.34f, 0.72f, pfbm(u, v, 90, 3)) *
                        smoothstepf(-0.25f, 0.35f, pfbm(u, v, 20, 3));

            // --- distance to plate seams / rivets -----------------------------
            const float dGrid = std::min(distToLines(px, seamPitch, 0.0f),
                                         distToLines(py, seamPitch, 0.0f));
            // rivet columns run parallel to every seam on both plate edges
            const float dxV = std::min(distToLines(px, seamPitch, rivetOffset),
                                       distToLines(px, seamPitch, seamPitch - rivetOffset));
            const float dyV = distToLines(py, rivetPitch, 0.0f);
            const float dxH = distToLines(px, rivetPitch, 0.0f);
            const float dyH = std::min(distToLines(py, seamPitch, rivetOffset),
                                       distToLines(py, seamPitch, seamPitch - rivetOffset));
            const float inv2s2 = 1.0f / (2.0f * rivetSigma * rivetSigma);
            float rivet = std::exp(-(dxV * dxV + dyV * dyV) * inv2s2) +
                          std::exp(-(dxH * dxH + dyH * dyH) * inv2s2);
            rivet = clampf(rivet, 0.0f, 1.0f);

            // --- height field (mm) --------------------------------------------
            float h = 0.0f;
            h += 1.8f * pfbm(u, v, 6, 4);                  // warped plates
            h += 0.6f * pfbm(u, v, 28, 3);                 // dents
            h += 0.9f * pillow;                            // oil-canning
            h -= 2.6f * (1.0f - smoothstepf(1.2f, 3.6f, dGrid));   // seam groove
            h += 1.1f * std::exp(-std::pow((dGrid - 5.5f) / 2.4f, 2.0f));  // overlap lip
            h -= 0.5f * (1.0f - smoothstepf(6.0f, 16.0f, dGrid));  // inset near edge
            h += 4.2f * rivet;                             // rivet domes
            h -= 2.4f * flake;                             // flaked craters
            h -= 1.5f * pit;                               // pitting

            // --- albedo modulation around (0.28, 0.16, 0.09) -------------------
            glm::vec3 col(1.0f);
            col *= 1.0f + 0.42f * broad + 0.28f * macro + 0.12f * macro2 + 0.085f * grain;
            const float orange = clampf(0.5f + 0.90f * macro2 + 0.45f * macro, 0.0f, 1.0f);
            col.r *= 0.90f + 0.26f * orange;
            col.g *= 0.94f + 0.13f * orange;
            col.b *= 1.04f - 0.20f * orange;
            col *= 0.88f + 0.24f * plateHash;
            col *= 0.55f + 0.45f * smoothstepf(0.5f, 7.0f, dGrid);      // dark seam band
            col *= 1.0f - 0.35f * rivet;                                 // rivet heads
            const glm::vec3 exposed(0.40f, 0.36f, 0.32f);                // pitted steel under the scale
            col = glm::mix(col, exposed * (0.8f + 0.35f * grain + 0.2f * fine), flake);
            col *= 1.0f - 0.35f * pit;
            t.albedo = col;

            t.height = h;
            t.rough = clampf(0.5f + 0.10f * grain + 0.20f * flake + 0.28f * pit -
                                 0.22f * rivet + 0.06f * macro2, 0.0f, 1.0f);
            t.extra = clampf(flake * 1.5f, 0.0f, 1.0f);
            texels[(size_t)y * kSize + x] = t;
        }
    }
    return texels;
}

// ---------------------------------------------------------------------------
// Material 1: bare / worn steel plate (anchors, break edges). 2 m tile,
// streaked along V (rust/water run-off) with shallow scoring.
// ---------------------------------------------------------------------------
std::vector<Texel> generateBareSteel() {
    std::vector<Texel> texels((size_t)kSize * kSize);
    for (int y = 0; y < kSize; ++y) {
        const float v = ((float)y + 0.5f) / (float)kSize;
        for (int x = 0; x < kSize; ++x) {
            const float u = ((float)x + 0.5f) / (float)kSize;
            const float streak = pfbm(u, v, 70, 8, 4, 0.5f);     // long vertical streaks
            const float streak2 = pfbm(u, v, 200, 20, 3, 0.5f);
            const float dents = pfbm(u, v, 12, 12, 3, 0.5f);
            const float grain = pfbm(u, v, 160, 160, 2, 0.5f);

            // irregular scored lines: threshold the zero-crossing contours of a
            // stretched noise field (tileable, no visible hatch period)
            const float scratchA = pfbm(u, v, 26, 5, 3);
            const float scratchB = pfbm(u, v, 7, 19, 4);
            const float s1 = 1.0f - smoothstepf(0.0f, 0.030f, std::abs(scratchA));
            const float s2 = 1.0f - smoothstepf(0.0f, 0.024f, std::abs(scratchB));

            Texel t;
            const float stain = pfbm(u, v, 6, 3);
            glm::vec3 col(1.0f);
            col *= 1.0f + 0.14f * streak + 0.07f * streak2 + 0.05f * dents + 0.03f * grain;
            col *= 1.0f - 0.32f * (s1 + 0.7f * s2);
            col *= 1.0f + 0.06f * stain;
            col.r *= 1.0f + 0.06f * streak;      // faint brown wash in the run-off streaks
            col.b *= 1.0f - 0.07f * streak;
            t.albedo = col;

            float h = 1.2f * dents + 0.5f * streak2 + 0.35f * grain;
            h -= 1.6f * s1 + 1.0f * s2;
            t.height = h;
            t.rough = clampf(0.5f + 0.10f * streak + 0.12f * dents + 0.22f * (s1 + s2), 0.0f, 1.0f);
            t.extra = 0.0f;
            texels[(size_t)y * kSize + x] = t;
        }
    }
    return texels;
}

// ---------------------------------------------------------------------------
// Material 2: deep-sea sediment. 4 m tile. Fine silt grain, current ripples
// (13 per tile, ~0.31 m wavelength, crests across the +X current), lineation
// streaks along the current and sparse debris specks.
// ---------------------------------------------------------------------------
std::vector<Texel> generateSediment() {
    std::vector<Texel> texels((size_t)kSize * kSize);
    for (int y = 0; y < kSize; ++y) {
        const float v = ((float)y + 0.5f) / (float)kSize;
        for (int x = 0; x < kSize; ++x) {
            const float u = ((float)x + 0.5f) / (float)kSize;

            const float patch = pfbm(u, v, 9, 3, 0.5f);
            const float dune = pfbm(u, v, 3, 4, 0.5f);
            const float grain = pfbm(u, v, 220, 3, 0.5f);
            const float fine = pfbm(u, v, 400, 2, 0.5f);
            const float lineation = pfbm(u, v, 20, 190, 3, 0.5f);   // streaks along +X

            // meandering asymmetric ripple train
            const float warp = 2.0f * pfbm(u, v, 7, 3, 0.5f) + 0.8f * pfbm(u, v, 23, 2, 0.5f);
            const float phase = kTwoPi * 13.0f * u + warp;
            const float phase2 = kTwoPi * (6.0f * u + 3.0f * v) + 1.3f * warp;
            const float ampMod = 0.55f + 0.45f * pfbm(u, v, 3, 3, 0.5f);
            float rip = std::sin(phase) * ampMod + 0.30f * std::sin(phase2);
            rip += 0.22f * rip * rip * rip;      // sharper crests, flatter troughs

            Texel t;
            float h = 0.0f;
            h += 9.0f * rip * (0.75f + 0.25f * patch);
            h += 5.0f * dune;
            h += 0.9f * grain;
            h += 0.25f * fine;
            h += 0.8f * lineation;

            glm::vec3 col(1.0f);
            col *= 1.0f + 0.10f * grain + 0.05f * fine + 0.04f * lineation;
            col *= 1.0f + 0.16f * patch;
            col *= 1.0f + 0.07f * rip;
            const float coarse = clampf(0.5f + 0.5f * patch + 0.3f * dune, 0.0f, 1.0f);
            col.r *= 0.97f + 0.10f * coarse;
            col.g *= 0.99f + 0.03f * coarse;
            col.b *= 1.03f - 0.10f * coarse;
            t.albedo = col;

            t.height = h;
            t.rough = clampf(0.5f + 0.08f * grain - 0.05f * rip + 0.05f * patch, 0.0f, 1.0f);
            t.extra = 0.0f;
            texels[(size_t)y * kSize + x] = t;
        }
    }

    // Sparse debris (small shell/pebble fragments) splatted into the field so it
    // stays cheap: each speck only touches its own bounding box, and all indices
    // wrap around the tile so the texture still repeats seamlessly.
    const int kSpecks = 160;
    for (int i = 0; i < kSpecks; ++i) {
        const float su = noise::hash1(i * 3 + 1);
        const float sv = noise::hash1(i * 3 + 2);
        const float sr = 1.1f + 3.2f * noise::hash1(i * 3 + 3);   // 4-17 mm radius
        const float sh = 1.2f + 2.2f * noise::hash1(i * 3 + 4);
        const int cx = (int)(su * (float)kSize);
        const int cy = (int)(sv * (float)kSize);
        const int rad = (int)(sr * 1.8f) + 1;
        for (int dy = -rad; dy <= rad; ++dy) {
            const int yy = ((cy + dy) % kSize + kSize) % kSize;
            for (int dx = -rad; dx <= rad; ++dx) {
                const int xx = ((cx + dx) % kSize + kSize) % kSize;
                const float d2 = (float)(dx * dx + dy * dy);
                const float w = std::exp(-d2 / (2.0f * sr * sr));
                if (w < 0.02f) continue;
                Texel& t = texels[(size_t)yy * kSize + xx];
                t.height += sh * w;
                t.albedo *= 1.0f - 0.45f * w;
                t.rough = clampf(t.rough + 0.30f * w, 0.0f, 1.0f);
            }
        }
    }
    return texels;
}

// ---------------------------------------------------------------------------
// Upload helpers
// ---------------------------------------------------------------------------

void dumpPpm(const char* name, const std::vector<uint8_t>& rgba) {
    if (!std::getenv("TITANIC_DUMP_MATERIALS")) return;
    std::string path = std::string("matdump_") + name + ".ppm";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", kSize, kSize);
    std::vector<uint8_t> rgb((size_t)kSize * kSize * 3);
    for (size_t i = 0; i < (size_t)kSize * kSize; ++i) {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    logger::info("materials: wrote %s", path.c_str());
}

// Mean-normalise each channel of the albedo modulation to 1.0 (so the material
// albedo on the Material struct is the true average), clamp to the 2x-encoded
// 8-bit range, then encode stored = 0.5 * modulation.
std::vector<uint8_t> bakeAlbedo(std::vector<Texel>& texels, glm::vec3 baseColor, const char* debugName) {
    const size_t count = texels.size();
    auto channelMean = [&](int c) {
        double sum = 0.0;
        for (const Texel& t : texels) sum += t.albedo[c];
        return sum / (double)count;
    };
    // 3 fixed-point iterations: divide out the mean, clamp, repeat. Converges
    // quickly and keeps the final average at 1.0 even where the clamp bites.
    for (int pass = 0; pass < 3; ++pass) {
        const glm::vec3 mean((float)channelMean(0), (float)channelMean(1), (float)channelMean(2));
        for (Texel& t : texels) {
            t.albedo = glm::clamp(t.albedo / glm::max(mean, glm::vec3(1e-6f)),
                                  glm::vec3(0.18f), glm::vec3(1.82f));
        }
    }

    std::vector<uint8_t> rgba(count * 4);
    std::vector<uint8_t> display(count * 4);
    for (size_t i = 0; i < count; ++i) {
        const glm::vec3 m = texels[i].albedo;
        const size_t o = i * 4;
        rgba[o + 0] = (uint8_t)clampf(m.r * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[o + 1] = (uint8_t)clampf(m.g * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[o + 2] = (uint8_t)clampf(m.b * 127.5f + 0.5f, 0.0f, 255.0f);
        rgba[o + 3] = (uint8_t)clampf(texels[i].rough * 255.0f + 0.5f, 0.0f, 255.0f);
        // human-readable preview: the albedo the scene will actually see (sRGB-encoded)
        const glm::vec3 lin = glm::clamp(baseColor * m, glm::vec3(0.0f), glm::vec3(1.0f));
        display[o + 0] = (uint8_t)clampf(std::pow(lin.r, 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f);
        display[o + 1] = (uint8_t)clampf(std::pow(lin.g, 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f);
        display[o + 2] = (uint8_t)clampf(std::pow(lin.b, 1.0f / 2.2f) * 255.0f + 0.5f, 0.0f, 255.0f);
        display[o + 3] = 255;
    }
    dumpPpm(debugName, display);
    logger::info("materials: %-12s albedo 1024^2 RGBA8 + 11 mips, mean modulation (%.3f %.3f %.3f)",
                 debugName, channelMean(0), channelMean(1), channelMean(2));
    return rgba;
}

std::vector<uint8_t> bakeNormal(const std::vector<Texel>& texels, float texelMeters, const char* debugName) {
    std::vector<uint8_t> rgba(texels.size() * 4);
    // one texel is texelMeters/kSize metres; heights are in mm, so the slope is
    // dh[mm] / dx[mm] with dx = texelMeters/kSize*1000.
    const float invTexelMm = (float)kSize / (texelMeters * 1000.0f);
    for (int y = 0; y < kSize; ++y) {
        const int yPrev = (y + kSize - 1) % kSize;
        const int yNext = (y + 1) % kSize;
        for (int x = 0; x < kSize; ++x) {
            const int xPrev = (x + kSize - 1) % kSize;
            const int xNext = (x + 1) % kSize;
            const float hL = texels[(size_t)y * kSize + xPrev].height;
            const float hR = texels[(size_t)y * kSize + xNext].height;
            const float hD = texels[(size_t)yPrev * kSize + x].height;
            const float hU = texels[(size_t)yNext * kSize + x].height;
            const float dhdu = 0.5f * (hR - hL) * invTexelMm;
            const float dhdv = 0.5f * (hU - hD) * invTexelMm;
            const glm::vec3 n = glm::normalize(glm::vec3(-dhdu, -dhdv, 1.0f));
            const size_t o = ((size_t)y * kSize + x) * 4;
            rgba[o + 0] = (uint8_t)clampf((n.x * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 1] = (uint8_t)clampf((n.y * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 2] = (uint8_t)clampf((n.z * 0.5f + 0.5f) * 255.0f + 0.5f, 0.0f, 255.0f);
            rgba[o + 3] = (uint8_t)clampf(texels[(size_t)y * kSize + x].extra * 255.0f + 0.5f, 0.0f, 255.0f);
        }
    }
    dumpPpm(debugName, rgba);
    logger::info("materials: %-12s normal 1024^2 RGBA8 + 11 mips, tile %.1f m", debugName, texelMeters);
    return rgba;
}

// Upload helpers: the bake step is pure CPU (also used by the GL-free dump mode).
GLuint uploadAlbedo(std::vector<Texel>& texels, glm::vec3 baseColor, const char* name, bool dumpOnly) {
    std::vector<uint8_t> rgba = bakeAlbedo(texels, baseColor, name);
    if (dumpOnly) return 0;
    return tex::create2D(kSize, kSize, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data(), true, true);
}

GLuint uploadNormal(const std::vector<Texel>& texels, float texelMeters, const char* name, bool dumpOnly) {
    std::vector<uint8_t> rgba = bakeNormal(texels, texelMeters, name);
    if (dumpOnly) return 0;
    return tex::create2D(kSize, kSize, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data(), true, true);
}

}  // namespace

void MaterialLibrary::build() {
    destroy();
    // TITANIC_DUMP_MATERIALS_ONLY=1 runs the CPU bake and PPM previews without a
    // GL context (used by the offline material preview harness).
    const bool dumpOnly = std::getenv("TITANIC_DUMP_MATERIALS_ONLY") != nullptr;

    std::vector<Texel> rustTexels = generateRust();
    std::vector<Texel> steelTexels = generateBareSteel();
    std::vector<Texel> siltTexels = generateSediment();

    Material rust;
    rust.albedo = glm::vec3(0.28f, 0.16f, 0.09f);      // rust is a DIELECTRIC: metallic = 0
    rust.roughness = 0.75f;
    rust.metallic = 0.0f;
    rust.albedoWorn = glm::vec3(0.56f, 0.57f, 0.58f);
    rust.roughnessWorn = 0.35f;
    rust.metallicWorn = 1.0f;
    rust.useWear = 1.0f;
    rust.normalStrength = 1.0f;
    rust.tiling = glm::vec2(0.25f, 0.25f);             // 4 m rust tile in metre UVs
    rust.triplanar = 0;
    rust.albedoTex = uploadAlbedo(rustTexels, rust.albedo, "rust_albedo", dumpOnly);
    rust.normalTex = uploadNormal(rustTexels, 4.0f, "rust_normal", dumpOnly);

    Material bare;
    bare.albedo = glm::vec3(0.56f, 0.57f, 0.58f);
    bare.roughness = 0.35f;
    bare.metallic = 1.0f;
    bare.albedoWorn = bare.albedo;
    bare.roughnessWorn = bare.roughness;
    bare.metallicWorn = bare.metallic;
    bare.useWear = 0.0f;
    bare.normalStrength = 0.6f;
    bare.tiling = glm::vec2(0.5f, 0.5f);               // 2 m steel tile
    bare.triplanar = 0;
    bare.albedoTex = uploadAlbedo(steelTexels, bare.albedo, "steel_albedo", dumpOnly);
    bare.normalTex = uploadNormal(steelTexels, 2.0f, "steel_normal", dumpOnly);

    Material silt;
    silt.albedo = glm::vec3(0.35f, 0.32f, 0.28f);
    silt.roughness = 0.95f;
    silt.metallic = 0.0f;
    silt.albedoWorn = silt.albedo;
    silt.roughnessWorn = silt.roughness;
    silt.metallicWorn = silt.metallic;
    silt.useWear = 0.0f;
    silt.normalStrength = 0.8f;
    silt.tiling = glm::vec2(0.25f, 0.25f);             // 4 m sediment tile (world-space triplanar)
    silt.triplanar = 1;
    silt.albedoTex = uploadAlbedo(siltTexels, silt.albedo, "silt_albedo", dumpOnly);
    silt.normalTex = uploadNormal(siltTexels, 4.0f, "silt_normal", dumpOnly);

    m_materials = {rust, bare, silt};
    logger::info("materials: %zu procedural PBR materials (rust dielectric m=0, bare m=1, silt triplanar)",
                 m_materials.size());
}

void MaterialLibrary::destroy() {
    for (Material& m : m_materials) {
        tex::destroy(m.albedoTex);
        tex::destroy(m.normalTex);
    }
    m_materials.clear();
}
