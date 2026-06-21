#pragma once

#include "gpu/framebuffer.h"
#include "gpu/readback_pbo_ring.h"
#include "rendering/composition/frame_cache.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace AnimationAPP {

struct EffectResultStoreConfig {
    std::uint64_t max_bytes = 1024ull * 1024ull * 1024ull;
    std::uint32_t max_pending_store_jobs = 8u;
    std::string root_path;
    std::string session_identity;
};

struct EffectResultStoreAdmission {
    bool allow_store = true;
    bool interaction_active = false;
};

struct EffectResultStoreStats {
    std::uint64_t load_requests = 0u;
    std::uint64_t load_hits = 0u;
    std::uint64_t load_misses = 0u;
    std::uint64_t load_enqueues = 0u;
    std::uint64_t load_failures = 0u;
    std::uint64_t store_requests = 0u;
    std::uint64_t store_enqueues = 0u;
    std::uint64_t store_writes = 0u;
    std::uint64_t store_failures = 0u;
    std::uint64_t trim_requests = 0u;
    std::uint64_t trim_deletions = 0u;
    std::uint64_t budget_rejections = 0u;
    std::uint64_t admission_rejections = 0u;
    std::uint64_t bytes_read = 0u;
    std::uint64_t bytes_written = 0u;
    std::uint64_t uncompressed_bytes_read = 0u;
    std::uint64_t uncompressed_bytes_written = 0u;
    std::uint64_t current_bytes = 0u;
    std::uint64_t peak_bytes = 0u;
};

struct EffectResultStoreBlock {
    std::uint64_t uncompressed_offset = 0u;
    std::uint64_t compressed_offset = 0u;
    std::uint32_t uncompressed_bytes = 0u;
    std::uint32_t compressed_bytes = 0u;
};

class EffectResultStore {
public:
    explicit EffectResultStore(EffectResultStoreConfig config = {});
    ~EffectResultStore();

    void setConfig(EffectResultStoreConfig config);

    bool tryLoadInto(const FrameCacheKey& key, Framebuffer& target);
    bool store(
        const FrameCacheKey& key,
        const Framebuffer& source,
        const EffectResultStoreAdmission& admission = {});
    bool pumpPendingReadbacks(bool wait = false);

    void trimToBudget();
    void shutdown();
    EffectResultStoreStats stats() const;
    void resetStats();

private:
    struct CacheFileEntry {
        std::string path;
        std::uint64_t size_bytes = 0u;
        std::int64_t last_write_ns = 0;
    };

    struct CompletedRead {
        FrameCacheKey key;
        std::uint32_t width = 0u;
        std::uint32_t height = 0u;
        std::vector<std::uint8_t> pixels_top_to_bottom;
    };

    struct PendingReadback {
        FrameCacheKey key;
        std::uint32_t width = 0u;
        std::uint32_t height = 0u;
    };

    enum class JobKind : std::uint8_t {
        Load = 0u,
        Store = 1u,
        Trim = 2u,
    };

    struct Job {
        JobKind kind = JobKind::Load;
        FrameCacheKey key;
        std::uint32_t width = 0u;
        std::uint32_t height = 0u;
        std::vector<std::uint8_t> pixels_top_to_bottom;
    };

    struct WorkerScratch {
        std::vector<std::uint8_t> shuffled_bytes;
        std::vector<std::uint8_t> compressed_bytes;
        std::vector<std::uint8_t> compressed_block_bytes;
        std::vector<EffectResultStoreBlock> compressed_blocks;
        std::vector<std::uint8_t> direct_sample;
        std::vector<std::uint8_t> direct_sample_payload;
        std::vector<std::uint8_t> shuffled_sample;
        std::vector<std::uint8_t> compressed_direct_sample;
        std::vector<std::uint8_t> compressed_shuffled_sample;
        std::vector<std::uint8_t> decompressed_bytes;
        std::size_t compressed_byte_count = 0u;
        std::size_t compressed_direct_sample_byte_count = 0u;
        std::size_t compressed_shuffled_sample_byte_count = 0u;
    };

    struct BudgetCleanupResult {
        std::uint64_t deleted_entries = 0u;
        std::uint64_t deleted_bytes = 0u;
        std::uint64_t replaced_bytes = 0u;
        std::uint64_t remaining_bytes = 0u;
    };

    struct LayoutDecision {
        std::uint32_t alpha_mode = 0u;
        std::uint32_t compression_layout = 0u;
    };

    void startWorkerIfNeeded();
    void stopWorker();
    void workerMain();
    bool tryPopJob(Job* out_job);
    void enqueueJob(Job job);

    std::string resolveRootPath() const;
    std::string cachePathForKey(const FrameCacheKey& key) const;
    std::vector<CacheFileEntry> scanEntries(const std::string& root) const;
    BudgetCleanupResult cleanupForBudget(
        const std::string& root,
        std::uint64_t incoming_bytes,
        const std::string& keep_path) const;
    void processLoadJob(const Job& job, WorkerScratch& scratch);
    void processStoreJob(Job& job, WorkerScratch& scratch);
    void processTrimJob();

    bool writeFile(
        const std::string& path,
        const void* header_bytes,
        std::size_t header_byte_count,
        const EffectResultStoreBlock* block_entries,
        std::size_t block_entry_count,
        const std::uint8_t* payload_bytes,
        std::size_t payload_byte_count) const;
    bool uploadTopToBottomRgba8(
        const std::vector<std::uint8_t>& pixels,
        int width,
        int height,
        Framebuffer& target);
    bool enqueueCompletedReadback(
        const ReadbackPboMetadata& metadata,
        std::vector<std::uint8_t> pixels_top_to_bottom);
    void releaseScratchStorage();

    EffectResultStoreConfig m_config;
    ReadbackPboRing m_readback_pbo_ring;
    Framebuffer m_readback_pbo_flipped;
    std::vector<std::uint8_t> m_pbo_byte_scratch;
    std::vector<std::uint8_t> m_upload_byte_scratch;
    std::vector<float> m_upload_float_scratch;

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;
    std::deque<Job> m_jobs;
    std::vector<std::vector<std::uint8_t>> m_readback_vector_pool;
    std::unordered_map<std::uint64_t, PendingReadback> m_pending_readbacks;
    std::unordered_set<std::uint64_t> m_pending_reads;
    std::unordered_set<std::uint64_t> m_pending_writes;
    std::unordered_map<std::uint64_t, CompletedRead> m_completed_reads;
    std::unordered_map<std::uint64_t, LayoutDecision> m_layout_decision_cache;
    EffectResultStoreStats m_stats;
    bool m_stop_worker = false;
};

} // namespace AnimationAPP
