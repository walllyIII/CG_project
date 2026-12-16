#include "engine/decals.hpp"
#include "engine/log.hpp"
#include "engine/noise.hpp"
#include "engine/shader.hpp"
#include "scene/deformation.hpp"
#include "scene/hull.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

// Deferred multiplicative decals; see engine/decals.hpp for the pipeline contract.
namespace decals {
namespace {

constexpr int kMaxDecals = 512;
constexpr int kCubeVertexCount = 36;

// Packed exactly like GpuDecal in shaders/decal.vert + decal.frag (std430).
struct GpuDecal {
    glm::mat4 model{1.0f};
    glm::mat4 invModel{1.0f};
    glm::vec4 tintType{1.0f};      // rgb = albedo ratio, w = type
    glm::vec4 params{0.25f, 0.25f, 0.15f, 1.0f};
    glm::vec4 extra{0.0f};         // x = seed
};

GLuint g_vao = 0;
GLuint g_vbo = 0;
GLuint g_ssbo = 0;
Shader g_shader;
std::vector<Decal> g_decals;
std::vector<float> g_age;      // seconds since spawn, parallel to g_decals
std::vector<float> g_alpha;    // lifetime fade multiplier, parallel to g_decals
std::vector<GpuDecal> g_gpu;
bool g_ready = false;
bool g_enabled = true;
bool g_dirty = true;
bool g_anyLifetime = false;    // true while at least one decal has life > 0

bool envFlag(const char* name, bool fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') return fallback;
    return value[0] != '0';
}

// Unit cube, 36 vertices, triangle list. Only the position is used: the decal pattern
// lives entirely in the fragment shader, indexed by the box's local coordinates.
const float kCube[kCubeVertexCount * 3] = {
    -1, -1,  1,   1, -1,  1,   1,  1,  1,   -1, -1,  1,   1,  1,  1,  -1,  1,  1,
     1, -1, -1,  -1, -1, -1,  -1,  1, -1,    1, -1, -1,  -1,  1, -1,   1,  1, -1,
     1, -1,  1,   1, -1, -1,   1,  1, -1,    1, -1,  1,   1,  1, -1,   1,  1,  1,
    -1, -1, -1,  -1, -1,  1,  -1,  1,  1,   -1, -1, -1,  -1,  1,  1,  -1,  1, -1,
    -1,  1,  1,   1,  1,  1,   1,  1, -1,   -1,  1,  1,   1,  1, -1,  -1,  1, -1,
    -1, -1, -1,   1, -1, -1,   1, -1,  1,   -1, -1, -1,   1, -1,  1,  -1, -1,  1};

// Local +X such that local +Y (the bitangent) points along forward on the surface.
glm::vec3 tangentForForward(const glm::vec3& normal, const glm::vec3& forward) {
    glm::vec3 f = forward - normal * glm::dot(forward, normal);
    if (glm::dot(f, f) < 1e-8f) {
        f = glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), normal);
        if (glm::dot(f, f) < 1e-8f) f = glm::vec3(1.0f, 0.0f, 0.0f);
    }
    f = glm::normalize(f);
    glm::vec3 t = glm::cross(f, normal);
    const float len = glm::length(t);
    return len > 1e-8f ? t / len : glm::vec3(1.0f, 0.0f, 0.0f);
}

// Terrain normal from finite differences of the collision height (noise + deformation).
glm::vec3 terrainNormal(float x, float z, float delta) {
    const float hL = deformation::heightAt(x - delta, z);
    const float hR = deformation::heightAt(x + delta, z);
    const float hD = deformation::heightAt(x, z - delta);
    const float hU = deformation::heightAt(x, z + delta);
    return glm::normalize(glm::vec3(hL - hR, 2.0f * delta, hD - hU));
}

// CPU decal description -> GPU instance: orthonormal frame + box transform.
GpuDecal pack(const Decal& decal, float alphaScale) {
    glm::vec3 n = decal.normal;
    if (glm::dot(n, n) < 1e-8f) n = glm::vec3(0.0f, 1.0f, 0.0f);
    n = glm::normalize(n);
    glm::vec3 t = decal.tangent - n * glm::dot(decal.tangent, n);
    if (glm::dot(t, t) < 1e-8f) t = tangentForForward(n, glm::vec3(1.0f, 0.0f, 0.0f));
    t = glm::normalize(t);
    const glm::vec3 b = glm::normalize(glm::cross(n, t));       // local +Y
    glm::mat4 rot(1.0f);
    rot[0] = glm::vec4(t, 0.0f);
    rot[1] = glm::vec4(b, 0.0f);
    rot[2] = glm::vec4(n, 0.0f);
    const float hx = std::max(decal.halfSize.x, 0.01f);
    const float hy = std::max(decal.halfSize.y, 0.01f);
    const float depth = std::max(decal.depth, 0.01f);
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), decal.position) * rot *
                            glm::scale(glm::mat4(1.0f), glm::vec3(hx, hy, depth));
    GpuDecal out;
    out.model = model;
    out.invModel = glm::inverse(model);
    out.tintType = glm::vec4(decal.tint, (float)(int)decal.type);
    out.params = glm::vec4(hx, hy, depth, clampf(decal.opacity * alphaScale, 0.0f, 1.0f));
    out.extra = glm::vec4(decal.seed, 0.0f, 0.0f, 0.0f);
    return out;
}

void uploadGpuData() {
    if (!g_ready) return;
    g_gpu.resize(g_decals.size());
    for (size_t i = 0; i < g_decals.size(); ++i) {
        const float alpha = i < g_alpha.size() ? g_alpha[i] : 1.0f;
        g_gpu[i] = pack(g_decals[i], alpha);
    }
    if (!g_gpu.empty()) {
        glNamedBufferSubData(g_ssbo, 0, (GLsizeiptr)(g_gpu.size() * sizeof(GpuDecal)), g_gpu.data());
    }
    g_dirty = false;
}

}  // namespace

// ---------------------------------------------------------------------------
// public API
// ---------------------------------------------------------------------------
void spawnAmbient();   // fixed environmental set; gameplay can add() more

void init() {
    if (g_ready) return;
    g_enabled = envFlag("TITANIC_DECAL", true);
    if (!g_shader.load("decal.vert", "decal.frag")) {
        logger::error("decals: shader load failed: %s", g_shader.errorLog().c_str());
        return;
    }
    glCreateVertexArrays(1, &g_vao);
    glCreateBuffers(1, &g_vbo);
    glNamedBufferData(g_vbo, sizeof(kCube), kCube, GL_STATIC_DRAW);
    glVertexArrayVertexBuffer(g_vao, 0, g_vbo, 0, sizeof(float) * 3);
    glEnableVertexArrayAttrib(g_vao, 0);
    glVertexArrayAttribFormat(g_vao, 0, 3, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(g_vao, 0, 0);
    glCreateBuffers(1, &g_ssbo);
    glNamedBufferData(g_ssbo, (GLsizeiptr)(sizeof(GpuDecal) * kMaxDecals), nullptr, GL_DYNAMIC_DRAW);
    g_decals.reserve((size_t)kMaxDecals);
    g_gpu.reserve((size_t)kMaxDecals);
    g_age.reserve((size_t)kMaxDecals);
    g_alpha.reserve((size_t)kMaxDecals);
    g_dirty = true;
    g_ready = true;
    if (envFlag("TITANIC_DECAL_AMBIENT", true)) spawnAmbient();
    // Dev only: pre-age the lifespan decals so a still capture can show the fade state.
    if (const char* age = std::getenv("TITANIC_DECAL_TEST_AGE")) {
        const float seconds = (float)std::atof(age);
        if (seconds > 0.0f) update(seconds);
    }
    logger::info("decals: %d cap, %d ambient decals, multiplicative deferred pass %s", kMaxDecals,
                 (int)g_decals.size(), g_enabled ? "on" : "off");
}

void shutdown() {
    if (g_ssbo) { glDeleteBuffers(1, &g_ssbo); g_ssbo = 0; }
    if (g_vbo) { glDeleteBuffers(1, &g_vbo); g_vbo = 0; }
    if (g_vao) { glDeleteVertexArrays(1, &g_vao); g_vao = 0; }
    g_shader.destroy();
    g_decals.clear();
    g_age.clear();
    g_alpha.clear();
    g_gpu.clear();
    g_anyLifetime = false;
    g_ready = false;
    g_dirty = true;
}

void clear() {
    g_decals.clear();
    g_age.clear();
    g_alpha.clear();
    g_anyLifetime = false;
    g_dirty = true;
}

void add(const Decal& decal) {
    if (g_decals.size() >= (size_t)kMaxDecals) {
        g_decals.erase(g_decals.begin());
        if (!g_age.empty()) g_age.erase(g_age.begin());
        if (!g_alpha.empty()) g_alpha.erase(g_alpha.begin());
    }
    g_decals.push_back(decal);
    g_age.push_back(0.0f);
    g_alpha.push_back(1.0f);
    if (decal.life > 0.0f) g_anyLifetime = true;
    g_dirty = true;
}

// Ages the lifespan decals and fades their opacity to zero over their life; expired decals
// are removed. Ambient decals (life = 0) never change.
void update(float dt) {
    if (dt <= 0.0f || !g_anyLifetime || g_decals.empty()) return;
    bool expired = false;
    for (size_t i = 0; i < g_decals.size(); ++i) {
        const Decal& d = g_decals[i];
        if (d.life <= 0.0f) continue;
        g_age[i] += dt;
        float t = g_age[i] / d.life;
        if (t >= 1.0f) { expired = true; continue; }
        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        g_alpha[i] = 1.0f - t * t * (3.0f - 2.0f * t);   // smooth fade out at the end
    }
    if (expired) {
        size_t w = 0;
        for (size_t i = 0; i < g_decals.size(); ++i) {
            if (g_decals[i].life > 0.0f && g_age[i] / g_decals[i].life >= 1.0f) continue;
            g_decals[w] = g_decals[i];
            g_age[w] = g_age[i];
            g_alpha[w] = g_alpha[i];
            ++w;
        }
        g_decals.resize(w);
        g_age.resize(w);
        g_alpha.resize(w);
    }
    g_anyLifetime = false;
    for (const Decal& d : g_decals) {
        if (d.life > 0.0f) { g_anyLifetime = true; break; }
    }
    g_dirty = true;      // the faded opacity has to reach the GPU instance buffer
}

int count() { return (int)g_decals.size(); }

int capacity() { return kMaxDecals; }

void setEnabled(bool enabledValue) { g_enabled = enabledValue; }

bool enabled() { return g_enabled; }

bool ready() { return g_ready; }

void draw(GLuint sceneDepthTexture, const glm::mat4& viewProj, GLuint targetFramebuffer) {
    if (!g_ready || g_decals.empty()) return;
    if (!g_enabled || !envFlag("TITANIC_DECAL", true)) return;
    if (sceneDepthTexture == 0 || targetFramebuffer == 0) return;
    if (g_dirty) uploadGpuData();
    if (g_gpu.empty()) return;

    // Save the GL state the follow-up passes rely on.
    GLint prevFbo = 0, prevProgram = 0, prevVao = 0;
    GLint prevSrcRgb = GL_ONE, prevDstRgb = GL_ZERO, prevEqRgb = GL_FUNC_ADD;
    GLboolean prevDepthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean prevDepthMask = GL_TRUE;
    GLboolean prevBlend = glIsEnabled(GL_BLEND);
    GLboolean prevCull = glIsEnabled(GL_CULL_FACE);
    GLint viewport[4] = {0, 0, 1, 1};
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRgb);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &prevEqRgb);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &prevDepthMask);
    glGetIntegerv(GL_VIEWPORT, viewport);

    glBindFramebuffer(GL_FRAMEBUFFER, targetFramebuffer);
    glDisable(GL_DEPTH_TEST);       // the decal test is done from the depth texture
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);      // dst.rgb *= decal albedo ratio
    glEnable(GL_CULL_FACE);                  // front faces only: one fragment per pixel
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    g_shader.use();
    g_shader.setMat4("uViewProj", viewProj);
    g_shader.setMat4("uInvViewProj", glm::inverse(viewProj));
    g_shader.setVec2("uViewport", glm::vec2((float)viewport[2], (float)viewport[3]));
    g_shader.setInt("uSceneDepth", 0);
    glBindTextureUnit(0, sceneDepthTexture);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_ssbo);
    glBindVertexArray(g_vao);
    glDrawArraysInstanced(GL_TRIANGLES, 0, kCubeVertexCount, (GLsizei)g_gpu.size());

    // Restore.
    glBindVertexArray((GLuint)prevVao);
    glUseProgram((GLuint)prevProgram);
    glBlendEquation((GLenum)prevEqRgb);
    glBlendFunc((GLenum)prevSrcRgb, (GLenum)prevDstRgb);
    if (prevBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glDepthMask(prevDepthMask);
    if (prevDepthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    if (!prevCull) glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
}

// ---------------------------------------------------------------------------
// ambient decal set: the fixed environmental markings of the wreck site
// ---------------------------------------------------------------------------
void addRustStreak(float s, float y, bool portSide, int i) {
    const float side = portSide ? -1.0f : 1.0f;
    const glm::vec3 normal(side * hull::shape::surfaceNormal(s, y).x, hull::shape::surfaceNormal(s, y).y,
                           hull::shape::surfaceNormal(s, y).z);
    Decal d;
    d.position = glm::vec3(side * hull::shape::surfacePoint(s, y).x, y, hull::shape::surfacePoint(s, y).z) +
                 normal * 0.015f;
    d.normal = normal;
    d.tangent = tangentForForward(normal, glm::vec3(0.0f, -1.0f, 0.0f));   // local +Y = downhill
    d.halfSize = glm::vec2(0.11f + 0.26f * noise::hash1(i * 7 + 1),
                           0.85f + 1.70f * noise::hash1(i * 7 + 2));
    d.depth = 0.18f;
    d.type = Type::Rust;
    d.tint = glm::vec3(1.55f, 0.85f, 0.45f);
    d.opacity = 0.55f + 0.40f * noise::hash1(i * 7 + 3);
    d.seed = noise::hash1(i * 7 + 4) * 97.0f;
    add(d);
}

// Rust run-off under the superstructure deck edges (vertical wall, starboard/port).
void addSuperstructureRust(float s, float wallHalf, float y, bool portSide, int i) {
    const float side = portSide ? -1.0f : 1.0f;
    const glm::vec3 normal(side, 0.0f, 0.0f);
    Decal d;
    d.position = glm::vec3(side * wallHalf, y, hull::shape::kZ0 + s) + normal * 0.02f;
    d.normal = normal;
    d.tangent = tangentForForward(normal, glm::vec3(0.0f, -1.0f, 0.0f));
    d.halfSize = glm::vec2(0.13f + 0.28f * noise::hash1(i * 11 + 5),
                           0.65f + 1.50f * noise::hash1(i * 11 + 6));
    d.depth = 0.15f;
    d.type = Type::Rust;
    d.tint = glm::vec3(1.50f, 0.82f, 0.44f);
    d.opacity = 0.50f + 0.40f * noise::hash1(i * 11 + 7);
    d.seed = noise::hash1(i * 11 + 8) * 83.0f;
    add(d);
}

// Silt piled against the hull where it enters the mud.
void addSiltAtHull(int i) {
    const float s = 7.0f + 37.0f * noise::hash1(i * 13 + 1);
    const float side = noise::hash1(i * 13 + 2) < 0.5f ? -1.0f : 1.0f;
    const float x = side * (hull::shape::halfWidthAt(s, 1.0f) + 0.20f + 0.75f * noise::hash1(i * 13 + 3));
    const float z = hull::shape::kZ0 + s;
    const glm::vec3 n = terrainNormal(x, z, 0.4f);
    Decal d;
    d.position = glm::vec3(x, deformation::heightAt(x, z) + 0.01f, z);
    d.normal = n;
    d.tangent = tangentForForward(n, glm::vec3(0.0f, 0.0f, 1.0f));
    d.halfSize = glm::vec2(0.65f + 0.85f * noise::hash1(i * 13 + 4),
                           0.75f + 0.95f * noise::hash1(i * 13 + 5));
    d.depth = 0.16f;
    d.type = Type::Sediment;
    d.tint = glm::vec3(2.45f, 2.30f, 2.10f);
    d.opacity = 0.85f + 0.15f * noise::hash1(i * 13 + 6);
    d.seed = noise::hash1(i * 13 + 7) * 61.0f;
    add(d);
}

// Silt drift on the forecastle / well deck plating (horizontal surfaces).
void addSiltOnDeck(int i) {
    const float s = 2.0f + 40.0f * noise::hash1(i * 17 + 1);
    const float edge = hull::shape::deckEdgeHalf(s);
    const float x = (0.55f + 0.40f * noise::hash1(i * 17 + 2)) * edge * (i % 2 == 0 ? 1.0f : -1.0f);
    const float y = hull::shape::deckYAt(s, x) + 0.012f;
    const glm::vec3 n = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + hull::shape::surfaceNormal(s, y) * 0.10f);
    Decal d;
    d.position = glm::vec3(x, y, hull::shape::kZ0 + s);
    d.normal = n;
    d.tangent = tangentForForward(n, glm::vec3(0.0f, 0.0f, 1.0f));
    d.halfSize = glm::vec2(0.50f + 0.80f * noise::hash1(i * 17 + 3),
                           0.60f + 0.90f * noise::hash1(i * 17 + 4));
    d.depth = 0.10f;
    d.type = Type::Sediment;
    d.tint = glm::vec3(2.20f, 2.08f, 1.90f);
    d.opacity = 0.80f + 0.20f * noise::hash1(i * 17 + 5);
    d.seed = noise::hash1(i * 17 + 6) * 47.0f;
    add(d);
}

void spawnAmbient() {
    int i = 0;
    // Rust run-off down the starboard/port shell plating (views 5 / 13).
    for (int k = 0; k < 34; ++k, ++i) {
        const float s = 3.0f + 40.0f * noise::hash1(k * 5 + 1);
        const float y = 6.2f + 4.2f * noise::hash1(k * 5 + 2);
        addRustStreak(s, y, false, i);
    }
    for (int k = 0; k < 14; ++k, ++i) {
        const float s = 4.0f + 40.0f * noise::hash1(k * 5 + 101);
        const float y = 6.5f + 4.0f * noise::hash1(k * 5 + 102);
        addRustStreak(s, y, true, i);
    }
    // Rust under the superstructure deck edges (view 10 profile).
    for (int k = 0; k < 30; ++k, ++i) {
        const float s = 62.0f + 74.0f * noise::hash1(k * 7 + 201);
        const float y = hull::shape::kCDeckY - 0.25f - 1.1f * noise::hash1(k * 7 + 202);
        addSuperstructureRust(s, hull::shape::superHalf(s), y, (k % 2) == 1, i);
    }
    // Silt against the hull waterline and drifting on the decks.
    for (int k = 0; k < 30; ++k, ++i) addSiltAtHull(i);
    for (int k = 0; k < 22; ++k, ++i) addSiltOnDeck(i);
    // Drag grooves in the seabed around the break debris (view 8 / debris field).
    for (int k = 0; k < 10; ++k, ++i) {
        const float z = 150.0f + 38.0f * noise::hash1(k * 9 + 301);
        const float x = -20.0f + 40.0f * noise::hash1(k * 9 + 302);
        const float dir = 6.2831853f * noise::hash1(k * 9 + 303);
        const glm::vec3 fwd(std::cos(dir), 0.0f, std::sin(dir));
        const glm::vec3 n = terrainNormal(x, z, 0.45f);
        Decal d;
        d.position = glm::vec3(x, deformation::heightAt(x, z) + 0.012f, z);
        d.normal = n;
        d.tangent = tangentForForward(n, fwd);
        d.halfSize = glm::vec2(0.30f + 0.30f * noise::hash1(k * 9 + 304),
                               1.8f + 3.0f * noise::hash1(k * 9 + 305));
        d.depth = 0.20f;
        d.type = Type::Drag;
        d.tint = glm::vec3(0.45f, 0.44f, 0.42f);
        d.opacity = 0.85f + 0.15f * noise::hash1(k * 9 + 306);
        d.seed = noise::hash1(k * 9 + 307) * 53.0f;
        add(d);
    }
    // Boot trail in the silt where the ADS walks (views 12 / 14, beside the bow).
    {
        const glm::vec3 start(12.6f, 0.0f, -31.0f);
        const glm::vec3 end(8.2f, 0.0f, -16.5f);
        const glm::vec3 dir = glm::normalize(glm::vec3(end.x - start.x, 0.0f, end.z - start.z));
        const glm::vec3 side(-dir.z, 0.0f, dir.x);
        const int steps = 20;
        for (int k = 0; k < steps; ++k, ++i) {
            const float t = (float)k / (float)(steps - 1);
            const glm::vec3 p = glm::mix(start, end, t) + side * ((k % 2) ? 0.17f : -0.17f);
            const glm::vec3 n = terrainNormal(p.x, p.z, 0.35f);
            Decal d;
            d.position = glm::vec3(p.x, deformation::heightAt(p.x, p.z) + 0.01f, p.z);
            d.normal = n;
            d.tangent = tangentForForward(n, dir);       // local +Y = walking direction
            d.halfSize = glm::vec2(0.085f, 0.185f);
            d.depth = 0.06f;
            d.type = Type::Footprint;
            d.tint = glm::vec3(0.45f, 0.46f, 0.45f);
            d.opacity = 0.85f + 0.15f * noise::hash1(k * 3 + 401);
            d.seed = noise::hash1(k * 3 + 402) * 71.0f;
            add(d);
        }
    }
    // Water-jet disturbance blotches around the pre-dug craters (view 14).
    for (int k = 0; k < 6; ++k, ++i) {
        const float x = 11.3f + 2.6f * (noise::hash1(k * 5 + 501) - 0.5f);
        const float z = -25.0f + 3.6f * (noise::hash1(k * 5 + 502) - 0.5f);
        const glm::vec3 n = terrainNormal(x, z, 0.4f);
        Decal d;
        d.position = glm::vec3(x, deformation::heightAt(x, z) + 0.01f, z);
        d.normal = n;
        d.tangent = tangentForForward(n, glm::vec3(0.0f, 0.0f, 1.0f));
        d.halfSize = glm::vec2(0.45f + 0.5f * noise::hash1(k * 5 + 503),
                               0.45f + 0.5f * noise::hash1(k * 5 + 504));
        d.depth = 0.10f;
        d.type = Type::Generic;
        d.tint = glm::vec3(1.30f, 1.24f, 1.14f);   // winnowed silt: slightly lighter
        d.opacity = 0.60f;
        d.seed = noise::hash1(k * 5 + 505) * 37.0f;
        add(d);
    }
    // Hand-placed hero decals used for the W6 before/after comparison captures.
    {
        // A big rust bloom running down the starboard shell at station 15, height 9.
        const float s = 15.0f, y = 9.0f;
        const glm::vec3 n = hull::shape::surfaceNormal(s, y);
        Decal d;
        d.position = hull::shape::surfacePoint(s, y) + n * 0.02f;
        d.normal = n;
        d.tangent = tangentForForward(n, glm::vec3(0.0f, -1.0f, 0.0f));
        d.halfSize = glm::vec2(0.55f, 2.10f);
        d.depth = 0.25f;
        d.type = Type::Rust;
        d.tint = glm::vec3(1.62f, 0.86f, 0.44f);
        d.opacity = 0.95f;
        d.seed = 13.0f;
        add(d);
    }
    {
        // Silt mound on the mud just off the stem.
        const float x = 6.4f, z = -4.2f;
        const glm::vec3 n = terrainNormal(x, z, 0.4f);
        Decal d;
        d.position = glm::vec3(x, deformation::heightAt(x, z) + 0.01f, z);
        d.normal = n;
        d.tangent = tangentForForward(n, glm::vec3(0.0f, 0.0f, 1.0f));
        d.halfSize = glm::vec2(1.70f, 1.30f);
        d.depth = 0.20f;
        d.type = Type::Sediment;
        d.tint = glm::vec3(2.55f, 2.40f, 2.18f);
        d.opacity = 1.0f;
        d.seed = 31.0f;
        add(d);
    }
    {
        // A drag groove in the seabed near the break debris.
        const float x = 4.0f, z = 152.0f;
        const glm::vec3 n = terrainNormal(x, z, 0.45f);
        Decal d;
        d.position = glm::vec3(x, deformation::heightAt(x, z) + 0.012f, z);
        d.normal = n;
        d.tangent = tangentForForward(n, glm::vec3(1.0f, 0.0f, 0.0f));
        d.halfSize = glm::vec2(0.45f, 3.0f);
        d.depth = 0.22f;
        d.type = Type::Drag;
        d.tint = glm::vec3(0.42f, 0.41f, 0.39f);
        d.opacity = 1.0f;
        d.seed = 7.0f;
        add(d);
    }
    {
        // A fresh boot trail in the silt beside the bow, right under the dig-test camera.
        const glm::vec3 start(10.6f, 0.0f, -24.5f);
        const glm::vec3 end(9.2f, 0.0f, -20.3f);
        const glm::vec3 dir = glm::normalize(glm::vec3(end.x - start.x, 0.0f, end.z - start.z));
        const glm::vec3 sideDir(-dir.z, 0.0f, dir.x);
        for (int k = 0; k < 8; ++k) {
            const float t = (float)k / 7.0f;
            const glm::vec3 p = glm::mix(start, end, t) + sideDir * ((k % 2) ? 0.16f : -0.16f);
            const glm::vec3 n = terrainNormal(p.x, p.z, 0.35f);
            Decal d;
            d.position = glm::vec3(p.x, deformation::heightAt(p.x, p.z) + 0.01f, p.z);
            d.normal = n;
            d.tangent = tangentForForward(n, dir);
            d.halfSize = glm::vec2(0.09f, 0.20f);
            d.depth = 0.06f;
            d.type = Type::Footprint;
            d.tint = glm::vec3(0.42f, 0.43f, 0.42f);
            d.opacity = 0.95f;
            d.seed = 3.0f + (float)k * 11.0f;
            d.life = 30.0f;      // a fresh trail: fades out over ~30 s
            add(d);
        }
    }
    logger::info("decals: spawned %d ambient decals", (int)g_decals.size());
}

}  // namespace decals
