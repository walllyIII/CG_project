#include "scene/deformation.hpp"
#include "engine/noise.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace deformation {
namespace {
GLuint g_texture = 0;
std::vector<float> g_depth;        // CPU mirror, metres removed
bool g_dirty = false;
int g_dirtyMinX = 0, g_dirtyMinZ = 0, g_dirtyMaxX = 0, g_dirtyMaxZ = 0;
glm::vec2 g_origin{kMinX, kMinZ};

// GPU brush (M6): compute program + its uniform locations.
GLuint g_brushProgram = 0;
GLint g_uCenter = -1, g_uRadius = -1, g_uDepth = -1, g_uStrength = -1, g_uMinTexel = -1, g_uSize = -1;
bool g_gpuBrush = false;

int texelOfX(float x) { return (int)std::floor((x - kMinX) / kTexelWorld); }
int texelOfZ(float z) { return (int)std::floor((z - kMinZ) / kTexelWorld); }
float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

std::string readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::string();
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

GLuint compileCompute(const std::string& file) {
    const std::string path = paths::join(paths::shaderDir(), file);
    const std::string source = readTextFile(path);
    if (source.empty()) {
        logger::error("deformation: cannot read compute shader %s", path.c_str());
        return 0;
    }
    GLuint shader = glCreateShader(GL_COMPUTE_SHADER);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, (GLsizei)sizeof(log), &len, log);
        logger::warn("deformation: %s compile failed: %s", file.c_str(), log);
        glDeleteShader(shader);
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, shader);
    glLinkProgram(program);
    glDeleteShader(shader);
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei len = 0;
        glGetProgramInfoLog(program, (GLsizei)sizeof(log), &len, log);
        logger::warn("deformation: %s link failed: %s", file.c_str(), log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}
}  // namespace

void init() {
    if (g_texture != 0) return;
    g_depth.assign((size_t)kResolution * kResolution, 0.0f);
    glGenTextures(1, &g_texture);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, kResolution, kResolution, 0, GL_RED, GL_FLOAT,
                 g_depth.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    logger::info("deformation: %dx%d R16F heightfield, %.2f m/texel", kResolution, kResolution,
                 kTexelWorld);

    // Optional compute brush (falls back to the CPU patch path if it does not link).
    g_brushProgram = compileCompute("deform_brush.comp");
    if (g_brushProgram != 0) {
        g_uCenter = glGetUniformLocation(g_brushProgram, "uCenter");
        g_uRadius = glGetUniformLocation(g_brushProgram, "uRadius");
        g_uDepth = glGetUniformLocation(g_brushProgram, "uDepth");
        g_uStrength = glGetUniformLocation(g_brushProgram, "uStrength");
        g_uMinTexel = glGetUniformLocation(g_brushProgram, "uMinTexel");
        g_uSize = glGetUniformLocation(g_brushProgram, "uSize");
        g_gpuBrush = true;
        logger::info("deformation: compute brush ready (image load/store, no CPU upload)");
    }

    // Dev check: TITANIC_BRUSH_TEST=1 digs one crater through the GPU path at start-up and
    // logs the CPU mirror before/after, so render + collision sync is verifiable in one shot.
    if (std::getenv("TITANIC_BRUSH_TEST") != nullptr) {
        const float x = 11.3f, z = -26.2f;
        const float before = sample(x, z);
        brushGpu(x, z, 1.5f, 0.35f, 1.0f);
        logger::info("deformation: brushGpu test at (%.1f, %.1f): sample %.3f -> %.3f m, gpu=%d",
                     (double)x, (double)z, (double)before, (double)sample(x, z), (int)g_gpuBrush);
    }
}

void shutdown() {
    if (g_brushProgram) { glDeleteProgram(g_brushProgram); g_brushProgram = 0; }
    g_gpuBrush = false;
    if (g_texture) { glDeleteTextures(1, &g_texture); g_texture = 0; }
    g_depth.clear();
    g_dirty = false;
}

void reset() {
    std::fill(g_depth.begin(), g_depth.end(), 0.0f);
    g_dirty = true;
    g_dirtyMinX = g_dirtyMinZ = 0;
    g_dirtyMaxX = g_dirtyMaxZ = kResolution - 1;
}

void bind(unsigned int unit) {
    if (!g_texture) return;
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glActiveTexture(GL_TEXTURE0);
}

unsigned int texture() { return g_texture; }
const glm::vec2& uvOrigin() { return g_origin; }
float worldSize() { return kWorldSize; }

void brush(float x, float z, float radiusMeters, float depthMeters, float strength) {
    if (g_depth.empty() || radiusMeters <= 0.0f || depthMeters <= 0.0f) return;
    const float r = std::max(radiusMeters, kTexelWorld);
    const int x0 = std::max(0, texelOfX(x - r) - 1), x1 = std::min(kResolution - 1, texelOfX(x + r) + 1);
    const int z0 = std::max(0, texelOfZ(z - r) - 1), z1 = std::min(kResolution - 1, texelOfZ(z + r) + 1);
    for (int tz = z0; tz <= z1; ++tz) {
        const float wz = kMinZ + ((float)tz + 0.5f) * kTexelWorld;
        for (int tx = x0; tx <= x1; ++tx) {
            const float wx = kMinX + ((float)tx + 0.5f) * kTexelWorld;
            const float d = std::sqrt((wx - x) * (wx - x) + (wz - z) * (wz - z)) / r;
            if (d >= 1.0f) continue;
            const float falloff = 1.0f - smooth(d);
            const float target = std::min(0.40f, depthMeters * strength * falloff);
            float& v = g_depth[(size_t)tz * kResolution + tx];
            v = std::max(v, target);
        }
    }
    g_dirty = true;
    g_dirtyMinX = std::min(g_dirtyMinX, x0); g_dirtyMaxX = std::max(g_dirtyMaxX, x1);
    g_dirtyMinZ = std::min(g_dirtyMinZ, z0); g_dirtyMaxZ = std::max(g_dirtyMaxZ, z1);
}

void footprint(const glm::vec3& footWorld, float radius, float depth) {
    brush(footWorld.x, footWorld.z, radius, depth, 1.0f);
}

// GPU brush: compute shader writes the crater into the R16F image (image load/store) and
// the same falloff is mirrored on the CPU, so collision::heightAt and the render agree and
// no CPU patch is uploaded. Falls back to the CPU brush if the compute program is missing.
void brushGpu(float x, float z, float radiusMeters, float depthMeters, float strength) {
    if (g_depth.empty() || radiusMeters <= 0.0f || depthMeters <= 0.0f) return;
    if (!g_gpuBrush || g_texture == 0 || g_brushProgram == 0) {
        brush(x, z, radiusMeters, depthMeters, strength);
        return;
    }
    const float r = std::max(radiusMeters, kTexelWorld);
    const int x0 = std::max(0, texelOfX(x - r) - 1), x1 = std::min(kResolution - 1, texelOfX(x + r) + 1);
    const int z0 = std::max(0, texelOfZ(z - r) - 1), z1 = std::min(kResolution - 1, texelOfZ(z + r) + 1);
    const int w = x1 - x0 + 1, h = z1 - z0 + 1;
    if (w <= 0 || h <= 0) return;

    glBindImageTexture(0, g_texture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_R16F);
    glUseProgram(g_brushProgram);
    glUniform2f(g_uCenter, x, z);
    glUniform1f(g_uRadius, r);
    glUniform1f(g_uDepth, depthMeters);
    glUniform1f(g_uStrength, strength);
    glUniform2i(g_uMinTexel, x0, z0);
    glUniform2i(g_uSize, w, h);
    glDispatchCompute((GLuint)((w + 7) / 8), (GLuint)((h + 7) / 8), 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT |
                    GL_TEXTURE_UPDATE_BARRIER_BIT);
    glUseProgram(0);

    // CPU mirror with the identical formula: the very next heightAt() call already sees the
    // crater; the GPU texture already holds it, so the dirty-rectangle upload stays clean.
    for (int tz = z0; tz <= z1; ++tz) {
        const float wz = kMinZ + ((float)tz + 0.5f) * kTexelWorld;
        for (int tx = x0; tx <= x1; ++tx) {
            const float wx = kMinX + ((float)tx + 0.5f) * kTexelWorld;
            const float d = std::sqrt((wx - x) * (wx - x) + (wz - z) * (wz - z)) / r;
            if (d >= 1.0f) continue;
            const float falloff = 1.0f - smooth(d);
            const float target = std::min(0.40f, depthMeters * strength * falloff);
            float& v = g_depth[(size_t)tz * kResolution + tx];
            v = std::max(v, target);
        }
    }
    static bool logged = false;
    if (!logged) {
        logged = true;
        logger::info("deformation: GPU brush (%dx%d texels dispatched, CPU mirror in sync)", w, h);
    }
}

bool gpuBrushReady() { return g_gpuBrush; }



float sample(float x, float z) {
    if (g_depth.empty()) return 0.0f;
    const float fx = (x - kMinX) / kTexelWorld - 0.5f;
    const float fz = (z - kMinZ) / kTexelWorld - 0.5f;
    const int x0 = (int)std::floor(fx), z0 = (int)std::floor(fz);
    const float tx = fx - (float)x0, tz = fz - (float)z0;
    const int cx[2] = {std::clamp(x0, 0, kResolution - 1), std::clamp(x0 + 1, 0, kResolution - 1)};
    const int cz[2] = {std::clamp(z0, 0, kResolution - 1), std::clamp(z0 + 1, 0, kResolution - 1)};
    auto at = [&](int ix, int iz) { return g_depth[(size_t)iz * kResolution + ix]; };
    const float a = at(cx[0], cz[0]) * (1.0f - tx) + at(cx[1], cz[0]) * tx;
    const float b = at(cx[0], cz[1]) * (1.0f - tx) + at(cx[1], cz[1]) * tx;
    return a * (1.0f - tz) + b * tz;
}

float heightAt(float x, float z) { return noise::seabedHeight(x, z) - sample(x, z); }

// Re-uploads only the dirty rectangle (called once per frame from the app).
void uploadIfDirty() {
    if (!g_dirty || !g_texture) return;
    const int w = g_dirtyMaxX - g_dirtyMinX + 1, h = g_dirtyMaxZ - g_dirtyMinZ + 1;
    std::vector<float> patch((size_t)w * h);
    for (int z = 0; z < h; ++z)
        for (int x = 0; x < w; ++x)
            patch[(size_t)z * w + x] = g_depth[(size_t)(g_dirtyMinZ + z) * kResolution + (g_dirtyMinX + x)];
    glBindTexture(GL_TEXTURE_2D, g_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, g_dirtyMinX, g_dirtyMinZ, w, h, GL_RED, GL_FLOAT, patch.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    g_dirty = false;
    g_dirtyMinX = g_dirtyMaxX = g_dirtyMinZ = g_dirtyMaxZ = 0;
}

}  // namespace deformation
