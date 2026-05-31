#include "rendering/gl/texture_array.h"

#include "platform/log.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace AnimationAPP {

namespace {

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

Texture2DArray::Texture2DArray() = default;

Texture2DArray::~Texture2DArray()
{
    destroy();
}

Texture2DArray::Texture2DArray(Texture2DArray&& other) noexcept
    : m_textureID(other.m_textureID)
    , m_desc(other.m_desc)
    , m_name(std::move(other.m_name))
    , m_backupData(std::move(other.m_backupData))
{
    other.m_textureID = 0;
    other.m_desc = TextureArrayDesc{};
}

Texture2DArray& Texture2DArray::operator=(Texture2DArray&& other) noexcept
{
    if (this != &other) {
        destroy();
        m_textureID = other.m_textureID;
        m_desc = other.m_desc;
        m_name = std::move(other.m_name);
        m_backupData = std::move(other.m_backupData);

        other.m_textureID = 0;
        other.m_desc = TextureArrayDesc{};
    }
    return *this;
}

bool Texture2DArray::create(const TextureArrayDesc& desc, const void* data)
{
    destroy();
    m_desc = desc;
    if (!m_desc.isValid()) {
        ENGINE_LOG("Texture2DArray::create - Invalid descriptor");
        m_desc = TextureArrayDesc{};
        return false;
    }

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        ENGINE_LOG("Texture2DArray::create - Failed to generate texture");
        return false;
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);
    glTexImage3D(
        GL_TEXTURE_2D_ARRAY,
        0,
        m_desc.internal_format,
        m_desc.width,
        m_desc.height,
        m_desc.layer_count,
        0,
        m_desc.format,
        m_desc.type,
        nullptr);

    int bytesPerPixel = 4;
    if (m_desc.format == GL_RGB) {
        bytesPerPixel = 3;
    } else if (m_desc.format == GL_RED) {
        bytesPerPixel = 1;
    }

    const size_t totalSize =
        static_cast<size_t>(m_desc.width) *
        static_cast<size_t>(m_desc.height) *
        static_cast<size_t>(m_desc.layer_count) *
        static_cast<size_t>(bytesPerPixel);
    m_backupData.resize(totalSize);

    {
        const ScopedUnpackAlignment unpack_alignment(1);
        glTexImage3D(
            GL_TEXTURE_2D_ARRAY,
            0,
            m_desc.internal_format,
            m_desc.width,
            m_desc.height,
            m_desc.layer_count,
            0,
            m_desc.format,
            m_desc.type,
            data);
    }

    if (data && totalSize > 0) {
        std::memcpy(m_backupData.data(), data, totalSize);
    } else if (totalSize > 0) {
        std::fill(m_backupData.begin(), m_backupData.end(), 0u);
    }

    if (!m_name.empty()) {
        render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());
    }
    setParameters(
        m_desc.sampler.min_filter,
        m_desc.sampler.mag_filter,
        m_desc.sampler.wrap_s,
        m_desc.sampler.wrap_t);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    ENGINE_LOG(
        "Texture2DArray created: %dx%dx%d layers [%s]",
        m_desc.width,
        m_desc.height,
        m_desc.layer_count,
        m_name.c_str());
    return true;
}

void Texture2DArray::bind(int unit) const
{
    if (m_textureID) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);
    }
}

void Texture2DArray::destroy()
{
    if (m_textureID) {
        glDeleteTextures(1, &m_textureID);
        m_textureID = 0;
    }
    m_desc = TextureArrayDesc{};
}

void Texture2DArray::setName(const std::string& name)
{
    m_name = name;
    if (m_textureID != 0) {
        render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());
    }
}

bool Texture2DArray::recreate()
{
    if (m_backupData.empty() || !m_desc.isValid()) {
        ENGINE_LOG(
            "Texture2DArray::recreate - No backup data available for %s",
            m_name.c_str());
        return false;
    }

    const TextureArrayDesc desc = m_desc;
    const std::string name = m_name;
    std::vector<uint8_t> backup = m_backupData;

    const bool recreated = create(desc, backup.data());
    if (recreated) {
        setParameters(
            desc.sampler.min_filter,
            desc.sampler.mag_filter,
            desc.sampler.wrap_s,
            desc.sampler.wrap_t);
        return true;
    }

    m_desc = desc;
    m_name = name;
    m_backupData = std::move(backup);
    ENGINE_LOG(
        "Texture2DArray::recreate - Failed to recreate texture array [%s]",
        m_name.c_str());
    return false;
}

std::vector<uint8_t> Texture2DArray::read() const
{
    return m_backupData;
}

void Texture2DArray::setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT)
{
    m_desc.sampler.min_filter = minFilter;
    m_desc.sampler.mag_filter = magFilter;
    m_desc.sampler.wrap_s = wrapS;
    m_desc.sampler.wrap_t = wrapT;

    if (m_textureID) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, m_desc.sampler.min_filter);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, m_desc.sampler.mag_filter);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, m_desc.sampler.wrap_s);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, m_desc.sampler.wrap_t);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
}

} // namespace AnimationAPP
