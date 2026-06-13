#ifdef _WIN32

#include "common/utilities.h"
#include "engine/engine_instance.h"
#include "gpu/wgl_context.h"
#include "io/media/media_decode_session.h"
#include "rendering/media/media_frame_upload_cache.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/renderer_presentation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

using Clock = std::chrono::steady_clock;

enum class BenchmarkPipeline {
    DecodeUploadPresent = 0,
    EngineComposite = 1,
    DecodeOnly = 2,
};

enum class BenchmarkAccessPattern {
    WarmSequential = 0,
    ColdRandom = 1,
};

struct BenchmarkConfig {
    fs::path input_path;
    AnimationAPP::MediaDecodeBackend backend =
        AnimationAPP::MediaDecodeBackend::None;
    BenchmarkPipeline pipeline = BenchmarkPipeline::DecodeUploadPresent;
    BenchmarkAccessPattern access_pattern =
        BenchmarkAccessPattern::WarmSequential;
    AnimationAPP::ViewportSamplingMode viewport_sampling =
        AnimationAPP::ViewportSamplingMode::Filtered;
    bool sample_by_seconds = false;
    double start_seconds = 0.0;
    std::int64_t start_frame_index = 0;
    std::uint32_t count = 60u;
    std::uint32_t warmup = 2u;
    std::uint32_t iterations = 5u;
    int output_width = 0;
    int output_height = 0;
    std::optional<fs::path> csv_path;
    std::optional<std::string> start_text;
};

struct MeasurementRow {
    std::uint32_t pass_index = 0u;
    std::uint32_t sample_offset = 0u;
    double requested_seconds = 0.0;
    std::int64_t requested_frame_index = -1;
    double resolved_seconds = 0.0;
    std::int64_t resolved_frame_index = -1;
    double end_to_end_ms = 0.0;
    double decode_ms = 0.0;
    double decode_raw_ms = 0.0;
    double decode_hw_transfer_ms = 0.0;
    double decode_materialize_ms = 0.0;
    double decode_wall_ms = 0.0;
    double upload_cpu_ms = 0.0;
    double render_cpu_ms = 0.0;
    double present_cpu_ms = 0.0;
    double readback_cpu_ms = 0.0;
    std::uint64_t upload_gpu_ns = 0u;
    std::uint64_t present_gpu_ns = 0u;
    std::uint64_t checksum = 0u;
};

struct BenchmarkContextInfo {
    std::string decode_session_scope;
    std::string decode_worker;
    std::string decoded_frame_cache;
    std::string upload_cache;
    std::string engine_composite;
    std::string sample_order;
    std::string cache_temperature;
};

struct StatsSummary {
    double min_ms = std::numeric_limits<double>::max();
    double max_ms = 0.0;
    double total_ms = 0.0;
    std::size_t count = 0u;

    void add(double value_ms) {
        min_ms = std::min(min_ms, value_ms);
        max_ms = std::max(max_ms, value_ms);
        total_ms += value_ms;
        ++count;
    }

    double average_ms() const {
        return count == 0u ? 0.0 : total_ms / static_cast<double>(count);
    }
};

struct GpuTimerQuery {
    bool available = false;
    GLuint query = 0u;

    bool initialize() {
        available = glGenQueries != nullptr &&
                    glBeginQuery != nullptr &&
                    glEndQuery != nullptr &&
                    glGetQueryObjectui64v != nullptr;
        if (!available) {
            return false;
        }
        glGenQueries(1, &query);
        available = query != 0u;
        return available;
    }

    void shutdown() {
        if (query != 0u && glDeleteQueries != nullptr) {
            glDeleteQueries(1, &query);
        }
        query = 0u;
        available = false;
    }

    void begin() const {
        if (available) {
            glBeginQuery(GL_TIME_ELAPSED, query);
        }
    }

    std::uint64_t end_and_collect() const {
        if (!available) {
            return 0u;
        }
        glEndQuery(GL_TIME_ELAPSED);
        GLuint64 elapsed_ns = 0u;
        glGetQueryObjectui64v(query, GL_QUERY_RESULT, &elapsed_ns);
        return static_cast<std::uint64_t>(elapsed_ns);
    }
};

struct ScopeGpuTimer {
    const GpuTimerQuery* timer = nullptr;
    std::uint64_t* out_ns = nullptr;

    ScopeGpuTimer(const GpuTimerQuery* in_timer, std::uint64_t* in_out_ns)
        : timer(in_timer), out_ns(in_out_ns) {
        if (timer && timer->available) {
            timer->begin();
        }
    }

    ~ScopeGpuTimer() {
        if (timer && timer->available && out_ns) {
            *out_ns = timer->end_and_collect();
        }
    }
};

struct ScopeCpuTimer {
    Clock::time_point start = Clock::now();
    double* out_ms = nullptr;

    explicit ScopeCpuTimer(double* in_out_ms) : out_ms(in_out_ms) {}

    ~ScopeCpuTimer() {
        if (out_ms) {
            *out_ms = std::chrono::duration<double, std::milli>(
                          Clock::now() - start)
                          .count();
        }
    }
};

fs::path engine_core_root() {
    return fs::path(__FILE__).parent_path().parent_path();
}

std::string shader_assets_base_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

std::uint64_t hash_input_revision(const fs::path& path) {
    std::error_code size_ec;
    std::error_code time_ec;
    const std::uint64_t size_bytes =
        static_cast<std::uint64_t>(fs::file_size(path, size_ec));
    const auto write_time = fs::last_write_time(path, time_ec);
    std::uint64_t hash = 1469598103934665603ull;
    hash ^= size_ec ? 0u : size_bytes;
    hash *= 1099511628211ull;
    if (!time_ec) {
        hash ^= static_cast<std::uint64_t>(
            write_time.time_since_epoch().count());
        hash *= 1099511628211ull;
    }
    return hash;
}

std::uint64_t fnv1a64(const std::uint8_t* bytes, std::size_t size) {
    std::uint64_t hash = 1469598103934665603ull;
    for (std::size_t index = 0; index < size; ++index) {
        hash ^= static_cast<std::uint64_t>(bytes[index]);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string_view backend_name(AnimationAPP::MediaDecodeBackend backend) {
    return AnimationAPP::media_decode_backend_name(backend);
}

std::string_view pipeline_name(BenchmarkPipeline pipeline) {
    switch (pipeline) {
        case BenchmarkPipeline::DecodeUploadPresent:
            return "decode_upload_present";
        case BenchmarkPipeline::EngineComposite:
            return "engine_composite";
        case BenchmarkPipeline::DecodeOnly:
            return "decode_only";
    }
    return "unknown";
}

std::string_view access_pattern_name(BenchmarkAccessPattern access_pattern) {
    switch (access_pattern) {
        case BenchmarkAccessPattern::WarmSequential:
            return "warm_sequential";
        case BenchmarkAccessPattern::ColdRandom:
            return "cold_random";
    }
    return "unknown";
}

std::optional<AnimationAPP::MediaDecodeBackend> parse_backend(
    std::string_view text) {
    if (text == "auto") {
        return AnimationAPP::MediaDecodeBackend::None;
    }
    if (text == "software") {
        return AnimationAPP::MediaDecodeBackend::Software;
    }
    if (text == "d3d11va") {
        return AnimationAPP::MediaDecodeBackend::D3D11VA;
    }
    if (text == "d3d12va") {
        return AnimationAPP::MediaDecodeBackend::D3D12VA;
    }
    if (text == "dxva2") {
        return AnimationAPP::MediaDecodeBackend::DXVA2;
    }
    if (text == "qsv") {
        return AnimationAPP::MediaDecodeBackend::QSV;
    }
    if (text == "cuda") {
        return AnimationAPP::MediaDecodeBackend::CUDA;
    }
    return std::nullopt;
}

std::optional<BenchmarkPipeline> parse_pipeline(std::string_view text) {
    if (text == "decode_upload_present" || text == "direct") {
        return BenchmarkPipeline::DecodeUploadPresent;
    }
    if (text == "engine_composite" || text == "engine") {
        return BenchmarkPipeline::EngineComposite;
    }
    if (text == "decode_only") {
        return BenchmarkPipeline::DecodeOnly;
    }
    return std::nullopt;
}

std::optional<BenchmarkAccessPattern> parse_access_pattern(
    std::string_view text) {
    if (text == "warm_sequential") {
        return BenchmarkAccessPattern::WarmSequential;
    }
    if (text == "cold_random") {
        return BenchmarkAccessPattern::ColdRandom;
    }
    return std::nullopt;
}

std::optional<AnimationAPP::ViewportSamplingMode> parse_viewport_sampling(
    std::string_view text) {
    if (text == "filtered") {
        return AnimationAPP::ViewportSamplingMode::Filtered;
    }
    if (text == "pixelated") {
        return AnimationAPP::ViewportSamplingMode::Pixelated;
    }
    return std::nullopt;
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

bool parse_int(const std::string& text, int* out_value) {
    if (!out_value) {
        return false;
    }
    try {
        *out_value = std::stoi(text);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_int64(const std::string& text, std::int64_t* out_value) {
    if (!out_value) {
        return false;
    }
    try {
        *out_value = std::stoll(text);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_double(const std::string& text, double* out_value) {
    if (!out_value) {
        return false;
    }
    try {
        *out_value = std::stod(text);
        return true;
    } catch (...) {
        return false;
    }
}

void print_help() {
    std::cout
        << "animation_app_test_bench\n"
        << "  --input <path> | --sample <bundled-name>\n"
        << "  --pipeline decode_upload_present|engine_composite|decode_only\n"
        << "  --backend auto|software|d3d11va|d3d12va|dxva2|qsv|cuda\n"
        << "  --access warm_sequential|cold_random\n"
        << "  --sampling index|seconds\n"
        << "  --start <frame-index-or-seconds>\n"
        << "  --count <n>\n"
        << "  --warmup <passes>\n"
        << "  --iterations <passes>\n"
        << "  --output-width <px> --output-height <px>\n"
        << "  --viewport-sampling filtered|pixelated\n"
        << "  --csv <path>\n";
}

bool parse_args(
    int argc,
    char** argv,
    BenchmarkConfig* out_config,
    std::string* out_error) {
    if (!out_config || !out_error) {
        return false;
    }
    BenchmarkConfig config;
    std::optional<std::string> sample_name;
    for (int index = 1; index < argc; ++index) {
        const std::string arg = argv[index];
        const auto require_value = [&](const char* flag) -> std::optional<std::string> {
            if (index + 1 >= argc) {
                *out_error = std::string(flag) + " requires a value";
                return std::nullopt;
            }
            return std::string(argv[++index]);
        };

        if (arg == "--help" || arg == "-h") {
            print_help();
            std::exit(0);
        }
        if (arg == "--input") {
            const auto value = require_value("--input");
            if (!value) {
                return false;
            }
            config.input_path = fs::path(*value);
            continue;
        }
        if (arg == "--sample") {
            const auto value = require_value("--sample");
            if (!value) {
                return false;
            }
            sample_name = *value;
            continue;
        }
        if (arg == "--backend") {
            const auto value = require_value("--backend");
            if (!value) {
                return false;
            }
            const auto backend = parse_backend(*value);
            if (!backend) {
                *out_error = "unsupported backend: " + *value;
                return false;
            }
            config.backend = *backend;
            continue;
        }
        if (arg == "--pipeline") {
            const auto value = require_value("--pipeline");
            if (!value) {
                return false;
            }
            const auto pipeline = parse_pipeline(*value);
            if (!pipeline) {
                *out_error = "unsupported pipeline: " + *value;
                return false;
            }
            config.pipeline = *pipeline;
            continue;
        }
        if (arg == "--sampling") {
            const auto value = require_value("--sampling");
            if (!value) {
                return false;
            }
            if (*value == "index") {
                config.sample_by_seconds = false;
            } else if (*value == "seconds") {
                config.sample_by_seconds = true;
            } else {
                *out_error = "unsupported sampling mode: " + *value;
                return false;
            }
            continue;
        }
        if (arg == "--access") {
            const auto value = require_value("--access");
            if (!value) {
                return false;
            }
            const auto access_pattern = parse_access_pattern(*value);
            if (!access_pattern) {
                *out_error = "unsupported access pattern: " + *value;
                return false;
            }
            config.access_pattern = *access_pattern;
            continue;
        }
        if (arg == "--start") {
            const auto value = require_value("--start");
            if (!value) {
                return false;
            }
            config.start_text = *value;
            continue;
        }
        if (arg == "--count") {
            const auto value = require_value("--count");
            if (!value || !parse_uint32(*value, &config.count) ||
                config.count == 0u) {
                *out_error = "invalid --count";
                return false;
            }
            continue;
        }
        if (arg == "--warmup") {
            const auto value = require_value("--warmup");
            if (!value || !parse_uint32(*value, &config.warmup)) {
                *out_error = "invalid --warmup";
                return false;
            }
            continue;
        }
        if (arg == "--iterations") {
            const auto value = require_value("--iterations");
            if (!value || !parse_uint32(*value, &config.iterations) ||
                config.iterations == 0u) {
                *out_error = "invalid --iterations";
                return false;
            }
            continue;
        }
        if (arg == "--output-width") {
            const auto value = require_value("--output-width");
            if (!value || !parse_int(*value, &config.output_width) ||
                config.output_width <= 0) {
                *out_error = "invalid --output-width";
                return false;
            }
            continue;
        }
        if (arg == "--output-height") {
            const auto value = require_value("--output-height");
            if (!value || !parse_int(*value, &config.output_height) ||
                config.output_height <= 0) {
                *out_error = "invalid --output-height";
                return false;
            }
            continue;
        }
        if (arg == "--viewport-sampling") {
            const auto value = require_value("--viewport-sampling");
            if (!value) {
                return false;
            }
            const auto parsed = parse_viewport_sampling(*value);
            if (!parsed) {
                *out_error = "invalid --viewport-sampling: " + *value;
                return false;
            }
            config.viewport_sampling = *parsed;
            continue;
        }
        if (arg == "--csv") {
            const auto value = require_value("--csv");
            if (!value) {
                return false;
            }
            config.csv_path = fs::path(*value);
            continue;
        }

        *out_error = "unknown argument: " + arg;
        return false;
    }

    if (!config.input_path.empty() && sample_name.has_value()) {
        *out_error = "use either --input or --sample, not both";
        return false;
    }
    if (config.output_width > 0 || config.output_height > 0) {
        if (config.output_width <= 0 || config.output_height <= 0) {
            *out_error =
                "--output-width and --output-height must be provided together";
            return false;
        }
    }

    if (config.input_path.empty()) {
        const std::string resolved_sample =
            sample_name.value_or("probe_h264_8bit_420.mp4");
        config.input_path =
            engine_core_root() / "assets" / "test_media" / resolved_sample;
    }
    if (config.start_text.has_value()) {
        if (config.sample_by_seconds) {
            if (!parse_double(*config.start_text, &config.start_seconds)) {
                *out_error = "invalid --start seconds value: " +
                             *config.start_text;
                return false;
            }
        } else if (!parse_int64(*config.start_text, &config.start_frame_index)) {
            *out_error = "invalid --start frame index: " +
                         *config.start_text;
            return false;
        }
    }
    config.input_path = fs::absolute(config.input_path);
    *out_config = config;
    return true;
}

std::vector<std::uint32_t> build_sample_sequence(const BenchmarkConfig& config) {
    std::vector<std::uint32_t> sequence(config.count);
    for (std::uint32_t index = 0; index < config.count; ++index) {
        sequence[index] = index;
    }
    if (config.access_pattern == BenchmarkAccessPattern::ColdRandom) {
        std::mt19937 rng(0xA341316Cu);
        std::shuffle(sequence.begin(), sequence.end(), rng);
    }
    return sequence;
}

bool write_csv(
    const fs::path& path,
    const std::vector<MeasurementRow>& rows,
    std::string* out_error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        if (out_error) {
            *out_error = "failed to open csv path: " + path.string();
        }
        return false;
    }
    out << "pass_index,sample_offset,requested_seconds,requested_frame_index,"
           "resolved_seconds,resolved_frame_index,end_to_end_ms,decode_ms,"
           "decode_raw_ms,decode_hw_transfer_ms,decode_materialize_ms,"
           "decode_wall_ms,upload_cpu_ms,present_cpu_ms,readback_cpu_ms,"
           "upload_gpu_ns,present_gpu_ns,checksum\n";
    out << std::fixed << std::setprecision(6);
    for (const MeasurementRow& row : rows) {
        out << row.pass_index << ','
            << row.sample_offset << ','
            << row.requested_seconds << ','
            << row.requested_frame_index << ','
            << row.resolved_seconds << ','
            << row.resolved_frame_index << ','
            << row.end_to_end_ms << ','
            << row.decode_ms << ','
            << row.decode_raw_ms << ','
            << row.decode_hw_transfer_ms << ','
            << row.decode_materialize_ms << ','
            << row.decode_wall_ms << ','
            << row.upload_cpu_ms << ','
            << row.present_cpu_ms << ','
            << row.readback_cpu_ms << ','
            << row.upload_gpu_ns << ','
            << row.present_gpu_ns << ','
            << row.checksum << '\n';
    }
    return true;
}

double resolved_source_fps(const AnimationAPP::MediaDecodeSessionInfo& info) {
    if (info.source_fps_num == 0u || info.source_fps_den == 0u) {
        return 1.0;
    }
    return static_cast<double>(info.source_fps_num) /
           static_cast<double>(info.source_fps_den);
}

double requested_seconds_for_offset(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    std::uint32_t sample_offset) {
    return config.start_seconds +
           static_cast<double>(sample_offset) /
               resolved_source_fps(session_info);
}

std::int64_t requested_frame_for_offset(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    std::uint32_t sample_offset) {
    if (!config.sample_by_seconds) {
        return config.start_frame_index +
               static_cast<std::int64_t>(sample_offset);
    }
    const double requested_seconds =
        requested_seconds_for_offset(config, session_info, sample_offset);
    return static_cast<std::int64_t>(
        std::llround(requested_seconds * resolved_source_fps(session_info)));
}

std::uint32_t benchmark_duration_frames(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info) {
    const std::int64_t last_frame =
        requested_frame_for_offset(config, session_info, config.count - 1u);
    const std::int64_t bounded_last_frame = (std::max)(last_frame, 0ll);
    const std::uint64_t duration =
        static_cast<std::uint64_t>(bounded_last_frame) +
        static_cast<std::uint64_t>(8u);
    return static_cast<std::uint32_t>(
        (std::min)(duration,
                   static_cast<std::uint64_t>(
                       std::numeric_limits<std::uint32_t>::max())));
}

std::string benchmark_docs_path() {
    const fs::path path = engine_core_root() / "out" / "benchmark_docs";
    std::error_code ec;
    fs::create_directories(path, ec);
    return path.string();
}

bool open_benchmark_session(
    const BenchmarkConfig& config,
    AnimationAPP::MediaDecodeSession* session,
    std::string* out_error) {
    if (!session) {
        if (out_error) {
            *out_error = "missing decode session";
        }
        return false;
    }
    AnimationAPP::MediaDecodeOpenOptions open_options;
    open_options.preferred_backend = config.backend;
    if (!session->openVideoFile(config.input_path.string(), open_options)) {
        if (out_error) {
            *out_error = std::string("failed to open media file with backend ") +
                         std::string(backend_name(config.backend));
        }
        return false;
    }
    return true;
}

BenchmarkContextInfo benchmark_context_info(const BenchmarkConfig& config) {
    BenchmarkContextInfo info;
    info.sample_order = std::string(access_pattern_name(config.access_pattern));
    info.cache_temperature =
        config.access_pattern == BenchmarkAccessPattern::ColdRandom
            ? "cold_per_sample"
            : "warm_reused";
    switch (config.pipeline) {
        case BenchmarkPipeline::DecodeOnly:
            info.decode_session_scope =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "per_sample_reopen"
                    : "reused";
            info.decode_worker = "disabled";
            info.decoded_frame_cache =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "disabled_by_reopen"
                    : "session_local";
            info.upload_cache = "disabled";
            info.engine_composite = "disabled";
            break;
        case BenchmarkPipeline::DecodeUploadPresent:
            info.decode_session_scope =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "per_sample_reopen"
                    : "reused";
            info.decode_worker = "disabled";
            info.decoded_frame_cache =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "disabled_by_reopen"
                    : "session_local";
            info.upload_cache =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "per_sample_reset"
                    : "shared_lru";
            info.engine_composite = "disabled";
            break;
        case BenchmarkPipeline::EngineComposite:
            info.decode_session_scope =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "per_sample_engine"
                    : "worker_session_pool";
            info.decode_worker = "enabled";
            info.decoded_frame_cache =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "disabled_by_engine_recreate"
                    : "worker_lru";
            info.upload_cache =
                config.access_pattern == BenchmarkAccessPattern::ColdRandom
                    ? "disabled_by_engine_recreate"
                    : "resolver_lru";
            info.engine_composite = "enabled";
            break;
    }
    return info;
}

bool warmup_direct_path(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    AnimationAPP::MediaDecodeSession* session,
    AnimationAPP::MediaFrameUploadCache* upload_cache,
    AnimationAPP::RendererPresentation* presentation,
    std::uint64_t source_revision,
    std::vector<std::uint8_t>* readback_bytes,
    int readback_stride,
    std::string* out_error) {
    if (!session || !upload_cache || !presentation || !readback_bytes) {
        if (out_error) {
            *out_error = "warmup_direct_path received null dependency";
        }
        return false;
    }

    for (std::uint32_t warmup_pass = 0; warmup_pass < config.warmup;
         ++warmup_pass) {
        for (std::uint32_t sample_offset = 0; sample_offset < config.count;
             ++sample_offset) {
            std::shared_ptr<const AnimationAPP::DecodedVideoFrame> decoded_frame;
            if (config.sample_by_seconds) {
                const double seconds = requested_seconds_for_offset(
                    config, session_info, sample_offset);
                if (!session->decodeFrameAtSecondsShared(seconds, &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "warmup decode failed at seconds=" +
                            std::to_string(seconds);
                    }
                    return false;
                }
            } else {
                const std::int64_t frame_index = requested_frame_for_offset(
                    config, session_info, sample_offset);
                if (!session->decodeFrameAtIndexShared(frame_index, &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "warmup decode failed at frame=" +
                            std::to_string(frame_index);
                    }
                    return false;
                }
            }
            if (!decoded_frame) {
                if (out_error) {
                    *out_error = "warmup decode produced null frame";
                }
                return false;
            }

            AnimationAPP::MediaFrameUploadKey upload_key;
            upload_key.source_id = config.input_path.string();
            upload_key.source_revision = source_revision;
            upload_key.stream_index =
                static_cast<std::uint32_t>(session->info().stream_index);
            upload_key.width = static_cast<std::uint32_t>(decoded_frame->width);
            upload_key.height = static_cast<std::uint32_t>(decoded_frame->height);
            upload_key.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
            upload_key.sampling_mode = config.sample_by_seconds
                ? AnimationAPP::MediaFrameSamplingMode::SourceSeconds
                : AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex;
            upload_key.source_frame_index =
                session->info().last_resolved_frame_index;
            upload_key.cache_time_units =
                session->info().last_resolved_frame_index;
            upload_key.color_transfer =
                static_cast<AnimationAPP::Nv12ColorTransfer>(
                    static_cast<std::uint8_t>(decoded_frame->color_transfer));

            const AnimationAPP::Framebuffer* uploaded = nullptr;
            if (!upload_cache->upload(upload_key, *decoded_frame, &uploaded) ||
                !uploaded ||
                !presentation->presentComposition(*uploaded, nullptr) ||
                !presentation->readPixelsSync(
                    readback_bytes->data(), readback_stride)) {
                if (out_error) {
                    *out_error = "warmup media path failed";
                }
                return false;
            }
        }
    }

    return true;
}

bool run_direct_benchmark(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    AnimationAPP::MediaDecodeSession* session,
    int output_width,
    int output_height,
    std::uint64_t source_revision,
    std::vector<MeasurementRow>* out_rows,
    bool upload_gpu_available,
    bool present_gpu_available,
    const GpuTimerQuery* upload_gpu_timer,
    const GpuTimerQuery* present_gpu_timer,
    std::string* out_error) {
    if (!session || !out_rows) {
        if (out_error) {
            *out_error = "run_direct_benchmark received null dependency";
        }
        return false;
    }

    const std::vector<std::uint32_t> sample_sequence =
        build_sample_sequence(config);
    AnimationAPP::RendererPresentation presentation;
    if (!presentation.initialize() ||
        !presentation.setViewport(0, 0, output_width, output_height) ||
        !presentation.setSamplingMode(config.viewport_sampling)) {
        if (out_error) {
            *out_error = "failed to initialize presentation path";
        }
        return false;
    }

    AnimationAPP::MediaFrameUploadCache upload_cache;
    std::vector<std::uint8_t> readback_bytes(
        static_cast<std::size_t>(output_width) *
            static_cast<std::size_t>(output_height) * 4u,
        0u);
    const int readback_stride = output_width * 4;
    if (config.access_pattern == BenchmarkAccessPattern::WarmSequential) {
        if (!warmup_direct_path(
                config,
                session_info,
                session,
                &upload_cache,
                &presentation,
                source_revision,
                &readback_bytes,
                readback_stride,
                out_error)) {
            presentation.shutdown();
            upload_cache.shutdown();
            return false;
        }
    }

    out_rows->reserve(static_cast<std::size_t>(config.count) *
                      static_cast<std::size_t>(config.iterations));

    for (std::uint32_t pass_index = 0; pass_index < config.iterations;
         ++pass_index) {
        for (std::uint32_t sequence_index = 0;
             sequence_index < sample_sequence.size();
             ++sequence_index) {
            const std::uint32_t sample_offset = sample_sequence[sequence_index];
            MeasurementRow row;
            row.pass_index = pass_index;
            row.sample_offset = sample_offset;
            const Clock::time_point iteration_start = Clock::now();

            AnimationAPP::MediaDecodeSession per_sample_session;
            AnimationAPP::MediaDecodeSession* active_session = session;
            AnimationAPP::MediaFrameUploadCache per_sample_upload_cache;
            AnimationAPP::MediaFrameUploadCache* active_upload_cache =
                &upload_cache;
            if (config.access_pattern == BenchmarkAccessPattern::ColdRandom) {
                if (!open_benchmark_session(
                        config, &per_sample_session, out_error)) {
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
                active_session = &per_sample_session;
                active_upload_cache = &per_sample_upload_cache;
            }

            std::shared_ptr<const AnimationAPP::DecodedVideoFrame> decoded_frame;
            if (config.sample_by_seconds) {
                row.requested_seconds = requested_seconds_for_offset(
                    config, session_info, sample_offset);
                if (!active_session->decodeFrameAtSecondsShared(
                        row.requested_seconds,
                        &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "decode failed at seconds=" +
                            std::to_string(row.requested_seconds);
                    }
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
                row.requested_frame_index = -1;
            } else {
                row.requested_frame_index = requested_frame_for_offset(
                    config, session_info, sample_offset);
                if (!active_session->decodeFrameAtIndexShared(
                        row.requested_frame_index,
                        &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "decode failed at frame=" +
                            std::to_string(row.requested_frame_index);
                    }
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
            }
            if (!decoded_frame) {
                if (out_error) {
                    *out_error = "decode returned null frame";
                }
                presentation.shutdown();
                upload_cache.shutdown();
                return false;
            }

            row.decode_ms = active_session->info().last_decode_millis;
            row.decode_raw_ms = active_session->info().last_raw_decode_millis;
            row.decode_hw_transfer_ms =
                active_session->info().last_hw_transfer_millis;
            row.decode_materialize_ms =
                active_session->info().last_materialize_millis;
            row.decode_wall_ms = active_session->info().last_wall_millis;
            row.resolved_seconds = active_session->info().last_resolved_seconds;
            row.resolved_frame_index =
                active_session->info().last_resolved_frame_index;

            AnimationAPP::MediaFrameUploadKey upload_key;
            upload_key.source_id = config.input_path.string();
            upload_key.source_revision = source_revision;
            upload_key.stream_index =
                static_cast<std::uint32_t>(active_session->info().stream_index);
            upload_key.width = static_cast<std::uint32_t>(decoded_frame->width);
            upload_key.height = static_cast<std::uint32_t>(decoded_frame->height);
            upload_key.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
            upload_key.sampling_mode = config.sample_by_seconds
                ? AnimationAPP::MediaFrameSamplingMode::SourceSeconds
                : AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex;
            upload_key.source_frame_index = row.resolved_frame_index;
            upload_key.cache_time_units = row.resolved_frame_index;
            upload_key.color_transfer =
                static_cast<AnimationAPP::Nv12ColorTransfer>(
                    static_cast<std::uint8_t>(decoded_frame->color_transfer));

            const AnimationAPP::Framebuffer* uploaded = nullptr;
            {
                ScopeCpuTimer upload_timer(&row.upload_cpu_ms);
                ScopeGpuTimer upload_gpu_scope(
                    upload_gpu_available ? upload_gpu_timer : nullptr,
                    &row.upload_gpu_ns);
                if (!active_upload_cache->upload(
                        upload_key, *decoded_frame, &uploaded) ||
                    !uploaded) {
                    if (out_error) {
                        *out_error =
                            "upload failed for frame=" +
                            std::to_string(row.resolved_frame_index);
                    }
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
            }

            {
                ScopeCpuTimer present_timer(&row.present_cpu_ms);
                ScopeGpuTimer present_gpu_scope(
                    present_gpu_available ? present_gpu_timer : nullptr,
                    &row.present_gpu_ns);
                if (!presentation.presentComposition(*uploaded, nullptr)) {
                    if (out_error) {
                        *out_error =
                            "present failed for frame=" +
                            std::to_string(row.resolved_frame_index);
                    }
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
            }

            {
                ScopeCpuTimer readback_timer(&row.readback_cpu_ms);
                if (!presentation.readPixelsSync(
                        readback_bytes.data(),
                        readback_stride)) {
                    if (out_error) {
                        *out_error =
                            "sync readback failed for frame=" +
                            std::to_string(row.resolved_frame_index);
                    }
                    presentation.shutdown();
                    upload_cache.shutdown();
                    return false;
                }
            }

            row.render_cpu_ms = row.upload_cpu_ms + row.present_cpu_ms;
            row.checksum =
                fnv1a64(readback_bytes.data(), readback_bytes.size());
            row.end_to_end_ms =
                std::chrono::duration<double, std::milli>(
                    Clock::now() - iteration_start)
                    .count();
            out_rows->push_back(row);
        }
    }

    presentation.shutdown();
    upload_cache.shutdown();
    return true;
}

bool run_decode_only_benchmark(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    AnimationAPP::MediaDecodeSession* session,
    std::vector<MeasurementRow>* out_rows,
    std::string* out_error) {
    if (!session || !out_rows) {
        if (out_error) {
            *out_error = "run_decode_only_benchmark received null dependency";
        }
        return false;
    }

    const std::vector<std::uint32_t> sample_sequence =
        build_sample_sequence(config);
    out_rows->reserve(static_cast<std::size_t>(config.count) *
                      static_cast<std::size_t>(config.iterations));

    for (std::uint32_t pass_index = 0; pass_index < config.iterations;
         ++pass_index) {
        for (std::uint32_t sequence_index = 0;
             sequence_index < sample_sequence.size();
             ++sequence_index) {
            const std::uint32_t sample_offset = sample_sequence[sequence_index];
            MeasurementRow row;
            row.pass_index = pass_index;
            row.sample_offset = sample_offset;
            const Clock::time_point iteration_start = Clock::now();

            AnimationAPP::MediaDecodeSession per_sample_session;
            AnimationAPP::MediaDecodeSession* active_session = session;
            if (config.access_pattern == BenchmarkAccessPattern::ColdRandom) {
                if (!open_benchmark_session(
                        config, &per_sample_session, out_error)) {
                    return false;
                }
                active_session = &per_sample_session;
            }

            std::shared_ptr<const AnimationAPP::DecodedVideoFrame> decoded_frame;
            if (config.sample_by_seconds) {
                row.requested_seconds = requested_seconds_for_offset(
                    config, session_info, sample_offset);
                row.requested_frame_index = -1;
                if (!active_session->decodeFrameAtSecondsShared(
                        row.requested_seconds, &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "decode failed at seconds=" +
                            std::to_string(row.requested_seconds);
                    }
                    return false;
                }
            } else {
                row.requested_frame_index = requested_frame_for_offset(
                    config, session_info, sample_offset);
                if (!active_session->decodeFrameAtIndexShared(
                        row.requested_frame_index, &decoded_frame)) {
                    if (out_error) {
                        *out_error =
                            "decode failed at frame=" +
                            std::to_string(row.requested_frame_index);
                    }
                    return false;
                }
            }
            if (!decoded_frame) {
                if (out_error) {
                    *out_error = "decode returned null frame";
                }
                return false;
            }

            row.decode_ms = active_session->info().last_decode_millis;
            row.decode_raw_ms = active_session->info().last_raw_decode_millis;
            row.decode_hw_transfer_ms =
                active_session->info().last_hw_transfer_millis;
            row.decode_materialize_ms =
                active_session->info().last_materialize_millis;
            row.decode_wall_ms = active_session->info().last_wall_millis;
            row.resolved_seconds = active_session->info().last_resolved_seconds;
            row.resolved_frame_index =
                active_session->info().last_resolved_frame_index;
            row.end_to_end_ms =
                std::chrono::duration<double, std::milli>(
                    Clock::now() - iteration_start)
                    .count();
            out_rows->push_back(row);
        }
    }

    return true;
}

bool render_engine_frame_until_published(
    void* engine_handle,
    std::vector<std::uint8_t>* readback_bytes,
    int readback_stride,
    MeasurementRow* out_row,
    std::string* out_error) {
    if (!engine_handle || !readback_bytes || !out_row) {
        if (out_error) {
            *out_error =
                "render_engine_frame_until_published received null dependency";
        }
        return false;
    }

    constexpr std::uint32_t kMaxAttempts = 256u;
    for (std::uint32_t attempt = 0; attempt < kMaxAttempts; ++attempt) {
        EngineFrameInfo frame_info = engine_render_frame(
            engine_handle,
            0,
            readback_bytes->data(),
            readback_stride);
        out_row->render_cpu_ms +=
            static_cast<double>(frame_info.render_time_us) / 1000.0;
        out_row->readback_cpu_ms +=
            static_cast<double>(frame_info.readback_time_us) / 1000.0;
        out_row->resolved_frame_index = frame_info.frame_index;
        if (frame_info.presentation_published != 0 &&
            frame_info.content_rendered != 0) {
            out_row->checksum =
                fnv1a64(readback_bytes->data(), readback_bytes->size());
            return true;
        }
    }

    if (out_error) {
        *out_error = "engine path did not publish rendered content in time";
    }
    return false;
}

struct EngineBenchmarkRun {
    std::unique_ptr<AnimationAPP::EngineInstance> engine;
    std::uint32_t composition_id = 1u;
};

bool create_engine_benchmark_run(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    int output_width,
    int output_height,
    EngineBenchmarkRun* out_run,
    std::string* out_error) {
    if (!out_run) {
        if (out_error) {
            *out_error = "missing engine benchmark run output";
        }
        return false;
    }

    const std::string assets_path = shader_assets_base_path();
    const std::string docs_path = benchmark_docs_path();
    EngineInitParams init_params{};
    init_params.viewport_width = output_width;
    init_params.viewport_height = output_height;
    init_params.assets_path = assets_path.c_str();
    init_params.docs_path = docs_path.c_str();
    init_params.log_callback = nullptr;

    std::unique_ptr<AnimationAPP::EngineInstance> engine =
        AnimationAPP::EngineInstance::create(&init_params);
    if (!engine) {
        if (out_error) {
            *out_error = "failed to create engine instance";
        }
        return false;
    }
    engine->setPreviewFrameDropPolicy(false);
    engine->renderer().setPreferredDecodeBackend(config.backend);
    if (!engine->setViewportSamplingMode(config.viewport_sampling)) {
        if (out_error) {
            *out_error = "failed to set viewport sampling mode";
        }
        return false;
    }

    const std::uint32_t composition_id = 1u;
    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = session_info.width;
    create_params.height = session_info.height;
    create_params.fps_numerator =
        session_info.source_fps_num > 0u ? session_info.source_fps_num : 30u;
    create_params.fps_denominator =
        session_info.source_fps_den > 0u ? session_info.source_fps_den : 1u;
    create_params.duration_frames =
        benchmark_duration_frames(config, session_info);
    if (engine_create_project(engine.get(), &create_params) != ENGINE_STATUS_OK) {
        if (out_error) {
            *out_error = std::string("engine_create_project failed: ") +
                         (engine_last_error() ? engine_last_error() : "");
        }
        return false;
    }

    const std::string input_path = config.input_path.string();
    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    import_params.composition_id = composition_id;
    import_params.path = input_path.c_str();
    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    if (engine_import_media_file(engine.get(), &import_params, &batch) !=
        ENGINE_STATUS_OK) {
        if (out_error) {
            *out_error = std::string("engine_import_media_file failed: ") +
                         (engine_last_error() ? engine_last_error() : "");
        }
        return false;
    }
    if (batch.item_count == 0u || !batch.items) {
        engine_release_imported_media_batch(&batch);
        if (out_error) {
            *out_error = "engine_import_media_file returned no media items";
        }
        return false;
    }

    const EngineImportedMediaSummary imported = batch.items[0];
    EngineMediaLayerCreateParams layer_params =
        engine_media_layer_create_params_defaults_v1();
    layer_params.composition_id = composition_id;
    layer_params.label_slot = 0u;
    layer_params.start_frame = 0;
    layer_params.layer_duration_frames = (std::max)(
        imported.default_layer_duration_frames,
        create_params.duration_frames);
    layer_params.source_type = imported.source_type;
    layer_params.timing_mode = imported.timing_mode;
    layer_params.alpha_mode = imported.alpha_mode;
    layer_params.stream_index = imported.stream_index;
    layer_params.width = imported.width;
    layer_params.height = imported.height;
    layer_params.source_fps_numerator = imported.source_fps_numerator;
    layer_params.source_fps_denominator = imported.source_fps_denominator;
    layer_params.interpret_fps_numerator = imported.interpret_fps_numerator;
    layer_params.interpret_fps_denominator = imported.interpret_fps_denominator;
    layer_params.duration_frames = imported.duration_frames;
    layer_params.sequence_entry_count = imported.sequence_entry_count;
    layer_params.source_in_frame = imported.source_in_frame;
    layer_params.source_out_frame_exclusive =
        imported.source_out_frame_exclusive;
    layer_params.source_in_seconds = imported.source_in_seconds;
    layer_params.source_out_seconds = imported.source_out_seconds;
    layer_params.playback_rate = imported.playback_rate;
    layer_params.source_revision = imported.source_revision;
    layer_params.primary_uri = imported.primary_uri;
    layer_params.name = "Benchmark Media Layer";
    layer_params.sequence_pattern = imported.sequence_pattern;
    layer_params.sequence_entries = imported.sequence_entries;

    std::uint32_t layer_id = 0u;
    const EngineStatus create_layer_status =
        engine_create_media_layer(engine.get(), &layer_params, &layer_id);
    engine_release_imported_media_batch(&batch);
    if (create_layer_status != ENGINE_STATUS_OK || layer_id == 0u) {
        if (out_error) {
            *out_error = std::string("engine_create_media_layer failed: ") +
                         (engine_last_error() ? engine_last_error() : "");
        }
        return false;
    }

    out_run->engine = std::move(engine);
    out_run->composition_id = composition_id;
    return true;
}

bool run_engine_benchmark(
    const BenchmarkConfig& config,
    const AnimationAPP::MediaDecodeSessionInfo& session_info,
    int output_width,
    int output_height,
    std::vector<MeasurementRow>* out_rows,
    std::string* out_error) {
    if (!out_rows) {
        if (out_error) {
            *out_error = "run_engine_benchmark received null row output";
        }
        return false;
    }

    const std::vector<std::uint32_t> sample_sequence =
        build_sample_sequence(config);
    std::vector<std::uint8_t> readback_bytes(
        static_cast<std::size_t>(output_width) *
            static_cast<std::size_t>(output_height) * 4u,
        0u);
    const int readback_stride = output_width * 4;
    out_rows->reserve(static_cast<std::size_t>(config.count) *
                      static_cast<std::size_t>(config.iterations));

    EngineBenchmarkRun shared_run;
    if (config.access_pattern == BenchmarkAccessPattern::WarmSequential) {
        if (!create_engine_benchmark_run(
                config,
                session_info,
                output_width,
                output_height,
                &shared_run,
                out_error)) {
            return false;
        }
        for (std::uint32_t warmup_pass = 0; warmup_pass < config.warmup;
             ++warmup_pass) {
            for (std::uint32_t sample_offset : sample_sequence) {
                const std::int64_t frame_index = requested_frame_for_offset(
                    config, session_info, sample_offset);
                if (engine_set_active_frame(
                        shared_run.engine.get(),
                        shared_run.composition_id,
                        frame_index) != ENGINE_STATUS_OK) {
                    if (out_error) {
                        *out_error =
                            std::string("engine_set_active_frame failed: ") +
                            (engine_last_error() ? engine_last_error() : "");
                    }
                    return false;
                }
                MeasurementRow warmup_row;
                if (!render_engine_frame_until_published(
                        shared_run.engine.get(),
                        &readback_bytes,
                        readback_stride,
                        &warmup_row,
                        out_error)) {
                    return false;
                }
            }
        }
    }

    for (std::uint32_t pass_index = 0; pass_index < config.iterations;
         ++pass_index) {
        for (std::uint32_t sample_offset : sample_sequence) {
            MeasurementRow row;
            row.pass_index = pass_index;
            row.sample_offset = sample_offset;
            if (config.sample_by_seconds) {
                row.requested_seconds = requested_seconds_for_offset(
                    config, session_info, sample_offset);
                row.requested_frame_index = -1;
            } else {
                row.requested_frame_index = requested_frame_for_offset(
                    config, session_info, sample_offset);
            }

            const std::int64_t frame_index = requested_frame_for_offset(
                config, session_info, sample_offset);
            const Clock::time_point iteration_start = Clock::now();
            EngineBenchmarkRun per_sample_run;
            EngineBenchmarkRun* active_run = &shared_run;
            if (config.access_pattern == BenchmarkAccessPattern::ColdRandom) {
                if (!create_engine_benchmark_run(
                        config,
                        session_info,
                        output_width,
                        output_height,
                        &per_sample_run,
                        out_error)) {
                    return false;
                }
                active_run = &per_sample_run;
            }
            if (engine_set_active_frame(
                    active_run->engine.get(),
                    active_run->composition_id,
                    frame_index) !=
                ENGINE_STATUS_OK) {
                if (out_error) {
                    *out_error = std::string("engine_set_active_frame failed: ") +
                                 (engine_last_error() ? engine_last_error() : "");
                }
                return false;
            }
            if (!render_engine_frame_until_published(
                    active_run->engine.get(),
                    &readback_bytes,
                    readback_stride,
                    &row,
                    out_error)) {
                return false;
            }

            row.resolved_seconds = static_cast<double>(row.resolved_frame_index) /
                                   resolved_source_fps(session_info);
            row.end_to_end_ms =
                std::chrono::duration<double, std::milli>(
                    Clock::now() - iteration_start)
                    .count();
            out_rows->push_back(row);
        }
    }

    return true;
}

BenchmarkConfig validated_config_or_exit(int argc, char** argv) {
    BenchmarkConfig config;
    std::string error;
    if (!parse_args(argc, argv, &config, &error)) {
        std::cerr << "argument error: " << error << "\n\n";
        print_help();
        std::exit(1);
    }
    if (!fs::is_regular_file(config.input_path)) {
        std::cerr << "input does not exist: " << config.input_path.string()
                  << '\n';
        std::exit(1);
    }
    return config;
}

}  // namespace

int main(int argc, char** argv) {
    const BenchmarkConfig config = validated_config_or_exit(argc, argv);
    const BenchmarkContextInfo context_info = benchmark_context_info(config);

    AnimationAPP::Utilities::setBasePaths(shader_assets_base_path(), "");

    AnimationAPP::WglContext gl_context;
    if (!gl_context.initialize() || !gl_context.makeCurrent()) {
        std::cerr << "failed to initialize hidden WGL context\n";
        return 1;
    }

    AnimationAPP::MediaDecodeSession session;
    if (!open_benchmark_session(config, &session, nullptr)) {
        std::cerr << "failed to open media file with backend "
                  << backend_name(config.backend) << '\n';
        return 1;
    }

    const AnimationAPP::MediaDecodeSessionInfo& session_info = session.info();
    const int output_width =
        config.output_width > 0 ? config.output_width
                                : static_cast<int>(session_info.width);
    const int output_height =
        config.output_height > 0 ? config.output_height
                                 : static_cast<int>(session_info.height);
    if (output_width <= 0 || output_height <= 0) {
        std::cerr << "invalid output size resolved from source\n";
        return 1;
    }

    const std::uint64_t source_revision = hash_input_revision(config.input_path);

    GpuTimerQuery upload_gpu_timer;
    GpuTimerQuery present_gpu_timer;
    const bool uses_present_path =
        config.pipeline == BenchmarkPipeline::DecodeUploadPresent;
    const bool upload_gpu_available =
        uses_present_path && upload_gpu_timer.initialize();
    const bool present_gpu_available =
        uses_present_path && present_gpu_timer.initialize();

    std::vector<MeasurementRow> rows;
    std::string benchmark_error;
    bool benchmark_ok = false;
    if (config.pipeline == BenchmarkPipeline::DecodeUploadPresent) {
        benchmark_ok = run_direct_benchmark(
            config,
            session_info,
            &session,
            output_width,
            output_height,
            source_revision,
            &rows,
            upload_gpu_available,
            present_gpu_available,
            &upload_gpu_timer,
            &present_gpu_timer,
            &benchmark_error);
    } else if (config.pipeline == BenchmarkPipeline::EngineComposite) {
        benchmark_ok = run_engine_benchmark(
            config,
            session_info,
            output_width,
            output_height,
            &rows,
            &benchmark_error);
    } else {
        benchmark_ok = run_decode_only_benchmark(
            config, session_info, &session, &rows, &benchmark_error);
    }
    if (!benchmark_ok) {
        std::cerr << benchmark_error << '\n';
        upload_gpu_timer.shutdown();
        present_gpu_timer.shutdown();
        session.reset();
        gl_context.destroy();
        return 1;
    }

    StatsSummary end_to_end_stats;
    StatsSummary decode_stats;
    StatsSummary decode_raw_stats;
    StatsSummary decode_hw_transfer_stats;
    StatsSummary decode_materialize_stats;
    StatsSummary render_stats;
    StatsSummary upload_stats;
    StatsSummary present_stats;
    StatsSummary readback_stats;
    for (const MeasurementRow& row : rows) {
        end_to_end_stats.add(row.end_to_end_ms);
        decode_stats.add(row.decode_ms);
        decode_raw_stats.add(row.decode_raw_ms);
        decode_hw_transfer_stats.add(row.decode_hw_transfer_ms);
        decode_materialize_stats.add(row.decode_materialize_ms);
        render_stats.add(row.render_cpu_ms);
        upload_stats.add(row.upload_cpu_ms);
        present_stats.add(row.present_cpu_ms);
        readback_stats.add(row.readback_cpu_ms);
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "animation_app_test_bench\n";
    std::cout << "  input: " << config.input_path.string() << '\n';
    std::cout << "  pipeline: " << pipeline_name(config.pipeline) << '\n';
    std::cout << "  access: " << access_pattern_name(config.access_pattern) << '\n';
    std::cout << "  selected_backend: "
              << backend_name(session.info().selected_backend) << '\n';
    std::cout << "  requested_backend: " << backend_name(config.backend) << '\n';
    std::cout << "  source_size: " << session.info().width << 'x'
              << session.info().height << '\n';
    std::cout << "  output_size: " << output_width << 'x' << output_height
              << '\n';
    std::cout << "  count: " << config.count << '\n';
    std::cout << "  warmup_passes: " << config.warmup << '\n';
    std::cout << "  iterations: " << config.iterations << '\n';
    std::cout << "  measured_samples: " << rows.size() << '\n';
    std::cout << "  gpu_upload_timer: "
              << (upload_gpu_available ? "available" : "unavailable") << '\n';
    std::cout << "  gpu_present_timer: "
              << (present_gpu_available ? "available" : "unavailable") << '\n';
    std::cout << "  decode_session_scope: " << context_info.decode_session_scope
              << '\n';
    std::cout << "  decode_worker: " << context_info.decode_worker << '\n';
    std::cout << "  decoded_frame_cache: " << context_info.decoded_frame_cache
              << '\n';
    std::cout << "  upload_cache: " << context_info.upload_cache << '\n';
    std::cout << "  engine_composite: " << context_info.engine_composite
              << '\n';
    std::cout << "  sample_order: " << context_info.sample_order << '\n';
    std::cout << "  cache_temperature: " << context_info.cache_temperature
              << '\n';
    std::cout << "  last_checksum: "
              << (rows.empty() ? 0u : rows.back().checksum) << '\n';
    std::cout << "  end_to_end_ms avg/min/max: " << end_to_end_stats.average_ms()
              << " / " << end_to_end_stats.min_ms
              << " / " << end_to_end_stats.max_ms << '\n';
    std::cout << "  render_cpu_ms avg/min/max: " << render_stats.average_ms()
              << " / " << render_stats.min_ms
              << " / " << render_stats.max_ms << '\n';
    if (config.pipeline != BenchmarkPipeline::EngineComposite) {
        std::cout << "  decode_ms avg/min/max: " << decode_stats.average_ms()
                  << " / " << decode_stats.min_ms
                  << " / " << decode_stats.max_ms << '\n';
        std::cout << "  decode_raw_ms avg/min/max: "
                  << decode_raw_stats.average_ms()
                  << " / " << decode_raw_stats.min_ms
                  << " / " << decode_raw_stats.max_ms << '\n';
        std::cout << "  decode_hw_transfer_ms avg/min/max: "
                  << decode_hw_transfer_stats.average_ms()
                  << " / " << decode_hw_transfer_stats.min_ms
                  << " / " << decode_hw_transfer_stats.max_ms << '\n';
        std::cout << "  decode_materialize_ms avg/min/max: "
                  << decode_materialize_stats.average_ms()
                  << " / " << decode_materialize_stats.min_ms
                  << " / " << decode_materialize_stats.max_ms << '\n';
    }
    if (config.pipeline == BenchmarkPipeline::DecodeUploadPresent) {
        std::cout << "  upload_cpu_ms avg/min/max: " << upload_stats.average_ms()
                  << " / " << upload_stats.min_ms
                  << " / " << upload_stats.max_ms << '\n';
        std::cout << "  present_cpu_ms avg/min/max: " << present_stats.average_ms()
                  << " / " << present_stats.min_ms
                  << " / " << present_stats.max_ms << '\n';
    }
    if (config.pipeline != BenchmarkPipeline::DecodeOnly) {
        std::cout << "  readback_cpu_ms avg/min/max: "
                  << readback_stats.average_ms() << " / "
                  << readback_stats.min_ms << " / "
                  << readback_stats.max_ms << '\n';
    }

    if (config.csv_path.has_value()) {
        std::string csv_error;
        if (!write_csv(*config.csv_path, rows, &csv_error)) {
            std::cerr << csv_error << '\n';
            return 1;
        }
        std::cout << "  csv: " << config.csv_path->string() << '\n';
    }

    upload_gpu_timer.shutdown();
    present_gpu_timer.shutdown();
    session.reset();
    gl_context.destroy();
    return 0;
}

#else

int main() {
    return 1;
}

#endif
