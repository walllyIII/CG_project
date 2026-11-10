#include "engine/shader.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

Shader::~Shader() { destroy(); }

std::string Shader::readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::string();
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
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
void Shader::setFloatArray(const char* name, const float* v, int count) { GLint l = uniform(name); if (l >= 0) glUniform1fv(l, count, v); }
void Shader::setMat4Array(const char* name, const glm::mat4* m, int count) {
    GLint l = uniform(name);
    if (l >= 0) glUniformMatrix4fv(l, count, GL_FALSE, glm::value_ptr(m[0]));
}
