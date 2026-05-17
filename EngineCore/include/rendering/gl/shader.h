#pragma once

#include "core/gl_includes.h"
#include <string>

namespace AnimationAPP {

/**
 * @brief Shader program wrapper with automatic recreation support
 * 
 * Stores shader source code to enable recreation after OpenGL context loss.
 */
class Shader {
public:
    Shader();
    ~Shader();

    // Non-copyable but movable
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;
    Shader(Shader&& other) noexcept;
    Shader& operator=(Shader&& other) noexcept;

    /**
     * @brief Load and compile shaders from source (ES 3.0 compatible)
     * 
     * Sources are stored internally to enable recreation after context loss.
     * 
     * @param vertexSource GLSL vertex shader source code
     * @param fragmentSource GLSL fragment shader source code
     * @return true if compilation and linking succeeded
     */
    bool loadFromSource(const char* vertexSource, const char* fragmentSource);
    bool loadFromSource(const std::string& vertexSource, const std::string& fragmentSource);

    /**
     * @brief Use this shader program for subsequent draw calls
     */
    void use() const;

    // Uniform setters
    void setInt(const char* name, int value);
    void setFloat(const char* name, float value);
    void setVec2(const char* name, float x, float y);
    void setVec3(const char* name, float x, float y, float z);
    void setVec4(const char* name, float x, float y, float z, float w);
    void setMat4(const char* name, const float* matrix);

    GLuint getProgram() const { return m_program; }
    GLuint getID() const { return m_program; }

    /**
     * @brief Set a name for this shader (for debugging/logging)
     */
    void setName(const std::string& name) { m_name = name; }
    void setSourceNames(const std::string& vertexSourceName, const std::string& fragmentSourceName) {
        m_vertexSourceName = vertexSourceName;
        m_fragmentSourceName = fragmentSourceName;
    }

    /**
     * @brief Recreate shader program from stored sources
     * @return true if recreation successful
     */
    [[nodiscard]] bool recreate();

    /**
     * @brief Destroy the shader program
     */
    void destroy();

    /**
     * @brief Check if shader program is valid
     */
    [[nodiscard]] bool isValid() const { return m_program != 0; }

private:
    GLuint m_program;

    // Stored sources for recreation
    std::string m_vertexSource;
    std::string m_fragmentSource;
    std::string m_name;
    std::string m_vertexSourceName;
    std::string m_fragmentSourceName;

    GLuint compileShader(GLenum type, const char* source);
    GLint getUniformLocation(const char* name);
    [[nodiscard]] std::string expandIncludes(
        const std::string& source,
        const std::string& sourceName) const;
};

} // namespace AnimationAPP
