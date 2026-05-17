#include "rendering/gl/texture.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"
#include <utility>
#include <vector>

namespace AnimationAPP {

namespace {

int bytes_per_component(GLenum type) {
    switch (type) {
    case GL_UNSIGNED_BYTE:
    case GL_BYTE:
        return 1;
    case GL_UNSIGNED_SHORT:
    case GL_SHORT:
    case GL_HALF_FLOAT:
        return 2;
    case GL_UNSIGNED_INT:
    case GL_INT:
    case GL_FLOAT:
        return 4;
    default:
        return 0;
    }
}

int channel_count(GLenum format) {
    switch (format) {
    case GL_RED:
        return 1;
    case GL_RG:
        return 2;
    case GL_RGB:
        return 3;
    case GL_RGBA:
    default:
        return 4;
    }
}

class ScopedUnpackAlignment {
public:
    explicit ScopedUnpackAlignment(GLint alignment)
    {
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &m_previous);
        glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    }

    ~ScopedUnpackAlignment()
    {
        glPixelStorei(GL_UNPACK_ALIGNMENT, m_previous);
    }

    ScopedUnpackAlignment(const ScopedUnpackAlignment&) = delete;
    ScopedUnpackAlignment& operator=(const ScopedUnpackAlignment&) = delete;

private:
    GLint m_previous = 4;
};

} // namespace

Texture2D::Texture2D()
    : m_textureID(0)
    , m_created(false)
    , m_keepData(false)
{
}

Texture2D::~Texture2D()
{
    destroy();
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : m_textureID(std::exchange(other.m_textureID, 0))
    , m_desc(other.m_desc)
    , m_created(std::exchange(other.m_created, false))
    , m_keepData(std::exchange(other.m_keepData, false))
    , m_name(std::move(other.m_name))
    , m_backupData(std::move(other.m_backupData))
{
    other.m_desc = TextureDesc{};
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept
{
    if (this != &other) {
        destroy();

        m_textureID = std::exchange(other.m_textureID, 0);
        m_desc = other.m_desc;
        m_created = std::exchange(other.m_created, false);
        m_keepData = std::exchange(other.m_keepData, false);
        m_name = std::move(other.m_name);
        m_backupData = std::move(other.m_backupData);
        other.m_desc = TextureDesc{};
    }
    return *this;
}

    [[nodiscard]] bool Texture2D::create(const std::string& debugName, int width, int height, const void* data, GLenum internalFormat,
                       GLenum format, GLenum type, bool keepData)
{
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.target = GL_TEXTURE_2D;
    desc.internal_format = internalFormat;
    desc.format = format;
    desc.type = type;
    desc.min_filter = m_desc.min_filter;
    desc.mag_filter = m_desc.mag_filter;
    desc.wrap_s = m_desc.wrap_s;
    desc.wrap_t = m_desc.wrap_t;
    return create(debugName, desc, data, keepData);
}

[[nodiscard]] bool Texture2D::create(
    const std::string& debugName,
    const TextureDesc& desc,
    const void* data,
    bool keepData)
{
    if (desc.target != GL_TEXTURE_2D) {
        ENGINE_LOG("Texture2D::create - Unsupported target: 0x%x", desc.target);
        return false;
    }
    if (desc.width <= 0 || desc.height <= 0) {
        ENGINE_LOG(
            "Texture2D::create - Invalid dimensions: %dx%d",
            desc.width,
            desc.height);
        return false;
    }

    destroy(); // Clean up existing texture if any

    m_name = debugName;
    m_desc = desc;
    m_keepData = keepData;

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        ENGINE_LOG("Texture2D::create - Failed to generate texture");
        return false;
    }
    render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());

    glBindTexture(GL_TEXTURE_2D, m_textureID);

    // Set parameters
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_desc.min_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_desc.mag_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_desc.wrap_s);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_desc.wrap_t);

    // Uploads use tightly packed CPU rows. RGB/R textures with odd widths are
    // otherwise misread by OpenGL's default 4-byte unpack alignment.
    {
        const ScopedUnpackAlignment unpack_alignment(1);
        glTexImage2D(GL_TEXTURE_2D, 0, m_desc.internal_format, m_desc.width, m_desc.height,
                     0, m_desc.format, m_desc.type, data);
    }

    checkGLError("Texture2D::create");

    m_created = true;

    m_backupData.clear();
    if (m_keepData && data) {
        const int component_bytes = bytes_per_component(m_desc.type);
        const int channels = channel_count(m_desc.format);
        if (component_bytes > 0 && channels > 0) {
            const std::size_t byte_count =
                static_cast<std::size_t>(m_desc.width) *
                static_cast<std::size_t>(m_desc.height) *
                static_cast<std::size_t>(channels) *
                static_cast<std::size_t>(component_bytes);
            const auto* bytes = static_cast<const unsigned char*>(data);
            m_backupData.assign(bytes, bytes + byte_count);
        }
    }

    return true;
}

void Texture2D::update(const void* data, int x, int y, int width, int height)
{
    if (!m_created || m_textureID == 0) {
        ENGINE_LOG("Texture2D::update - Texture not created");
        return;
    }

    if (width < 0) width = m_desc.width;
    if (height < 0) height = m_desc.height;

    glBindTexture(GL_TEXTURE_2D, m_textureID);
    {
        const ScopedUnpackAlignment unpack_alignment(1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, m_desc.format, m_desc.type, data);
    }

    checkGLError("Texture2D::update");
}

void Texture2D::clear(float r, float g, float b, float a)
{
    if (!m_created || m_textureID == 0) {
        return;
    }

    // Use FBO-based clear for GPU efficiency (avoids CPU allocation)
    GLuint tempFBO;
    glGenFramebuffers(1, &tempFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, tempFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_textureID, 0);
    
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT);
    
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &tempFBO);

    checkGLError("Texture2D::clear");
}

std::vector<unsigned char> Texture2D::read(int x, int y, int width, int height) const
{
    if (!m_created || m_textureID == 0) {
        ENGINE_LOG("Texture2D::read - Texture not created");
        return {};
    }

    // Default to full texture dimensions
    if (width < 0) width = m_desc.width - x;
    if (height < 0) height = m_desc.height - y;

    // Validate bounds
    if (x < 0 || y < 0 || x + width > m_desc.width || y + height > m_desc.height) {
        ENGINE_LOG("Texture2D::read - Invalid region: x=%d y=%d w=%d h=%d (texture: %dx%d)",
                x, y, width, height, m_desc.width, m_desc.height);
        return {};
    }

    int channels = getChannelCount();
    
    // Create temporary FBO for reading
    GLuint tempFBO;
    glGenFramebuffers(1, &tempFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, tempFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_textureID, 0);

    std::vector<unsigned char> result;
    
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        size_t dataSize = static_cast<size_t>(width) * height * channels;
        result.resize(dataSize);

        // Ensure tight packing for non-4-byte-aligned rows (crucial for RGB/Red formats)
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        
        // Read directly using the texture's internal format
        glReadPixels(x, y, width, height, m_desc.format, GL_UNSIGNED_BYTE, result.data());
        
        // Restore default alignment
        glPixelStorei(GL_PACK_ALIGNMENT, 4);

        GLenum error = glGetError();
        if (error != GL_NO_ERROR) {
            ENGINE_LOG("Texture2D::read - glReadPixels failed: 0x%x (format: 0x%x)", error, m_desc.format);
            result.clear();
        }
    } else {
        ENGINE_LOG("Texture2D::read - FBO incomplete");
    }

    // Cleanup
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &tempFBO);

    return result;
}

void Texture2D::bind(int unit) const
{
    if (m_textureID == 0) return;

    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, m_textureID);
}

void Texture2D::destroy()
{
    if (m_textureID != 0) {
        glDeleteTextures(1, &m_textureID);
        m_textureID = 0;
    }
    m_created = false;
}

bool Texture2D::recreate()
{
    const bool keep_data = m_keepData && !m_backupData.empty();
    const TextureDesc desc = m_desc;
    const bool keep_data_flag = m_keepData;
    const std::string name = m_name;
    std::vector<unsigned char> backup = m_backupData;
    const bool recreated = create(
        m_name,
        m_desc,
        keep_data ? backup.data() : nullptr,
        m_keepData);
    if (!recreated) {
        m_desc = desc;
        m_keepData = keep_data_flag;
        m_name = name;
        m_backupData = std::move(backup);
        ENGINE_LOG("Texture2D::recreate - Failed to recreate texture [%s]", m_name.c_str());
    }
    return recreated;
}

void Texture2D::setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT)
{
    m_desc.min_filter = minFilter;
    m_desc.mag_filter = magFilter;
    m_desc.wrap_s = wrapS;
    m_desc.wrap_t = wrapT;

    if (m_textureID == 0) return;

    glBindTexture(GL_TEXTURE_2D, m_textureID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_desc.min_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_desc.mag_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_desc.wrap_s);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_desc.wrap_t);
}

int Texture2D::getChannelCount() const
{
    return channel_count(m_desc.format);
}

uint64_t Texture2D::getMemorySize() const
{
    int bytesPerPixel = 4; // Default to 4 (e.g., GL_RGBA8)
    switch (m_desc.internal_format) {
    case GL_R8:
#ifdef GL_R16
    case GL_R16:
#endif
    case GL_R16F:
    case GL_R32F:
        bytesPerPixel = 1;
        break;
    case GL_RG8:
#ifdef GL_RG16
    case GL_RG16:
#endif
    case GL_RG16F:
    case GL_RG32F:
        bytesPerPixel = 2;
        break;
    case GL_RGB8:
#ifdef GL_RGB16
    case GL_RGB16:
#endif
    case GL_RGB16F:
    case GL_RGB32F:
        bytesPerPixel = 3;
        break;
    case GL_RGBA8:
#ifdef GL_RGBA16
    case GL_RGBA16:
#endif
    case GL_RGBA16F:
    case GL_RGBA32F:
        bytesPerPixel = 4;
        break;
    default:
        bytesPerPixel = 4; // Fallback
        break;
    }
    size_t gpuSize = static_cast<size_t>(m_desc.width) * static_cast<size_t>(m_desc.height) * static_cast<size_t>(bytesPerPixel);
    return gpuSize;
}

} // namespace AnimationAPP
