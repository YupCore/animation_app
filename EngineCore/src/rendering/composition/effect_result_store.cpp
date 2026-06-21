#include "rendering/composition/effect_result_store.h"

#include "common/log.h"
#include "common/lz4_compression.h"
#include "common/numeric_utils.h"
#include "common/rgba8_shuffle.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_target_desc.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>
#include <type_traits>
#include <utility>

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

constexpr char kEffectResultStoreExtension[] = ".afxcache";
constexpr std::uint32_t kEffectResultStoreVersion = 3u;
constexpr std::uint32_t kEffectResultStorePixelFormatRgba8 = 1u;
constexpr std::uint32_t kEffectResultStoreColorSpaceLinear = 1u;
constexpr std::uint32_t kEffectResultStoreLayoutChannelMajorRgba8 = 1u;
constexpr std::uint32_t kEffectResultStoreLayoutInterleavedRgba8 = 2u;
constexpr std::uint32_t kEffectResultStoreAlphaStored = 0u;
constexpr std::uint32_t kEffectResultStoreAlphaConstant255 = 1u;
constexpr std::uint32_t kEffectResultStoreAlphaConstant0 = 2u;
constexpr std::uint32_t kAdaptiveSampleMaxWidth = 128u;
constexpr std::uint32_t kAdaptiveSampleMaxHeight = 128u;
constexpr std::size_t kAdaptiveShuffleMinSavedBytes = 256u;
constexpr std::size_t kLayoutDecisionCacheMaxEntries = 512u;
constexpr std::size_t kCompressionStripeBytes = 1024u * 1024u;
constexpr std::array<char, 16u> kEffectResultStoreMagic = {
    'A', 'A', 'P', 'P', '_', 'F', 'X', '_',
    'S', 'T', 'O', 'R', 'E', '\0', '\0', '\0'};

#pragma pack(push, 1)
struct EffectResultStoreHeader {
    std::array<char, 16u> magic = kEffectResultStoreMagic;
    std::uint32_t version = kEffectResultStoreVersion;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t row_bytes = 0u;
    std::uint32_t pixel_format = kEffectResultStorePixelFormatRgba8;
    std::uint32_t color_space = kEffectResultStoreColorSpaceLinear;
    std::uint32_t quality_tier = 0u;
    std::uint64_t cache_key_hash = 0u;
    std::uint64_t source_desc_revision = 0u;
    std::uint64_t content_revision = 0u;
    std::uint64_t effect_revision = 0u;
    std::uint64_t uncompressed_bytes = 0u;
    std::uint64_t compressed_bytes = 0u;
    std::uint32_t compression_layout = kEffectResultStoreLayoutChannelMajorRgba8;
    std::uint32_t alpha_mode = kEffectResultStoreAlphaStored;
    std::uint32_t block_count = 0u;
    std::uint32_t block_table_bytes = 0u;
};
#pragma pack(pop)

static_assert(
    std::is_trivially_copyable<EffectResultStoreHeader>::value,
    "Effect result store header must be POD");

std::uint64_t pixel_bytes(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) {
        return 0u;
    }
    if (width > (std::numeric_limits<std::uint64_t>::max() / 4ull) / height) {
        return 0u;
    }
    return static_cast<std::uint64_t>(width) *
           static_cast<std::uint64_t>(height) * 4ull;
}

std::uint64_t layout_decision_hash(
    const FrameCacheKey& key,
    std::uint32_t alpha_mode) {
    std::uint64_t hash = kHashSeed64;
    hash = hash_combine(hash, static_cast<std::uint64_t>(key.output_width));
    hash = hash_combine(hash, static_cast<std::uint64_t>(key.output_height));
    hash = hash_combine(hash, static_cast<std::uint64_t>(key.quality_tier));
    hash = hash_combine(hash, key.source_desc_revision);
    hash = hash_combine(hash, key.target_desc_revision);
    hash = hash_combine(hash, key.content_revision);
    hash = hash_combine(hash, key.effect_revision);
    hash = hash_combine(hash, static_cast<std::uint64_t>(alpha_mode));
    return hash;
}

std::int64_t file_time_ns(const fs::file_time_type& value) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               value.time_since_epoch())
        .count();
}

void remove_file_if_exists(const std::string& path) {
    if (path.empty()) {
        return;
    }
    std::error_code ec;
    fs::remove(fs::path(path), ec);
}

void add_store_bytes(
    EffectResultStoreStats* stats,
    std::uint64_t compressed_bytes,
    std::uint64_t uncompressed_bytes) {
    if (!stats) {
        return;
    }
    stats->bytes_written += compressed_bytes;
    stats->uncompressed_bytes_written += uncompressed_bytes;
}

template <typename T>
void release_vector_storage(std::vector<T>& values) {
    std::vector<T>().swap(values);
}

bool header_matches_key(
    const EffectResultStoreHeader& header,
    const FrameCacheKey& key) {
    const bool supported_layout =
        header.compression_layout == kEffectResultStoreLayoutChannelMajorRgba8 ||
        header.compression_layout == kEffectResultStoreLayoutInterleavedRgba8;
    const bool supported_alpha =
        header.alpha_mode == kEffectResultStoreAlphaStored ||
        header.alpha_mode == kEffectResultStoreAlphaConstant255 ||
        header.alpha_mode == kEffectResultStoreAlphaConstant0;
    return header.magic == kEffectResultStoreMagic &&
           header.version == kEffectResultStoreVersion &&
           header.pixel_format == kEffectResultStorePixelFormatRgba8 &&
           header.color_space == kEffectResultStoreColorSpaceLinear &&
           supported_layout &&
           supported_alpha &&
           header.cache_key_hash == hash_frame_cache_key(key) &&
           header.source_desc_revision == key.source_desc_revision &&
           header.content_revision == key.content_revision &&
           header.effect_revision == key.effect_revision &&
           header.width == key.output_width &&
           header.height == key.output_height &&
           header.row_bytes == header.width * 4u &&
           header.quality_tier == key.quality_tier;
}

std::uint32_t alpha_mode_for_pixels(const std::vector<std::uint8_t>& pixels) {
    if (pixels.empty() || pixels.size() % 4u != 0u) {
        return kEffectResultStoreAlphaStored;
    }
    const std::uint8_t first_alpha = pixels[3u];
    if (first_alpha != 0u && first_alpha != 255u) {
        return kEffectResultStoreAlphaStored;
    }
    for (std::size_t offset = 7u; offset < pixels.size(); offset += 4u) {
        if (pixels[offset] != first_alpha) {
            return kEffectResultStoreAlphaStored;
        }
    }
    return first_alpha == 255u ? kEffectResultStoreAlphaConstant255
                               : kEffectResultStoreAlphaConstant0;
}

std::uint8_t alpha_value_for_mode(std::uint32_t alpha_mode) {
    return alpha_mode == kEffectResultStoreAlphaConstant0 ? 0u : 255u;
}

std::uint64_t stored_uncompressed_bytes(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode) {
    const std::uint64_t pixels = pixel_bytes(width, height) / 4ull;
    if (pixels == 0u) {
        return 0u;
    }
    const std::uint64_t channels =
        alpha_mode == kEffectResultStoreAlphaStored ? 4ull : 3ull;
    return pixels * channels;
}

bool build_interleaved_payload(
    const std::vector<std::uint8_t>& pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes || pixel_bytes(width, height) != pixels.size()) {
        return false;
    }
    if (alpha_mode == kEffectResultStoreAlphaStored) {
        *out_bytes = pixels;
        return true;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out_bytes->resize(pixel_count * 3u);
    for (std::size_t pixel = 0u; pixel < pixel_count; ++pixel) {
        const std::size_t src = pixel * 4u;
        const std::size_t dst = pixel * 3u;
        (*out_bytes)[dst + 0u] = pixels[src + 0u];
        (*out_bytes)[dst + 1u] = pixels[src + 1u];
        (*out_bytes)[dst + 2u] = pixels[src + 2u];
    }
    return true;
}

bool build_channel_major_payload(
    const std::vector<std::uint8_t>& pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode,
    std::vector<std::uint8_t>* out_bytes) {
    if (!shuffle_rgba8_to_channel_major(pixels, width, height, out_bytes)) {
        return false;
    }
    if (alpha_mode != kEffectResultStoreAlphaStored) {
        out_bytes->resize(out_bytes->size() / 4u * 3u);
    }
    return true;
}

bool restore_interleaved_payload(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels) {
        return false;
    }
    const std::uint64_t expected = stored_uncompressed_bytes(width, height, alpha_mode);
    if (expected == 0u || payload.size() != static_cast<std::size_t>(expected)) {
        return false;
    }
    if (alpha_mode == kEffectResultStoreAlphaStored) {
        *out_pixels = payload;
        return true;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out_pixels->resize(pixel_count * 4u);
    const std::uint8_t alpha = alpha_value_for_mode(alpha_mode);
    for (std::size_t pixel = 0u; pixel < pixel_count; ++pixel) {
        const std::size_t src = pixel * 3u;
        const std::size_t dst = pixel * 4u;
        (*out_pixels)[dst + 0u] = payload[src + 0u];
        (*out_pixels)[dst + 1u] = payload[src + 1u];
        (*out_pixels)[dst + 2u] = payload[src + 2u];
        (*out_pixels)[dst + 3u] = alpha;
    }
    return true;
}

bool restore_channel_major_payload(
    const std::vector<std::uint8_t>& payload,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels) {
        return false;
    }
    const std::uint64_t expected = stored_uncompressed_bytes(width, height, alpha_mode);
    if (expected == 0u || payload.size() != static_cast<std::size_t>(expected)) {
        return false;
    }
    if (alpha_mode == kEffectResultStoreAlphaStored) {
        return unshuffle_rgba8_from_channel_major(payload, width, height, out_pixels);
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out_pixels->resize(pixel_count * 4u);
    const std::uint8_t alpha = alpha_value_for_mode(alpha_mode);
    const std::uint8_t* r = payload.data();
    const std::uint8_t* g = r + pixel_count;
    const std::uint8_t* b = g + pixel_count;
    for (std::size_t pixel = 0u; pixel < pixel_count; ++pixel) {
        const std::size_t dst = pixel * 4u;
        (*out_pixels)[dst + 0u] = r[pixel];
        (*out_pixels)[dst + 1u] = g[pixel];
        (*out_pixels)[dst + 2u] = b[pixel];
        (*out_pixels)[dst + 3u] = alpha;
    }
    return true;
}

bool make_sample_pixels(
    const std::vector<std::uint8_t>& pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_sample,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (!out_sample || !out_width || !out_height ||
        pixel_bytes(width, height) != pixels.size()) {
        return false;
    }
    const std::uint32_t sample_width = (std::min)(width, kAdaptiveSampleMaxWidth);
    const std::uint32_t sample_height = (std::min)(height, kAdaptiveSampleMaxHeight);
    const std::size_t sample_row_bytes = static_cast<std::size_t>(sample_width) * 4u;
    const std::size_t source_row_bytes = static_cast<std::size_t>(width) * 4u;
    out_sample->resize(sample_row_bytes * static_cast<std::size_t>(sample_height));
    for (std::uint32_t y = 0u; y < sample_height; ++y) {
        std::copy_n(
            pixels.data() + static_cast<std::size_t>(y) * source_row_bytes,
            static_cast<std::ptrdiff_t>(sample_row_bytes),
            out_sample->data() + static_cast<std::size_t>(y) * sample_row_bytes);
    }
    *out_width = sample_width;
    *out_height = sample_height;
    return true;
}

bool should_use_channel_major(
    const std::vector<std::uint8_t>& pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t alpha_mode,
    std::vector<std::uint8_t>* direct_sample,
    std::vector<std::uint8_t>* direct_sample_payload,
    std::vector<std::uint8_t>* shuffled_sample,
    std::vector<std::uint8_t>* compressed_direct_sample,
    std::size_t* out_compressed_direct_sample_size,
    std::vector<std::uint8_t>* compressed_shuffled_sample,
    std::size_t* out_compressed_shuffled_sample_size) {
    std::uint32_t sample_width = 0u;
    std::uint32_t sample_height = 0u;
    if (!make_sample_pixels(
            pixels,
            width,
            height,
            direct_sample,
            &sample_width,
            &sample_height) ||
        !build_interleaved_payload(
            *direct_sample,
            sample_width,
            sample_height,
            alpha_mode,
            direct_sample_payload) ||
        !build_channel_major_payload(
            *direct_sample,
            sample_width,
            sample_height,
            alpha_mode,
            shuffled_sample) ||
        !compression::lz4_compress_block_reuse(
            direct_sample_payload->data(),
            direct_sample_payload->size(),
            compressed_direct_sample,
            out_compressed_direct_sample_size) ||
        !compression::lz4_compress_block_reuse(
            shuffled_sample->data(),
            shuffled_sample->size(),
            compressed_shuffled_sample,
            out_compressed_shuffled_sample_size)) {
        return true;
    }
    const std::size_t direct_size =
        out_compressed_direct_sample_size ? *out_compressed_direct_sample_size : 0u;
    const std::size_t shuffled_size =
        out_compressed_shuffled_sample_size ? *out_compressed_shuffled_sample_size : 0u;
    if (direct_size <= shuffled_size) {
        return false;
    }
    const std::size_t saved = direct_size - shuffled_size;
    return saved >= kAdaptiveShuffleMinSavedBytes ||
           shuffled_size * 100u <= direct_size * 95u;
}

bool compress_payload_striped(
    const std::vector<std::uint8_t>& payload,
    std::vector<EffectResultStoreBlock>* out_blocks,
    std::vector<std::uint8_t>* out_compressed_bytes,
    std::vector<std::uint8_t>* block_scratch) {
    if (!out_blocks || !out_compressed_bytes || !block_scratch || payload.empty()) {
        return false;
    }
    out_blocks->clear();
    out_compressed_bytes->clear();
    const std::size_t block_count =
        (payload.size() + kCompressionStripeBytes - 1u) / kCompressionStripeBytes;
    out_blocks->reserve(block_count);
    out_compressed_bytes->reserve(payload.size() / 2u);
    for (std::size_t offset = 0u; offset < payload.size(); offset += kCompressionStripeBytes) {
        const std::size_t remaining = payload.size() - offset;
        const std::size_t uncompressed_size =
            (std::min)(remaining, kCompressionStripeBytes);
        std::size_t compressed_size = 0u;
        if (!compression::lz4_compress_block_reuse(
                payload.data() + offset,
                uncompressed_size,
                block_scratch,
                &compressed_size) ||
            compressed_size == 0u ||
            uncompressed_size >
                static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()) ||
            compressed_size >
                static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
            return false;
        }
        EffectResultStoreBlock block;
        block.uncompressed_offset = static_cast<std::uint64_t>(offset);
        block.compressed_offset =
            static_cast<std::uint64_t>(out_compressed_bytes->size());
        block.uncompressed_bytes = static_cast<std::uint32_t>(uncompressed_size);
        block.compressed_bytes = static_cast<std::uint32_t>(compressed_size);
        out_blocks->push_back(block);
        out_compressed_bytes->insert(
            out_compressed_bytes->end(),
            block_scratch->data(),
            block_scratch->data() + compressed_size);
    }
    return !out_blocks->empty() && !out_compressed_bytes->empty();
}

} // namespace

EffectResultStore::EffectResultStore(EffectResultStoreConfig config)
    : m_config(std::move(config)) {}

EffectResultStore::~EffectResultStore() {
    shutdown();
}

void EffectResultStore::setConfig(EffectResultStoreConfig config) {
    bool same = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        same = m_config.max_bytes == config.max_bytes &&
               m_config.max_pending_store_jobs == config.max_pending_store_jobs &&
               m_config.root_path == config.root_path &&
               m_config.session_identity == config.session_identity;
    }
    if (same) {
        return;
    }

    stopWorker();
    releaseScratchStorage();

    std::lock_guard<std::mutex> lock(m_mutex);
    m_config = std::move(config);
    m_jobs.clear();
    m_readback_vector_pool.clear();
    m_pending_reads.clear();
    m_pending_writes.clear();
    m_pending_readbacks.clear();
    m_completed_reads.clear();
    m_layout_decision_cache.clear();
    m_stats = EffectResultStoreStats{};
    m_stop_worker = false;
}

EffectResultStoreStats EffectResultStore::stats() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_stats;
}

void EffectResultStore::resetStats() {
    std::lock_guard<std::mutex> lock(m_mutex);
    const std::uint64_t current_bytes = m_stats.current_bytes;
    const std::uint64_t peak_bytes = m_stats.peak_bytes;
    m_stats = EffectResultStoreStats{};
    m_stats.current_bytes = current_bytes;
    m_stats.peak_bytes = peak_bytes;
}

bool EffectResultStore::tryLoadInto(
    const FrameCacheKey& key,
    Framebuffer& target) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_requests;
    }
    if (key.tier != FrameCacheTier::PostEffectLayer || !target.isValid()) {
        return false;
    }

    const Texture* target_texture = target.getColorTexture();
    if (!target_texture || !target_texture->isValid()) {
        return false;
    }
    const TextureDesc& target_desc = target_texture->getDesc();
    if (target_desc.width != static_cast<int>(key.output_width) ||
        target_desc.height != static_cast<int>(key.output_height) ||
        target_desc.format != GL_RGBA ||
        (target_desc.type != GL_UNSIGNED_BYTE && target_desc.type != GL_FLOAT)) {
        return false;
    }

    const std::uint64_t key_hash = hash_frame_cache_key(key);
    CompletedRead ready_read;
    bool has_ready_read = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto ready_it = m_completed_reads.find(key_hash);
        if (ready_it != m_completed_reads.end()) {
            ready_read = std::move(ready_it->second);
            m_completed_reads.erase(ready_it);
            has_ready_read = true;
        }
    }
    if (has_ready_read) {
        if (!uploadTopToBottomRgba8(
                ready_read.pixels_top_to_bottom,
                static_cast<int>(ready_read.width),
                static_cast<int>(ready_read.height),
                target)) {
            std::lock_guard<std::mutex> lock(m_mutex);
            ++m_stats.load_failures;
            return false;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_hits;
        return true;
    }

    const std::string root = resolveRootPath();
    if (root.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_misses;
        return false;
    }

    bool should_enqueue = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        should_enqueue = m_pending_reads.insert(key_hash).second;
        ++m_stats.load_misses;
        if (should_enqueue) {
            ++m_stats.load_enqueues;
        }
    }
    if (should_enqueue) {
        Job job;
        job.kind = JobKind::Load;
        job.key = key;
        enqueueJob(std::move(job));
    }
    return false;
}

bool EffectResultStore::store(
    const FrameCacheKey& key,
    const Framebuffer& source,
    const EffectResultStoreAdmission& admission) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_requests;
    }
    if (!admission.allow_store || admission.interaction_active) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.admission_rejections;
        return false;
    }
    if (key.tier != FrameCacheTier::PostEffectLayer || !source.isValid()) {
        return false;
    }

    const std::string root = resolveRootPath();
    if (root.empty()) {
        return false;
    }

    const int width = source.getWidth();
    const int height = source.getHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }

    const std::uint64_t payload_bytes64 = pixel_bytes(
        static_cast<std::uint32_t>(width),
        static_cast<std::uint32_t>(height));
    if (payload_bytes64 == 0u ||
        payload_bytes64 >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    const std::size_t payload_bytes = static_cast<std::size_t>(payload_bytes64);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const std::size_t outstanding =
            m_pending_writes.size() + m_pending_readbacks.size();
        if (m_config.max_pending_store_jobs > 0u &&
            outstanding >= m_config.max_pending_store_jobs) {
            ++m_stats.admission_rejections;
            return false;
        }
    }

    (void)pumpPendingReadbacks(false);

    if (!m_readback_pbo_flipped.isValid() ||
        m_readback_pbo_flipped.getWidth() != width ||
        m_readback_pbo_flipped.getHeight() != height) {
        m_readback_pbo_ring.flush();
        m_readback_pbo_flipped.destroy();
        if (!m_readback_pbo_flipped.create(
                "EffectResultStorePboFlipped",
                make_output_rgba8_desc(width, height))) {
            ENGINE_LOG_WARN(
                "EffectResultStore::store - failed to create PBO readback target key=%s",
                frame_cache_key_hash_hex(key).c_str());
            return false;
        }
    }

    m_pbo_byte_scratch.resize(payload_bytes);
    ReadbackPboMetadata metadata;
    metadata.composition_id = key.composition_id;
    metadata.frame_index = key.frame_index;
    metadata.cache_key_hash = hash_frame_cache_key(key);
    metadata.content_rendered = true;
    metadata.valid = true;
    ReadbackPboMetadata published_metadata;
    const bool published = m_readback_pbo_ring.readFramebufferRgba8FlippedTopToBottom(
        source,
        m_readback_pbo_flipped,
        m_pbo_byte_scratch.data(),
        width * 4,
        metadata,
        &published_metadata,
        true);

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        PendingReadback pending;
        pending.key = key;
        pending.width = static_cast<std::uint32_t>(width);
        pending.height = static_cast<std::uint32_t>(height);
        m_pending_readbacks[metadata.cache_key_hash] = std::move(pending);
    }

    if (published) {
        std::vector<std::uint8_t> completed_pixels;
        completed_pixels.swap(m_pbo_byte_scratch);
        if (!enqueueCompletedReadback(
                published_metadata,
                std::move(completed_pixels))) {
            return false;
        }
        m_pbo_byte_scratch.resize(payload_bytes);
    } else if (m_readback_pbo_ring.lastOutcome() !=
               ReadbackPboRing::LastOutcome::SkipNoFence &&
               m_readback_pbo_ring.lastOutcome() !=
                   ReadbackPboRing::LastOutcome::SkipFenceNotReady) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - PBO readback queue failed key=%s",
            frame_cache_key_hash_hex(key).c_str());
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_pending_readbacks.erase(metadata.cache_key_hash);
            ++m_stats.store_failures;
        }
        return false;
    }

    return true;
}

bool EffectResultStore::pumpPendingReadbacks(bool wait) {
    if (!m_readback_pbo_ring.hasPendingValidReadback()) {
        return false;
    }
    const std::uint64_t payload_bytes64 = pixel_bytes(
        static_cast<std::uint32_t>(m_readback_pbo_ring.width()),
        static_cast<std::uint32_t>(m_readback_pbo_ring.height()));
    if (payload_bytes64 == 0u ||
        payload_bytes64 >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    m_pbo_byte_scratch.resize(static_cast<std::size_t>(payload_bytes64));
    ReadbackPboMetadata metadata;
    if (!m_readback_pbo_ring.tryReadPendingRgba8TopToBottom(
            m_pbo_byte_scratch.data(),
            m_readback_pbo_ring.width() * 4,
            &metadata,
            wait)) {
        return false;
    }
    std::vector<std::uint8_t> completed_pixels;
    completed_pixels.swap(m_pbo_byte_scratch);
    return enqueueCompletedReadback(metadata, std::move(completed_pixels));
}

void EffectResultStore::trimToBudget() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.trim_requests;
    }
    enqueueJob(Job{JobKind::Trim});
}

void EffectResultStore::shutdown() {
    (void)pumpPendingReadbacks(true);
    stopWorker();
    releaseScratchStorage();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_jobs.clear();
    m_readback_vector_pool.clear();
    m_pending_reads.clear();
    m_pending_writes.clear();
    m_pending_readbacks.clear();
    m_completed_reads.clear();
    m_layout_decision_cache.clear();
    m_stop_worker = false;
}

void EffectResultStore::startWorkerIfNeeded() {
    if (m_worker.joinable()) {
        return;
    }
    m_worker = std::thread([this]() { workerMain(); });
}

void EffectResultStore::stopWorker() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_worker.joinable()) {
            return;
        }
        m_stop_worker = true;
    }
    m_cv.notify_all();
    m_worker.join();
}

void EffectResultStore::workerMain() {
    WorkerScratch scratch;
    for (;;) {
        Job job;
        if (!tryPopJob(&job)) {
            return;
        }
        switch (job.kind) {
        case JobKind::Load:
            processLoadJob(job, scratch);
            break;
        case JobKind::Store:
            processStoreJob(job, scratch);
            if (!job.pixels_top_to_bottom.empty()) {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_readback_vector_pool.size() < 2u) {
                    m_readback_vector_pool.push_back(
                        std::move(job.pixels_top_to_bottom));
                }
            }
            break;
        case JobKind::Trim:
            processTrimJob();
            break;
        }
    }
}

bool EffectResultStore::tryPopJob(Job* out_job) {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [this]() { return m_stop_worker || !m_jobs.empty(); });
    if (m_stop_worker && m_jobs.empty()) {
        return false;
    }
    if (!out_job || m_jobs.empty()) {
        return false;
    }
    *out_job = std::move(m_jobs.front());
    m_jobs.pop_front();
    return true;
}

void EffectResultStore::enqueueJob(Job job) {
    const std::string root = resolveRootPath();
    if (root.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push_back(std::move(job));
        startWorkerIfNeeded();
    }
    m_cv.notify_one();
}

std::string EffectResultStore::resolveRootPath() const {
    if (m_config.session_identity.empty()) {
        return std::string();
    }

    std::filesystem::path root =
        m_config.root_path.empty()
            ? std::filesystem::path(Utilities::getPrefDir("effect_result_store/"))
            : std::filesystem::path(m_config.root_path);
    if (root.empty()) {
        return std::string();
    }

    root /= "session_" + m_config.session_identity;
    std::string normalized = root.string();
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    return normalized;
}

std::string EffectResultStore::cachePathForKey(const FrameCacheKey& key) const {
    const std::string root = resolveRootPath();
    const std::string hash = frame_cache_key_hash_hex(key);
    if (root.empty() || hash.size() < 2u) {
        return std::string();
    }

    std::string normalized_root = root;
    const char last = normalized_root.back();
    if (last != '/' && last != '\\') {
        normalized_root.push_back('/');
    }

    const fs::path path =
        fs::path(normalized_root) /
        hash.substr(0u, 2u) /
        (hash + kEffectResultStoreExtension);
    return path.string();
}

std::vector<EffectResultStore::CacheFileEntry> EffectResultStore::scanEntries(
    const std::string& root) const {
    std::vector<CacheFileEntry> entries;
    if (root.empty()) {
        return entries;
    }

    std::error_code ec;
    const fs::path root_path(root);
    if (!fs::exists(root_path, ec) || ec) {
        return entries;
    }

    for (const fs::directory_entry& entry :
         fs::recursive_directory_iterator(root_path, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        if (entry.path().extension() != kEffectResultStoreExtension) {
            continue;
        }
        const std::uint64_t size_bytes = entry.file_size(ec);
        if (ec) {
            continue;
        }
        const fs::file_time_type write_time = entry.last_write_time(ec);
        if (ec) {
            continue;
        }
        entries.push_back(CacheFileEntry{
            entry.path().string(),
            size_bytes,
            file_time_ns(write_time),
        });
    }

    std::sort(
        entries.begin(),
        entries.end(),
        [](const CacheFileEntry& lhs, const CacheFileEntry& rhs) {
            if (lhs.last_write_ns != rhs.last_write_ns) {
                return lhs.last_write_ns < rhs.last_write_ns;
            }
            return lhs.path < rhs.path;
        });
    return entries;
}

EffectResultStore::BudgetCleanupResult EffectResultStore::cleanupForBudget(
    const std::string& root,
    std::uint64_t incoming_bytes,
    const std::string& keep_path) const {
    BudgetCleanupResult result;
    if (m_config.max_bytes == 0u || root.empty()) {
        return result;
    }

    std::vector<CacheFileEntry> entries = scanEntries(root);
    std::uint64_t total_bytes = 0u;
    std::uint64_t keep_bytes = 0u;
    for (const CacheFileEntry& entry : entries) {
        total_bytes += entry.size_bytes;
        if (!keep_path.empty() && entry.path == keep_path) {
            keep_bytes = entry.size_bytes;
        }
    }

    auto over_budget = [&]() {
        return total_bytes - keep_bytes + incoming_bytes > m_config.max_bytes;
    };

    for (const CacheFileEntry& entry : entries) {
        if (!over_budget()) {
            break;
        }
        if (!keep_path.empty() && entry.path == keep_path) {
            continue;
        }
        std::error_code ec;
        fs::remove(fs::path(entry.path), ec);
        if (ec) {
            continue;
        }
        total_bytes =
            (total_bytes > entry.size_bytes) ? (total_bytes - entry.size_bytes) : 0u;
        ++result.deleted_entries;
        result.deleted_bytes += entry.size_bytes;
    }
    result.remaining_bytes = total_bytes;
    result.replaced_bytes = keep_bytes;
    return result;
}

void EffectResultStore::processLoadJob(const Job& job, WorkerScratch& scratch) {
    const std::uint64_t key_hash = hash_frame_cache_key(job.key);
    auto note_load_failure = [&]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        m_pending_reads.erase(key_hash);
    };

    const std::string path = cachePathForKey(job.key);
    if (path.empty()) {
        note_load_failure();
        return;
    }

    std::error_code ec;
    if (!fs::is_regular_file(fs::path(path), ec) || ec) {
        note_load_failure();
        return;
    }

    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        note_load_failure();
        return;
    }
    const std::streamsize file_size = in.tellg();
    if (file_size < static_cast<std::streamsize>(sizeof(EffectResultStoreHeader))) {
        in.close();
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }
    in.seekg(0, std::ios::beg);

    EffectResultStoreHeader header;
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!in || !header_matches_key(header, job.key)) {
        in.close();
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }

    const std::uint64_t expected_pixel_bytes =
        pixel_bytes(header.width, header.height);
    const std::uint64_t expected_payload_bytes =
        stored_uncompressed_bytes(header.width, header.height, header.alpha_mode);
    if (expected_pixel_bytes == 0u ||
        expected_payload_bytes == 0u ||
        header.uncompressed_bytes != expected_payload_bytes ||
        header.compressed_bytes == 0u ||
        header.block_count == 0u ||
        header.block_table_bytes !=
            header.block_count * sizeof(EffectResultStoreBlock) ||
        header.compressed_bytes >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()) ||
        header.block_table_bytes >
            static_cast<std::uint32_t>((std::numeric_limits<std::size_t>::max)()) ||
        expected_payload_bytes >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        in.close();
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }

    const std::size_t compressed_byte_count =
        static_cast<std::size_t>(header.compressed_bytes);
    const std::size_t block_table_byte_count =
        static_cast<std::size_t>(header.block_table_bytes);
    const std::uint64_t expected_file_size =
        static_cast<std::uint64_t>(sizeof(EffectResultStoreHeader)) +
        static_cast<std::uint64_t>(block_table_byte_count) +
        static_cast<std::uint64_t>(compressed_byte_count);
    if (file_size < 0 ||
        static_cast<std::uint64_t>(file_size) != expected_file_size) {
        in.close();
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }
    scratch.compressed_blocks.resize(header.block_count);
    in.read(
        reinterpret_cast<char*>(scratch.compressed_blocks.data()),
        static_cast<std::streamsize>(block_table_byte_count));
    if (scratch.compressed_bytes.size() < compressed_byte_count) {
        scratch.compressed_bytes.resize(compressed_byte_count);
    }
    in.read(
        reinterpret_cast<char*>(scratch.compressed_bytes.data()),
        static_cast<std::streamsize>(compressed_byte_count));
    if (!in || in.peek() != std::ifstream::traits_type::eof()) {
        in.close();
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }
    in.close();

    scratch.decompressed_bytes.resize(static_cast<std::size_t>(expected_payload_bytes));
    std::uint64_t expected_uncompressed_offset = 0u;
    std::uint64_t expected_compressed_offset = 0u;
    for (const EffectResultStoreBlock& block : scratch.compressed_blocks) {
        const std::uint64_t uncompressed_end =
            block.uncompressed_offset + block.uncompressed_bytes;
        const std::uint64_t compressed_end =
            block.compressed_offset + block.compressed_bytes;
        if (block.uncompressed_bytes == 0u ||
            block.compressed_bytes == 0u ||
            block.uncompressed_offset != expected_uncompressed_offset ||
            block.compressed_offset != expected_compressed_offset ||
            uncompressed_end > expected_payload_bytes ||
            compressed_end > header.compressed_bytes) {
            remove_file_if_exists(path);
            note_load_failure();
            return;
        }
        std::vector<std::uint8_t> block_bytes;
        if (!compression::lz4_decompress_block(
                scratch.compressed_bytes.data() + block.compressed_offset,
                block.compressed_bytes,
                block.uncompressed_bytes,
                &block_bytes)) {
            remove_file_if_exists(path);
            note_load_failure();
            return;
        }
        std::copy(
            block_bytes.begin(),
            block_bytes.end(),
            scratch.decompressed_bytes.begin() +
                static_cast<std::ptrdiff_t>(block.uncompressed_offset));
        expected_uncompressed_offset = uncompressed_end;
        expected_compressed_offset = compressed_end;
    }
    if (expected_uncompressed_offset != expected_payload_bytes ||
        expected_compressed_offset != header.compressed_bytes) {
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }

    CompletedRead ready_read;
    ready_read.key = job.key;
    ready_read.width = header.width;
    ready_read.height = header.height;
    const bool restored =
        header.compression_layout == kEffectResultStoreLayoutChannelMajorRgba8
            ? restore_channel_major_payload(
                  scratch.decompressed_bytes,
                  header.width,
                  header.height,
                  header.alpha_mode,
                  &ready_read.pixels_top_to_bottom)
            : restore_interleaved_payload(
                  scratch.decompressed_bytes,
                  header.width,
                  header.height,
                  header.alpha_mode,
                  &ready_read.pixels_top_to_bottom);
    if (!restored) {
        remove_file_if_exists(path);
        note_load_failure();
        return;
    }

    fs::last_write_time(fs::path(path), fs::file_time_type::clock::now(), ec);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_reads.erase(key_hash);
        m_completed_reads[key_hash] = std::move(ready_read);
        m_stats.bytes_read += header.compressed_bytes;
        m_stats.uncompressed_bytes_read += header.uncompressed_bytes;
    }
}

void EffectResultStore::processStoreJob(Job& job, WorkerScratch& scratch) {
    const std::uint64_t key_hash = hash_frame_cache_key(job.key);
    auto clear_pending_write = [&]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_writes.erase(key_hash);
    };
    auto note_store_failure = [&]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
        m_pending_writes.erase(key_hash);
    };

    const std::string path = cachePathForKey(job.key);
    if (path.empty()) {
        note_store_failure();
        return;
    }

    const std::uint32_t alpha_mode =
        alpha_mode_for_pixels(job.pixels_top_to_bottom);
    const std::uint64_t layout_hash =
        layout_decision_hash(job.key, alpha_mode);
    std::uint32_t compression_layout = 0u;
    const auto cached_layout = m_layout_decision_cache.find(layout_hash);
    if (cached_layout != m_layout_decision_cache.end() &&
        cached_layout->second.alpha_mode == alpha_mode) {
        compression_layout = cached_layout->second.compression_layout;
    } else {
        const bool use_channel_major = should_use_channel_major(
            job.pixels_top_to_bottom,
            job.width,
            job.height,
            alpha_mode,
            &scratch.direct_sample,
            &scratch.direct_sample_payload,
            &scratch.shuffled_sample,
            &scratch.compressed_direct_sample,
            &scratch.compressed_direct_sample_byte_count,
            &scratch.compressed_shuffled_sample,
            &scratch.compressed_shuffled_sample_byte_count);
        compression_layout = use_channel_major
            ? kEffectResultStoreLayoutChannelMajorRgba8
            : kEffectResultStoreLayoutInterleavedRgba8;
        if (m_layout_decision_cache.size() >= kLayoutDecisionCacheMaxEntries) {
            m_layout_decision_cache.clear();
        }
        m_layout_decision_cache[layout_hash] =
            LayoutDecision{alpha_mode, compression_layout};
    }

    const bool payload_ready =
        compression_layout == kEffectResultStoreLayoutChannelMajorRgba8
            ? build_channel_major_payload(
                  job.pixels_top_to_bottom,
                  job.width,
                  job.height,
                  alpha_mode,
                  &scratch.shuffled_bytes)
            : build_interleaved_payload(
                  job.pixels_top_to_bottom,
                  job.width,
                  job.height,
                  alpha_mode,
                  &scratch.shuffled_bytes);
    if (!payload_ready) {
        note_store_failure();
        return;
    }

    scratch.compressed_byte_count = 0u;
    if (!compress_payload_striped(
            scratch.shuffled_bytes,
            &scratch.compressed_blocks,
            &scratch.compressed_bytes,
            &scratch.compressed_block_bytes)) {
        note_store_failure();
        return;
    }
    scratch.compressed_byte_count = scratch.compressed_bytes.size();
    const std::uint64_t block_table_bytes =
        static_cast<std::uint64_t>(scratch.compressed_blocks.size()) *
        static_cast<std::uint64_t>(sizeof(EffectResultStoreBlock));

    const std::uint64_t entry_bytes =
        static_cast<std::uint64_t>(sizeof(EffectResultStoreHeader)) +
        block_table_bytes +
        static_cast<std::uint64_t>(scratch.compressed_byte_count);
    if (m_config.max_bytes != 0u && entry_bytes > m_config.max_bytes) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - entry exceeds budget key=%s bytes=%llu budget=%llu",
            frame_cache_key_hash_hex(job.key).c_str(),
            static_cast<unsigned long long>(entry_bytes),
            static_cast<unsigned long long>(m_config.max_bytes));
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            ++m_stats.budget_rejections;
            ++m_stats.store_failures;
            m_pending_writes.erase(key_hash);
        }
        return;
    }

    const fs::path parent = fs::path(path).parent_path();
    std::error_code ec;
    fs::create_directories(parent, ec);
    if (ec) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - failed to create cache dir %s",
            parent.string().c_str());
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            ++m_stats.store_failures;
            m_pending_writes.erase(key_hash);
        }
        return;
    }

    EffectResultStoreHeader header;
    header.width = job.width;
    header.height = job.height;
    header.row_bytes = job.width * 4u;
    header.quality_tier = job.key.quality_tier;
    header.cache_key_hash = key_hash;
    header.source_desc_revision = job.key.source_desc_revision;
    header.content_revision = job.key.content_revision;
    header.effect_revision = job.key.effect_revision;
    header.uncompressed_bytes =
        static_cast<std::uint64_t>(scratch.shuffled_bytes.size());
    header.compressed_bytes =
        static_cast<std::uint64_t>(scratch.compressed_byte_count);
    header.compression_layout = compression_layout;
    header.alpha_mode = alpha_mode;
    header.block_count =
        static_cast<std::uint32_t>(scratch.compressed_blocks.size());
    header.block_table_bytes = static_cast<std::uint32_t>(block_table_bytes);

    bool should_enqueue_trim = false;
    if (!writeFile(
            path,
            &header,
            sizeof(header),
            scratch.compressed_blocks.data(),
            scratch.compressed_blocks.size(),
            scratch.compressed_bytes.data(),
            scratch.compressed_byte_count)) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - write failed key=%s path=%s",
            frame_cache_key_hash_hex(job.key).c_str(),
            path.c_str());
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_writes;
        add_store_bytes(
            &m_stats,
            static_cast<std::uint64_t>(scratch.compressed_byte_count),
            static_cast<std::uint64_t>(scratch.shuffled_bytes.size()));
        m_stats.current_bytes += entry_bytes;
        m_stats.peak_bytes =
            (std::max)(m_stats.peak_bytes, m_stats.current_bytes);
        should_enqueue_trim =
            m_config.max_bytes != 0u && m_stats.current_bytes > m_config.max_bytes;
    }
    clear_pending_write();
    if (should_enqueue_trim) {
        enqueueJob(Job{JobKind::Trim});
    }
}

void EffectResultStore::processTrimJob() {
    const BudgetCleanupResult cleanup =
        cleanupForBudget(resolveRootPath(), 0u, std::string());
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stats.trim_deletions += cleanup.deleted_entries;
    m_stats.current_bytes = cleanup.remaining_bytes;
}

bool EffectResultStore::writeFile(
    const std::string& path,
    const void* header_bytes,
    std::size_t header_byte_count,
    const EffectResultStoreBlock* block_entries,
    std::size_t block_entry_count,
    const std::uint8_t* payload_bytes,
    std::size_t payload_byte_count) const {
    if (path.empty() ||
        !header_bytes ||
        header_byte_count == 0u ||
        !block_entries ||
        block_entry_count == 0u ||
        !payload_bytes ||
        payload_byte_count == 0u) {
        return false;
    }

    const std::string temp_path = path + ".tmp";
    std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out.write(
        reinterpret_cast<const char*>(header_bytes),
        static_cast<std::streamsize>(header_byte_count));
    out.write(
        reinterpret_cast<const char*>(block_entries),
        static_cast<std::streamsize>(
            block_entry_count * sizeof(EffectResultStoreBlock)));
    out.write(
        reinterpret_cast<const char*>(payload_bytes),
        static_cast<std::streamsize>(payload_byte_count));
    out.close();
    if (!out) {
        remove_file_if_exists(temp_path);
        return false;
    }

    std::error_code ec;
    fs::remove(fs::path(path), ec);
    ec.clear();
    fs::rename(fs::path(temp_path), fs::path(path), ec);
    if (ec) {
        remove_file_if_exists(temp_path);
        return false;
    }
    return true;
}

bool EffectResultStore::uploadTopToBottomRgba8(
    const std::vector<std::uint8_t>& pixels,
    int width,
    int height,
    Framebuffer& target) {
    if (!target.isValid() || width <= 0 || height <= 0) {
        return false;
    }

    const Texture* const_texture = target.getColorTexture();
    Texture* texture = target.getColorTexture();
    if (!const_texture || !texture || !const_texture->isValid()) {
        return false;
    }
    const TextureDesc& desc = const_texture->getDesc();
    if (desc.width != width || desc.height != height || desc.format != GL_RGBA) {
        return false;
    }

    const std::size_t byte_count =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u;
    if (pixels.size() != byte_count) {
        return false;
    }

    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;

    if (desc.type == GL_UNSIGNED_BYTE) {
        if (m_upload_byte_scratch.size() != byte_count) {
            m_upload_byte_scratch.resize(byte_count);
        }
        for (int y = 0; y < height; ++y) {
            const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
            const std::size_t dst_offset =
                static_cast<std::size_t>(height - 1 - y) * row_bytes;
            std::copy_n(
                pixels.data() + src_offset,
                static_cast<std::ptrdiff_t>(row_bytes),
                m_upload_byte_scratch.data() + dst_offset);
        }
        texture->update(m_upload_byte_scratch.data(), 0, 0, width, height);
        return true;
    }

    if (desc.type != GL_FLOAT) {
        return false;
    }

    const std::size_t float_count = byte_count;
    if (m_upload_float_scratch.size() != float_count) {
        m_upload_float_scratch.resize(float_count);
    }
    for (int y = 0; y < height; ++y) {
        const std::size_t src_offset = static_cast<std::size_t>(y) * row_bytes;
        const std::size_t dst_offset =
            static_cast<std::size_t>(height - 1 - y) * row_bytes;
        for (std::size_t channel = 0u; channel < row_bytes; ++channel) {
            m_upload_float_scratch[dst_offset + channel] =
                static_cast<float>(pixels[src_offset + channel]) / 255.0f;
        }
    }
    texture->update(m_upload_float_scratch.data(), 0, 0, width, height);
    return true;
}

bool EffectResultStore::enqueueCompletedReadback(
    const ReadbackPboMetadata& metadata,
    std::vector<std::uint8_t> pixels_top_to_bottom) {
    if (!metadata.valid || metadata.cache_key_hash == 0u) {
        return false;
    }

    PendingReadback pending;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto pending_it = m_pending_readbacks.find(metadata.cache_key_hash);
        if (pending_it == m_pending_readbacks.end()) {
            return false;
        }
        pending = std::move(pending_it->second);
        m_pending_readbacks.erase(pending_it);
    }

    const std::uint64_t expected_bytes =
        pixel_bytes(pending.width, pending.height);
    if (expected_bytes == 0u ||
        pixels_top_to_bottom.size() !=
            static_cast<std::size_t>(expected_bytes)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
        return false;
    }

    Job job;
    job.kind = JobKind::Store;
    job.key = pending.key;
    job.width = pending.width;
    job.height = pending.height;
    job.pixels_top_to_bottom = std::move(pixels_top_to_bottom);

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_writes.insert(metadata.cache_key_hash);
        ++m_stats.store_enqueues;
    }
    enqueueJob(std::move(job));
    return true;
}

void EffectResultStore::releaseScratchStorage() {
    m_readback_pbo_ring.flush();
    m_readback_pbo_flipped.destroy();
    release_vector_storage(m_pbo_byte_scratch);
    release_vector_storage(m_upload_byte_scratch);
    release_vector_storage(m_upload_float_scratch);
    std::lock_guard<std::mutex> lock(m_mutex);
    m_readback_vector_pool.clear();
    m_layout_decision_cache.clear();
}

} // namespace AnimationAPP
