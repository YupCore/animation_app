#include "rendering/composition/effect_result_store.h"

#include "common/log.h"
#include "common/lz4_compression.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"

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
constexpr std::uint32_t kEffectResultStoreVersion = 1u;
constexpr std::uint32_t kEffectResultStorePixelFormatRgba8 = 1u;
constexpr std::uint32_t kEffectResultStoreColorSpaceLinear = 1u;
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
    return header.magic == kEffectResultStoreMagic &&
           header.version == kEffectResultStoreVersion &&
           header.pixel_format == kEffectResultStorePixelFormatRgba8 &&
           header.color_space == kEffectResultStoreColorSpaceLinear &&
           header.cache_key_hash == hash_frame_cache_key(key) &&
           header.source_desc_revision == key.source_desc_revision &&
           header.content_revision == key.content_revision &&
           header.effect_revision == key.effect_revision &&
           header.width == key.output_width &&
           header.height == key.output_height &&
           header.row_bytes == header.width * 4u &&
           header.quality_tier == key.quality_tier;
}

bool shuffle_rgba8_top_to_bottom(
    const std::vector<std::uint8_t>& input_pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    const std::uint64_t raw_bytes64 = pixel_bytes(width, height);
    if (raw_bytes64 == 0u ||
        raw_bytes64 >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    const std::size_t raw_bytes = static_cast<std::size_t>(raw_bytes64);
    if (input_pixels.size() != raw_bytes) {
        return false;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out_bytes->assign(raw_bytes, 0u);
    for (std::size_t pixel_index = 0u; pixel_index < pixel_count; ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * 4u;
        for (std::size_t channel = 0u; channel < 4u; ++channel) {
            (*out_bytes)[channel * pixel_count + pixel_index] =
                input_pixels[rgba_offset + channel];
        }
    }
    return true;
}

bool unshuffle_rgba8_top_to_bottom(
    const std::vector<std::uint8_t>& shuffled_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels) {
        return false;
    }
    const std::uint64_t raw_bytes64 = pixel_bytes(width, height);
    if (raw_bytes64 == 0u ||
        raw_bytes64 >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }
    const std::size_t raw_bytes = static_cast<std::size_t>(raw_bytes64);
    if (shuffled_bytes.size() != raw_bytes) {
        return false;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    out_pixels->assign(raw_bytes, 0u);
    for (std::size_t pixel_index = 0u; pixel_index < pixel_count; ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * 4u;
        for (std::size_t channel = 0u; channel < 4u; ++channel) {
            (*out_pixels)[rgba_offset + channel] =
                shuffled_bytes[channel * pixel_count + pixel_index];
        }
    }
    return true;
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
    m_pending_reads.clear();
    m_pending_writes.clear();
    m_completed_reads.clear();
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
    const Framebuffer& source) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_requests;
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
    if (m_readback_byte_scratch.size() != payload_bytes) {
        m_readback_byte_scratch.resize(payload_bytes);
    }
    if (!GlHelpers::readFramebufferRgba8TopToBottom(
            source,
            m_readback_scratch,
            m_readback_byte_scratch.data(),
            width * 4)) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - readback failed key=%s",
            frame_cache_key_hash_hex(key).c_str());
        releaseScratchStorage();
        return false;
    }

    Job job;
    job.kind = JobKind::Store;
    job.key = key;
    job.width = static_cast<std::uint32_t>(width);
    job.height = static_cast<std::uint32_t>(height);
    job.pixels_top_to_bottom = m_readback_byte_scratch;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_writes.insert(hash_frame_cache_key(key));
        ++m_stats.store_enqueues;
    }
    enqueueJob(std::move(job));
    releaseScratchStorage();
    return true;
}

void EffectResultStore::trimToBudget() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.trim_requests;
    }
    enqueueJob(Job{JobKind::Trim});
}

void EffectResultStore::shutdown() {
    stopWorker();
    releaseScratchStorage();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_jobs.clear();
    m_pending_reads.clear();
    m_pending_writes.clear();
    m_completed_reads.clear();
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
    for (;;) {
        Job job;
        if (!tryPopJob(&job)) {
            return;
        }
        switch (job.kind) {
        case JobKind::Load:
            processLoadJob(job);
            break;
        case JobKind::Store:
            processStoreJob(job);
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
    return result;
}

void EffectResultStore::processLoadJob(const Job& job) {
    const std::uint64_t key_hash = hash_frame_cache_key(job.key);
    auto clear_pending = [&]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_reads.erase(key_hash);
    };

    const std::string path = cachePathForKey(job.key);
    if (path.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }

    std::error_code ec;
    if (!fs::is_regular_file(fs::path(path), ec) || ec) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }

    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }
    const std::streamsize file_size = in.tellg();
    if (file_size < static_cast<std::streamsize>(sizeof(EffectResultStoreHeader))) {
        in.close();
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }
    in.seekg(0, std::ios::beg);

    EffectResultStoreHeader header;
    in.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!in || !header_matches_key(header, job.key)) {
        in.close();
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }

    const std::uint64_t expected_uncompressed_bytes =
        pixel_bytes(header.width, header.height);
    if (expected_uncompressed_bytes == 0u ||
        header.uncompressed_bytes != expected_uncompressed_bytes ||
        header.compressed_bytes == 0u ||
        header.compressed_bytes >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)()) ||
        expected_uncompressed_bytes >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        in.close();
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }

    std::vector<std::uint8_t> compressed_bytes(
        static_cast<std::size_t>(header.compressed_bytes),
        0u);
    in.read(
        reinterpret_cast<char*>(compressed_bytes.data()),
        static_cast<std::streamsize>(compressed_bytes.size()));
    if (!in || in.peek() != std::ifstream::traits_type::eof()) {
        in.close();
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }
    in.close();

    std::vector<std::uint8_t> shuffled_bytes;
    if (!compression::lz4_decompress_block(
            compressed_bytes.data(),
            compressed_bytes.size(),
            static_cast<std::size_t>(expected_uncompressed_bytes),
            &shuffled_bytes)) {
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
        return;
    }

    CompletedRead ready_read;
    ready_read.key = job.key;
    ready_read.width = header.width;
    ready_read.height = header.height;
    if (!unshuffle_rgba8_top_to_bottom(
            shuffled_bytes,
            header.width,
            header.height,
            &ready_read.pixels_top_to_bottom)) {
        remove_file_if_exists(path);
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.load_failures;
        clear_pending();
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

void EffectResultStore::processStoreJob(const Job& job) {
    const std::uint64_t key_hash = hash_frame_cache_key(job.key);
    auto clear_pending = [&]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending_writes.erase(key_hash);
    };

    const std::string path = cachePathForKey(job.key);
    if (path.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
        clear_pending();
        return;
    }

    std::vector<std::uint8_t> shuffled_bytes;
    if (!shuffle_rgba8_top_to_bottom(
            job.pixels_top_to_bottom,
            job.width,
            job.height,
            &shuffled_bytes)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
        clear_pending();
        return;
    }

    std::vector<std::uint8_t> compressed_bytes;
    if (!compression::lz4_compress_block(
            shuffled_bytes.data(),
            shuffled_bytes.size(),
            &compressed_bytes)) {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
        clear_pending();
        return;
    }

    const std::uint64_t entry_bytes =
        static_cast<std::uint64_t>(sizeof(EffectResultStoreHeader)) +
        static_cast<std::uint64_t>(compressed_bytes.size());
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
        }
        clear_pending();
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
        }
        clear_pending();
        return;
    }

    const BudgetCleanupResult cleanup =
        cleanupForBudget(resolveRootPath(), entry_bytes, path);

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
        static_cast<std::uint64_t>(shuffled_bytes.size());
    header.compressed_bytes =
        static_cast<std::uint64_t>(compressed_bytes.size());

    if (!writeFile(
            path,
            &header,
            sizeof(header),
            compressed_bytes.data(),
            compressed_bytes.size())) {
        ENGINE_LOG_WARN(
            "EffectResultStore::store - write failed key=%s path=%s",
            frame_cache_key_hash_hex(job.key).c_str(),
            path.c_str());
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_failures;
    } else {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_stats.store_writes;
        m_stats.trim_deletions += cleanup.deleted_entries;
        add_store_bytes(
            &m_stats,
            static_cast<std::uint64_t>(compressed_bytes.size()),
            static_cast<std::uint64_t>(shuffled_bytes.size()));
        m_stats.current_bytes = cleanup.remaining_bytes + entry_bytes;
        m_stats.peak_bytes =
            (std::max)(m_stats.peak_bytes, m_stats.current_bytes);
    }
    clear_pending();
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
    const std::uint8_t* payload_bytes,
    std::size_t payload_byte_count) const {
    if (path.empty() ||
        !header_bytes ||
        header_byte_count == 0u ||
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

void EffectResultStore::releaseScratchStorage() {
    m_readback_scratch = ReadbackBuffer{};
    release_vector_storage(m_readback_byte_scratch);
    release_vector_storage(m_upload_byte_scratch);
    release_vector_storage(m_upload_float_scratch);
}

} // namespace AnimationAPP
