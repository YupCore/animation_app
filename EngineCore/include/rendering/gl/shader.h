#pragma once

#include "core/gl_includes.h"
#include <string>
#include <unordered_map>

namespace AnimationAPP {

struct ShaderSourceDesc {
    std::string vertex_source;
    std::string fragment_source;
    std::string vertex_source_name;
    std::string fragment_source_name;

    [[nodiscard]] bool isValid() const
    {
        return !vertex_source.empty() && !fragment_source.empty();
    }
};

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
    bool loadFromSource(const ShaderSourceDesc& source_desc);

    /**
     * @brief Use this shader program for subsequent draw calls
     */
    void use() const;

    // Uniform setters by name (string lookup each call)
    void setInt(const char* name, int value);
    void setFloat(const char* name, float value);
    void setVec2(const char* name, float x, float y);
    void setVec3(const char* name, float x, float y, float z);
    void setVec4(const char* name, float x, float y, float z, float w);
    void setMat4(const char* name, const float* matrix);

    // Cached uniform lookup. Logs error with context if location is -1.
    GLint requireUniform(const char* name, const char* context);

    // Cached uniform lookup (silent on miss, returns -1 if not found)
    GLint getUniformLocation(const char* name);

    // Uniform setters by cached location (no string lookup)
    void setInt(GLint location, int value) const;
    void setFloat(GLint location, float value) const;
    void setVec2(GLint location, float x, float y) const;
    void setVec3(GLint location, float x, float y, float z) const;
    void setVec4(GLint location, float x, float y, float z, float w) const;
    void setIVec2(GLint location, int x, int y) const;
    void setIVec4(GLint location, int x, int y, int z, int w) const;
    void setMat3(GLint location, const float* matrix) const;
    void setMat4(GLint location, const float* matrix) const;

    // Convenience: lookup and bind a sampler to a fixed unit
    void bindSamplerUnit(const char* name, GLuint unit, const char* context = nullptr);

    // Convenience: bind a uniform block to a binding point
    void bindUniformBlock(const char* name, GLuint binding, const char* context = nullptr);

    GLuint getProgram() const { return m_program; }
    GLuint getID() const { return m_program; }
    const ShaderSourceDesc& getSourceDesc() const { return m_sourceDesc; }

    /**
     * @brief Set a name for this shader (for debugging/logging)
     */
    void setName(const std::string& name) { m_name = name; }
    void setSourceNames(const std::string& vertexSourceName, const std::string& fragmentSourceName) {
        m_sourceDesc.vertex_source_name = vertexSourceName;
        m_sourceDesc.fragment_source_name = fragmentSourceName;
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
    ShaderSourceDesc m_sourceDesc;
    std::string m_name;
    std::unordered_map<std::string, GLint> m_uniformCache;

    void clearUniformCache();
    GLuint compileShader(GLenum type, const char* source);
    [[nodiscard]] std::string expandIncludes(
        const std::string& source,
        const std::string& sourceName) const;
};

} // namespace AnimationAPP
