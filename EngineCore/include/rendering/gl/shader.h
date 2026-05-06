#pragma once

#include "gl_resource.h"
#include <string>
#include <unordered_map>

namespace AnimationAPP {

/**
 * @brief Shader program wrapper with automatic recreation support
 * 
 * Stores shader source code to enable recreation after OpenGL context loss.
 * Implements IGLResource for centralized resource management.
 */
class Shader : public IGLResource, public std::enable_shared_from_this<Shader> {
public:
    Shader();
    ~Shader() override;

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

    // =========================================================================
    // IGLResource Interface Implementation
    // =========================================================================

    /**
     * @brief Recreate shader program from stored sources
     * @return true if recreation successful
     */
    [[nodiscard]] bool recreate() override;

    /**
     * @brief Destroy the shader program
     */
    void destroy() override;

    /**
     * @brief Check if shader program is valid
     */
    [[nodiscard]] bool isValid() const override { return m_program != 0; }

    /**
     * @brief Get resource type
     */
    [[nodiscard]] ResourceType getResourceType() const override { return ResourceType::Shader; }

    /**
     * @brief Get shader name for debugging
     */
    [[nodiscard]] std::string getResourceName() const override { return m_name; }

private:
    GLuint m_program;
    std::unordered_map<std::string, GLint> m_uniformCache;

    // Stored sources for recreation
    std::string m_vertexSource;
    std::string m_fragmentSource;
    std::string m_name;

    GLuint compileShader(GLenum type, const char* source);
    GLint getUniformLocation(const char* name);
};

} // namespace AnimationAPP