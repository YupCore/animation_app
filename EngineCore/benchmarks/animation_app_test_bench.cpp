#ifdef _WIN32

#include "common/utilities.h"
#include "gpu/wgl_context.h"
#include "io/media/media_decode_session.h"
#include "rendering/media/media_frame_upload_cache.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/renderer_presentation.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

using Clock = std::chrono::steady_clock;

struct BenchmarkConfig {
    fs::path input_path;
    AnimationAPP::MediaDecodeBackend backend =
        AnimationAPP::MediaDecodeBackend::None;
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
    double decode_wall_ms = 0.0;
    double upload_cpu_ms = 0.0;
    double present_cpu_ms = 0.0;
    double readback_cpu_ms = 0.0;
    std::uint64_t upload_gpu_ns = 0u;
    std::uint64_t present_gpu_ns = 0u;
    std::uint64_t checksum = 0u;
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
        << "  --backend auto|software|d3d11va|d3d12va|dxva2|qsv|cuda\n"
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

    AnimationAPP::Utilities::setBasePaths(shader_assets_base_path(), "");

    AnimationAPP::WglContext gl_context;
    if (!gl_context.initialize() || !gl_context.makeCurrent()) {
        std::cerr << "failed to initialize hidden WGL context\n";
        return 1;
    }

    AnimationAPP::MediaDecodeSession session;
    AnimationAPP::MediaDecodeOpenOptions open_options;
    open_options.preferred_backend = config.backend;
    if (!session.openVideoFile(config.input_path.string(), open_options)) {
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

    AnimationAPP::RendererPresentation presentation;
    if (!presentation.initialize() ||
        !presentation.setViewport(0, 0, output_width, output_height) ||
        !presentation.setSamplingMode(config.viewport_sampling)) {
        std::cerr << "failed to initialize presentation path\n";
        return 1;
    }

    AnimationAPP::MediaFrameUploadCache upload_cache;
    std::vector<std::uint8_t> readback_bytes(
        static_cast<std::size_t>(output_width) *
            static_cast<std::size_t>(output_height) * 4u,
        0u);
    const int readback_stride = output_width * 4;
    const std::uint64_t source_revision = hash_input_revision(config.input_path);

    GpuTimerQuery upload_gpu_timer;
    GpuTimerQuery present_gpu_timer;
    const bool upload_gpu_available = upload_gpu_timer.initialize();
    const bool present_gpu_available = present_gpu_timer.initialize();

    std::vector<MeasurementRow> rows;
    rows.reserve(static_cast<std::size_t>(config.count) *
                 static_cast<std::size_t>(config.iterations));

    for (std::uint32_t warmup_pass = 0; warmup_pass < config.warmup;
         ++warmup_pass) {
        for (std::uint32_t sample_offset = 0; sample_offset < config.count;
             ++sample_offset) {
            std::shared_ptr<const AnimationAPP::DecodedVideoFrame> decoded_frame;
            if (config.sample_by_seconds) {
                const double seconds =
                    config.start_seconds +
                    static_cast<double>(sample_offset) /
                        (session_info.source_fps_num > 0u
                             ? static_cast<double>(session_info.source_fps_num) /
                                   static_cast<double>(session_info.source_fps_den)
                             : 1.0);
                if (!session.decodeFrameAtSecondsShared(seconds, &decoded_frame)) {
                    std::cerr << "warmup decode failed at seconds=" << seconds
                              << '\n';
                    return 1;
                }
            } else {
                const std::int64_t frame_index =
                    config.start_frame_index +
                    static_cast<std::int64_t>(sample_offset);
                if (!session.decodeFrameAtIndexShared(frame_index, &decoded_frame)) {
                    std::cerr << "warmup decode failed at frame=" << frame_index
                              << '\n';
                    return 1;
                }
            }
            if (!decoded_frame) {
                std::cerr << "warmup decode produced null frame\n";
                return 1;
            }

            AnimationAPP::MediaFrameUploadKey upload_key;
            upload_key.source_id = config.input_path.string();
            upload_key.source_revision = source_revision;
            upload_key.stream_index =
                static_cast<std::uint32_t>(session.info().stream_index);
            upload_key.width = static_cast<std::uint32_t>(decoded_frame->width);
            upload_key.height = static_cast<std::uint32_t>(decoded_frame->height);
            upload_key.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
            upload_key.sampling_mode = config.sample_by_seconds
                ? AnimationAPP::MediaFrameSamplingMode::SourceSeconds
                : AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex;
            upload_key.source_frame_index = session.info().last_resolved_frame_index;
            upload_key.cache_time_units = session.info().last_resolved_frame_index;
            upload_key.color_transfer = static_cast<AnimationAPP::Nv12ColorTransfer>(
                static_cast<std::uint8_t>(decoded_frame->color_transfer));

            const AnimationAPP::Framebuffer* uploaded = nullptr;
            if (!upload_cache.upload(upload_key, *decoded_frame, &uploaded) ||
                !uploaded || !presentation.presentComposition(*uploaded, nullptr) ||
                !presentation.readPixelsSync(readback_bytes.data(), readback_stride)) {
                std::cerr << "warmup media path failed\n";
                return 1;
            }
        }
    }

    for (std::uint32_t pass_index = 0; pass_index < config.iterations;
         ++pass_index) {
        for (std::uint32_t sample_offset = 0; sample_offset < config.count;
             ++sample_offset) {
            MeasurementRow row;
            row.pass_index = pass_index;
            row.sample_offset = sample_offset;
            const Clock::time_point iteration_start = Clock::now();

            std::shared_ptr<const AnimationAPP::DecodedVideoFrame> decoded_frame;
            if (config.sample_by_seconds) {
                const double fps =
                    session_info.source_fps_num > 0u
                        ? static_cast<double>(session_info.source_fps_num) /
                              static_cast<double>(session_info.source_fps_den)
                        : 1.0;
                row.requested_seconds =
                    config.start_seconds +
                    static_cast<double>(sample_offset) / fps;
                if (!session.decodeFrameAtSecondsShared(
                        row.requested_seconds,
                        &decoded_frame)) {
                    std::cerr << "decode failed at seconds="
                              << row.requested_seconds << '\n';
                    return 1;
                }
                row.requested_frame_index = -1;
            } else {
                row.requested_frame_index =
                    config.start_frame_index +
                    static_cast<std::int64_t>(sample_offset);
                if (!session.decodeFrameAtIndexShared(
                        row.requested_frame_index,
                        &decoded_frame)) {
                    std::cerr << "decode failed at frame="
                              << row.requested_frame_index << '\n';
                    return 1;
                }
            }
            if (!decoded_frame) {
                std::cerr << "decode returned null frame\n";
                return 1;
            }

            row.decode_ms = session.info().last_decode_millis;
            row.decode_wall_ms = session.info().last_wall_millis;
            row.resolved_seconds = session.info().last_resolved_seconds;
            row.resolved_frame_index = session.info().last_resolved_frame_index;

            AnimationAPP::MediaFrameUploadKey upload_key;
            upload_key.source_id = config.input_path.string();
            upload_key.source_revision = source_revision;
            upload_key.stream_index =
                static_cast<std::uint32_t>(session.info().stream_index);
            upload_key.width = static_cast<std::uint32_t>(decoded_frame->width);
            upload_key.height = static_cast<std::uint32_t>(decoded_frame->height);
            upload_key.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
            upload_key.sampling_mode = config.sample_by_seconds
                ? AnimationAPP::MediaFrameSamplingMode::SourceSeconds
                : AnimationAPP::MediaFrameSamplingMode::SourceFrameIndex;
            upload_key.source_frame_index = row.resolved_frame_index;
            upload_key.cache_time_units = row.resolved_frame_index;
            upload_key.color_transfer = static_cast<AnimationAPP::Nv12ColorTransfer>(
                static_cast<std::uint8_t>(decoded_frame->color_transfer));

            const AnimationAPP::Framebuffer* uploaded = nullptr;
            {
                ScopeCpuTimer upload_timer(&row.upload_cpu_ms);
                ScopeGpuTimer upload_gpu_scope(
                    upload_gpu_available ? &upload_gpu_timer : nullptr,
                    &row.upload_gpu_ns);
                if (!upload_cache.upload(upload_key, *decoded_frame, &uploaded) ||
                    !uploaded) {
                    std::cerr << "upload failed for frame="
                              << row.resolved_frame_index << '\n';
                    return 1;
                }
            }

            {
                ScopeCpuTimer present_timer(&row.present_cpu_ms);
                ScopeGpuTimer present_gpu_scope(
                    present_gpu_available ? &present_gpu_timer : nullptr,
                    &row.present_gpu_ns);
                if (!presentation.presentComposition(*uploaded, nullptr)) {
                    std::cerr << "present failed for frame="
                              << row.resolved_frame_index << '\n';
                    return 1;
                }
            }

            {
                ScopeCpuTimer readback_timer(&row.readback_cpu_ms);
                if (!presentation.readPixelsSync(
                        readback_bytes.data(),
                        readback_stride)) {
                    std::cerr << "sync readback failed for frame="
                              << row.resolved_frame_index << '\n';
                    return 1;
                }
            }

            row.checksum =
                fnv1a64(readback_bytes.data(), readback_bytes.size());
            row.end_to_end_ms =
                std::chrono::duration<double, std::milli>(
                    Clock::now() - iteration_start)
                    .count();
            rows.push_back(row);
        }
    }

    StatsSummary end_to_end_stats;
    StatsSummary decode_stats;
    StatsSummary upload_stats;
    StatsSummary present_stats;
    StatsSummary readback_stats;
    for (const MeasurementRow& row : rows) {
        end_to_end_stats.add(row.end_to_end_ms);
        decode_stats.add(row.decode_ms);
        upload_stats.add(row.upload_cpu_ms);
        present_stats.add(row.present_cpu_ms);
        readback_stats.add(row.readback_cpu_ms);
    }

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "animation_app_test_bench\n";
    std::cout << "  input: " << config.input_path.string() << '\n';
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
    std::cout << "  last_checksum: "
              << (rows.empty() ? 0u : rows.back().checksum) << '\n';
    std::cout << "  end_to_end_ms avg/min/max: " << end_to_end_stats.average_ms()
              << " / " << end_to_end_stats.min_ms
              << " / " << end_to_end_stats.max_ms << '\n';
    std::cout << "  decode_ms avg/min/max: " << decode_stats.average_ms()
              << " / " << decode_stats.min_ms
              << " / " << decode_stats.max_ms << '\n';
    std::cout << "  upload_cpu_ms avg/min/max: " << upload_stats.average_ms()
              << " / " << upload_stats.min_ms
              << " / " << upload_stats.max_ms << '\n';
    std::cout << "  present_cpu_ms avg/min/max: " << present_stats.average_ms()
              << " / " << present_stats.min_ms
              << " / " << present_stats.max_ms << '\n';
    std::cout << "  readback_cpu_ms avg/min/max: "
              << readback_stats.average_ms() << " / "
              << readback_stats.min_ms << " / "
              << readback_stats.max_ms << '\n';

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
    presentation.shutdown();
    upload_cache.shutdown();
    session.reset();
    gl_context.destroy();
    return 0;
}

#else

int main() {
    return 1;
}

#endif
