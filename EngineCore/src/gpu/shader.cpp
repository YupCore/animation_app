#include "gpu/shader.h"

#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "common/utilities.h"

#include <filesystem>
#include <sstream>
#include <utility>
#include <vector>

namespace AnimationAPP {

namespace {

void unbind_program_if_current(GLuint program)
{
    if (program == 0) {
        return;
    }
    GLint current_program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &current_program);
    if (static_cast<GLuint>(current_program) == program) {
        glUseProgram(0);
    }
}

} // namespace

Shader::Shader()
    : m_program(0)
{
}

Shader::~Shader()
{
    destroy();
}

Shader::Shader(Shader&& other) noexcept
    : m_program(std::exchange(other.m_program, 0))
    , m_sourceDesc(std::move(other.m_sourceDesc))
    , m_name(std::move(other.m_name))
{
}

Shader& Shader::operator=(Shader&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_program = std::exchange(other.m_program, 0);
        m_sourceDesc = std::move(other.m_sourceDesc);
        m_name = std::move(other.m_name);
    }
    return *this;
}

bool Shader::loadFromSource(const char* vertexSource, const char* fragmentSource)
{
    ShaderSourceDesc desc;
    desc.vertex_source = vertexSource ? vertexSource : "";
    desc.fragment_source = fragmentSource ? fragmentSource : "";
    desc.vertex_source_name = m_sourceDesc.vertex_source_name;
    desc.fragment_source_name = m_sourceDesc.fragment_source_name;
    return loadFromSource(desc);
}

bool Shader::loadFromSource(const std::string& vertexSource, const std::string& fragmentSource)
{
    ShaderSourceDesc desc;
    desc.vertex_source = vertexSource;
    desc.fragment_source = fragmentSource;
    desc.vertex_source_name = m_sourceDesc.vertex_source_name;
    desc.fragment_source_name = m_sourceDesc.fragment_source_name;
    return loadFromSource(desc);
}

bool Shader::loadFromSource(const ShaderSourceDesc& source_desc)
{
    if (!source_desc.isValid()) {
        ENGINE_LOG_ERROR("Shader '%s' load failed: empty source", m_name.c_str());
        return false;
    }

    m_sourceDesc = source_desc;
    const std::string expanded_vertex =
        expandIncludes(m_sourceDesc.vertex_source, m_sourceDesc.vertex_source_name);
    const std::string expanded_fragment =
        expandIncludes(m_sourceDesc.fragment_source, m_sourceDesc.fragment_source_name);

    GLuint vertexShader = compileShader(GL_VERTEX_SHADER, expanded_vertex.c_str());
    if (vertexShader == 0) {
        return false;
    }

    GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, expanded_fragment.c_str());
    if (fragmentShader == 0) {
        glDeleteShader(vertexShader);
        return false;
    }

    if (m_program != 0) {
        unbind_program_if_current(m_program);
        glDeleteProgram(m_program);
    }
    clearUniformCache();
    m_program = glCreateProgram();
    GlHelpers::labelObject(GL_PROGRAM, m_program, m_name.c_str());
    glAttachShader(m_program, vertexShader);
    glAttachShader(m_program, fragmentShader);
    glLinkProgram(m_program);

    GLint success = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &success);
    if (!success) {
        GLint logLength = 0;
        glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength);
        glGetProgramInfoLog(m_program, logLength, nullptr, log.data());
        ENGINE_LOG_ERROR(
            "Shader '%s' linking failed (vertex=%s fragment=%s): %s",
            m_name.c_str(),
            m_sourceDesc.vertex_source_name.empty() ? "<memory>" : m_sourceDesc.vertex_source_name.c_str(),
            m_sourceDesc.fragment_source_name.empty() ? "<memory>" : m_sourceDesc.fragment_source_name.c_str(),
            log.data());
        render_debug_log_gl_errors("Shader::loadFromSource link");

        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        glDeleteProgram(m_program);
        m_program = 0;
        return false;
    }

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "Shader '%s' compiled and linked successfully (vertex=%s fragment=%s)",
            m_name.c_str(),
            m_sourceDesc.vertex_source_name.empty() ? "<memory>" : m_sourceDesc.vertex_source_name.c_str(),
            m_sourceDesc.fragment_source_name.empty() ? "<memory>" : m_sourceDesc.fragment_source_name.c_str());
    }
    return true;
}

std::string Shader::expandIncludes(
    const std::string& source,
    const std::string& sourceName) const
{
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

GLuint Shader::compileShader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint success = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        GLint logLength = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        std::vector<char> log(logLength);
        glGetShaderInfoLog(shader, logLength, nullptr, log.data());

        const char* shaderType = (type == GL_VERTEX_SHADER) ? "Vertex" : "Fragment";
        const std::string& sourceName =
            (type == GL_VERTEX_SHADER)
            ? m_sourceDesc.vertex_source_name
            : m_sourceDesc.fragment_source_name;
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

void Shader::use() const
{
    glUseProgram(m_program);
}

void Shader::clearUniformCache()
{
    m_uniformCache.clear();
}

GLint Shader::getUniformLocation(const char* name)
{
    if (name == nullptr) return -1;
    auto it = m_uniformCache.find(name);
    if (it != m_uniformCache.end()) {
        return it->second;
    }
    GLint location = glGetUniformLocation(m_program, name);
    m_uniformCache[name] = location;
    return location;
}

GLint Shader::requireUniform(const char* name, const char* context)
{
    const GLint location = getUniformLocation(name);
    if (location < 0 && context != nullptr) {
        ENGINE_LOG_ERROR(
            "Shader '%s': required uniform '%s' not found in %s",
            m_name.c_str(), name, context);
    }
    return location;
}

void Shader::setInt(const char* name, int value)
{
    glUniform1i(getUniformLocation(name), value);
}

void Shader::setFloat(const char* name, float value)
{
    glUniform1f(getUniformLocation(name), value);
}

void Shader::setVec2(const char* name, float x, float y)
{
    glUniform2f(getUniformLocation(name), x, y);
}

void Shader::setVec3(const char* name, float x, float y, float z)
{
    glUniform3f(getUniformLocation(name), x, y, z);
}

void Shader::setVec4(const char* name, float x, float y, float z, float w)
{
    glUniform4f(getUniformLocation(name), x, y, z, w);
}

void Shader::setMat4(const char* name, const float* matrix)
{
    glUniformMatrix4fv(getUniformLocation(name), 1, GL_FALSE, matrix);
}

// Location-based setters (no string lookup).
// A negative `location` (GL returns -1 for unknown uniform names) is a
// silent no-op here. Callers that want to know about missing uniforms
// should use requireUniform() (which logs and asserts) or
// getUniformLocation() (silent) and branch explicitly.
void Shader::setInt(GLint location, int value) const
{
    if (location < 0) return;
    glUniform1i(location, value);
}

void Shader::setFloat(GLint location, float value) const
{
    if (location < 0) return;
    glUniform1f(location, value);
}

void Shader::setVec2(GLint location, float x, float y) const
{
    if (location < 0) return;
    glUniform2f(location, x, y);
}

void Shader::setVec3(GLint location, float x, float y, float z) const
{
    if (location < 0) return;
    glUniform3f(location, x, y, z);
}

void Shader::setVec4(GLint location, float x, float y, float z, float w) const
{
    if (location < 0) return;
    glUniform4f(location, x, y, z, w);
}

void Shader::setIVec2(GLint location, int x, int y) const
{
    if (location < 0) return;
    glUniform2i(location, x, y);
}

void Shader::setIVec4(GLint location, int x, int y, int z, int w) const
{
    if (location < 0) return;
    glUniform4i(location, x, y, z, w);
}

void Shader::setMat3(GLint location, const float* matrix) const
{
    if (location < 0) return;
    glUniformMatrix3fv(location, 1, GL_FALSE, matrix);
}

void Shader::setMat4(GLint location, const float* matrix) const
{
    if (location < 0) return;
    glUniformMatrix4fv(location, 1, GL_FALSE, matrix);
}

void Shader::bindSamplerUnit(const char* name, GLuint unit, const char* context)
{
    const GLint loc = requireUniform(name, context);
    if (loc >= 0) {
        glUniform1i(loc, static_cast<GLint>(unit));
    }
}

void Shader::bindUniformBlock(const char* name, GLuint binding, const char* context)
{
    if (m_program == 0) return;
    const GLuint block_index = glGetUniformBlockIndex(m_program, name);
    if (block_index == GL_INVALID_INDEX) {
        if (context != nullptr) {
            ENGINE_LOG_ERROR(
                "Shader '%s': uniform block '%s' not found in %s",
                m_name.c_str(), name, context);
        }
        return;
    }
    glUniformBlockBinding(m_program, block_index, binding);
}

bool Shader::recreate()
{
    if (!m_sourceDesc.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG("Shader::recreate '%s' - No stored sources, cannot recreate", m_name.c_str());
        }
        return false;
    }

    if (render_debug_enabled()) {
        ENGINE_LOG("Shader::recreate '%s' - Recompiling from stored sources...", m_name.c_str());
    }
    m_program = 0;
    return loadFromSource(m_sourceDesc);
}

void Shader::destroy()
{
    if (m_program != 0) {
        unbind_program_if_current(m_program);
        glDeleteProgram(m_program);
        m_program = 0;
    }
    clearUniformCache();
}

} // namespace AnimationAPP
