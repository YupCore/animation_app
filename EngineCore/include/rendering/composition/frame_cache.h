#pragma once

#include "gpu/framebuffer.h"

#include <cstdint>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace AnimationAPP {

enum class FrameCacheTier : std::uint8_t {
    LayerSource = 0u,
    PostEffectLayer = 1u,
    CompositionPreview = 2u,
    CompositionExport = 3u,
};

struct FrameCacheKey {
    FrameCacheTier tier = FrameCacheTier::CompositionPreview;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t drawing_id = 0u;
    std::uint32_t child_composition_id = 0u;
    std::int64_t frame_index = 0;
    std::uint32_t output_width = 0u;
    std::uint32_t output_height = 0u;
    std::uint32_t quality_tier = 0u;
    std::uint64_t source_desc_revision = 0u;
    std::uint64_t target_desc_revision = 0u;
    std::uint64_t composition_revision = 0u;
    std::uint64_t child_composition_revision = 0u;
    std::uint64_t settings_revision = 0u;
    std::uint64_t layer_stack_revision = 0u;
    std::uint64_t content_revision = 0u;
    std::uint64_t effect_revision = 0u;
    std::uint64_t onion_skin_revision = 0u;

    bool operator==(const FrameCacheKey& other) const {
        return tier == other.tier &&
               composition_id == other.composition_id &&
               layer_id == other.layer_id &&
               drawing_id == other.drawing_id &&
               child_composition_id == other.child_composition_id &&
               frame_index == other.frame_index &&
               output_width == other.output_width &&
               output_height == other.output_height &&
               quality_tier == other.quality_tier &&
               source_desc_revision == other.source_desc_revision &&
               target_desc_revision == other.target_desc_revision &&
               composition_revision == other.composition_revision &&
               child_composition_revision == other.child_composition_revision &&
               settings_revision == other.settings_revision &&
               layer_stack_revision == other.layer_stack_revision &&
               content_revision == other.content_revision &&
               effect_revision == other.effect_revision &&
               onion_skin_revision == other.onion_skin_revision;
    }
};

struct FrameCacheEntry {
    FrameCacheKey key;
    Framebuffer target;
    std::uint64_t byte_size = 0u;
    std::uint64_t last_use_tick = 0u;
    std::uint64_t reuse_count = 0u;
    std::uint64_t render_cost_ewma_us = 0u;
    bool valid = false;
};

struct FrameCacheAdmission {
    bool allow_store = true;
};

struct FrameCacheConfig {
    std::uint32_t max_entries = 0u;
    std::uint32_t max_megapixels_per_entry = 0u;
    std::uint64_t max_bytes = 1024ull * 1024ull * 1024ull;
    bool allow_layer_source_entries = false;
    bool allow_post_effect_layer_entries = true;
    bool allow_composition_preview_entries = true;
    bool allow_composition_export_entries = false;
    std::uint64_t preview_min_render_cost_us = 1000u;
    std::uint32_t preview_min_repeat_requests = 2u;
    std::uint32_t preview_budget_divisor = 4u;
    std::uint64_t post_effect_store_min_render_cost_us = 500u;
    std::uint32_t post_effect_store_min_repeat_requests = 2u;
};

struct FrameCacheStats {
    std::uint64_t hits = 0u;
    std::uint64_t misses = 0u;
    std::uint64_t stores = 0u;
    std::uint64_t invalidations = 0u;
    std::uint64_t evictions = 0u;
    std::uint64_t current_bytes = 0u;
    std::uint64_t peak_bytes = 0u;
    std::uint64_t evicted_bytes = 0u;
    std::uint64_t live_edit_bypasses = 0u;
    std::uint64_t admission_attempts = 0u;
    std::uint64_t admission_accepts = 0u;
    std::uint64_t admission_rejections = 0u;
};

std::uint64_t hash_frame_cache_key(const FrameCacheKey& key) noexcept;
std::string frame_cache_key_hash_hex(const FrameCacheKey& key);

class FrameCache {
public:
    bool initialize(const FrameCacheConfig& config);
    void shutdown();

    Framebuffer* find(const FrameCacheKey& key);
    Framebuffer* acquireWriteTarget(const FrameCacheKey& key, int width, int height);
    bool markFilled(
        const FrameCacheKey& key,
        const FrameCacheAdmission& admission = {},
        std::uint64_t render_cost_us = 0u,
        std::uint64_t frame_budget_us = 0u);
    bool markFilled(
        const FrameCacheKey& key,
        std::uint64_t render_cost_us,
        std::uint64_t frame_budget_us) {
        return markFilled(key, FrameCacheAdmission{}, render_cost_us, frame_budget_us);
    }
    bool shouldPersistPostEffectResult(
        const FrameCacheKey& key,
        std::uint64_t render_cost_us) const;

    void invalidateComposition(std::uint32_t composition_id);
    void invalidateLayer(std::uint32_t composition_id, std::uint32_t layer_id);
    void invalidateAll();

    void beginFrameTick();

    void noteLiveEditBypass() { ++m_stats.live_edit_bypasses; }

    const FrameCacheStats& stats() const { return m_stats; }
    void resetStats();

private:
    struct FrameCacheHistory {
        FrameCacheKey key;
        std::uint64_t request_count = 0u;
        std::uint64_t hit_count = 0u;
        std::uint64_t last_use_tick = 0u;
        std::uint64_t byte_size = 0u;
        std::uint64_t render_cost_ewma_us = 0u;
    };

    bool ensureTarget(FrameCacheEntry& entry, int width, int height);
    FrameCacheHistory& touchHistory(const FrameCacheKey& key);
    void pruneHistory();
    std::size_t entryIndex(const FrameCacheEntry& entry) const;
    FrameCacheEntry* indexedEntry(const FrameCacheKey& key, bool require_valid);
    void indexEntry(std::size_t index);
    void eraseEntryIndex(std::size_t index);
    void releaseIndexedEntryStorage(
        FrameCacheEntry& entry,
        FrameCacheStats* stats,
        bool count_eviction);

    FrameCacheConfig m_config;
    std::vector<FrameCacheEntry> m_entries;
    std::unordered_multimap<std::uint64_t, std::size_t> m_entry_index;
    std::unordered_map<std::uint64_t, FrameCacheHistory> m_history;
    std::uint64_t m_current_tick = 1u;
    FrameCacheStats m_stats;
    bool m_initialized = false;
};

} // namespace AnimationAPP
