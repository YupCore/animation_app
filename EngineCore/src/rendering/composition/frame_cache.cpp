#include "rendering/composition/frame_cache.h"

#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <limits>

namespace AnimationAPP {

namespace {

constexpr std::uint64_t kMegapixel = 1000000ull;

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

} // namespace

bool FrameCache::initialize(const FrameCacheConfig& config) {
    shutdown();

    if (config.max_entries == 0u) {
        return false;
    }

    m_config = config;
    m_entries.resize(config.max_entries);
    m_current_tick = 1u;
    m_stats = FrameCacheStats{};
    m_initialized = true;
    return true;
}

void FrameCache::shutdown() {
    for (FrameCacheEntry& entry : m_entries) {
        entry.target.destroy();
        entry.valid = false;
        entry.last_use_tick = 0u;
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
    if (exceeds_pixel_budget(m_config.max_megapixels_per_entry, width, height)) {
        return nullptr;
    }

    FrameCacheEntry* selected = nullptr;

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
        if (selected->valid) {
            ++m_stats.evictions;
        }
    }

    if (!ensureTarget(*selected, width, height)) {
        selected->valid = false;
        return nullptr;
    }

    selected->key = key;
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
    m_stats = FrameCacheStats{};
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
