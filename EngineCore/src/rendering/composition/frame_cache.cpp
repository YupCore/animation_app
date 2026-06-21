#include "rendering/composition/frame_cache.h"

#include "common/log.h"
#include "common/numeric_utils.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cstdio>
#include <limits>

namespace AnimationAPP {

namespace {

constexpr std::uint64_t kMegapixel = 1000000ull;
constexpr std::uint64_t kHistoryTickRetainWindow = 240u;
constexpr std::size_t kHistoryEntryMultiplier = 8u;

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

FramebufferDesc cache_target_desc(const FrameCacheKey& key, int width, int height) {
    if (key.tier == FrameCacheTier::CompositionPreview) {
        return make_preview_cache_rgba8_desc(width, height);
    }
    return make_composition_output_desc(width, height);
}

std::uint64_t frame_cache_byte_size(
    const FrameCacheKey& key,
    int width,
    int height) {
    if (width <= 0 || height <= 0) {
        return 0u;
    }
    return texture_desc_storage_byte_size(
        cache_target_desc(key, width, height).color);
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

std::uint64_t update_cost_ewma(
    std::uint64_t current_us,
    std::uint64_t sample_us) {
    if (sample_us == 0u) {
        return current_us;
    }
    if (current_us == 0u) {
        return sample_us;
    }
    return ((current_us * 3u) + sample_us + 2u) / 4u;
}

bool should_apply_preview_admission_policy(
    const FrameCacheKey& key,
    std::uint64_t render_cost_us) {
    return key.tier == FrameCacheTier::CompositionPreview &&
           render_cost_us > 0u;
}

const char* frame_cache_tier_name(FrameCacheTier tier) {
    switch (tier) {
    case FrameCacheTier::LayerSource:
        return "LayerSource";
    case FrameCacheTier::PostEffectLayer:
        return "PostEffectLayer";
    case FrameCacheTier::CompositionPreview:
        return "CompositionPreview";
    case FrameCacheTier::CompositionExport:
        return "CompositionExport";
    }
    return "Unknown";
}

void log_admission_decision(
    const char* decision,
    const FrameCacheKey& key,
    const FrameCacheEntry& entry,
    std::uint64_t request_count,
    std::uint64_t hit_count,
    std::uint64_t render_cost_ewma_us,
    std::uint64_t frame_budget_us,
    bool repeated_enough,
    bool expensive_enough,
    bool oversized_entry) {
    if (!render_debug_enabled()) {
        return;
    }
    ENGINE_LOG(
        "[render.debug] frame_cache_admission decision=%s key=%s tier=%s quality=%u "
        "bytes=%llu requests=%llu hits=%llu render_cost_ewma_us=%llu frame_budget_us=%llu "
        "repeated_enough=%u expensive_enough=%u oversized_entry=%u",
        decision ? decision : "unknown",
        frame_cache_key_hash_hex(key).c_str(),
        frame_cache_tier_name(key.tier),
        static_cast<unsigned>(key.quality_tier),
        static_cast<unsigned long long>(entry.byte_size),
        static_cast<unsigned long long>(request_count),
        static_cast<unsigned long long>(hit_count),
        static_cast<unsigned long long>(render_cost_ewma_us),
        static_cast<unsigned long long>(frame_budget_us),
        repeated_enough ? 1u : 0u,
        expensive_enough ? 1u : 0u,
        oversized_entry ? 1u : 0u);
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
    m_entry_index.clear();
    m_entry_index.reserve(config.max_entries);
    m_history.clear();
    m_current_tick = 1u;
    m_stats = FrameCacheStats{};
    m_stats.current_bytes = 0u;
    m_stats.peak_bytes = 0u;
    m_initialized = true;
    return true;
}

void FrameCache::shutdown() {
    for (FrameCacheEntry& entry : m_entries) {
        releaseIndexedEntryStorage(entry, nullptr, false);
    }
    m_entries.clear();
    m_entry_index.clear();
    m_history.clear();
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

    FrameCacheHistory& history = touchHistory(key);
    history.request_count += 1u;
    history.last_use_tick = m_current_tick;

    if (FrameCacheEntry* entry = indexedEntry(key, true)) {
        if (!entry->target.isValid()) {
            eraseEntryIndex(entryIndex(*entry));
            entry->valid = false;
            ++m_stats.misses;
            return nullptr;
        }
        if (entry->target.getWidth() != static_cast<int>(key.output_width) ||
            entry->target.getHeight() != static_cast<int>(key.output_height)) {
            eraseEntryIndex(entryIndex(*entry));
            entry->valid = false;
            ++m_stats.misses;
            return nullptr;
        }
        entry->last_use_tick = m_current_tick;
        entry->reuse_count += 1u;
        ++m_stats.hits;
        history.hit_count += 1u;
        return &entry->target;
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
    const std::uint64_t requested_bytes =
        frame_cache_byte_size(key, width, height);
    if (requested_bytes == 0u) {
        return nullptr;
    }
    if (m_config.max_bytes != 0u && requested_bytes > m_config.max_bytes) {
        return nullptr;
    }

    // Skip the speculative cache render for the first request. `find()` already
    // increments the history request count before this path runs, so a value of
    // 1 means this is the first ever request for the key. The preview admission
    // policy would reject that render anyway, so allocate the 8.3 MB cache FBO
    // only after the key has been requested at least twice. That keeps a
    // one-shot composition render (like the post-stroke frame) on the direct
    // output path instead of rendering it twice.
    const auto history_it = m_history.find(hash_frame_cache_key(key));
    const std::uint64_t request_count =
        history_it != m_history.end() && history_it->second.key == key
            ? history_it->second.request_count
            : 0u;
    if (key.tier == FrameCacheTier::CompositionPreview &&
        request_count <= 1u) {
        return nullptr;
    }

    FrameCacheEntry* selected = nullptr;
    bool selected_replaces_existing_valid = false;

    selected = indexedEntry(key, true);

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

            releaseIndexedEntryStorage(
                *reclaim_candidate,
                &m_stats,
                reclaim_candidate->valid);
        }
    }

    const std::size_t selected_index = entryIndex(*selected);
    if (!ensureTarget(*selected, width, height)) {
        eraseEntryIndex(selected_index);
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
    eraseEntryIndex(selected_index);
    m_stats.current_bytes = m_stats.current_bytes - selected_previous_bytes + requested_bytes;
    m_stats.peak_bytes = std::max(m_stats.peak_bytes, m_stats.current_bytes);
    selected->key = key;
    selected->byte_size = requested_bytes;
    selected->valid = false;
    selected->last_use_tick = m_current_tick;
    indexEntry(selected_index);
    return &selected->target;
}

bool FrameCache::markFilled(
    const FrameCacheKey& key,
    const FrameCacheAdmission& admission,
    std::uint64_t render_cost_us,
    std::uint64_t frame_budget_us) {
    if (!m_initialized) {
        return false;
    }

    FrameCacheHistory& history = touchHistory(key);
    history.last_use_tick = m_current_tick;
    history.render_cost_ewma_us =
        update_cost_ewma(history.render_cost_ewma_us, render_cost_us);

    if (FrameCacheEntry* entry = indexedEntry(key, false)) {
        if (!entry->target.isValid()) {
            eraseEntryIndex(entryIndex(*entry));
            entry->valid = false;
            return false;
        }
        if (entry->target.getWidth() != static_cast<int>(key.output_width) ||
            entry->target.getHeight() != static_cast<int>(key.output_height)) {
            eraseEntryIndex(entryIndex(*entry));
            entry->valid = false;
            return false;
        }

        if (!admission.allow_store) {
            ++m_stats.admission_attempts;
            ++m_stats.admission_rejections;
            log_admission_decision(
                "explicit_reject",
                key,
                *entry,
                history.request_count,
                history.hit_count,
                history.render_cost_ewma_us,
                frame_budget_us,
                false,
                false,
                false);
            releaseIndexedEntryStorage(*entry, nullptr, false);
            entry->reuse_count = 0u;
            entry->render_cost_ewma_us = 0u;
            entry->last_use_tick = m_current_tick;
            return false;
        }

        if (should_apply_preview_admission_policy(key, render_cost_us)) {
            ++m_stats.admission_attempts;

            const std::uint64_t requested_bytes = entry->byte_size;
            const std::uint64_t frame_budget_threshold =
                (frame_budget_us > 0u && m_config.preview_budget_divisor > 0u)
                    ? (frame_budget_us /
                       static_cast<std::uint64_t>(m_config.preview_budget_divisor))
                    : 0u;
            const std::uint64_t render_cost_threshold =
                m_config.preview_min_render_cost_us;
            const bool expensive_enough =
                history.render_cost_ewma_us >= render_cost_threshold;
            const bool repeated_enough =
                history.request_count >=
                static_cast<std::uint64_t>(m_config.preview_min_repeat_requests);
            const bool oversized_entry =
                m_config.max_bytes != 0u &&
                requested_bytes > (m_config.max_bytes / 2u);
            const bool oversized_budget_worthy =
                !oversized_entry ||
                frame_budget_threshold == 0u ||
                history.render_cost_ewma_us >= frame_budget_threshold;
            const bool admit =
                repeated_enough ||
                (expensive_enough && oversized_budget_worthy);

            if (!admit) {
                ++m_stats.admission_rejections;
                log_admission_decision(
                    "reject",
                    key,
                    *entry,
                    history.request_count,
                    history.hit_count,
                    history.render_cost_ewma_us,
                    frame_budget_us,
                    repeated_enough,
                    expensive_enough,
                    oversized_entry);
                releaseIndexedEntryStorage(*entry, nullptr, false);
                entry->reuse_count = 0u;
                entry->render_cost_ewma_us = 0u;
                entry->last_use_tick = m_current_tick;
                return false;
            }

            ++m_stats.admission_accepts;
            log_admission_decision(
                "accept",
                key,
                *entry,
                history.request_count,
                history.hit_count,
                history.render_cost_ewma_us,
                frame_budget_us,
                repeated_enough,
                expensive_enough,
                oversized_entry);
        }

        entry->valid = true;
        entry->last_use_tick = m_current_tick;
        entry->render_cost_ewma_us = history.render_cost_ewma_us;
        entry->reuse_count = history.hit_count;
        history.byte_size = entry->byte_size;
        ++m_stats.stores;
        return true;
    }
    return false;
}

bool FrameCache::shouldPersistPostEffectResult(
    const FrameCacheKey& key,
    std::uint64_t render_cost_us) const {
    if (!m_initialized ||
        key.tier != FrameCacheTier::PostEffectLayer ||
        !m_config.allow_post_effect_layer_entries) {
        return false;
    }
    const auto history_it = m_history.find(hash_frame_cache_key(key));
    const std::uint64_t request_count =
        history_it != m_history.end() && history_it->second.key == key
            ? history_it->second.request_count
            : 0u;
    return request_count >=
               static_cast<std::uint64_t>(
                   m_config.post_effect_store_min_repeat_requests) ||
           render_cost_us >= m_config.post_effect_store_min_render_cost_us;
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
            eraseEntryIndex(entryIndex(entry));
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
        eraseEntryIndex(entryIndex(entry));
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
        releaseIndexedEntryStorage(entry, &m_stats, false);
    }
}

void FrameCache::beginFrameTick() {
    if (!m_initialized) {
        return;
    }

    if (m_current_tick == (std::numeric_limits<std::uint64_t>::max)()) {
        m_current_tick = 1u;
        pruneHistory();
        return;
    }
    ++m_current_tick;
    pruneHistory();
}

void FrameCache::resetStats() {
    const std::uint64_t current_bytes = m_stats.current_bytes;
    m_stats = FrameCacheStats{};
    m_stats.current_bytes = current_bytes;
    m_stats.peak_bytes = current_bytes;
}

bool FrameCache::ensureTarget(FrameCacheEntry& entry, int width, int height) {
    const FramebufferDesc expected_desc =
        cache_target_desc(entry.key, width, height);
    if (entry.target.isValid() &&
        entry.target.getWidth() == width &&
        entry.target.getHeight() == height &&
        entry.target.getDesc().isCompatibleWith(expected_desc)) {
        return true;
    }

    return ensure_framebuffer_target(
        entry.target,
        "FrameCacheEntry",
        expected_desc);
}

std::size_t FrameCache::entryIndex(const FrameCacheEntry& entry) const {
    return static_cast<std::size_t>(&entry - m_entries.data());
}

FrameCacheEntry* FrameCache::indexedEntry(
    const FrameCacheKey& key,
    bool require_valid) {
    const std::uint64_t key_hash = hash_frame_cache_key(key);
    const auto range = m_entry_index.equal_range(key_hash);
    for (auto it = range.first; it != range.second; ++it) {
        if (it->second >= m_entries.size()) {
            continue;
        }
        FrameCacheEntry& entry = m_entries[it->second];
        if (!(entry.key == key)) {
            continue;
        }
        if (require_valid && !entry.valid) {
            continue;
        }
        return &entry;
    }
    return nullptr;
}

void FrameCache::indexEntry(std::size_t index) {
    if (index >= m_entries.size()) {
        return;
    }
    eraseEntryIndex(index);
    m_entry_index.emplace(hash_frame_cache_key(m_entries[index].key), index);
}

void FrameCache::eraseEntryIndex(std::size_t index) {
    if (index >= m_entries.size()) {
        return;
    }
    const std::uint64_t key_hash = hash_frame_cache_key(m_entries[index].key);
    const auto range = m_entry_index.equal_range(key_hash);
    for (auto it = range.first; it != range.second;) {
        if (it->second == index) {
            it = m_entry_index.erase(it);
            continue;
        }
        ++it;
    }
}

void FrameCache::releaseIndexedEntryStorage(
    FrameCacheEntry& entry,
    FrameCacheStats* stats,
    bool count_eviction) {
    eraseEntryIndex(entryIndex(entry));
    release_entry_storage(entry, stats, &m_stats.current_bytes, count_eviction);
}

FrameCache::FrameCacheHistory& FrameCache::touchHistory(const FrameCacheKey& key) {
    const std::uint64_t key_hash = hash_frame_cache_key(key);
    auto it = m_history.find(key_hash);
    if (it == m_history.end() || !(it->second.key == key)) {
        FrameCacheHistory history{};
        history.key = key;
        history.last_use_tick = m_current_tick;
        it = m_history.insert_or_assign(key_hash, history).first;
    }
    return it->second;
}

void FrameCache::pruneHistory() {
    const std::size_t max_history_entries =
        std::max<std::size_t>(m_entries.size() * kHistoryEntryMultiplier, 32u);
    if (m_history.size() <= max_history_entries) {
        return;
    }

    for (auto it = m_history.begin(); it != m_history.end();) {
        const std::uint64_t age =
            (m_current_tick >= it->second.last_use_tick)
                ? (m_current_tick - it->second.last_use_tick)
                : 0u;
        if (age > kHistoryTickRetainWindow) {
            it = m_history.erase(it);
            continue;
        }
        ++it;
    }
}

} // namespace AnimationAPP
