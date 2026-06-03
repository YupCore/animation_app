#include "rendering/media/media_frame_upload_cache.h"

#include "platform/log.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace AnimationAPP {

namespace {

constexpr std::size_t kMaxUploadEntries = 8u;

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

std::vector<std::uint8_t> flip_rgba8_rows_top_to_bottom(
    const ImageRgba8& image,
    MediaAlphaMode alpha_mode) {
    const std::size_t row_bytes =
        static_cast<std::size_t>(image.width) * 4u;
    std::vector<std::uint8_t> flipped(
        static_cast<std::size_t>(image.height) * row_bytes);
    for (int y = 0; y < image.height; ++y) {
        const std::size_t src_offset =
            static_cast<std::size_t>(y) * row_bytes;
        const std::size_t dst_offset =
            static_cast<std::size_t>(image.height - 1 - y) * row_bytes;
        std::copy_n(
            image.pixels.data() + src_offset,
            static_cast<std::ptrdiff_t>(row_bytes),
            flipped.data() + dst_offset);
    }
    if (alpha_mode == MediaAlphaMode::Opaque) {
        for (std::size_t i = 3u; i < flipped.size(); i += 4u) {
            flipped[i] = 255u;
        }
    }
    return flipped;
}

} // namespace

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
    const std::size_t expected_size =
        static_cast<std::size_t>(image.width) *
        static_cast<std::size_t>(image.height) * 4u;
    if (image.pixels.size() != expected_size) {
        return false;
    }

    Entry* entry = acquireEntry(key);
    if (!entry) {
        return false;
    }
    if (!ensure_framebuffer_target(
            entry->framebuffer,
            "MediaFrameUpload",
            make_media_upload_desc(image.width, image.height))) {
        entry->valid = false;
        return false;
    }

    Texture* texture = entry->framebuffer.getColorTexture();
    if (!texture || !texture->isValid()) {
        entry->valid = false;
        return false;
    }

    const std::vector<std::uint8_t> upload_pixels =
        flip_rgba8_rows_top_to_bottom(image, key.alpha_mode);
    texture->update(upload_pixels.data(), 0, 0, image.width, image.height);

    entry->key = key;
    entry->last_use_tick = m_use_tick++;
    entry->valid = true;
    if (out_framebuffer) {
        *out_framebuffer = &entry->framebuffer;
    }
    return true;
}

void MediaFrameUploadCache::shutdown() {
    for (Entry& entry : m_entries) {
        entry.framebuffer.destroy();
        entry.valid = false;
        entry.last_use_tick = 0u;
        entry.key = MediaFrameUploadKey{};
    }
    m_entries.clear();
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
    const MediaFrameUploadKey& key) {
    if (Entry* existing = findEntry(key)) {
        return existing;
    }
    if (m_entries.size() < kMaxUploadEntries) {
        m_entries.push_back(Entry{});
        return &m_entries.back();
    }

    auto victim_it = std::min_element(
        m_entries.begin(),
        m_entries.end(),
        [](const Entry& lhs, const Entry& rhs) {
            return lhs.last_use_tick < rhs.last_use_tick;
        });
    if (victim_it == m_entries.end()) {
        return nullptr;
    }

    victim_it->framebuffer.destroy();
    victim_it->valid = false;
    victim_it->key = key;
    victim_it->last_use_tick = 0u;
    return &(*victim_it);
}

} // namespace AnimationAPP
