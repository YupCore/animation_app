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

Texture2DArray::~Texture2DArray() {
    destroy();
}

Texture2DArray::Texture2DArray(Texture2DArray&& other) noexcept
    : m_textureID(other.m_textureID)
    , m_width(other.m_width)
    , m_height(other.m_height)
    , m_layerCount(other.m_layerCount)
    , m_internalFormat(other.m_internalFormat)
    , m_format(other.m_format)
    , m_type(other.m_type)
    , m_minFilter(other.m_minFilter)
    , m_magFilter(other.m_magFilter)
    , m_wrapS(other.m_wrapS)
    , m_wrapT(other.m_wrapT)
    , m_name(std::move(other.m_name))
    , m_backupData(std::move(other.m_backupData))
{
    other.m_textureID = 0;
    other.m_width = 0;
    other.m_height = 0;
    other.m_layerCount = 0;
}

Texture2DArray& Texture2DArray::operator=(Texture2DArray&& other) noexcept {
    if (this != &other) {
        destroy();
        m_textureID = other.m_textureID;
        m_width = other.m_width;
        m_height = other.m_height;
        m_layerCount = other.m_layerCount;
        m_internalFormat = other.m_internalFormat;
        m_format = other.m_format;
        m_type = other.m_type;
        m_minFilter = other.m_minFilter;
        m_magFilter = other.m_magFilter;
        m_wrapS = other.m_wrapS;
        m_wrapT = other.m_wrapT;
        m_name = std::move(other.m_name);
        m_backupData = std::move(other.m_backupData);

        other.m_textureID = 0;
        other.m_width = 0;
        other.m_height = 0;
        other.m_layerCount = 0;
    }
    return *this;
}

bool Texture2DArray::create(int width, int height, int layers,
                            const std::vector<const void*>& layerData,
                            GLenum internalFormat, GLenum format, GLenum type) {
    if (width <= 0 || height <= 0 || layers <= 0) {
        ENGINE_LOG("Texture2DArray::create - Invalid dimensions: %dx%dx%d", width, height, layers);
        return false;
    }

    if (layerData.size() != static_cast<size_t>(layers)) {
        ENGINE_LOG("Texture2DArray::create - Layer data count mismatch: got %zu, expected %d", 
                layerData.size(), layers);
        return false;
    }

    destroy();

    m_width = width;
    m_height = height;
    m_layerCount = layers;
    m_internalFormat = internalFormat;
    m_format = format;
    m_type = type;

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        ENGINE_LOG("Texture2DArray::create - Failed to generate texture");
        return false;
    }
    if (!m_name.empty()) {
        render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);

    // Allocate storage for all layers
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, m_internalFormat,
                 m_width, m_height, m_layerCount,
                 0, m_format, m_type, nullptr);

    // Upload each layer
    int bytesPerPixel = 4; // Default RGBA
    if (format == GL_RGB) bytesPerPixel = 3;
    else if (format == GL_RED) bytesPerPixel = 1;

    size_t layerSize = static_cast<size_t>(width) * height * bytesPerPixel;
    m_backupData.resize(layerSize * layers);

    {
        // Uploads use tightly packed CPU rows. RGB/R texture-array brush cells can
        // have odd widths, so do not rely on OpenGL's default 4-byte unpack stride.
        const ScopedUnpackAlignment unpack_alignment(1);
        for (int i = 0; i < layers; ++i) {
            if (layerData[i]) {
                glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0,
                               0, 0, i, // offset
                               m_width, m_height, 1, // size
                               m_format, m_type, layerData[i]);

                // Backup for context loss
                std::memcpy(m_backupData.data() + i * layerSize, layerData[i], layerSize);
            }
        }
    }
    // Default parameters
    setParameters(m_minFilter, m_magFilter, m_wrapS, m_wrapT);

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    ENGINE_LOG("Texture2DArray created: %dx%dx%d layers [%s]", width, height, layers, m_name.c_str());
    return true;
}

bool Texture2DArray::createFromAtlas(const void* atlasData,
                                     int atlasWidth, int atlasHeight,
                                     int cellWidth, int cellHeight,
                                     int cols, int rows,
                                     GLenum internalFormat, GLenum format, GLenum type) {
    if (!atlasData || atlasWidth <= 0 || atlasHeight <= 0) {
        ENGINE_LOG("Texture2DArray::createFromAtlas - Invalid atlas data");
        return false;
    }

    if (cellWidth <= 0 || cellHeight <= 0 || cols <= 0 || rows <= 0) {
        ENGINE_LOG("Texture2DArray::createFromAtlas - Invalid cell dimensions");
        return false;
    }

    int layers = cols * rows;
    int bytesPerPixel = 4;
    if (format == GL_RGB) bytesPerPixel = 3;
    else if (format == GL_RED) bytesPerPixel = 1;

    size_t cellSize = static_cast<size_t>(cellWidth) * cellHeight * bytesPerPixel;
    int atlasRowBytes = atlasWidth * bytesPerPixel;
    
    // Extract each cell into separate layer data
    std::vector<std::vector<uint8_t>> cellData(layers);
    std::vector<const void*> layerPtrs(layers);

    const uint8_t* atlas = static_cast<const uint8_t*>(atlasData);

    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            int layerIdx = row * cols + col;
            cellData[layerIdx].resize(cellSize);

            // Copy row by row from atlas to cell
            for (int y = 0; y < cellHeight; ++y) {
                int atlasX = col * cellWidth;
                int atlasY = row * cellHeight + y;
                
                if (atlasY >= atlasHeight) break;

                const uint8_t* srcRow = atlas + atlasY * atlasRowBytes + atlasX * bytesPerPixel;
                uint8_t* dstRow = cellData[layerIdx].data() + y * cellWidth * bytesPerPixel;
                
                int copyWidth = std::min(cellWidth, atlasWidth - atlasX);
                std::memcpy(dstRow, srcRow, copyWidth * bytesPerPixel);
            }

            layerPtrs[layerIdx] = cellData[layerIdx].data();
        }
    }

    return create(cellWidth, cellHeight, layers, layerPtrs, internalFormat, format, type);
}

bool Texture2DArray::createFromContiguousBuffer(const void* data,
                                                 int width, int height, int layers,
                                                 GLenum internalFormat, GLenum format, GLenum type) {
    if (!data || width <= 0 || height <= 0 || layers <= 0) {
        ENGINE_LOG("Texture2DArray::createFromContiguousBuffer - Invalid parameters");
        return false;
    }

    destroy();

    m_width = width;
    m_height = height;
    m_layerCount = layers;
    m_internalFormat = internalFormat;
    m_format = format;
    m_type = type;

    glGenTextures(1, &m_textureID);
    if (m_textureID == 0) {
        ENGINE_LOG("Texture2DArray::createFromContiguousBuffer - Failed to generate texture");
        return false;
    }
    if (!m_name.empty()) {
        render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());
    }

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);

    // Single upload of all layers at once - much more efficient than per-layer uploads
    {
        const ScopedUnpackAlignment unpack_alignment(1);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, m_internalFormat,
                     m_width, m_height, m_layerCount,
                     0, m_format, m_type, data);
    }

    // Backup for context loss recovery
    int bytesPerPixel = 4;
    if (format == GL_RGB) bytesPerPixel = 3;
    else if (format == GL_RED) bytesPerPixel = 1;

    size_t totalSize = static_cast<size_t>(width) * height * layers * bytesPerPixel;
    m_backupData.resize(totalSize);
    std::memcpy(m_backupData.data(), data, totalSize);

    setParameters(m_minFilter, m_magFilter, m_wrapS, m_wrapT);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    ENGINE_LOG("Texture2DArray created from contiguous buffer: %dx%dx%d layers [%s]", 
            width, height, layers, m_name.c_str());
    return true;
}

void Texture2DArray::bind(int unit) const {
    if (m_textureID) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);
    }
}

void Texture2DArray::destroy() {
    if (m_textureID) {
        glDeleteTextures(1, &m_textureID);
        m_textureID = 0;
    }
}

void Texture2DArray::setName(const std::string& name) {
    m_name = name;
    if (m_textureID != 0) {
        render_debug_label_gl_object(GL_TEXTURE, m_textureID, m_name.c_str());
    }
}

bool Texture2DArray::recreate() {
    if (m_backupData.empty() || m_width <= 0 || m_height <= 0 || m_layerCount <= 0) {
        ENGINE_LOG("Texture2DArray::recreate - No backup data available for %s", m_name.c_str());
        return false;
    }

    const int width = m_width;
    const int height = m_height;
    const int layer_count = m_layerCount;
    const GLenum internal_format = m_internalFormat;
    const GLenum format = m_format;
    const GLenum type = m_type;
    const GLenum min_filter = m_minFilter;
    const GLenum mag_filter = m_magFilter;
    const GLenum wrap_s = m_wrapS;
    const GLenum wrap_t = m_wrapT;
    const std::string name = m_name;
    std::vector<uint8_t> backup = m_backupData;

    const bool recreated = createFromContiguousBuffer(
        backup.data(),
        width,
        height,
        layer_count,
        internal_format,
        format,
        type);
    if (recreated) {
        setParameters(min_filter, mag_filter, wrap_s, wrap_t);
        return true;
    }

    m_width = width;
    m_height = height;
    m_layerCount = layer_count;
    m_internalFormat = internal_format;
    m_format = format;
    m_type = type;
    m_minFilter = min_filter;
    m_magFilter = mag_filter;
    m_wrapS = wrap_s;
    m_wrapT = wrap_t;
    m_name = name;
    m_backupData = std::move(backup);
    ENGINE_LOG("Texture2DArray::recreate - Failed to recreate texture array [%s]", m_name.c_str());
    return false;
}

std::vector<uint8_t> Texture2DArray::read() const {
    return m_backupData;
}

void Texture2DArray::setParameters(GLenum minFilter, GLenum magFilter, GLenum wrapS, GLenum wrapT) {
    m_minFilter = minFilter;
    m_magFilter = magFilter;
    m_wrapS = wrapS;
    m_wrapT = wrapT;

    if (m_textureID) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_textureID);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, m_minFilter);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, m_magFilter);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, m_wrapS);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, m_wrapT);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
}

} // namespace AnimationAPP
