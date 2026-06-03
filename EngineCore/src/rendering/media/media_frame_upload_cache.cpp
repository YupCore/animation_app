#include "rendering/media/media_frame_upload_cache.h"

#include "platform/log.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace AnimationAPP {

namespace {

FramebufferDesc make_media_upload_desc(int width, int height) {
    return make_framebuffer_desc(make_texture_desc(
        width,
        height,
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GL_LINEAR,
        GL_CLAMP_TO_EDGE,
        ResourceUsageIntent::TransientRenderTarget));
}

std::size_t image_byte_size(int width, int height) {
    if (width <= 0 || height <= 0) {
        return 0u;
    }
    return static_cast<std::size_t>(width) *
           static_cast<std::size_t>(height) * 4u;
}

} // namespace

MediaFrameUploadCache::MediaFrameUploadCache(
    MediaFrameUploadCacheConfig config)
    : m_config(config) {}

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
    const ImageRgba8& image,
    const Framebuffer** out_framebuffer) {
    if (out_framebuffer) {
        *out_framebuffer = nullptr;
    }
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t expected_size = image_byte_size(image.width, image.height);
    if (image.pixels.size() != expected_size) {
        return false;
    }

    Entry* entry = acquireEntry(key, expected_size);
    if (!entry) {
        return false;
    }
    if (!ensure_framebuffer_target(
            entry->framebuffer,
            "MediaFrameUpload",
            make_media_upload_desc(image.width, image.height))) {
        destroyEntry(entry);
        return false;
    }

    Texture* texture = entry->framebuffer.getColorTexture();
    if (!texture || !texture->isValid()) {
        destroyEntry(entry);
        return false;
    }

    if (m_flip_scratch.size() != expected_size) {
        m_flip_scratch.resize(expected_size);
    }
    const std::size_t row_bytes =
        static_cast<std::size_t>(image.width) * 4u;
    for (int y = 0; y < image.height; ++y) {
        const std::size_t src_offset =
            static_cast<std::size_t>(y) * row_bytes;
        const std::size_t dst_offset =
            static_cast<std::size_t>(image.height - 1 - y) * row_bytes;
        std::copy_n(
            image.pixels.data() + src_offset,
            static_cast<std::ptrdiff_t>(row_bytes),
            m_flip_scratch.data() + dst_offset);
    }
    if (key.alpha_mode == MediaAlphaMode::Opaque) {
        for (std::size_t i = 3u; i < m_flip_scratch.size(); i += 4u) {
            m_flip_scratch[i] = 255u;
        }
    }
    texture->update(m_flip_scratch.data(), 0, 0, image.width, image.height);

    entry->key = key;
    if (entry->byte_size == 0u) {
        entry->byte_size = expected_size;
        m_live_bytes += expected_size;
        m_peak_bytes = std::max(m_peak_bytes, m_live_bytes);
    }
    entry->last_use_tick = m_use_tick++;
    entry->valid = true;
    if (out_framebuffer) {
        *out_framebuffer = &entry->framebuffer;
    }
    return true;
}

void MediaFrameUploadCache::shutdown() {
    for (Entry& entry : m_entries) {
        destroyEntry(&entry);
    }
    m_entries.clear();
    m_flip_scratch.clear();
    m_live_bytes = 0u;
    m_peak_bytes = 0u;
    m_use_tick = 1u;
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
    if (Entry* existing = findEntry(key)) {
        return existing;
    }

    while (!m_entries.empty() &&
           m_live_bytes + required_bytes > m_config.max_bytes) {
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
