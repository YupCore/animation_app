#include "rendering/gl/texture.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"
#include <algorithm>
#include <cstring>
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

bool encode_clear_component(GLenum type, float value, unsigned char* dst)
{
    switch (type) {
    case GL_UNSIGNED_BYTE: {
        const float clamped = std::max(0.0f, std::min(1.0f, value));
        *dst = static_cast<unsigned char>(clamped * 255.0f + 0.5f);
        return true;
    }
    case GL_FLOAT: {
        std::memcpy(dst, &value, sizeof(float));
        return true;
    }
    default:
        return false;
    }
}

std::size_t texture_byte_count(const TextureDesc& desc)
{
    const int component_bytes = bytes_per_component(desc.type);
    const int channels = channel_count(desc.format);
    if (component_bytes <= 0 || channels <= 0 || !desc.isValid()) {
        return 0;
    }
    return static_cast<std::size_t>(desc.width) *
        static_cast<std::size_t>(desc.height) *
        static_cast<std::size_t>(desc.layer_count) *
        static_cast<std::size_t>(channels) *
        static_cast<std::size_t>(component_bytes);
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

Texture::Texture()
    : m_textureID(0)
    , m_created(false)
{
}

Texture::~Texture()
{
    destroy();
}

Texture::Texture(Texture&& other) noexcept
    : m_textureID(std::exchange(other.m_textureID, 0))
    , m_desc(other.m_desc)
    , m_created(std::exchange(other.m_created, false))
    , m_name(std::move(other.m_name))
    , m_backupData(std::move(other.m_backupData))
{
    other.m_desc = TextureDesc{};
}

Texture& Texture::operator=(Texture&& other) noexcept
{
    if (this != &other) {
        destroy();

        m_textureID = std::exchange(other.m_textureID, 0);
        m_desc = other.m_desc;
        m_created = std::exchange(other.m_created, false);
        m_name = std::move(other.m_name);
        m_backupData = std::move(other.m_backupData);
        other.m_desc = TextureDesc{};
    }
    return *this;
}

bool Texture::create(
    const std::string& debugName,
    int width,
    int height,
    const void* data,
    GLenum internalFormat,
    GLenum format,
    GLenum type,
    GpuResourceRestorePolicy restore_policy)
{
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.target = GL_TEXTURE_2D;
    desc.internal_format = internalFormat;
    desc.format = format;
    desc.type = type;
    desc.restore_policy = restore_policy;
    return create(debugName, desc, data);
}

bool Texture::create(
    const std::string& debugName,
    const TextureDesc& desc,
    const void* data)
{
    if (!desc.isValid()) {
        ENGINE_LOG(
            "Texture::create - Invalid descriptor target=0x%x size=%dx%d",
            desc.target,
            desc.width,
            desc.height);
        return false;
    }

    destroy(); // Clean up existing texture if any

    m_name = debugName;
    m_desc = desc;

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        ENGINE_LOG("Texture::create - Failed to generate texture");
        return false;
    }

    glBindTexture(m_desc.target, m_textureID);

    // Set parameters
    glTexParameteri(m_desc.target, GL_TEXTURE_MIN_FILTER, m_desc.sampler.min_filter);
    glTexParameteri(m_desc.target, GL_TEXTURE_MAG_FILTER, m_desc.sampler.mag_filter);
    glTexParameteri(m_desc.target, GL_TEXTURE_WRAP_S, m_desc.sampler.wrap_s);
    glTexParameteri(m_desc.target, GL_TEXTURE_WRAP_T, m_desc.sampler.wrap_t);

    // Uploads use tightly packed CPU rows. RGB/R textures with odd widths are
    // otherwise misread by OpenGL's default 4-byte unpack alignment.
    {
        const ScopedUnpackAlignment unpack_alignment(1);
        if (m_desc.target == GL_TEXTURE_2D_ARRAY) {
            glTexImage3D(
                m_desc.target,
                0,
                m_desc.internal_format,
                m_desc.width,
                m_desc.height,
                m_desc.layer_count,
                0,
                m_desc.format,
                m_desc.type,
                data);
        } else {
            glTexImage2D(
                m_desc.target,
                0,
                m_desc.internal_format,
                m_desc.width,
                m_desc.height,
                0,
                m_desc.format,
                m_desc.type,
                data);
        }
    }
    GlRenderDevice::labelObject(GL_TEXTURE, m_textureID, m_name.c_str());

    checkGLError("Texture::create");

    m_created = true;

    m_backupData.clear();
    if (restore_policy_keeps_cpu_payload(m_desc.restore_policy)) {
        const std::size_t byte_count = texture_byte_count(m_desc);
        if (byte_count == 0) {
            ENGINE_LOG("Texture::create - Unsupported data type");
            destroy();
            return false;
        }
        if (byte_count > kLargeCpuMirrorWarningBytes &&
            m_desc.restore_policy != GpuResourceRestorePolicy::PlatformBackup) {
            ENGINE_LOG(
                "Texture::create - CPU mirror for %s is large (%zu bytes, policy=%s)",
                m_name.c_str(),
                byte_count,
                restore_policy_name(m_desc.restore_policy));
        }
        m_backupData.resize(byte_count);
        if (data) {
            const auto* bytes = static_cast<const unsigned char*>(data);
            std::copy(bytes, bytes + byte_count, m_backupData.begin());
        } else {
            std::fill(m_backupData.begin(), m_backupData.end(), 0u);
        }
    }

    return true;
}

void Texture::update(const void* data, int x, int y, int width, int height)
{
    if (!m_created || m_textureID == 0) {
        ENGINE_LOG("Texture::update - Texture not created");
        return;
    }
    if (m_desc.target != GL_TEXTURE_2D) {
        ENGINE_LOG("Texture::update - Region update is only supported for GL_TEXTURE_2D");
        return;
    }

    if (width < 0) width = m_desc.width;
    if (height < 0) height = m_desc.height;

    glBindTexture(m_desc.target, m_textureID);
    {
        const ScopedUnpackAlignment unpack_alignment(1);
        glTexSubImage2D(m_desc.target, 0, x, y, width, height, m_desc.format, m_desc.type, data);
    }
    updateBackupRegion(data, x, y, width, height);

    checkGLError("Texture::update");
}

void Texture::clear(float r, float g, float b, float a)
{
    if (!m_created || m_textureID == 0) {
        return;
    }
    if (m_desc.target != GL_TEXTURE_2D) {
        ENGINE_LOG("Texture::clear - Clear is only supported for GL_TEXTURE_2D");
        return;
    }

    // Use FBO-based clear for GPU efficiency (avoids CPU allocation)
    GLuint tempFBO;
    glGenFramebuffers(1, &tempFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, tempFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_desc.target, m_textureID, 0);
    
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT);
    
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &tempFBO);
    updateBackupClear(r, g, b, a);

    checkGLError("Texture::clear");
}

std::vector<unsigned char> Texture::read(int x, int y, int width, int height) const
{
    if (!m_created || m_textureID == 0) {
        ENGINE_LOG("Texture::read - Texture not created");
        return {};
    }
    if (m_desc.target == GL_TEXTURE_2D_ARRAY) {
        return m_backupData;
    }
    if (m_desc.target != GL_TEXTURE_2D) {
        ENGINE_LOG("Texture::read - Unsupported texture target: 0x%x", m_desc.target);
        return {};
    }

    // Default to full texture dimensions
    if (width < 0) width = m_desc.width - x;
    if (height < 0) height = m_desc.height - y;

    // Validate bounds
    if (x < 0 || y < 0 || x + width > m_desc.width || y + height > m_desc.height) {
        ENGINE_LOG("Texture::read - Invalid region: x=%d y=%d w=%d h=%d (texture: %dx%d)",
                x, y, width, height, m_desc.width, m_desc.height);
        return {};
    }

    int channels = getChannelCount();
    
    // Create temporary FBO for reading
    GLuint tempFBO;
    glGenFramebuffers(1, &tempFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, tempFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_desc.target, m_textureID, 0);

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
            ENGINE_LOG("Texture::read - glReadPixels failed: 0x%x (format: 0x%x)", error, m_desc.format);
            result.clear();
        }
    } else {
        ENGINE_LOG("Texture::read - FBO incomplete");
    }

    // Cleanup
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &tempFBO);

    return result;
}

void Texture::bind(int unit) const
{
    if (m_textureID == 0) return;

    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(m_desc.target, m_textureID);
}

void Texture::destroy()
{
    if (m_textureID != 0) {
        glDeleteTextures(1, &m_textureID);
        m_textureID = 0;
    }
    m_created = false;
}

bool Texture::recreate()
{
    if (!restore_policy_keeps_cpu_payload(m_desc.restore_policy)) {
        ENGINE_LOG(
            "Texture::recreate - Texture [%s] is %s; owner must rebuild or recreate it",
            m_name.c_str(),
            restore_policy_name(m_desc.restore_policy));
        return false;
    }

    const bool keep_data = !m_backupData.empty();
    const TextureDesc desc = m_desc;
    const std::string name = m_name;
    std::vector<unsigned char> backup = m_backupData;
    const bool recreated = create(
        m_name,
        m_desc,
        keep_data ? backup.data() : nullptr);
    if (!recreated) {
        m_desc = desc;
        m_name = name;
        m_backupData = std::move(backup);
        ENGINE_LOG("Texture::recreate - Failed to recreate texture [%s]", m_name.c_str());
    }
    return recreated;
}

void Texture::setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT)
{
    m_desc.sampler.min_filter = minFilter;
    m_desc.sampler.mag_filter = magFilter;
    m_desc.sampler.wrap_s = wrapS;
    m_desc.sampler.wrap_t = wrapT;

    if (m_textureID == 0) return;

    glBindTexture(m_desc.target, m_textureID);

    glTexParameteri(m_desc.target, GL_TEXTURE_MIN_FILTER, m_desc.sampler.min_filter);
    glTexParameteri(m_desc.target, GL_TEXTURE_MAG_FILTER, m_desc.sampler.mag_filter);
    glTexParameteri(m_desc.target, GL_TEXTURE_WRAP_S, m_desc.sampler.wrap_s);
    glTexParameteri(m_desc.target, GL_TEXTURE_WRAP_T, m_desc.sampler.wrap_t);
}

int Texture::getChannelCount() const
{
    return channel_count(m_desc.format);
}

uint64_t Texture::getMemorySize() const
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
    size_t gpuSize =
        static_cast<size_t>(m_desc.width) *
        static_cast<size_t>(m_desc.height) *
        static_cast<size_t>(m_desc.layer_count) *
        static_cast<size_t>(bytesPerPixel);
    return gpuSize;
}

void Texture::updateBackupRegion(const void* data, int x, int y, int width, int height)
{
    if (!restore_policy_keeps_cpu_payload(m_desc.restore_policy) || !data ||
        m_backupData.empty() || m_desc.target != GL_TEXTURE_2D) {
        return;
    }
    if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
        x + width > m_desc.width || y + height > m_desc.height) {
        return;
    }

    const int component_bytes = bytes_per_component(m_desc.type);
    const int channels = channel_count(m_desc.format);
    if (component_bytes <= 0 || channels <= 0) {
        return;
    }

    const std::size_t bytes_per_pixel =
        static_cast<std::size_t>(component_bytes) * static_cast<std::size_t>(channels);
    const std::size_t src_stride = static_cast<std::size_t>(width) * bytes_per_pixel;
    const std::size_t expected_size =
        static_cast<std::size_t>(m_desc.width) *
        static_cast<std::size_t>(m_desc.height) *
        bytes_per_pixel;
    if (m_backupData.size() < expected_size) {
        return;
    }
    const auto* src = static_cast<const unsigned char*>(data);
    for (int row = 0; row < height; ++row) {
        const std::size_t dst_offset =
            (static_cast<std::size_t>(y + row) * static_cast<std::size_t>(m_desc.width) +
             static_cast<std::size_t>(x)) *
            bytes_per_pixel;
        std::copy(
            src + static_cast<std::size_t>(row) * src_stride,
            src + static_cast<std::size_t>(row + 1) * src_stride,
            m_backupData.begin() + static_cast<std::ptrdiff_t>(dst_offset));
    }
}

void Texture::updateBackupClear(float r, float g, float b, float a)
{
    if (!restore_policy_keeps_cpu_payload(m_desc.restore_policy) ||
        m_backupData.empty() || m_desc.target != GL_TEXTURE_2D) {
        return;
    }

    const int component_bytes = bytes_per_component(m_desc.type);
    const int channels = channel_count(m_desc.format);
    if (component_bytes <= 0 || channels <= 0) {
        return;
    }

    std::vector<unsigned char> pixel(
        static_cast<std::size_t>(component_bytes) * static_cast<std::size_t>(channels));
    const float values[] = {r, g, b, a};
    for (int channel = 0; channel < channels; ++channel) {
        if (!encode_clear_component(
                m_desc.type,
                values[channel],
                pixel.data() + static_cast<std::size_t>(channel) *
                    static_cast<std::size_t>(component_bytes))) {
            return;
        }
    }

    for (std::size_t offset = 0; offset + pixel.size() <= m_backupData.size(); offset += pixel.size()) {
        std::copy(pixel.begin(), pixel.end(), m_backupData.begin() + static_cast<std::ptrdiff_t>(offset));
    }
}

} // namespace AnimationAPP
