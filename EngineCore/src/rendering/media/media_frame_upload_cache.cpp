#include "rendering/media/media_frame_upload_cache.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

namespace AnimationAPP {

namespace {

// Y plane format is always single-channel (R8). The chroma format depends on
// how the decode session arranged the chroma data: NV12 is one interleaved
// RG8 plane, YUV420P arrives as two separate R8 planes (U and V).
bool yuv_has_interleaved_chroma(const DecodedVideoFrame& frame) {
    // NV12-style: one chroma plane with the same byte width as the luma
    // plane (i.e. stride covers U+V pairs for the same number of columns).
    return frame.plane_heights[1] > 0 && frame.plane_heights[2] <= 0;
}

GLenum yuv_upload_type(int sample_bytes) {
    return sample_bytes == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
}

}  // namespace

MediaFrameUploadCache::MediaFrameUploadCache(
    MediaFrameUploadCacheConfig config)
    : m_config(config) {}

MediaFrameUploadCache::~MediaFrameUploadCache() {
    shutdown();
}

const Framebuffer* MediaFrameUploadCache::find(const MediaFrameUploadKey& key) {
    Entry* entry = findEntry(key);
    if (!entry || !entry->framebuffer.isValid()) {
        return nullptr;
    }
    entry->last_use_tick = m_use_tick++;
    return &entry->framebuffer;
}

bool MediaFrameUploadCache::upload(
    const MediaFrameUploadKey& key,
    const DecodedVideoFrame& frame,
    const Framebuffer** out_framebuffer) {
    if (out_framebuffer) {
        *out_framebuffer = nullptr;
    }
    if (frame.width <= 0 || frame.height <= 0) {
        return false;
    }

    const TextureDesc cache_desc = make_media_cache_desc(frame.width, frame.height);
    const std::uint64_t expected_size64 =
        texture_desc_storage_byte_size(cache_desc);
    if (expected_size64 == 0u ||
        expected_size64 > static_cast<std::uint64_t>(
            (std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    const std::size_t expected_size =
        static_cast<std::size_t>(expected_size64);
    Entry* entry = acquireEntry(key, expected_size);
    if (!entry) {
        return false;
    }
    if (!ensure_framebuffer_target(
            entry->framebuffer,
            "MediaFrameUpload",
            make_framebuffer_desc(cache_desc))) {
        destroyEntry(entry);
        return false;
    }

    Texture* texture = entry->framebuffer.getColorTexture();
    if (!texture || !texture->isValid()) {
        destroyEntry(entry);
        return false;
    }

    if (frame.has_yuv_planes) {
        if (!uploadYuv(key, frame, entry->framebuffer)) {
            destroyEntry(entry);
            return false;
        }
    } else {
        if (!uploadRgba(frame, entry->framebuffer)) {
            destroyEntry(entry);
            return false;
        }
    }

    entry->key = key;
    if (entry->byte_size != expected_size) {
        if (entry->byte_size <= m_live_bytes) {
            m_live_bytes -= entry->byte_size;
        } else {
            m_live_bytes = 0u;
        }
        entry->byte_size = expected_size;
        m_live_bytes += expected_size;
    }
    m_peak_bytes = std::max(m_peak_bytes, m_live_bytes);
    entry->last_use_tick = m_use_tick++;
    entry->valid = true;
    if (out_framebuffer) {
        *out_framebuffer = &entry->framebuffer;
    }
    return true;
}

bool MediaFrameUploadCache::upload(
    const MediaFrameUploadKey& key,
    const ImageRgba8& image,
    const Framebuffer** out_framebuffer) {
    DecodedVideoFrame frame;
    frame.width = image.width;
    frame.height = image.height;
    frame.has_yuv_planes = false;
    frame.color_transfer = MediaColorTransfer::Srgb;
    frame.pixels = image.pixels;
    return upload(key, frame, out_framebuffer);
}

bool MediaFrameUploadCache::uploadYuv(
    const MediaFrameUploadKey& key,
    const DecodedVideoFrame& frame,
    Framebuffer& dst) {
    if (frame.plane_heights[0] <= 0 || frame.plane_strides[0] <= 0) {
        return false;
    }
    if (!frame.planeData(0)) {
        return false;
    }
    const bool interleaved_chroma = yuv_has_interleaved_chroma(frame);
    if (interleaved_chroma) {
        if (frame.plane_heights[1] <= 0 || frame.plane_strides[1] <= 0 ||
            !frame.planeData(1)) {
            return false;
        }
    } else {
        if (frame.plane_heights[1] <= 0 || frame.plane_heights[2] <= 0) {
            ENGINE_LOG_ERROR(
                "MediaFrameUploadCache::uploadYuv - missing U/V plane w=%d h=%d",
                frame.width,
                frame.height);
            return false;
        }
    }

    if (!m_nv12_pass.isInitialized() && !m_nv12_pass.initialize()) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::uploadYuv - failed to init NV12 pass");
        return false;
    }
    const int sample_bytes = frame.yuv_sample_bytes == 2 ? 2 : 1;
    const int bits_per_sample = frame.yuv_bits_per_sample == 10 ? 10 : 8;
    if (!ensureYuvScratch(
            frame.width, frame.height, sample_bytes, !interleaved_chroma)) {
        return false;
    }

    // Luma plane upload. The texture is sized to the logical width; the
    // row length controls how many source bytes are skipped per row so
    // ffmpeg's per-line padding is dropped.
    {
        const ScopedBufferBinding unpack_buffer(GL_PIXEL_UNPACK_BUFFER, 0u);
        const ScopedUnpackAlignment unpack_alignment(1);
        glBindTexture(GL_TEXTURE_2D, m_y_scratch.getID());
        glPixelStorei(
            GL_UNPACK_ROW_LENGTH,
            frame.plane_strides[0] / sample_bytes);
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            frame.plane_widths[0],
            frame.plane_heights[0],
            GL_RED,
            yuv_upload_type(sample_bytes),
            frame.planeData(0));
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }

    if (interleaved_chroma) {
        // NV12 / P010 family: the chroma plane is already interleaved
        // U/V pairs. Upload as-is into the RG8 scratch.
        const int bytes_per_chroma_pixel = 2 * sample_bytes;
        const ScopedBufferBinding unpack_buffer(GL_PIXEL_UNPACK_BUFFER, 0u);
        const ScopedUnpackAlignment unpack_alignment(1);
        glBindTexture(GL_TEXTURE_2D, m_uv_scratch.getID());
        glPixelStorei(
            GL_UNPACK_ROW_LENGTH,
            frame.plane_strides[1] / bytes_per_chroma_pixel);
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            frame.plane_widths[1],
            frame.plane_heights[1],
            GL_RG,
            yuv_upload_type(sample_bytes),
            frame.planeData(1));
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    } else {
        // YUV420P family: upload U and V directly as separate R textures.
        // The shader samples both planes, avoiding a CPU U/V interleave pass.
        const int chroma_width = frame.plane_widths[1];
        const int chroma_height = frame.plane_heights[1];
        const int u_stride = frame.plane_strides[1];
        const int v_stride = frame.plane_strides[2];
        const std::uint8_t* u_src = frame.planeData(1);
        const std::uint8_t* v_src = frame.planeData(2);
        if (!u_src || !v_src) {
            return false;
        }
        const ScopedBufferBinding unpack_buffer(GL_PIXEL_UNPACK_BUFFER, 0u);
        const ScopedUnpackAlignment unpack_alignment(1);
        glBindTexture(GL_TEXTURE_2D, m_uv_scratch.getID());
        glPixelStorei(GL_UNPACK_ROW_LENGTH, u_stride / sample_bytes);
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            chroma_width,
            chroma_height,
            GL_RED,
            yuv_upload_type(sample_bytes),
            u_src);
        glBindTexture(GL_TEXTURE_2D, m_v_scratch.getID());
        glPixelStorei(GL_UNPACK_ROW_LENGTH, v_stride / sample_bytes);
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            chroma_width,
            chroma_height,
            GL_RED,
            yuv_upload_type(sample_bytes),
            v_src);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }

    const Nv12ColorMatrix matrix = (frame.color_matrix == MediaColorMatrix::BT709)
        ? Nv12ColorMatrix::BT709
        : Nv12ColorMatrix::BT601;
    const Nv12ColorRange range = (frame.color_range == MediaColorRange::Full)
        ? Nv12ColorRange::Full
        : Nv12ColorRange::Limited;
    // The key identifies a cache slot; the frame is the actual upload data.
    // The key's color_transfer is part of the cache key so different
    // transfers don't collide, but the upload itself uses the frame's
    // metadata.
    const bool converted = interleaved_chroma
        ? m_nv12_pass.convert(
              m_y_scratch.getID(),
              m_uv_scratch.getID(),
              matrix,
              range,
              key.color_transfer,
              frame.yuv_uv_swapped,
              bits_per_sample,
              dst)
        : m_nv12_pass.convertPlanar(
              m_y_scratch.getID(),
              m_uv_scratch.getID(),
              m_v_scratch.getID(),
              matrix,
              range,
              key.color_transfer,
              frame.yuv_uv_swapped,
              bits_per_sample,
              dst);
    if (!converted) {
        return false;
    }

    return true;
}

bool MediaFrameUploadCache::uploadRgba(
    const DecodedVideoFrame& frame,
    Framebuffer& dst) {
    if (!m_rgba_to_linear_pass.isInitialized() &&
        !m_rgba_to_linear_pass.initialize()) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::uploadRgba - failed to init RGBA-to-linear pass");
        return false;
    }
    if (!ensureRgbaScratch(frame.width, frame.height)) {
        return false;
    }
    const std::size_t expected_size = static_cast<std::size_t>(frame.width) *
                                      static_cast<std::size_t>(frame.height) * 4u;
    if (!frame.rgbaData() ||
        (!frame.rgba_ptr && frame.pixels.size() < expected_size)) {
        return false;
    }

    Texture* scratch_tex = m_rgba_scratch.getColorTexture();
    if (!scratch_tex || !scratch_tex->isValid()) {
        return false;
    }

    // Upload encoded top-down RGBA bytes as-is, then run a GPU pass that flips
    // into the renderer's bottom-up convention and applies the inverse
    // transfer into the cached float target.
    {
        const ScopedBufferBinding unpack_buffer(GL_PIXEL_UNPACK_BUFFER, 0u);
        const ScopedUnpackAlignment unpack_alignment(1);
        glBindTexture(GL_TEXTURE_2D, scratch_tex->getID());
        const int source_stride = frame.rgba_stride > 0
            ? frame.rgba_stride
            : frame.width * 4;
        glPixelStorei(GL_UNPACK_ROW_LENGTH, source_stride / 4);
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            frame.width,
            frame.height,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            frame.rgbaData());
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    }

    return m_rgba_to_linear_pass.convert(
        scratch_tex->getID(),
        frame.color_transfer,
        true,
        dst);
}

bool MediaFrameUploadCache::ensureYuvScratch(
    int width,
    int height,
    int sample_bytes,
    bool planar_chroma) {
    const bool chroma_valid = planar_chroma
        ? (m_uv_scratch.isValid() && m_v_scratch.isValid())
        : m_uv_scratch.isValid();
    if (m_y_scratch.isValid() && chroma_valid &&
        m_yuv_scratch_width == width && m_yuv_scratch_height == height &&
        m_yuv_scratch_sample_bytes == sample_bytes &&
        m_yuv_scratch_planar == planar_chroma) {
        return true;
    }
    m_y_scratch.destroy();
    m_uv_scratch.destroy();
    m_v_scratch.destroy();
    if (!m_y_scratch.create(
            "MediaFrameUpload_Y",
            make_y_upload_desc(width, height, sample_bytes),
            nullptr)) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::ensureYuvScratch - Y create failed %dx%d",
            width,
            height);
        return false;
    }
    if (!m_uv_scratch.create(
            "MediaFrameUpload_UV",
            make_uv_upload_desc(width, height, sample_bytes, planar_chroma),
            nullptr)) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::ensureYuvScratch - UV create failed %dx%d",
            width,
            height);
        m_y_scratch.destroy();
        return false;
    }
    if (planar_chroma &&
        !m_v_scratch.create(
            "MediaFrameUpload_V",
            make_uv_upload_desc(width, height, sample_bytes, true),
            nullptr)) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::ensureYuvScratch - V create failed %dx%d",
            width,
            height);
        m_y_scratch.destroy();
        m_uv_scratch.destroy();
        return false;
    }
    m_yuv_scratch_width = width;
    m_yuv_scratch_height = height;
    m_yuv_scratch_sample_bytes = sample_bytes;
    m_yuv_scratch_planar = planar_chroma;
    return true;
}

bool MediaFrameUploadCache::ensureRgbaScratch(int width, int height) {
    if (m_rgba_scratch.isValid() &&
        m_rgba_scratch_width == width && m_rgba_scratch_height == height) {
        return true;
    }
    m_rgba_scratch.destroy();
    if (!m_rgba_scratch.create(
            "MediaFrameUpload_RgbaScratch",
            make_framebuffer_desc(make_rgba_scratch_desc(width, height)))) {
        ENGINE_LOG_ERROR(
            "MediaFrameUploadCache::ensureRgbaScratch - create failed %dx%d",
            width,
            height);
        return false;
    }
    m_rgba_scratch_width = width;
    m_rgba_scratch_height = height;
    return true;
}

TextureDesc MediaFrameUploadCache::make_media_cache_desc(int width, int height) {
    // Half-float so the YUV->RGB matrix and inverse OETF computed in the
    // shader (srgbToLinear / bt709ToLinear) keep their full precision in
    // dark frames. An 8-bit UNORM intermediate here reintroduces visible
    // banding in dark video frames before the float composite ever runs.
    return make_texture_desc(
        width,
        height,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::SourceTexture);
}

TextureDesc MediaFrameUploadCache::make_rgba_scratch_desc(int width, int height) {
    return make_texture_desc(
        width,
        height,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch);
}

TextureDesc MediaFrameUploadCache::make_y_upload_desc(
    int width,
    int height,
    int sample_bytes) {
    return make_texture_desc(
        width,
        height,
        sample_bytes == 2 ? GL_R16 : GL_R8,
        GL_RED,
        yuv_upload_type(sample_bytes),
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch);
}

TextureDesc MediaFrameUploadCache::make_uv_upload_desc(
    int width,
    int height,
    int sample_bytes,
    bool planar_chroma) {
    // Chroma scratch is half-resolution. NV12/P010 uses interleaved RG;
    // planar YUV420P/P016 uses separate single-channel U and V textures.
    return make_texture_desc(
        (width + 1) / 2,
        (height + 1) / 2,
        planar_chroma
            ? (sample_bytes == 2 ? GL_R16 : GL_R8)
            : (sample_bytes == 2 ? GL_RG16 : GL_RG8),
        planar_chroma ? GL_RED : GL_RG,
        yuv_upload_type(sample_bytes),
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::WorkspaceScratch);
}

void MediaFrameUploadCache::shutdown() {
    for (Entry& entry : m_entries) {
        destroyEntry(&entry);
    }
    m_entries.clear();
    m_live_bytes = 0u;
    m_peak_bytes = 0u;
    m_use_tick = 1u;
    destroyScratch();
}

void MediaFrameUploadCache::reloadShaders() {
    ENGINE_LOG(
        "MediaFrameUploadCache::reloadShaders - reloading media upload shaders");
    (void)m_nv12_pass.reloadShaders();
    (void)m_rgba_to_linear_pass.reloadShaders();
}

void MediaFrameUploadCache::discardSource(const std::string& source_id) {
    if (source_id.empty()) {
        return;
    }
    auto entry_it = m_entries.begin();
    while (entry_it != m_entries.end()) {
        if (entry_it->key.source_id != source_id) {
            ++entry_it;
            continue;
        }
        destroyEntry(&(*entry_it));
        entry_it = m_entries.erase(entry_it);
    }
}

void MediaFrameUploadCache::destroyScratch() {
    m_nv12_pass.shutdown();
    m_rgba_to_linear_pass.shutdown();
    m_y_scratch.destroy();
    m_uv_scratch.destroy();
    m_v_scratch.destroy();
    m_rgba_scratch.destroy();
    m_yuv_scratch_width = 0;
    m_yuv_scratch_height = 0;
    m_yuv_scratch_sample_bytes = 0;
    m_yuv_scratch_planar = false;
    m_rgba_scratch_width = 0;
    m_rgba_scratch_height = 0;
}

MediaFrameUploadCache::Entry* MediaFrameUploadCache::findEntry(
    const MediaFrameUploadKey& key) {
    for (Entry& entry : m_entries) {
        if (entry.valid && entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

MediaFrameUploadCache::Entry* MediaFrameUploadCache::acquireEntry(
    const MediaFrameUploadKey& key,
    std::size_t required_bytes) {
    if (required_bytes == 0u || m_config.max_entries == 0u) {
        return nullptr;
    }
    if (m_config.max_bytes != 0u && required_bytes > m_config.max_bytes) {
        return nullptr;
    }
    if (Entry* existing = findEntry(key)) {
        return existing;
    }

    while (m_config.max_bytes != 0u &&
           !m_entries.empty() &&
           m_live_bytes > m_config.max_bytes - required_bytes) {
        if (!evictLeastRecentlyUsed()) {
            return nullptr;
        }
    }

    if (m_entries.size() < m_config.max_entries) {
        m_entries.push_back(Entry{});
        m_entries.back().key = key;
        return &m_entries.back();
    }

    if (!evictLeastRecentlyUsed()) {
        return nullptr;
    }
    m_entries.push_back(Entry{});
    m_entries.back().key = key;
    return &m_entries.back();
}

void MediaFrameUploadCache::destroyEntry(Entry* entry) {
    if (!entry) {
        return;
    }
    if (entry->framebuffer.isValid()) {
        entry->framebuffer.destroy();
    }
    if (entry->byte_size <= m_live_bytes) {
        m_live_bytes -= entry->byte_size;
    } else {
        m_live_bytes = 0u;
    }
    entry->valid = false;
    entry->byte_size = 0u;
    entry->last_use_tick = 0u;
    entry->key = MediaFrameUploadKey{};
}

bool MediaFrameUploadCache::evictLeastRecentlyUsed() {
    if (m_entries.empty()) {
        return false;
    }

    auto victim_it = std::min_element(
        m_entries.begin(),
        m_entries.end(),
        [](const Entry& lhs, const Entry& rhs) {
            return lhs.last_use_tick < rhs.last_use_tick;
        });
    if (victim_it == m_entries.end()) {
        return false;
    }

    destroyEntry(&(*victim_it));
    m_entries.erase(victim_it);
    return true;
}

} // namespace AnimationAPP
