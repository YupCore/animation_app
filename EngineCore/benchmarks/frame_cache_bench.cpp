#ifdef _WIN32

#include "common/lz4_compression.h"
#include "common/rgba8_shuffle.h"
#include "common/utilities.h"
#include "gpu/wgl_context.h"
#include "rendering/composition/effect_result_store.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/render_target_desc.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

using Clock = std::chrono::steady_clock;

enum class BenchGroup {
    All,
    BytePrep,
    EffectStore,
    FrameCache,
};

enum class PixelPattern {
    Gradient,
    Noise,
    Flat,
    Sparse,
};

struct Config {
    BenchGroup group = BenchGroup::All;
    PixelPattern pattern = PixelPattern::Gradient;
    std::uint32_t width = 1920u;
    std::uint32_t height = 1080u;
    std::uint32_t warmup = 3u;
    std::uint32_t iterations = 30u;
    std::optional<fs::path> csv_path;
};

struct SampleRow {
    std::string group;
    std::uint32_t iteration = 0u;
    double shuffle_ms = 0.0;
    double direct_compress_ms = 0.0;
    double shuffled_compress_ms = 0.0;
    double effect_store_enqueue_ms = 0.0;
    double effect_store_write_wait_ms = 0.0;
    double effect_store_load_wait_ms = 0.0;
    double frame_cache_store_ms = 0.0;
    double frame_cache_hit_ms = 0.0;
    std::uint64_t raw_bytes = 0u;
    std::uint64_t direct_compressed_bytes = 0u;
    std::uint64_t shuffled_compressed_bytes = 0u;
    std::uint64_t checksum = 0u;
};

struct StatsSummary {
    double min_ms = std::numeric_limits<double>::max();
    double max_ms = 0.0;
    double total_ms = 0.0;
    std::size_t count = 0u;
    std::vector<double> values;

    void add(double value_ms) {
        min_ms = std::min(min_ms, value_ms);
        max_ms = std::max(max_ms, value_ms);
        total_ms += value_ms;
        ++count;
        values.push_back(value_ms);
    }

    double avg() const {
        return count == 0u ? 0.0 : total_ms / static_cast<double>(count);
    }

    double min_or_zero() const { return count == 0u ? 0.0 : min_ms; }

    double percentile(double fraction) const {
        if (values.empty()) {
            return 0.0;
        }
        std::vector<double> sorted = values;
        std::sort(sorted.begin(), sorted.end());
        const double clamped = std::clamp(fraction, 0.0, 1.0);
        const auto index = static_cast<std::size_t>(
            clamped * static_cast<double>(sorted.size() - 1u));
        return sorted[index];
    }
};

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
}

std::string normalized_path(fs::path path) {
    std::string value = path.string();
    std::replace(value.begin(), value.end(), '\\', '/');
    return value;
}

std::uint64_t fnv1a64(const std::uint8_t* bytes, std::size_t size) {
    std::uint64_t hash = 1469598103934665603ull;
    for (std::size_t index = 0u; index < size; ++index) {
        hash ^= static_cast<std::uint64_t>(bytes[index]);
        hash *= 1099511628211ull;
    }
    return hash;
}

double elapsed_ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

bool parse_uint32(const std::string& text, std::uint32_t* out_value) {
    if (!out_value) {
        return false;
    }
    try {
        const unsigned long parsed = std::stoul(text);
        if (parsed > std::numeric_limits<std::uint32_t>::max()) {
            return false;
        }
        *out_value = static_cast<std::uint32_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<BenchGroup> parse_group(std::string_view text) {
    if (text == "all") return BenchGroup::All;
    if (text == "byte_prep") return BenchGroup::BytePrep;
    if (text == "effect_store") return BenchGroup::EffectStore;
    if (text == "frame_cache") return BenchGroup::FrameCache;
    return std::nullopt;
}

std::optional<PixelPattern> parse_pattern(std::string_view text) {
    if (text == "gradient") return PixelPattern::Gradient;
    if (text == "noise") return PixelPattern::Noise;
    if (text == "flat") return PixelPattern::Flat;
    if (text == "sparse") return PixelPattern::Sparse;
    return std::nullopt;
}

std::string_view pattern_name(PixelPattern pattern) {
    switch (pattern) {
    case PixelPattern::Gradient:
        return "gradient";
    case PixelPattern::Noise:
        return "noise";
    case PixelPattern::Flat:
        return "flat";
    case PixelPattern::Sparse:
        return "sparse";
    }
    return "unknown";
}

void print_help() {
    std::cout
        << "frame_cache_bench\n"
        << "  --group all|byte_prep|effect_store|frame_cache\n"
        << "  --pattern gradient|noise|flat|sparse\n"
        << "  --width <px> --height <px>\n"
        << "  --warmup <n>\n"
        << "  --iterations <n>\n"
        << "  --csv <path>\n";
}

bool parse_args(int argc, char** argv, Config* out_config) {
    if (!out_config) {
        return false;
    }
    Config config;
    for (int index = 1; index < argc; ++index) {
        const std::string arg = argv[index];
        auto require_value = [&](const char* flag) -> std::optional<std::string> {
            if (index + 1 >= argc) {
                std::cerr << flag << " requires value\n";
                return std::nullopt;
            }
            return std::string(argv[++index]);
        };
        if (arg == "--help" || arg == "-h") {
            print_help();
            std::exit(0);
        }
        if (arg == "--group") {
            const auto value = require_value("--group");
            if (!value) return false;
            const auto parsed = parse_group(*value);
            if (!parsed) {
                std::cerr << "invalid --group: " << *value << '\n';
                return false;
            }
            config.group = *parsed;
            continue;
        }
        if (arg == "--pattern") {
            const auto value = require_value("--pattern");
            if (!value) return false;
            const auto parsed = parse_pattern(*value);
            if (!parsed) {
                std::cerr << "invalid --pattern: " << *value << '\n';
                return false;
            }
            config.pattern = *parsed;
            continue;
        }
        if (arg == "--width") {
            const auto value = require_value("--width");
            if (!value || !parse_uint32(*value, &config.width) ||
                config.width == 0u) {
                std::cerr << "invalid --width\n";
                return false;
            }
            continue;
        }
        if (arg == "--height") {
            const auto value = require_value("--height");
            if (!value || !parse_uint32(*value, &config.height) ||
                config.height == 0u) {
                std::cerr << "invalid --height\n";
                return false;
            }
            continue;
        }
        if (arg == "--warmup") {
            const auto value = require_value("--warmup");
            if (!value || !parse_uint32(*value, &config.warmup)) {
                std::cerr << "invalid --warmup\n";
                return false;
            }
            continue;
        }
        if (arg == "--iterations") {
            const auto value = require_value("--iterations");
            if (!value || !parse_uint32(*value, &config.iterations) ||
                config.iterations == 0u) {
                std::cerr << "invalid --iterations\n";
                return false;
            }
            continue;
        }
        if (arg == "--csv") {
            const auto value = require_value("--csv");
            if (!value) return false;
            config.csv_path = fs::path(*value);
            continue;
        }
        std::cerr << "unknown argument: " << arg << '\n';
        return false;
    }
    *out_config = config;
    return true;
}

std::vector<std::uint8_t> make_pixels(
    std::uint32_t width,
    std::uint32_t height,
    PixelPattern pattern) {
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> pixels(pixel_count * 4u, 0u);
    if (pattern == PixelPattern::Noise) {
        std::mt19937 rng(0xA11CE5u);
        std::uniform_int_distribution<int> dist(0, 255);
        for (std::uint8_t& value : pixels) {
            value = static_cast<std::uint8_t>(dist(rng));
        }
        return pixels;
    }
    for (std::uint32_t y = 0u; y < height; ++y) {
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::size_t offset =
                (static_cast<std::size_t>(y) * width + x) * 4u;
            if (pattern == PixelPattern::Flat) {
                pixels[offset + 0u] = 96u;
                pixels[offset + 1u] = 128u;
                pixels[offset + 2u] = 160u;
                pixels[offset + 3u] = 255u;
            } else if (pattern == PixelPattern::Sparse) {
                const bool on =
                    ((x / 32u) % 7u == 0u) && ((y / 32u) % 5u == 0u);
                pixels[offset + 0u] = on ? 255u : 0u;
                pixels[offset + 1u] = on ? 220u : 0u;
                pixels[offset + 2u] = on ? 64u : 0u;
                pixels[offset + 3u] = on ? 255u : 0u;
            } else {
                pixels[offset + 0u] = static_cast<std::uint8_t>(x & 0xFFu);
                pixels[offset + 1u] = static_cast<std::uint8_t>(y & 0xFFu);
                pixels[offset + 2u] =
                    static_cast<std::uint8_t>((x + y) & 0xFFu);
                pixels[offset + 3u] = 255u;
            }
        }
    }
    return pixels;
}

bool upload_top_to_bottom_rgba8(
    AnimationAPP::Framebuffer* framebuffer,
    const std::vector<std::uint8_t>& pixels) {
    if (!framebuffer || !framebuffer->isValid()) {
        return false;
    }
    AnimationAPP::Texture* texture = framebuffer->getColorTexture();
    if (!texture || !texture->isValid()) {
        return false;
    }
    const int width = framebuffer->getWidth();
    const int height = framebuffer->getHeight();
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
    if (pixels.size() != row_bytes * static_cast<std::size_t>(height)) {
        return false;
    }
    std::vector<std::uint8_t> bottom_to_top(pixels.size(), 0u);
    for (int y = 0; y < height; ++y) {
        std::copy_n(
            pixels.data() + static_cast<std::size_t>(y) * row_bytes,
            static_cast<std::ptrdiff_t>(row_bytes),
            bottom_to_top.data() +
                static_cast<std::size_t>(height - 1 - y) * row_bytes);
    }
    texture->update(bottom_to_top.data(), 0, 0, width, height);
    return true;
}

AnimationAPP::FrameCacheKey make_key(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t iteration) {
    AnimationAPP::FrameCacheKey key;
    key.tier = AnimationAPP::FrameCacheTier::PostEffectLayer;
    key.composition_id = 1u;
    key.layer_id = 100u + iteration;
    key.frame_index = static_cast<std::int64_t>(iteration);
    key.output_width = width;
    key.output_height = height;
    key.quality_tier = 0u;
    key.source_desc_revision = 11u;
    key.content_revision = 23u + iteration;
    key.effect_revision = 37u;
    return key;
}

bool wait_until_file_exists(const fs::path& path) {
    const Clock::time_point start = Clock::now();
    while (elapsed_ms(start) < 5000.0) {
        std::error_code ec;
        if (fs::exists(path, ec) && !ec) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

bool wait_until_effect_store_file_exists(
    AnimationAPP::EffectResultStore& store,
    const fs::path& path) {
    const Clock::time_point start = Clock::now();
    while (elapsed_ms(start) < 5000.0) {
        (void)store.pumpPendingReadbacks(true);
        std::error_code ec;
        if (fs::exists(path, ec) && !ec) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

bool wait_until_loads(
    AnimationAPP::EffectResultStore& store,
    const AnimationAPP::FrameCacheKey& key,
    AnimationAPP::Framebuffer& target) {
    const Clock::time_point start = Clock::now();
    while (elapsed_ms(start) < 5000.0) {
        if (store.tryLoadInto(key, target)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

std::string make_run_identity(const Config& config) {
    const auto tick = std::chrono::duration_cast<std::chrono::nanoseconds>(
                          Clock::now().time_since_epoch())
                          .count();
    return std::string(pattern_name(config.pattern)) + "_" +
           std::to_string(config.width) + "x" + std::to_string(config.height) +
           "_" + std::to_string(tick);
}

fs::path effect_store_path(
    const fs::path& root,
    const std::string& session_identity,
    const AnimationAPP::FrameCacheKey& key) {
    const std::string hash = AnimationAPP::frame_cache_key_hash_hex(key);
    return root / ("session_" + session_identity) / hash.substr(0u, 2u) /
           (hash + ".afxcache");
}

void append_byte_prep_rows(
    const Config& config,
    const std::vector<std::uint8_t>& pixels,
    std::vector<SampleRow>* rows) {
    std::vector<std::uint8_t> shuffled;
    std::vector<std::uint8_t> compressed_direct;
    std::vector<std::uint8_t> compressed_shuffled;
    std::size_t compressed_direct_size = 0u;
    std::size_t compressed_shuffled_size = 0u;
    for (std::uint32_t iteration = 0u;
         iteration < config.warmup + config.iterations;
         ++iteration) {
        SampleRow row;
        row.group = "byte_prep";
        row.iteration = iteration >= config.warmup ? iteration - config.warmup : 0u;
        row.raw_bytes = static_cast<std::uint64_t>(pixels.size());

        Clock::time_point start = Clock::now();
        (void)AnimationAPP::shuffle_rgba8_to_channel_major(
            pixels,
            config.width,
            config.height,
            &shuffled);
        row.shuffle_ms = elapsed_ms(start);

        start = Clock::now();
        (void)AnimationAPP::compression::lz4_compress_block_reuse(
            pixels.data(),
            pixels.size(),
            &compressed_direct,
            &compressed_direct_size);
        row.direct_compress_ms = elapsed_ms(start);

        start = Clock::now();
        (void)AnimationAPP::compression::lz4_compress_block_reuse(
            shuffled.data(),
            shuffled.size(),
            &compressed_shuffled,
            &compressed_shuffled_size);
        row.shuffled_compress_ms = elapsed_ms(start);

        row.direct_compressed_bytes =
            static_cast<std::uint64_t>(compressed_direct_size);
        row.shuffled_compressed_bytes =
            static_cast<std::uint64_t>(compressed_shuffled_size);
        row.checksum = fnv1a64(shuffled.data(), shuffled.size());
        if (iteration >= config.warmup) {
            rows->push_back(row);
        }
    }
}

bool append_effect_store_rows(
    const Config& config,
    const std::vector<std::uint8_t>& pixels,
    const fs::path& bench_root,
    std::vector<SampleRow>* rows) {
    const std::string session_identity = make_run_identity(config);
    const fs::path store_root =
        bench_root / "effect_result_store" / session_identity;
    std::error_code ec;
    fs::create_directories(store_root, ec);

    AnimationAPP::Framebuffer source;
    AnimationAPP::Framebuffer target;
    if (!source.create(
            "EffectStoreBenchSource",
            AnimationAPP::make_output_rgba8_desc(
                static_cast<int>(config.width),
                static_cast<int>(config.height))) ||
        !target.create(
            "EffectStoreBenchTarget",
            AnimationAPP::make_output_rgba8_desc(
                static_cast<int>(config.width),
                static_cast<int>(config.height))) ||
        !upload_top_to_bottom_rgba8(&source, pixels)) {
        std::cerr << "failed to create/upload effect store framebuffers\n";
        return false;
    }

    AnimationAPP::EffectResultStoreConfig store_config;
    store_config.root_path = normalized_path(store_root);
    store_config.session_identity = session_identity;
    store_config.max_bytes = 4ull * 1024ull * 1024ull * 1024ull;

    AnimationAPP::EffectResultStore store(store_config);
    for (std::uint32_t iteration = 0u;
         iteration < config.warmup + config.iterations;
         ++iteration) {
        const AnimationAPP::FrameCacheKey key =
            make_key(config.width, config.height, iteration + 1u);
        const fs::path path = effect_store_path(store_root, session_identity, key);
        fs::remove(path, ec);

        SampleRow row;
        row.group = "effect_store";
        row.iteration = iteration >= config.warmup ? iteration - config.warmup : 0u;
        row.raw_bytes = static_cast<std::uint64_t>(pixels.size());

        Clock::time_point start = Clock::now();
        if (!store.store(key, source)) {
            std::cerr << "EffectResultStore::store failed\n";
            return false;
        }
        row.effect_store_enqueue_ms = elapsed_ms(start);

        start = Clock::now();
        if (!wait_until_effect_store_file_exists(store, path)) {
            std::cerr << "timed out waiting for effect store file\n";
            return false;
        }
        row.effect_store_write_wait_ms = elapsed_ms(start);
        row.shuffled_compressed_bytes =
            static_cast<std::uint64_t>(fs::file_size(path, ec));

        start = Clock::now();
        if (!wait_until_loads(store, key, target)) {
            std::cerr << "timed out waiting for effect store load\n";
            return false;
        }
        row.effect_store_load_wait_ms = elapsed_ms(start);
        row.checksum = row.shuffled_compressed_bytes;
        if (iteration >= config.warmup) {
            rows->push_back(row);
        }
    }
    store.shutdown();
    return true;
}

bool append_frame_cache_rows(
    const Config& config,
    const std::vector<std::uint8_t>& pixels,
    std::vector<SampleRow>* rows) {
    AnimationAPP::FrameCacheConfig cache_config;
    cache_config.max_entries = config.iterations + 8u;
    cache_config.max_megapixels_per_entry = 256u;
    cache_config.max_bytes = 4ull * 1024ull * 1024ull * 1024ull;
    cache_config.allow_post_effect_layer_entries = true;

    AnimationAPP::FrameCache cache;
    if (!cache.initialize(cache_config)) {
        std::cerr << "FrameCache initialize failed\n";
        return false;
    }
    for (std::uint32_t iteration = 0u;
         iteration < config.warmup + config.iterations;
         ++iteration) {
        cache.beginFrameTick();
        const AnimationAPP::FrameCacheKey key =
            make_key(config.width, config.height, iteration + 10000u);

        SampleRow row;
        row.group = "frame_cache";
        row.iteration = iteration >= config.warmup ? iteration - config.warmup : 0u;
        row.raw_bytes = static_cast<std::uint64_t>(pixels.size());

        Clock::time_point start = Clock::now();
        AnimationAPP::Framebuffer* target = cache.acquireWriteTarget(
            key,
            static_cast<int>(config.width),
            static_cast<int>(config.height));
        if (!target || !upload_top_to_bottom_rgba8(target, pixels) ||
            !cache.markFilled(key)) {
            std::cerr << "FrameCache store path failed\n";
            return false;
        }
        row.frame_cache_store_ms = elapsed_ms(start);

        cache.beginFrameTick();
        start = Clock::now();
        AnimationAPP::Framebuffer* hit = cache.find(key);
        row.frame_cache_hit_ms = elapsed_ms(start);
        if (!hit) {
            std::cerr << "FrameCache hit path missed\n";
            return false;
        }
        row.checksum = static_cast<std::uint64_t>(hit->getID());
        if (iteration >= config.warmup) {
            rows->push_back(row);
        }
    }
    cache.shutdown();
    return true;
}

void print_metric(const char* label, const StatsSummary& stats) {
    if (stats.count == 0u) {
        return;
    }
    std::cout << "  " << label << " avg/p50/p95/min/max: "
              << stats.avg() << " / "
              << stats.percentile(0.50) << " / "
              << stats.percentile(0.95) << " / "
              << stats.min_or_zero() << " / "
              << stats.max_ms << '\n';
}

void print_summary(
    const Config& config,
    const std::vector<SampleRow>& rows,
    const std::vector<std::uint8_t>& pixels) {
    StatsSummary shuffle;
    StatsSummary direct_compress;
    StatsSummary shuffled_compress;
    StatsSummary store_enqueue;
    StatsSummary store_write_wait;
    StatsSummary store_load_wait;
    StatsSummary frame_store;
    StatsSummary frame_hit;
    std::uint64_t direct_bytes = 0u;
    std::uint64_t shuffled_bytes = 0u;
    std::size_t direct_count = 0u;
    std::size_t shuffled_count = 0u;
    for (const SampleRow& row : rows) {
        if (row.shuffle_ms > 0.0) shuffle.add(row.shuffle_ms);
        if (row.direct_compress_ms > 0.0) direct_compress.add(row.direct_compress_ms);
        if (row.shuffled_compress_ms > 0.0) shuffled_compress.add(row.shuffled_compress_ms);
        if (row.effect_store_enqueue_ms > 0.0) store_enqueue.add(row.effect_store_enqueue_ms);
        if (row.effect_store_write_wait_ms > 0.0) store_write_wait.add(row.effect_store_write_wait_ms);
        if (row.effect_store_load_wait_ms > 0.0) store_load_wait.add(row.effect_store_load_wait_ms);
        if (row.frame_cache_store_ms > 0.0) frame_store.add(row.frame_cache_store_ms);
        if (row.frame_cache_hit_ms > 0.0) frame_hit.add(row.frame_cache_hit_ms);
        if (row.direct_compressed_bytes > 0u) {
            direct_bytes += row.direct_compressed_bytes;
            ++direct_count;
        }
        if (row.shuffled_compressed_bytes > 0u) {
            shuffled_bytes += row.shuffled_compressed_bytes;
            ++shuffled_count;
        }
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "frame_cache_bench\n";
    std::cout << "  size: " << config.width << 'x' << config.height << '\n';
    std::cout << "  pattern: " << pattern_name(config.pattern) << '\n';
    std::cout << "  raw_bytes: " << pixels.size() << '\n';
    std::cout << "  warmup: " << config.warmup << '\n';
    std::cout << "  iterations: " << config.iterations << '\n';
    std::cout << "  measured_rows: " << rows.size() << '\n';
    print_metric("shuffle_ms", shuffle);
    print_metric("direct_lz4_ms", direct_compress);
    print_metric("shuffled_lz4_ms", shuffled_compress);
    print_metric("effect_store_enqueue_ms", store_enqueue);
    print_metric("effect_store_async_write_wait_ms", store_write_wait);
    print_metric("effect_store_load_wait_ms", store_load_wait);
    print_metric("frame_cache_store_ms", frame_store);
    print_metric("frame_cache_hit_ms", frame_hit);
    if (direct_count > 0u) {
        std::cout << "  direct_lz4_bytes_avg: "
                  << (direct_bytes / direct_count) << '\n';
    }
    if (shuffled_count > 0u) {
        std::cout << "  shuffled_lz4_or_file_bytes_avg: "
                  << (shuffled_bytes / shuffled_count) << '\n';
    }
}

bool write_csv(const fs::path& path, const std::vector<SampleRow>& rows) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << "group,iteration,shuffle_ms,direct_compress_ms,"
           "shuffled_compress_ms,effect_store_enqueue_ms,"
           "effect_store_write_wait_ms,effect_store_load_wait_ms,"
           "frame_cache_store_ms,frame_cache_hit_ms,raw_bytes,"
           "direct_compressed_bytes,shuffled_compressed_bytes,checksum\n";
    out << std::fixed << std::setprecision(6);
    for (const SampleRow& row : rows) {
        out << row.group << ',' << row.iteration << ',' << row.shuffle_ms << ','
            << row.direct_compress_ms << ',' << row.shuffled_compress_ms << ','
            << row.effect_store_enqueue_ms << ','
            << row.effect_store_write_wait_ms << ','
            << row.effect_store_load_wait_ms << ',' << row.frame_cache_store_ms
            << ',' << row.frame_cache_hit_ms << ',' << row.raw_bytes << ','
            << row.direct_compressed_bytes << ','
            << row.shuffled_compressed_bytes << ',' << row.checksum << '\n';
    }
    return true;
}

bool needs_gl(BenchGroup group) {
    return group == BenchGroup::All ||
           group == BenchGroup::EffectStore ||
           group == BenchGroup::FrameCache;
}

}  // namespace

int main(int argc, char** argv) {
    Config config;
    if (!parse_args(argc, argv, &config)) {
        print_help();
        return 1;
    }

    AnimationAPP::Utilities::setBasePaths(
        normalized_path(engine_core_root() / "assets") + "/",
        normalized_path(fs::temp_directory_path() / "AnimationAPP_frame_cache_bench"));

    std::optional<AnimationAPP::WglContext> gl_context;
    if (needs_gl(config.group)) {
        gl_context.emplace();
        if (!gl_context->initialize() || !gl_context->makeCurrent()) {
            std::cerr << "failed to initialize hidden WGL context\n";
            return 1;
        }
    }

    const std::vector<std::uint8_t> pixels =
        make_pixels(config.width, config.height, config.pattern);
    std::vector<SampleRow> rows;
    rows.reserve(static_cast<std::size_t>(config.iterations) * 3u);

    if (config.group == BenchGroup::All ||
        config.group == BenchGroup::BytePrep) {
        append_byte_prep_rows(config, pixels, &rows);
    }
    const fs::path bench_root =
        fs::temp_directory_path() / "AnimationAPP_frame_cache_bench";
    if (config.group == BenchGroup::All ||
        config.group == BenchGroup::EffectStore) {
        if (!append_effect_store_rows(config, pixels, bench_root, &rows)) {
            return 1;
        }
    }
    if (config.group == BenchGroup::All ||
        config.group == BenchGroup::FrameCache) {
        if (!append_frame_cache_rows(config, pixels, &rows)) {
            return 1;
        }
    }

    print_summary(config, rows, pixels);
    if (config.csv_path.has_value()) {
        if (!write_csv(*config.csv_path, rows)) {
            std::cerr << "failed to write csv: " << config.csv_path->string()
                      << '\n';
            return 1;
        }
        std::cout << "  csv: " << config.csv_path->string() << '\n';
    }
    if (gl_context.has_value()) {
        gl_context->destroy();
    }
    return 0;
}

#else

int main() {
    return 1;
}

#endif
