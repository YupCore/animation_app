#include "rendering/gl/shader.h"
#include <vector>
#include <utility>

namespace AnimationAPP {

// Static for tracking currently bound program (optimization)
static GLuint s_currentProgram = 0;

Shader::Shader() 
    : m_program(0) 
{
}

Shader::~Shader() {
    destroy();
}

Shader::Shader(Shader&& other) noexcept
    : m_program(std::exchange(other.m_program, 0))
    , m_uniformCache(std::move(other.m_uniformCache))
    , m_vertexSource(std::move(other.m_vertexSource))
    , m_fragmentSource(std::move(other.m_fragmentSource))
    , m_name(std::move(other.m_name))
{
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        destroy();
        m_program = std::exchange(other.m_program, 0);
        m_uniformCache = std::move(other.m_uniformCache);
        m_vertexSource = std::move(other.m_vertexSource);
        m_fragmentSource = std::move(other.m_fragmentSource);
        m_name = std::move(other.m_name);
    }
    return *this;
}

bool Shader::loadFromSource(const char* vertexSource, const char* fragmentSource) {
    // Store sources for potential recreation
    m_vertexSource = vertexSource;
    m_fragmentSource = fragmentSource;

    // Compile shaders
    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource);
    if (vertexShader == 0) return false;
    
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (fragmentShader == 0) {
        glDeleteShader(vertexShader);
        return false;
    }
    
    // Link program
    if (m_program != 0) {
        glDeleteProgram(m_program);
        m_uniformCache.clear();
    }
    m_program = glCreateProgram();
    glAttachShader(m_program, vertexShader);
    glAttachShader(m_program, fragmentShader);
    glLinkProgram(m_program);
    
    // Check linking status
    GLint success;
    glGetProgramiv(m_program, GL_LINK_STATUS, &success);
    if (!success) {
        GLint logLength;
        glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength);
        glGetProgramInfoLog(m_program, logLength, nullptr, log.data());
        SDL_Log("Shader '%s' linking failed: %s", m_name.c_str(), log.data());
        
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        glDeleteProgram(m_program);
        m_program = 0;
        return false;
    }
    
    // Clean up shaders (they're linked into program now)
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    
    SDL_Log("Shader '%s' compiled and linked successfully", m_name.c_str());

    // Auto-register with GLResourceManager if managed by shared_ptr
    if (auto self = weak_from_this().lock()) {
        GLResourceManager::instance().registerResource(self);
    }

    return true;
}

bool Shader::loadFromSource(const std::string& vertexSource, const std::string& fragmentSource) {
    return loadFromSource(vertexSource.c_str(), fragmentSource.c_str());
}

GLuint Shader::compileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    
    // Check compilation status
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        GLint logLength;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength);
        glGetShaderInfoLog(shader, logLength, nullptr, log.data());
        
        const char* shaderType = (type == GL_VERTEX_SHADER) ? "Vertex" : "Fragment";
        SDL_Log("%s shader compilation failed for '%s': %s", shaderType, m_name.c_str(), log.data());
        
        glDeleteShader(shader);
        return 0;
    }
    
    return shader;
}

void Shader::use() const {
    if (m_program != s_currentProgram) {
        glUseProgram(m_program);
        s_currentProgram = m_program;
    }
}

GLint Shader::getUniformLocation(const char* name) {
    // Check cache first
    auto it = m_uniformCache.find(name);
    if (it != m_uniformCache.end()) {
        return it->second;
    }
    
    // Get location and cache it
    GLint location = glGetUniformLocation(m_program, name);
    m_uniformCache[name] = location;
    
    if (location == -1) {
        SDL_Log("Warning: Uniform '%s' not found in shader '%s'", name, m_name.c_str());
    }
    
    return location;
}

void Shader::setInt(const char* name, int value) {
    glUniform1i(getUniformLocation(name), value);
}

void Shader::setFloat(const char* name, float value) {
    glUniform1f(getUniformLocation(name), value);
}

void Shader::setVec2(const char* name, float x, float y) {
    glUniform2f(getUniformLocation(name), x, y);
}

void Shader::setVec3(const char* name, float x, float y, float z) {
    glUniform3f(getUniformLocation(name), x, y, z);
}

void Shader::setVec4(const char* name, float x, float y, float z, float w) {
    glUniform4f(getUniformLocation(name), x, y, z, w);
}

void Shader::setMat4(const char* name, const float* matrix) {
    glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, matrix);
}

// ============================================================================
// IGLResource Implementation
// ============================================================================

bool Shader::recreate() {
    if (m_vertexSource.empty() || m_fragmentSource.empty()) {
        SDL_Log("Shader::recreate '%s' - No stored sources, cannot recreate", m_name.c_str());
        return false;
    }

    SDL_Log("Shader::recreate '%s' - Recompiling from stored sources...", m_name.c_str());

    // Clear existing program (GPU handle is invalid after context loss anyway)
    m_program = 0;
    m_uniformCache.clear();
    
    // Reset static tracking since context was lost
    s_currentProgram = 0;

    // Recompile from stored sources
    return loadFromSource(m_vertexSource.c_str(), m_fragmentSource.c_str());
}

void Shader::destroy() {
    if (m_program != 0) {
        glDeleteProgram(m_program);
        m_program = 0;
    }
    m_uniformCache.clear();
    
    // Don't clear sources - we may need them for recreation
    // Sources are only cleared when the Shader object is destroyed
}

} // namespace AnimationAPP
