#pragma once
#include "engine/gl.hpp"
#include "engine/math.hpp"
#include <string>
#include <unordered_map>

// A GLSL program loaded from <shaderDir>/vertFile + fragFile.
// reload() recompiles from disk; on failure the previous program stays alive.
class Shader {
public:
    // Select before compiling any stages. Reload retains the startup profile.
    static void setBalanced(bool enabled);
    Shader() = default;
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    bool load(const std::string& vertFile, const std::string& fragFile);
    bool reload();
    void destroy();

    void use() const { glUseProgram(m_program); }
    GLuint id() const { return m_program; }
    bool valid() const { return m_program != 0; }
    const std::string& errorLog() const { return m_lastError; }
    const std::string& vertFile() const { return m_vertFile; }
    const std::string& fragFile() const { return m_fragFile; }

    void setInt(const char* name, int v);
    void setFloat(const char* name, float v);
    void setVec2(const char* name, const glm::vec2& v);
    void setVec3(const char* name, const glm::vec3& v);
    void setVec4(const char* name, const glm::vec4& v);
    void setMat4(const char* name, const glm::mat4& m);
    void setVec3Array(const char* name, const glm::vec3* v, int count);
    void setVec4Array(const char* name, const glm::vec4* v, int count);
    void setFloatArray(const char* name, const float* v, int count);
    void setMat4Array(const char* name, const glm::mat4* m, int count);

private:
    GLint uniform(const char* name);
    GLuint compileStage(GLenum type, const std::string& source, const std::string& path, std::string& log) const;
    static std::string readTextFile(const std::string& path);

    GLuint m_program = 0;
    std::string m_vertFile, m_fragFile;
    std::string m_lastError;
    std::unordered_map<std::string, GLint> m_uniforms;
};
