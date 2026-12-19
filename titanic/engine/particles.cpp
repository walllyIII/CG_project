#include "engine/particles.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"
#include "engine/shader.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

// Unified GPU particle system: one persistent SSBO, a compute spawn pass that copies
// the per-frame CPU staging burst into it, a compute integration pass (drag / buoyancy /
// camera-wrap snow) and one instanced billboard draw lit by the lamp rig.
namespace particles {
namespace {

struct GpuParticle {
    glm::vec4 posLife;   // xyz world position, w = remaining life (<=0 dead)
    glm::vec4 velSize;   // xyz velocity, w = world size (m)
    glm::vec4 misc;      // x class, y seed, z alpha scale, w initial life
};
struct GpuSpawn {
    glm::vec4 posType;   // xyz spawn position, w class
    glm::vec4 velSize;   // xyz spawn velocity, w size
    glm::vec4 extra;     // x initial life, y seed, z alpha, w initial life
};

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    uint32_t nextU32() {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return s;
    }
    float next() { return (float)(nextU32() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * next(); }
};

GLuint g_particleBuffer = 0;
GLuint g_spawnBuffer = 0;
GLuint g_emptyVao = 0;
GLuint g_spawnProgram = 0;
GLuint g_simProgram = 0;
Shader g_drawShader;
bool g_ready = false;

std::vector<GpuSpawn> g_spawns;      // per-frame CPU staging
int g_spawnCount = 0;
uint32_t g_writeCursor = 0;
// Slots above this high-water mark are still zero from allocation. Once the
// ring wraps we must keep simulating the tail until those particles expire.
uint32_t g_usedSlots = 0;
uint32_t g_frameSeed = 1u;
float g_snowOpacity = 1.0f;

GLint g_spawnCountLoc = -1, g_spawnBaseLoc = -1, g_maxParticlesLoc = -1;
GLint g_simDtLoc = -1, g_simTimeLoc = -1, g_cameraWrapLoc = -1, g_currentLoc = -1;
float g_simTime = 0.0f;

std::string readTextFile(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) return std::string();
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

GLuint compileCompute(const std::string& file) {
    const std::string path = paths::join(paths::shaderDir(), file);
    const std::string source = readTextFile(path);
    if (source.empty()) {
        logger::error("particles: cannot read shader %s", path.c_str());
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
        logger::error("particles: %s compile failed: %s", file.c_str(), log);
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
        logger::error("particles: %s link failed: %s", file.c_str(), log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

void push(const GpuSpawn& spawn) {
    if ((int)g_spawns.size() >= kMaxSpawnsPerFrame) return;
    g_spawns.push_back(spawn);
}

GpuSpawn makeSpawn(const glm::vec3& position, const glm::vec3& velocity, Type type, float size, float life,
                   float alpha, float seed) {
    GpuSpawn s;
    s.posType = glm::vec4(position, (float)(int)type);
    s.velSize = glm::vec4(velocity, size);
    s.extra = glm::vec4(life, seed, alpha, life);
    return s;
}

bool ensureBuffers() {
    if (g_particleBuffer || !g_ready) return true;
    std::vector<GpuParticle> zero((size_t)kMaxParticles);
    std::memset(zero.data(), 0, zero.size() * sizeof(GpuParticle));
    glCreateBuffers(1, &g_particleBuffer);
    glNamedBufferData(g_particleBuffer, (GLsizeiptr)(zero.size() * sizeof(GpuParticle)), zero.data(),
                      GL_DYNAMIC_DRAW);
    g_spawns.reserve((size_t)kMaxSpawnsPerFrame);
    glCreateBuffers(1, &g_spawnBuffer);
    glNamedBufferData(g_spawnBuffer, (GLsizeiptr)((size_t)kMaxSpawnsPerFrame * sizeof(GpuSpawn)), nullptr,
                      GL_DYNAMIC_DRAW);
    glCreateVertexArrays(1, &g_emptyVao);
    return g_particleBuffer != 0 && g_spawnBuffer != 0 && g_emptyVao != 0;
}

}  // namespace

int maxParticles() { return kMaxParticles; }

static void bindComputePrograms() {
    g_spawnCountLoc = glGetUniformLocation(g_spawnProgram, "uSpawnCount");
    g_spawnBaseLoc = glGetUniformLocation(g_spawnProgram, "uSpawnBase");
    g_maxParticlesLoc = glGetUniformLocation(g_spawnProgram, "uMaxParticles");
    g_simDtLoc = glGetUniformLocation(g_simProgram, "uDt");
    g_simTimeLoc = glGetUniformLocation(g_simProgram, "uTime");
    g_cameraWrapLoc = glGetUniformLocation(g_simProgram, "uCameraWrap");
    g_currentLoc = glGetUniformLocation(g_simProgram, "uCurrent");
}

bool init() {
    if (g_ready) return true;
    g_spawnProgram = compileCompute("particles_spawn.comp");
    g_simProgram = compileCompute("particles_sim.comp");
    g_drawShader.load("particles.vert", "particles.frag");
    g_ready = g_spawnProgram != 0 && g_simProgram != 0 && g_drawShader.valid();
    if (!g_ready) {
        logger::error("particles: init failed (spawn=%u sim=%u draw=%d)", g_spawnProgram, g_simProgram,
                      (int)g_drawShader.valid());
        return false;
    }
    ensureBuffers();
    bindComputePrograms();
    logger::info("particles: %d slots, spawn+sim compute, billboard draw", kMaxParticles);
    return true;
}

void shutdown() {
    if (g_particleBuffer) { glDeleteBuffers(1, &g_particleBuffer); g_particleBuffer = 0; }
    if (g_spawnBuffer) { glDeleteBuffers(1, &g_spawnBuffer); g_spawnBuffer = 0; }
    if (g_emptyVao) { glDeleteVertexArrays(1, &g_emptyVao); g_emptyVao = 0; }
    if (g_spawnProgram) { glDeleteProgram(g_spawnProgram); g_spawnProgram = 0; }
    if (g_simProgram) { glDeleteProgram(g_simProgram); g_simProgram = 0; }
    g_drawShader.destroy();
    g_spawns.clear();
    g_spawnCount = 0;
    g_writeCursor = 0;
    g_usedSlots = 0;
    g_ready = false;
}

void reloadShaders() {
    const GLuint spawn = compileCompute("particles_spawn.comp");
    const GLuint sim = compileCompute("particles_sim.comp");
    if (!spawn || !sim || !g_drawShader.reload()) {
        if (spawn) glDeleteProgram(spawn);
        if (sim) glDeleteProgram(sim);
        return;
    }
    if (g_spawnProgram) glDeleteProgram(g_spawnProgram);
    if (g_simProgram) glDeleteProgram(g_simProgram);
    g_spawnProgram = spawn;
    g_simProgram = sim;
    bindComputePrograms();
    g_ready = true;
}

bool ready() { return g_ready; }

void seedMarineSnow(int count, uint32_t seed) {
    if (!g_ready || count <= 0) return;
    ensureBuffers();
    count = std::min(count, kMaxParticles);
    Rng rng(seed);
    std::vector<GpuParticle> snow((size_t)count);
    for (int i = 0; i < count; ++i) {
        GpuParticle& p = snow[(size_t)i];
        p.posLife = glm::vec4(rng.range(-9.0f, 9.0f), rng.range(-9.0f, 9.0f), rng.range(-9.0f, 9.0f), 1.0e6f);
        p.posLife += glm::vec4(0.0f, 20.0f, 60.0f, 0.0f);
        p.velSize = glm::vec4(0.0f, 0.0f, 0.0f, rng.range(0.0015f, 0.0045f));
        p.misc = glm::vec4((float)(int)Type::Snow, rng.next(), rng.range(0.4f, 1.0f), 1.0e6f);
    }
    glNamedBufferSubData(g_particleBuffer, 0, (GLsizeiptr)(snow.size() * sizeof(GpuParticle)), snow.data());
    // make sure the ring cursor does not immediately overwrite the snow population
    g_usedSlots = std::max(g_usedSlots, (uint32_t)count);
    g_writeCursor = (uint32_t)count % kMaxParticles;
    logger::info("particles: seeded %d marine snow particles", count);
}

void spawnSilt(const glm::vec3& position, const glm::vec3& normal, float radius, float energy, int count,
               uint32_t seed) {
    Rng rng(seed);
    glm::vec3 n = glm::length(normal) > 1e-5f ? glm::normalize(normal) : glm::vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < count; ++i) {
        const glm::vec3 jitter(rng.range(-radius, radius), rng.range(-0.05f, 0.15f), rng.range(-radius, radius));
        const glm::vec3 p = position + jitter + n * rng.range(0.02f, 0.18f);
        glm::vec3 v = n * rng.range(0.25f, 1.1f) * (0.4f + energy) +
                      glm::vec3(rng.range(-0.55f, 0.55f), rng.range(0.15f, 0.85f), rng.range(-0.55f, 0.55f));
        const float size = radius * rng.range(0.10f, 0.28f) + 0.025f;
        const float life = rng.range(9.0f, 24.0f);
        push(makeSpawn(p, v, Type::Silt, size, life, rng.range(0.26f, 0.62f) * (0.5f + energy), rng.next()));
    }
}

void spawnDust(const glm::vec3& position, const glm::vec3& direction, float energy, int count, uint32_t seed) {
    Rng rng(seed);
    glm::vec3 d = glm::length(direction) > 1e-5f ? glm::normalize(direction) : glm::vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < count; ++i) {
        glm::vec3 v = d * rng.range(0.2f, 0.9f) * (0.5f + energy) +
                      glm::vec3(rng.range(-0.4f, 0.4f), rng.range(0.05f, 0.6f), rng.range(-0.4f, 0.4f));
        const float size = rng.range(0.02f, 0.06f);
        push(makeSpawn(position + glm::vec3(rng.range(-0.05f, 0.05f), rng.range(0.0f, 0.1f), rng.range(-0.05f, 0.05f)),
                       v, Type::Dust, size, rng.range(1.6f, 4.0f), rng.range(0.15f, 0.4f), rng.next()));
    }
}

void spawnBubble(const glm::vec3& position, const glm::vec3& velocity, float size, int count, uint32_t seed) {
    Rng rng(seed);
    for (int i = 0; i < count; ++i) {
        const glm::vec3 p = position + glm::vec3(rng.range(-0.05f, 0.05f), rng.range(0.0f, 0.15f), rng.range(-0.05f, 0.05f));
        glm::vec3 v = velocity + glm::vec3(rng.range(-0.15f, 0.15f), rng.range(0.05f, 0.3f), rng.range(-0.15f, 0.15f));
        push(makeSpawn(p, v, Type::Bubble, size * rng.range(0.6f, 1.6f), rng.range(3.5f, 9.0f),
                       rng.range(0.25f, 0.6f), rng.next()));
    }
}

void footstepDust(const glm::vec3& footWorld, const glm::vec3& moveDir, float strength) {
    Rng rng((uint32_t)(footWorld.x * 131.0f + footWorld.z * 977.0f) ^ 0x9e3779b9u);
    glm::vec3 d = glm::length(moveDir) > 1e-5f ? glm::normalize(moveDir) : glm::vec3(0.0f, 0.0f, 1.0f);
    const int count = (int)(10.0f + 10.0f * std::min(strength, 1.5f));
    for (int i = 0; i < count; ++i) {
        glm::vec3 v = glm::vec3(rng.range(-0.5f, 0.5f), rng.range(0.35f, 1.0f), rng.range(-0.5f, 0.5f)) * strength - d * 0.15f;
        const glm::vec3 p = footWorld + glm::vec3(rng.range(-0.2f, 0.2f), 0.03f, rng.range(-0.2f, 0.2f));
        push(makeSpawn(p, v, Type::Dust, rng.range(0.02f, 0.05f), rng.range(1.5f, 3.5f),
                       rng.range(0.12f, 0.35f) * strength, rng.next()));
    }
}

void spawnJetStream(const glm::vec3& nozzle, const glm::vec3& target, int count, uint32_t seed) {
    Rng rng(seed);
    const glm::vec3 d = target - nozzle;
    for (int i = 0; i < count; ++i) {
        const float t = rng.range(0.05f, 0.75f);
        const glm::vec3 p = nozzle + d * t + glm::vec3(rng.range(-0.04f, 0.04f), rng.range(-0.04f, 0.04f), rng.range(-0.04f, 0.04f));
        const glm::vec3 v = glm::normalize(d) * rng.range(2.0f, 5.0f);
        push(makeSpawn(p, v, Type::Dust, rng.range(0.02f, 0.05f), rng.range(0.4f, 1.1f), rng.range(0.25f, 0.5f),
                       rng.next()));
    }
}

void update(const View& view) {
    if (!g_ready || !ensureBuffers()) return;

    // --- dev capture hook ------------------------------------------------------
    // TITANIC_JET=1 spawns a continuous silt burst 1.7 m in front of the camera so the
    // W4 cloud can be inspected in --capture runs, where no interactive input exists.
    static const bool s_devJet = std::getenv("TITANIC_JET") != nullptr;
    if (s_devJet && view.viewProj != glm::mat4(1.0f)) {
        const glm::mat4 inv = glm::inverse(view.viewProj);
        glm::vec4 near4 = inv * glm::vec4(0.0f, 0.0f, -1.0f, 1.0f);
        if (std::abs(near4.w) > 1.0e-6f) {
            near4 /= near4.w;
            glm::vec3 fwd = glm::vec3(near4) - view.cameraPos;
            const float flen = glm::length(fwd);
            if (flen > 1.0e-4f) {
                fwd /= flen;
                const glm::vec3 centre = view.cameraPos + fwd * 1.7f;
                spawnSilt(centre, glm::vec3(0.0f, 1.0f, 0.0f), 0.42f, 0.9f, 14, g_frameSeed);
                spawnJetStream(view.cameraPos + fwd * 0.55f, centre, 3, g_frameSeed + 1u);
                if ((g_frameSeed % 12u) == 0u) spawnBubble(centre, glm::vec3(0.0f, 0.3f, 0.0f), 0.02f, 2, g_frameSeed + 2u);
            }
        }
    }

    g_spawnCount = (int)g_spawns.size();
    g_simTime += std::max(view.dt, 0.0f);
    if (g_spawnCount > 0) {
        glNamedBufferSubData(g_spawnBuffer, 0, (GLsizeiptr)(g_spawns.size() * sizeof(GpuSpawn)), g_spawns.data());
        glUseProgram(g_spawnProgram);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_particleBuffer);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, g_spawnBuffer);
        glUniform1i(g_spawnCountLoc, g_spawnCount);
        glUniform1ui(g_spawnBaseLoc, g_writeCursor);
        glUniform1ui(g_maxParticlesLoc, (GLuint)kMaxParticles);
        const GLuint groups = (GLuint)((g_spawnCount + 63) / 64);
        glDispatchCompute(groups, 1, 1);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        const uint32_t end = g_writeCursor + (uint32_t)g_spawnCount;
        g_usedSlots = std::max(g_usedSlots, std::min(end, (uint32_t)kMaxParticles));
        g_writeCursor = end % kMaxParticles;
    }
    ++g_frameSeed;
    if (!g_usedSlots) return;
    // The last partial group only touches zeroed slots inside the allocation.
    static_assert(kMaxParticles % 64 == 0);
    glUseProgram(g_simProgram);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_particleBuffer);
    glUniform1f(g_simDtLoc, std::min(std::max(view.dt, 0.0f), 0.1f));
    glUniform1f(g_simTimeLoc, g_simTime);
    glUniform4f(g_cameraWrapLoc, view.cameraPos.x, view.cameraPos.y, view.cameraPos.z, 18.0f);
    glUniform4f(g_currentLoc, 0.022f, -0.006f, 0.011f, 0.0f);
    glDispatchCompute((g_usedSlots + 63) / 64, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, 0);
    g_spawns.clear();
}

void draw(const View& view, const LightEnv& env, GLuint dstFbo, int width, int height, float amount) {
    if (!g_ready || !g_usedSlots || !g_particleBuffer || amount <= 0.0f) return;
    glBindFramebuffer(GL_FRAMEBUFFER, dstFbo);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    g_drawShader.use();
    env.bind(g_drawShader);
    g_drawShader.setMat4("uViewProj", view.viewProj);
    g_drawShader.setVec3("uCameraPos", view.cameraPos);
    g_drawShader.setVec3("uWhiteBalance", view.whiteBalance);
    g_drawShader.setVec2("uViewport", view.viewport);
    g_drawShader.setFloat("uTime", view.time);
    g_drawShader.setFloat("uPixelsPerRadian", view.pixelsPerRadian);
    g_drawShader.setFloat("uFocusDistance", view.focusDistance);
    g_drawShader.setFloat("uCocScale", view.cocScale);
    g_drawShader.setFloat("uShutter", view.shutter);
    g_drawShader.setFloat("uGain", amount);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, g_particleBuffer);
    glBindVertexArray(g_emptyVao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, g_usedSlots);
    glBindVertexArray(0);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

}  // namespace particles
