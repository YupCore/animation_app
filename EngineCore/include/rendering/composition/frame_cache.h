#pragma once

#include "rendering/gl/framebuffer.h"

#include <cstdint>
#include <string>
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
    std::uint64_t mask_revision = 0u;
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
               mask_revision == other.mask_revision &&
               onion_skin_revision == other.onion_skin_revision;
    }
};

struct FrameCacheEntry {
    FrameCacheKey key;
    Framebuffer target;
    std::uint64_t byte_size = 0u;
    std::uint64_t last_use_tick = 0u;
    bool valid = false;
};

struct FrameCacheConfig {
    std::uint32_t max_entries = 0u;
    std::uint32_t max_megapixels_per_entry = 0u;
    std::uint64_t max_bytes = 1024ull * 1024ull * 1024ull;
    bool allow_layer_source_entries = false;
    bool allow_post_effect_layer_entries = true;
    bool allow_composition_preview_entries = false;
    bool allow_composition_export_entries = false;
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
};

std::uint64_t hash_frame_cache_key(const FrameCacheKey& key) noexcept;
std::string frame_cache_key_hash_hex(const FrameCacheKey& key);

class FrameCache {
public:
    bool initialize(const FrameCacheConfig& config);
    void shutdown();

    Framebuffer* find(const FrameCacheKey& key);
    Framebuffer* acquireWriteTarget(const FrameCacheKey& key, int width, int height);
    void markFilled(const FrameCacheKey& key);

    void invalidateComposition(std::uint32_t composition_id);
    void invalidateLayer(std::uint32_t composition_id, std::uint32_t layer_id);
    void invalidateAll();

    void beginFrameTick();

    void noteLiveEditBypass() { ++m_stats.live_edit_bypasses; }

    const FrameCacheStats& stats() const { return m_stats; }
    void resetStats();

private:
    bool ensureTarget(FrameCacheEntry& entry, int width, int height);

    FrameCacheConfig m_config;
    std::vector<FrameCacheEntry> m_entries;
    std::uint64_t m_current_tick = 1u;
    FrameCacheStats m_stats;
    bool m_initialized = false;
};

} // namespace AnimationAPP
