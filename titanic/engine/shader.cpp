#include "engine/shader.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"

#include <cstdio>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <vector>

Shader::~Shader() { destroy(); }

namespace {
bool balanced = false;

std::string readRawFile(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) return std::string();
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Minimal GLSL preprocessor: a line of the form   #include "file.glsl"   is replaced
// by the contents of <shaderDir>/file.glsl (recursively, depth-limited). Shared code
// (light rig, shadow filtering, water optics) lives in shaders/*.glsl and is pulled
// into the surface / fog / snow programs this way, so the three passes can never
// disagree about how a lamp attenuates through the water.
std::string expandIncludes(const std::string& source, const std::string& dir, int depth) {
    if (depth > 8) return source;
    std::istringstream in(source);
    std::ostringstream out;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line.compare(first, 8, "#include") == 0) {
            const size_t q0 = line.find('"', first);
            const size_t q1 = q0 == std::string::npos ? std::string::npos : line.find('"', q0 + 1);
            if (q1 != std::string::npos) {
                const std::string name = line.substr(q0 + 1, q1 - q0 - 1);
                const std::string included = readRawFile(paths::join(dir, name));
                if (included.empty()) {
                    logger::error("shader include not found: %s", name.c_str());
                    out << "#error include not found: " << name << "\n";
                } else {
                    out << "// ---- begin include " << name << " ----\n"
                        << expandIncludes(included, dir, depth + 1)
                        << "\n// ---- end include " << name << " ----\n";
                }
                continue;
            }
        }
        out << line << "\n";
    }
    return out.str();
}

}  // namespace

std::string Shader::readTextFile(const std::string& path) {
    const std::string raw = readRawFile(path);
    if (raw.empty()) return raw;
    const size_t cut = path.find_last_of("\\/");
    const std::string dir = cut == std::string::npos ? std::string(".") : path.substr(0, cut);
    return expandIncludes(raw, dir, 0);
}

GLuint Shader::compileStage(GLenum type, const std::string& source, const std::string& path, std::string& log) const {
    GLuint stage = glCreateShader(type);
    const char* src = source.c_str();
    glShaderSource(stage, 1, &src, nullptr);
    glCompileShader(stage);
    GLint ok = GL_FALSE;
    glGetShaderiv(stage, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(stage, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> info(len > 1 ? len : 1);
        glGetShaderInfoLog(stage, (GLsizei)info.size(), nullptr, info.data());
        log += path + ":\n" + std::string(info.data()) + "\n";
        glDeleteShader(stage);
        return 0;
    }
    return stage;
}

void Shader::setBalanced(bool enabled) {
    balanced = enabled;
}

bool Shader::load(const std::string& vertFile, const std::string& fragFile) {
    m_vertFile = vertFile;
    m_fragFile = fragFile;
    m_lastError.clear();
    const std::string dir = paths::shaderDir();
    std::string vertPath = paths::join(dir, vertFile);
    std::string fragPath = paths::join(dir, fragFile);
    std::string vertSrc = readTextFile(vertPath);
    std::string fragSrc = readTextFile(fragPath);
    if (vertSrc.empty()) { m_lastError = "cannot read " + vertPath; logger::error("%s", m_lastError.c_str()); return false; }
    if (fragSrc.empty()) { m_lastError = "cannot read " + fragPath; logger::error("%s", m_lastError.c_str()); return false; }

    // GLSL requires #version first. Specialise only programs with a
    // sampling budget, without changing other effects or shader locations.
    if (balanced && fragSrc.find("WL_BALANCED") != std::string::npos) {
        const auto version = fragSrc.find("#version");
        const auto end = fragSrc.find('\n',version);
        if (end != std::string::npos)
            fragSrc.insert(end+1,"#define WL_BALANCED 1\n#line 2\n");
    }
    std::string log;
    GLuint vs = compileStage(GL_VERTEX_SHADER, vertSrc, vertPath, log);
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, fragSrc, fragPath, log);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        m_lastError = log;
        logger::error("shader compile failed (%s / %s), keeping previous program\n%s", vertFile.c_str(), fragFile.c_str(), log.c_str());
        return false;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> info(len > 1 ? len : 1);
        glGetProgramInfoLog(program, (GLsizei)info.size(), nullptr, info.data());
        m_lastError = info.data();
        logger::error("shader link failed (%s / %s):\n%s", vertFile.c_str(), fragFile.c_str(), info.data());
        glDeleteProgram(program);
        return false;
    }
    if (m_program) glDeleteProgram(m_program);
    m_program = program;
    m_uniforms.clear();
    logger::info("shader linked: %s + %s (id %u)", vertFile.c_str(), fragFile.c_str(), m_program);
    return true;
}

bool Shader::reload() {
    if (m_vertFile.empty()) return false;
    std::string v = m_vertFile, f = m_fragFile;
    return load(v, f);
}

void Shader::destroy() {
    if (m_program) {
        glDeleteProgram(m_program);
        m_program = 0;
    }
    m_uniforms.clear();
}

GLint Shader::uniform(const char* name) {
    auto it = m_uniforms.find(name);
    if (it != m_uniforms.end()) return it->second;
    GLint loc = glGetUniformLocation(m_program, name);
    m_uniforms.emplace(name, loc);
    return loc;
}

void Shader::setInt(const char* name, int v) { GLint l = uniform(name); if (l >= 0) glUniform1i(l, v); }
void Shader::setFloat(const char* name, float v) { GLint l = uniform(name); if (l >= 0) glUniform1f(l, v); }
void Shader::setVec2(const char* name, const glm::vec2& v) { GLint l = uniform(name); if (l >= 0) glUniform2fv(l, 1, glm::value_ptr(v)); }
void Shader::setVec3(const char* name, const glm::vec3& v) { GLint l = uniform(name); if (l >= 0) glUniform3fv(l, 1, glm::value_ptr(v)); }
void Shader::setVec4(const char* name, const glm::vec4& v) { GLint l = uniform(name); if (l >= 0) glUniform4fv(l, 1, glm::value_ptr(v)); }
void Shader::setMat4(const char* name, const glm::mat4& m) { GLint l = uniform(name); if (l >= 0) glUniformMatrix4fv(l, 1, GL_FALSE, glm::value_ptr(m)); }
void Shader::setVec3Array(const char* name, const glm::vec3* v, int count) {
    GLint l = uniform(name);
    if (l >= 0) glUniform3fv(l, count, glm::value_ptr(v[0]));
}
void Shader::setVec4Array(const char* name, const glm::vec4* v, int count) {
    GLint l = uniform(name);
    if (l >= 0) glUniform4fv(l, count, glm::value_ptr(v[0]));
}
void Shader::setFloatArray(const char* name, const float* v, int count) { GLint l = uniform(name); if (l >= 0) glUniform1fv(l, count, v); }
void Shader::setMat4Array(const char* name, const glm::mat4* m, int count) {
    GLint l = uniform(name);
    if (l >= 0) glUniformMatrix4fv(l, count, GL_FALSE, glm::value_ptr(m[0]));
}
