#include "rendering/gl/texture.h"
#include "rendering/renderer.h"
#include <vector>

namespace AnimationAPP {

Texture2D::Texture2D()
    : m_textureID(0)
    , m_width(0)
    , m_height(0)
    , m_internalFormat(GL_RGBA8)
    , m_format(GL_RGBA)
    , m_type(GL_UNSIGNED_BYTE)
    , m_minFilter(GL_LINEAR)
    , m_magFilter(GL_LINEAR)
    , m_wrapS(GL_CLAMP_TO_EDGE)
    , m_wrapT(GL_CLAMP_TO_EDGE)
    , m_created(false)
{
}

Texture2D::~Texture2D()
{
    destroy();
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : m_textureID(std::exchange(other.m_textureID, 0))
    , m_width(std::exchange(other.m_width, 0))
    , m_height(std::exchange(other.m_height, 0))
    , m_internalFormat(other.m_internalFormat)
    , m_format(other.m_format)
    , m_type(other.m_type)
    , m_minFilter(other.m_minFilter)
    , m_magFilter(other.m_magFilter)
    , m_wrapS(other.m_wrapS)
    , m_wrapT(other.m_wrapT)
    , m_created(std::exchange(other.m_created, false))
{
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept
{
    if (this != &other) {
        destroy();

        m_textureID = std::exchange(other.m_textureID, 0);
        m_width = std::exchange(other.m_width, 0);
        m_height = std::exchange(other.m_height, 0);
        m_internalFormat = other.m_internalFormat;
        m_format = other.m_format;
        m_type = other.m_type;
        m_minFilter = other.m_minFilter;
        m_magFilter = other.m_magFilter;
        m_wrapS = other.m_wrapS;
        m_wrapT = other.m_wrapT;
        m_created = std::exchange(other.m_created, false);
    }
    return *this;
}

    [[nodiscard]] bool Texture2D::create(const std::string& debugName, int width, int height, const void* data, GLenum internalFormat,
                       GLenum format, GLenum type, bool keepData)
{
    if (width <= 0 || height <= 0) {
        SDL_Log("Texture2D::create - Invalid dimensions: %dx%d", width, height);
        return false;
    }

    destroy(); // Clean up existing texture if any

    m_name = debugName;
    m_width = width;
    m_height = height;
    m_internalFormat = internalFormat;
    m_format = format;
    m_type = type;

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        SDL_Log("Texture2D::create - Failed to generate texture");
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, m_textureID);

    // Set default parameters
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_wrapS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_wrapT);

    // Allocate texture storage
    glTexImage2D(GL_TEXTURE_2D, 0, m_internalFormat, m_width, m_height,
                 0, m_format, m_type, data);

    checkGLError("Texture2D::create");

    m_created = true;

    // Auto-register with GLResourceManager if managed by shared_ptr
    if (auto self = weak_from_this().lock()) {
        GLResourceManager::instance().registerResource(self);
    }

    return true;
}

void Texture2D::update(const void* data, int x, int y, int width, int height)
{
    if (!m_created || m_textureID == 0) {
        SDL_Log("Texture2D::update - Texture not created");
        return;
    }

    if (width < 0) width = m_width;
    if (height < 0) height = m_height;

    glBindTexture(GL_TEXTURE_2D, m_textureID);
    glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, m_format, m_type, data);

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
        SDL_Log("Texture2D::read - Texture not created");
        return {};
    }

    // Default to full texture dimensions
    if (width < 0) width = m_width - x;
    if (height < 0) height = m_height - y;

    // Validate bounds
    if (x < 0 || y < 0 || x + width > m_width || y + height > m_height) {
        SDL_Log("Texture2D::read - Invalid region: x=%d y=%d w=%d h=%d (texture: %dx%d)",
                x, y, width, height, m_width, m_height);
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
        glReadPixels(x, y, width, height, m_format, GL_UNSIGNED_BYTE, result.data());
        
        // Restore default alignment
        glPixelStorei(GL_PACK_ALIGNMENT, 4);

        GLenum error = glGetError();
        if (error != GL_NO_ERROR) {
            SDL_Log("Texture2D::read - glReadPixels failed: 0x%x (format: 0x%x)", error, m_format);
            result.clear();
        }
    } else {
        SDL_Log("Texture2D::read - FBO incomplete");
    }

    // Cleanup
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &tempFBO);

    return result;
}

static int s_activeUnit = -1;

void Texture2D::bind(int unit) const
{
    if (m_textureID == 0) return;

    // Optimization: Only change active texture unit if necessary

    if (s_activeUnit != unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        s_activeUnit = unit;
    }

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
    destroy();

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        SDL_Log("Texture2D::recreate - Failed to generate texture");
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, m_textureID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_wrapS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_wrapT);

    checkGLError("Texture2D::recreate");

    m_created = true;
    return true;
}

void Texture2D::setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT)
{
    if (m_textureID == 0) return;

    glBindTexture(GL_TEXTURE_2D, m_textureID); // Bind ONCE

    m_minFilter = minFilter;
    m_magFilter = magFilter;
    m_wrapS = wrapS;
    m_wrapT = wrapT;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, m_minFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, m_magFilter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, m_wrapS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, m_wrapT);
}

int Texture2D::getChannelCount() const
{
    switch (m_format) {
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

uint64_t Texture2D::getMemorySize() const
{
    int bytesPerPixel = 4; // Default to 4 (e.g., GL_RGBA8)
    switch (m_internalFormat) {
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
    size_t gpuSize = static_cast<size_t>(m_width) * static_cast<size_t>(m_height) * static_cast<size_t>(bytesPerPixel);
    return gpuSize;
}

} // namespace AnimationAPP
