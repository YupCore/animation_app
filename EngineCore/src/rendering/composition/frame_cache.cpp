#include "rendering/composition/frame_cache.h"

#include "core/numeric_utils.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstdio>
#include <limits>

namespace AnimationAPP {

namespace {

constexpr std::uint64_t kMegapixel = 1000000ull;
constexpr std::uint64_t kRgbaBytesPerPixel = 4ull;

bool exceeds_pixel_budget(
    std::uint32_t max_megapixels_per_entry,
    int width,
    int height) {
    if (max_megapixels_per_entry == 0u) {
        return false;
    }
    const std::uint64_t width64 = static_cast<std::uint64_t>(width);
    const std::uint64_t height64 = static_cast<std::uint64_t>(height);
    const std::uint64_t pixels = width64 * height64;
    const std::uint64_t max_pixels =
        static_cast<std::uint64_t>(max_megapixels_per_entry) * kMegapixel;
    return pixels > max_pixels;
}

bool is_layer_tier(FrameCacheTier tier) {
    return tier == FrameCacheTier::LayerSource ||
           tier == FrameCacheTier::PostEffectLayer;
}

bool is_composition_tier(FrameCacheTier tier) {
    return tier == FrameCacheTier::CompositionPreview ||
           tier == FrameCacheTier::CompositionExport;
}

bool allows_persistent_cache_tier(
    const FrameCacheConfig& config,
    FrameCacheTier tier) {
    switch (tier) {
    case FrameCacheTier::LayerSource:
        return config.allow_layer_source_entries;
    case FrameCacheTier::PostEffectLayer:
        return config.allow_post_effect_layer_entries;
    case FrameCacheTier::CompositionPreview:
        return config.allow_composition_preview_entries;
    case FrameCacheTier::CompositionExport:
        return config.allow_composition_export_entries;
    }
    return false;
}

std::uint64_t frame_byte_size(int width, int height) {
    if (width <= 0 || height <= 0) {
        return 0u;
    }
    return static_cast<std::uint64_t>(width) *
           static_cast<std::uint64_t>(height) *
           kRgbaBytesPerPixel;
}

void release_entry_storage(
    FrameCacheEntry& entry,
    FrameCacheStats* stats,
    std::uint64_t* current_bytes,
    bool count_eviction) {
    const std::uint64_t released_bytes = entry.byte_size;
    if (released_bytes > 0u) {
        if (current_bytes) {
            *current_bytes = (*current_bytes > released_bytes)
                                 ? (*current_bytes - released_bytes)
                                 : 0u;
        }
        if (count_eviction && stats) {
            ++stats->evictions;
            stats->evicted_bytes += released_bytes;
        }
    }
    entry.target.destroy();
    entry.byte_size = 0u;
    entry.valid = false;
    entry.last_use_tick = 0u;
}

void hash_key_field(std::uint64_t* hash, std::uint64_t value) {
    if (!hash) {
        return;
    }
    *hash = hash_combine(*hash, value);
}

} // namespace

std::uint64_t hash_frame_cache_key(const FrameCacheKey& key) noexcept {
    std::uint64_t hash = kHashSeed64;
    hash_key_field(&hash, static_cast<std::uint64_t>(key.tier));
    hash_key_field(&hash, key.composition_id);
    hash_key_field(&hash, key.layer_id);
    hash_key_field(&hash, key.drawing_id);
    hash_key_field(&hash, key.child_composition_id);
    hash_key_field(&hash, static_cast<std::uint64_t>(key.frame_index));
    hash_key_field(&hash, key.output_width);
    hash_key_field(&hash, key.output_height);
    hash_key_field(&hash, key.quality_tier);
    hash_key_field(&hash, key.source_desc_revision);
    hash_key_field(&hash, key.target_desc_revision);
    hash_key_field(&hash, key.composition_revision);
    hash_key_field(&hash, key.child_composition_revision);
    hash_key_field(&hash, key.settings_revision);
    hash_key_field(&hash, key.layer_stack_revision);
    hash_key_field(&hash, key.content_revision);
    hash_key_field(&hash, key.effect_revision);
    hash_key_field(&hash, key.mask_revision);
    hash_key_field(&hash, key.onion_skin_revision);
    return hash;
}

std::string frame_cache_key_hash_hex(const FrameCacheKey& key) {
    char buffer[17] = {};
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%016llx",
        static_cast<unsigned long long>(hash_frame_cache_key(key)));
    return std::string(buffer);
}

bool FrameCache::initialize(const FrameCacheConfig& config) {
    shutdown();

    if (config.max_entries == 0u) {
        return false;
    }

    m_config = config;
    m_entries.resize(config.max_entries);
    m_current_tick = 1u;
    m_stats = FrameCacheStats{};
    m_stats.current_bytes = 0u;
    m_stats.peak_bytes = 0u;
    m_initialized = true;
    return true;
}

void FrameCache::shutdown() {
    for (FrameCacheEntry& entry : m_entries) {
        release_entry_storage(entry, nullptr, &m_stats.current_bytes, false);
    }
    m_entries.clear();
    m_config = FrameCacheConfig{};
    m_current_tick = 1u;
    m_stats = FrameCacheStats{};
    m_initialized = false;
}

Framebuffer* FrameCache::find(const FrameCacheKey& key) {
    if (!m_initialized) {
        return nullptr;
    }
    if (!allows_persistent_cache_tier(m_config, key.tier)) {
        return nullptr;
    }

    for (FrameCacheEntry& entry : m_entries) {
        if (!entry.valid || !(entry.key == key)) {
            continue;
        }
        if (!entry.target.isValid()) {
            entry.valid = false;
            continue;
        }
        if (entry.target.getWidth() != static_cast<int>(key.output_width) ||
            entry.target.getHeight() != static_cast<int>(key.output_height)) {
            entry.valid = false;
            continue;
        }
        entry.last_use_tick = m_current_tick;
        ++m_stats.hits;
        return &entry.target;
    }

    ++m_stats.misses;
    return nullptr;
}

Framebuffer* FrameCache::acquireWriteTarget(
    const FrameCacheKey& key,
    int width,
    int height) {
    if (!m_initialized) {
        return nullptr;
    }
    if (width <= 0 || height <= 0) {
        return nullptr;
    }
    if (key.output_width != static_cast<std::uint32_t>(width) ||
        key.output_height != static_cast<std::uint32_t>(height)) {
        return nullptr;
    }
    if (!allows_persistent_cache_tier(m_config, key.tier)) {
        return nullptr;
    }
    if (exceeds_pixel_budget(m_config.max_megapixels_per_entry, width, height)) {
        return nullptr;
    }
    const std::uint64_t requested_bytes = frame_byte_size(width, height);
    if (requested_bytes == 0u) {
        return nullptr;
    }
    if (m_config.max_bytes != 0u && requested_bytes > m_config.max_bytes) {
        return nullptr;
    }

    FrameCacheEntry* selected = nullptr;
    bool selected_replaces_existing_valid = false;

    for (FrameCacheEntry& entry : m_entries) {
        if (entry.key == key) {
            selected = &entry;
            break;
        }
    }

    if (!selected) {
        for (FrameCacheEntry& entry : m_entries) {
            // An invalid entry last touched on this tick is an in-flight reservation
            // for another cache key. Reusing it here can stomp an outer render target
            // before the owner has a chance to mark it filled.
            if (!entry.valid && entry.last_use_tick != m_current_tick) {
                selected = &entry;
                break;
            }
        }
    }

    if (!selected) {
        selected = &m_entries.front();
        if (!selected->valid) {
            selected = nullptr;
        }
        for (FrameCacheEntry& entry : m_entries) {
            if (!entry.valid) {
                continue;
            }
            if (!selected || entry.last_use_tick < selected->last_use_tick) {
                selected = &entry;
            }
        }
        if (!selected) {
            return nullptr;
        }
        selected_replaces_existing_valid = selected->valid;
    }

    const std::uint64_t selected_previous_bytes = selected->byte_size;
    if (m_config.max_bytes != 0u) {
        while (m_stats.current_bytes > selected_previous_bytes &&
               (m_stats.current_bytes - selected_previous_bytes + requested_bytes) >
                   m_config.max_bytes) {
            FrameCacheEntry* reclaim_candidate = nullptr;
            for (FrameCacheEntry& entry : m_entries) {
                if (&entry == selected ||
                    entry.byte_size == 0u ||
                    entry.valid ||
                    entry.last_use_tick == m_current_tick) {
                    continue;
                }
                reclaim_candidate = &entry;
                break;
            }

            if (!reclaim_candidate) {
                for (FrameCacheEntry& entry : m_entries) {
                    if (&entry == selected || !entry.valid || entry.byte_size == 0u) {
                        continue;
                    }
                    if (!reclaim_candidate ||
                        entry.last_use_tick < reclaim_candidate->last_use_tick) {
                        reclaim_candidate = &entry;
                    }
                }
            }

            if (!reclaim_candidate) {
                return nullptr;
            }

            release_entry_storage(
                *reclaim_candidate,
                &m_stats,
                &m_stats.current_bytes,
                reclaim_candidate->valid);
        }
    }

    if (!ensureTarget(*selected, width, height)) {
        if (!selected->target.isValid()) {
            m_stats.current_bytes = (m_stats.current_bytes > selected_previous_bytes)
                                        ? (m_stats.current_bytes - selected_previous_bytes)
                                        : 0u;
            selected->byte_size = 0u;
        }
        selected->valid = false;
        return nullptr;
    }

    if (selected_replaces_existing_valid) {
        ++m_stats.evictions;
        m_stats.evicted_bytes += selected_previous_bytes;
    }
    m_stats.current_bytes = m_stats.current_bytes - selected_previous_bytes + requested_bytes;
    m_stats.peak_bytes = std::max(m_stats.peak_bytes, m_stats.current_bytes);
    selected->key = key;
    selected->byte_size = requested_bytes;
    selected->valid = false;
    selected->last_use_tick = m_current_tick;
    return &selected->target;
}

void FrameCache::markFilled(const FrameCacheKey& key) {
    if (!m_initialized) {
        return;
    }

    for (FrameCacheEntry& entry : m_entries) {
        if (!(entry.key == key)) {
            continue;
        }
        if (!entry.target.isValid()) {
            entry.valid = false;
            continue;
        }
        if (entry.target.getWidth() != static_cast<int>(key.output_width) ||
            entry.target.getHeight() != static_cast<int>(key.output_height)) {
            entry.valid = false;
            continue;
        }
        entry.valid = true;
        entry.last_use_tick = m_current_tick;
        ++m_stats.stores;
        return;
    }
}

void FrameCache::invalidateComposition(std::uint32_t composition_id) {
    if (!m_initialized) {
        return;
    }
    for (FrameCacheEntry& entry : m_entries) {
        if (entry.key.composition_id == composition_id) {
            if (entry.valid) {
                ++m_stats.invalidations;
            }
            entry.valid = false;
        }
    }
}

void FrameCache::invalidateLayer(
    std::uint32_t composition_id,
    std::uint32_t layer_id) {
    if (!m_initialized) {
        return;
    }
    for (FrameCacheEntry& entry : m_entries) {
        if (entry.key.composition_id != composition_id) {
            continue;
        }
        const bool matches_layer_entry =
            is_layer_tier(entry.key.tier) && entry.key.layer_id == layer_id;
        const bool matches_composition_entry = is_composition_tier(entry.key.tier);
        if (!matches_layer_entry && !matches_composition_entry) {
            continue;
        }
        if (entry.valid) {
            ++m_stats.invalidations;
        }
        entry.valid = false;
    }
}

void FrameCache::invalidateAll() {
    if (!m_initialized) {
        return;
    }
    for (FrameCacheEntry& entry : m_entries) {
        if (entry.valid) {
            ++m_stats.invalidations;
        }
        entry.valid = false;
    }
}

void FrameCache::beginFrameTick() {
    if (!m_initialized) {
        return;
    }

    if (m_current_tick == (std::numeric_limits<std::uint64_t>::max)()) {
        m_current_tick = 1u;
        for (FrameCacheEntry& entry : m_entries) {
            entry.last_use_tick = 0u;
        }
        return;
    }
    ++m_current_tick;
}

void FrameCache::resetStats() {
    const std::uint64_t current_bytes = m_stats.current_bytes;
    m_stats = FrameCacheStats{};
    m_stats.current_bytes = current_bytes;
    m_stats.peak_bytes = current_bytes;
}

bool FrameCache::ensureTarget(FrameCacheEntry& entry, int width, int height) {
    if (entry.target.isValid() &&
        entry.target.getWidth() == width &&
        entry.target.getHeight() == height) {
        return true;
    }

    return ensure_framebuffer_target(
        entry.target,
        "FrameCacheEntry",
        make_composition_output_desc(width, height));
}

} // namespace AnimationAPP
