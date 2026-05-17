#include "rendering/gl/shader.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <filesystem>
#include <sstream>
#include <vector>
#include <utility>

namespace AnimationAPP {

Shader::Shader() 
    : m_program(0) 
{
}

Shader::~Shader() {
    destroy();
}

Shader::Shader(Shader&& other) noexcept
    : m_program(std::exchange(other.m_program, 0))
    , m_vertexSource(std::move(other.m_vertexSource))
    , m_fragmentSource(std::move(other.m_fragmentSource))
    , m_name(std::move(other.m_name))
    , m_vertexSourceName(std::move(other.m_vertexSourceName))
    , m_fragmentSourceName(std::move(other.m_fragmentSourceName))
{
}

Shader& Shader::operator=(Shader&& other) noexcept {
    if (this != &other) {
        destroy();
        m_program = std::exchange(other.m_program, 0);
        m_vertexSource = std::move(other.m_vertexSource);
        m_fragmentSource = std::move(other.m_fragmentSource);
        m_name = std::move(other.m_name);
        m_vertexSourceName = std::move(other.m_vertexSourceName);
        m_fragmentSourceName = std::move(other.m_fragmentSourceName);
    }
    return *this;
}

bool Shader::loadFromSource(const char* vertexSource, const char* fragmentSource) {
    m_vertexSource = expandIncludes(vertexSource ? vertexSource : "", m_vertexSourceName);
    m_fragmentSource = expandIncludes(fragmentSource ? fragmentSource : "", m_fragmentSourceName);

    // Compile shaders
    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, m_vertexSource.c_str());
    if (vertexShader == 0) return false;
    
    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, m_fragmentSource.c_str());
    if (fragmentShader == 0) {
        glDeleteShader(vertexShader);
        return false;
    }
    
    // Link program
    if (m_program != 0) {
        glDeleteProgram(m_program);
    }
    m_program = glCreateProgram();
    render_debug_label_gl_object(GL_PROGRAM, m_program, m_name.c_str());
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
        ENGINE_LOG_ERROR(
            "Shader '%s' linking failed (vertex=%s fragment=%s): %s",
            m_name.c_str(),
            m_vertexSourceName.empty() ? "<memory>" : m_vertexSourceName.c_str(),
            m_fragmentSourceName.empty() ? "<memory>" : m_fragmentSourceName.c_str(),
            log.data());
        render_debug_log_gl_errors("Shader::loadFromSource link");
        
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        glDeleteProgram(m_program);
        m_program = 0;
        return false;
    }
    
    // Clean up shaders (they're linked into program now)
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    
    ENGINE_LOG(
        "Shader '%s' compiled and linked successfully (vertex=%s fragment=%s)",
        m_name.c_str(),
        m_vertexSourceName.empty() ? "<memory>" : m_vertexSourceName.c_str(),
        m_fragmentSourceName.empty() ? "<memory>" : m_fragmentSourceName.c_str());

    return true;
}

bool Shader::loadFromSource(const std::string& vertexSource, const std::string& fragmentSource) {
    return loadFromSource(vertexSource.c_str(), fragmentSource.c_str());
}

std::string Shader::expandIncludes(
    const std::string& source,
    const std::string& sourceName) const {
    std::filesystem::path source_path(sourceName);
    std::string source_name_for_line = sourceName;
    const std::size_t variant_suffix = source_name_for_line.find('+');
    if (variant_suffix != std::string::npos) {
        source_name_for_line = source_name_for_line.substr(0, variant_suffix);
        source_path = std::filesystem::path(source_name_for_line);
    }
    const std::filesystem::path base_dir =
        source_path.has_parent_path() ? source_path.parent_path() : std::filesystem::path{};

    std::istringstream input(source);
    std::ostringstream output;
    std::string line;
    int line_number = 1;
    while (std::getline(input, line)) {
        const std::size_t include_pos = line.find("#include");
        if (include_pos == std::string::npos) {
            output << line << '\n';
            ++line_number;
            continue;
        }

        const std::size_t first_quote = line.find('"', include_pos);
        const std::size_t second_quote =
            first_quote == std::string::npos ? std::string::npos : line.find('"', first_quote + 1u);
        if (first_quote == std::string::npos || second_quote == std::string::npos) {
            output << line << '\n';
            ++line_number;
            continue;
        }

        const std::string include_name =
            line.substr(first_quote + 1u, second_quote - first_quote - 1u);
        std::filesystem::path include_path = base_dir / include_name;
        std::string include_source;
        const std::string include_path_string = include_path.generic_string();
        bool loaded_include =
            Utilities::LoadString(include_path_string.c_str(), include_source);
        if (!loaded_include && base_dir.empty()) {
            include_path = std::filesystem::path("assets/shaders") / include_name;
            loaded_include =
                Utilities::LoadString(include_path.generic_string().c_str(), include_source);
        }
        if (!loaded_include) {
            ENGINE_LOG_ERROR(
                "Shader '%s' include '%s' not found from source '%s'",
                m_name.c_str(),
                include_path.generic_string().c_str(),
                sourceName.empty() ? "<memory>" : sourceName.c_str());
            output << line << '\n';
            ++line_number;
            continue;
        }

        output << "#line 1\n";
        output << expandIncludes(include_source, include_path.generic_string());
        output << "#line " << (line_number + 1) << '\n';
        ++line_number;
    }
    return output.str();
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
        const std::string& sourceName =
            (type == GL_VERTEX_SHADER) ? m_vertexSourceName : m_fragmentSourceName;
        ENGINE_LOG_ERROR(
            "%s shader compilation failed for '%s' (source=%s): %s",
            shaderType,
            m_name.c_str(),
            sourceName.empty() ? "<memory>" : sourceName.c_str(),
            log.data());
        render_debug_log_gl_errors("Shader::compileShader");
        
        glDeleteShader(shader);
        return 0;
    }
    
    return shader;
}

void Shader::use() const {
    glUseProgram(m_program);
}

GLint Shader::getUniformLocation(const char* name) {
    GLint location = glGetUniformLocation(m_program, name);
    
    if (location == -1) {
        ENGINE_LOG("Warning: Uniform '%s' not found in shader '%s'", name, m_name.c_str());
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

bool Shader::recreate() {
    if (m_vertexSource.empty() || m_fragmentSource.empty()) {
        ENGINE_LOG("Shader::recreate '%s' - No stored sources, cannot recreate", m_name.c_str());
        return false;
    }

    ENGINE_LOG("Shader::recreate '%s' - Recompiling from stored sources...", m_name.c_str());

    // Clear existing program (GPU handle is invalid after context loss anyway)
    m_program = 0;
    
    // Recompile from stored sources
    return loadFromSource(m_vertexSource.c_str(), m_fragmentSource.c_str());
}

void Shader::destroy() {
    if (m_program != 0) {
        glDeleteProgram(m_program);
        m_program = 0;
    }
    
    // Don't clear sources - we may need them for recreation
    // Sources are only cleared when the Shader object is destroyed
}

} // namespace AnimationAPP
