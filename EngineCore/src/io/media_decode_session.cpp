#include "io/media_decode_session.h"

#include "ffmpeg_utils.h"
#include "platform/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libavutil/rational.h>
#include <libswscale/swscale.h>
}

namespace AnimationAPP {

namespace {

constexpr double kTimeEpsilon = 1e-6;
constexpr std::int64_t kMaxSequentialFrameAdvance = 120;

bool rational_to_uint32(
    const AVRational& rational,
    std::uint32_t* out_num,
    std::uint32_t* out_den) {
  if (!out_num || !out_den || rational.num <= 0 || rational.den <= 0) {
    return false;
  }
  if (static_cast<std::uint64_t>(rational.num) >
          (std::numeric_limits<std::uint32_t>::max)() ||
      static_cast<std::uint64_t>(rational.den) >
          (std::numeric_limits<std::uint32_t>::max)()) {
    return false;
  }
  *out_num = static_cast<std::uint32_t>(rational.num);
  *out_den = static_cast<std::uint32_t>(rational.den);
  return true;
}

double rational_to_double(std::uint32_t num, std::uint32_t den) {
  if (num == 0u || den == 0u) {
    return 0.0;
  }
  return static_cast<double>(num) / static_cast<double>(den);
}

std::int64_t seconds_to_frame_index(
    double seconds,
    std::uint32_t fps_num,
    std::uint32_t fps_den) {
  if (!std::isfinite(seconds) || seconds < 0.0 || fps_num == 0u ||
      fps_den == 0u) {
    return -1;
  }
  return static_cast<std::int64_t>(std::floor(
      seconds * rational_to_double(fps_num, fps_den) + kTimeEpsilon));
}

double frame_index_to_seconds(
    std::int64_t frame_index,
    std::uint32_t fps_num,
    std::uint32_t fps_den) {
  if (frame_index < 0 || fps_num == 0u || fps_den == 0u) {
    return 0.0;
  }
  return static_cast<double>(frame_index) /
         rational_to_double(fps_num, fps_den);
}

struct FfmpegFormatContext {
  AVFormatContext* ctx = nullptr;

  FfmpegFormatContext() = default;
  FfmpegFormatContext(const FfmpegFormatContext&) = delete;
  FfmpegFormatContext& operator=(const FfmpegFormatContext&) = delete;
  FfmpegFormatContext(FfmpegFormatContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }
  FfmpegFormatContext& operator=(FfmpegFormatContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (ctx) {
      avformat_close_input(&ctx);
    }
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegFormatContext() {
    if (ctx) {
      avformat_close_input(&ctx);
    }
  }
};

struct FfmpegCodecContext {
  AVCodecContext* ctx = nullptr;

  FfmpegCodecContext() = default;
  FfmpegCodecContext(const FfmpegCodecContext&) = delete;
  FfmpegCodecContext& operator=(const FfmpegCodecContext&) = delete;
  FfmpegCodecContext(FfmpegCodecContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }
  FfmpegCodecContext& operator=(FfmpegCodecContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (ctx) {
      avcodec_free_context(&ctx);
    }
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegCodecContext() {
    if (ctx) {
      avcodec_free_context(&ctx);
    }
  }
};

struct FfmpegPacket {
  AVPacket* packet = nullptr;

  FfmpegPacket() = default;
  FfmpegPacket(const FfmpegPacket&) = delete;
  FfmpegPacket& operator=(const FfmpegPacket&) = delete;
  FfmpegPacket(FfmpegPacket&& other) noexcept : packet(other.packet) {
    other.packet = nullptr;
  }
  FfmpegPacket& operator=(FfmpegPacket&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (packet) {
      av_packet_free(&packet);
    }
    packet = other.packet;
    other.packet = nullptr;
    return *this;
  }

  ~FfmpegPacket() {
    if (packet) {
      av_packet_free(&packet);
    }
  }
};

struct FfmpegFrame {
  AVFrame* frame = nullptr;

  FfmpegFrame() = default;
  FfmpegFrame(const FfmpegFrame&) = delete;
  FfmpegFrame& operator=(const FfmpegFrame&) = delete;
  FfmpegFrame(FfmpegFrame&& other) noexcept : frame(other.frame) {
    other.frame = nullptr;
  }
  FfmpegFrame& operator=(FfmpegFrame&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (frame) {
      av_frame_free(&frame);
    }
    frame = other.frame;
    other.frame = nullptr;
    return *this;
  }

  ~FfmpegFrame() {
    if (frame) {
      av_frame_free(&frame);
    }
  }
};

struct FfmpegBufferRef {
  AVBufferRef* ref = nullptr;

  FfmpegBufferRef() = default;
  FfmpegBufferRef(const FfmpegBufferRef&) = delete;
  FfmpegBufferRef& operator=(const FfmpegBufferRef&) = delete;
  FfmpegBufferRef(FfmpegBufferRef&& other) noexcept : ref(other.ref) {
    other.ref = nullptr;
  }
  FfmpegBufferRef& operator=(FfmpegBufferRef&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (ref) {
      av_buffer_unref(&ref);
    }
    ref = other.ref;
    other.ref = nullptr;
    return *this;
  }

  ~FfmpegBufferRef() {
    if (ref) {
      av_buffer_unref(&ref);
    }
  }
};

struct FfmpegSwsContext {
  SwsContext* ctx = nullptr;
  int src_width = 0;
  int src_height = 0;
  AVPixelFormat src_format = AV_PIX_FMT_NONE;

  FfmpegSwsContext() = default;
  FfmpegSwsContext(const FfmpegSwsContext&) = delete;
  FfmpegSwsContext& operator=(const FfmpegSwsContext&) = delete;
  FfmpegSwsContext(FfmpegSwsContext&& other) noexcept
      : ctx(other.ctx),
        src_width(other.src_width),
        src_height(other.src_height),
        src_format(other.src_format) {
    other.ctx = nullptr;
    other.src_width = 0;
    other.src_height = 0;
    other.src_format = AV_PIX_FMT_NONE;
  }
  FfmpegSwsContext& operator=(FfmpegSwsContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    if (ctx) {
      sws_freeContext(ctx);
    }
    ctx = other.ctx;
    src_width = other.src_width;
    src_height = other.src_height;
    src_format = other.src_format;
    other.ctx = nullptr;
    other.src_width = 0;
    other.src_height = 0;
    other.src_format = AV_PIX_FMT_NONE;
    return *this;
  }

  ~FfmpegSwsContext() {
    if (ctx) {
      sws_freeContext(ctx);
    }
  }
};

struct VideoFrameCache {
  bool valid = false;
  ImageRgba8 image;
  double seconds = 0.0;
  std::int64_t frame_index = -1;

  void clear() {
    valid = false;
    image = ImageRgba8{};
    seconds = 0.0;
    frame_index = -1;
  }
};

bool target_is_before_frame(
    double target_seconds,
    std::int64_t target_frame_index,
    const VideoFrameCache& frame) {
  return frame.valid &&
         ((target_frame_index >= 0 && frame.frame_index >= 0)
              ? target_frame_index < frame.frame_index
              : target_seconds < frame.seconds - kTimeEpsilon);
}

struct HwBackendCandidate {
  MediaDecodeBackend backend = MediaDecodeBackend::None;
  AVHWDeviceType device_type = AV_HWDEVICE_TYPE_NONE;
  const char* device_name = nullptr;
};

const std::vector<HwBackendCandidate>& hw_backend_candidates() {
  static const std::vector<HwBackendCandidate> candidates = {
      {MediaDecodeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA, nullptr},
      {MediaDecodeBackend::D3D12VA, AV_HWDEVICE_TYPE_D3D12VA, nullptr},
      {MediaDecodeBackend::DXVA2, AV_HWDEVICE_TYPE_DXVA2, nullptr},
      {MediaDecodeBackend::QSV, AV_HWDEVICE_TYPE_QSV, "auto"},
      {MediaDecodeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA, nullptr},
  };
  return candidates;
}

const AVCodecHWConfig* find_hw_config_for_device(
    const AVCodec* codec,
    AVHWDeviceType device_type) {
  if (!codec || device_type == AV_HWDEVICE_TYPE_NONE) {
    return nullptr;
  }
  for (int index = 0;; ++index) {
    const AVCodecHWConfig* config = avcodec_get_hw_config(codec, index);
    if (!config) {
      return nullptr;
    }
    if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) != 0 &&
        config->device_type == device_type) {
      return config;
    }
  }
}

std::string join_failure_reasons(const std::vector<std::string>& reasons) {
  if (reasons.empty()) {
    return std::string();
  }
  std::string joined;
  for (std::size_t index = 0; index < reasons.size(); ++index) {
    if (index > 0u) {
      joined += "; ";
    }
    joined += reasons[index];
  }
  return joined;
}

}  // namespace

const char* media_decode_backend_name(MediaDecodeBackend backend) {
  switch (backend) {
    case MediaDecodeBackend::None:
      return "none";
    case MediaDecodeBackend::Software:
      return "software";
    case MediaDecodeBackend::D3D11VA:
      return "d3d11va";
    case MediaDecodeBackend::D3D12VA:
      return "d3d12va";
    case MediaDecodeBackend::DXVA2:
      return "dxva2";
    case MediaDecodeBackend::QSV:
      return "qsv";
    case MediaDecodeBackend::CUDA:
      return "cuda";
  }
  return "none";
}

bool is_hardware_media_decode_backend(MediaDecodeBackend backend) {
  switch (backend) {
    case MediaDecodeBackend::D3D11VA:
    case MediaDecodeBackend::D3D12VA:
    case MediaDecodeBackend::DXVA2:
    case MediaDecodeBackend::QSV:
    case MediaDecodeBackend::CUDA:
      return true;
    case MediaDecodeBackend::None:
    case MediaDecodeBackend::Software:
      return false;
  }
  return false;
}

bool read_image_sequence_frame_rgba8(
    const ImageSequenceSource& source,
    std::int64_t source_frame_index,
    ImageRgba8* out_image) {
  if (!out_image || !source.isValid()) {
    return false;
  }
  for (const ImageSequenceEntry& entry : source.entries) {
    if (entry.index != source_frame_index) {
      continue;
    }
    return read_image_rgba8(entry.path.c_str(), out_image);
  }
  return false;
}

struct MediaDecodeSession::Impl {
  FfmpegFormatContext format_context;
  FfmpegCodecContext codec_context;
  FfmpegPacket packet;
  FfmpegFrame decode_frame;
  FfmpegFrame transfer_frame;
  FfmpegFrame candidate_frame;
  FfmpegBufferRef hw_device_context;
  FfmpegSwsContext sws_context;
  MediaDecodeSessionInfo info;
  int stream_index = -1;
  int frame_width = 0;
  int frame_height = 0;
  AVRational stream_time_base{0, 1};
  std::int64_t stream_start_pts = 0;
  AVPixelFormat selected_hw_format = AV_PIX_FMT_NONE;
  bool eof_sent = false;
  std::string last_error_message;
  VideoFrameCache current_frame;
  VideoFrameCache pending_frame;

  void reset() {
    pending_frame.clear();
    current_frame.clear();
    eof_sent = false;
    last_error_message.clear();
    selected_hw_format = AV_PIX_FMT_NONE;
    stream_start_pts = 0;
    stream_time_base = AVRational{0, 1};
    frame_width = 0;
    frame_height = 0;
    stream_index = -1;
    info = MediaDecodeSessionInfo{};
    sws_context = FfmpegSwsContext{};
    hw_device_context = FfmpegBufferRef{};
    candidate_frame = FfmpegFrame{};
    transfer_frame = FfmpegFrame{};
    decode_frame = FfmpegFrame{};
    packet = FfmpegPacket{};
    codec_context = FfmpegCodecContext{};
    format_context = FfmpegFormatContext{};
  }

  bool isOpen() const {
    return format_context.ctx != nullptr && codec_context.ctx != nullptr &&
           packet.packet != nullptr && decode_frame.frame != nullptr &&
           transfer_frame.frame != nullptr && candidate_frame.frame != nullptr &&
           stream_index >= 0;
  }

  static AVPixelFormat get_hw_format(
      AVCodecContext* codec_context,
      const AVPixelFormat* pixel_formats) {
    if (!codec_context || !codec_context->opaque || !pixel_formats) {
      return AV_PIX_FMT_NONE;
    }
    const Impl* self = static_cast<const Impl*>(codec_context->opaque);
    for (const AVPixelFormat* pixel_format = pixel_formats;
         *pixel_format != AV_PIX_FMT_NONE;
         ++pixel_format) {
      if (*pixel_format == self->selected_hw_format) {
        return *pixel_format;
      }
    }
    ENGINE_LOG_WARN(
        "MediaDecodeSession::get_hw_format - requested hw format %d not offered by decoder",
        static_cast<int>(self->selected_hw_format));
    return AV_PIX_FMT_NONE;
  }

  bool openVideoFile(
      const std::string& path,
      std::int64_t requested_stream_index,
      bool allow_hardware,
      const std::string& forced_fallback_reason = std::string()) {
    reset();
    ffmpeg_utils::init_once();
    if (path.empty()) {
      return false;
    }

    const int open_ret =
        avformat_open_input(&format_context.ctx, path.c_str(), nullptr, nullptr);
    if (open_ret < 0) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::openVideoFile - open failed path=%s error=%s",
          path.c_str(),
          ffmpeg_utils::error_string(open_ret).c_str());
      reset();
      return false;
    }
    const int stream_info_ret =
        avformat_find_stream_info(format_context.ctx, nullptr);
    if (stream_info_ret < 0) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::openVideoFile - stream info failed path=%s error=%s",
          path.c_str(),
          ffmpeg_utils::error_string(stream_info_ret).c_str());
      reset();
      return false;
    }

    int resolved_stream_index = -1;
    const AVCodec* decoder = nullptr;
    if (requested_stream_index >= 0) {
      resolved_stream_index = static_cast<int>(requested_stream_index);
      if (resolved_stream_index >=
          static_cast<int>(format_context.ctx->nb_streams)) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - invalid stream index path=%s stream=%lld",
            path.c_str(),
            static_cast<long long>(requested_stream_index));
        reset();
        return false;
      }
      AVStream* requested_stream =
          format_context.ctx->streams[resolved_stream_index];
      if (!requested_stream || !requested_stream->codecpar ||
          requested_stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - requested stream is not video path=%s stream=%lld",
            path.c_str(),
            static_cast<long long>(requested_stream_index));
        reset();
        return false;
      }
      decoder = avcodec_find_decoder(requested_stream->codecpar->codec_id);
    } else {
      resolved_stream_index = av_find_best_stream(
          format_context.ctx, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
      if (resolved_stream_index < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - no video stream path=%s error=%s",
            path.c_str(),
            ffmpeg_utils::error_string(resolved_stream_index).c_str());
        reset();
        return false;
      }
    }

    AVStream* stream = format_context.ctx->streams[resolved_stream_index];
    if (!stream || !stream->codecpar || !decoder) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::openVideoFile - decoder resolution failed path=%s stream=%d",
          path.c_str(),
          resolved_stream_index);
      reset();
      return false;
    }

    info.source_path = path;
    info.codec_name = decoder->name ? decoder->name
                                    : avcodec_get_name(stream->codecpar->codec_id);
    info.stream_index = resolved_stream_index;
    info.width = stream->codecpar->width > 0
                     ? static_cast<std::uint32_t>(stream->codecpar->width)
                     : 0u;
    info.height = stream->codecpar->height > 0
                      ? static_cast<std::uint32_t>(stream->codecpar->height)
                      : 0u;
    AVRational source_fps = stream->avg_frame_rate;
    if (source_fps.num <= 0 || source_fps.den <= 0) {
      source_fps = stream->r_frame_rate;
    }
    rational_to_uint32(
        source_fps, &info.source_fps_num, &info.source_fps_den);
    stream_index = resolved_stream_index;
    stream_time_base = stream->time_base;
    stream_start_pts =
        stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
    frame_width = stream->codecpar->width;
    frame_height = stream->codecpar->height;

    std::vector<std::string> failure_reasons;
    bool opened_codec = false;
    if (allow_hardware) {
      for (const HwBackendCandidate& candidate : hw_backend_candidates()) {
        const AVCodecHWConfig* config =
            find_hw_config_for_device(decoder, candidate.device_type);
        if (!config) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " unsupported by decoder");
          continue;
        }

        FfmpegBufferRef device_context;
        const int device_ret = av_hwdevice_ctx_create(
            &device_context.ref,
            candidate.device_type,
            candidate.device_name,
            nullptr,
            0);
        if (device_ret < 0) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " device init failed: " + ffmpeg_utils::error_string(device_ret));
          continue;
        }

        FfmpegCodecContext candidate_context;
        candidate_context.ctx = avcodec_alloc_context3(decoder);
        if (!candidate_context.ctx) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " codec allocation failed");
          continue;
        }
        const int params_ret = avcodec_parameters_to_context(
            candidate_context.ctx, stream->codecpar);
        if (params_ret < 0) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " codec params failed: " + ffmpeg_utils::error_string(params_ret));
          continue;
        }
        candidate_context.ctx->pkt_timebase = stream->time_base;
        selected_hw_format = config->pix_fmt;
        candidate_context.ctx->opaque = this;
        candidate_context.ctx->get_format = &Impl::get_hw_format;
        candidate_context.ctx->hw_device_ctx = av_buffer_ref(device_context.ref);
        if (!candidate_context.ctx->hw_device_ctx) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " device ref failed");
          continue;
        }

        const int codec_open_ret =
            avcodec_open2(candidate_context.ctx, decoder, nullptr);
        if (codec_open_ret < 0) {
          failure_reasons.push_back(
              std::string(media_decode_backend_name(candidate.backend)) +
              " codec open failed: " + ffmpeg_utils::error_string(codec_open_ret));
          continue;
        }

        codec_context = std::move(candidate_context);
        hw_device_context = std::move(device_context);
        info.selected_backend = candidate.backend;
        info.fallback_reason = join_failure_reasons(failure_reasons);
        opened_codec = true;
        break;
      }
    }

    if (!opened_codec) {
      codec_context.ctx = avcodec_alloc_context3(decoder);
      if (!codec_context.ctx) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec allocation failed path=%s",
            path.c_str());
        reset();
        return false;
      }
      const int params_ret =
          avcodec_parameters_to_context(codec_context.ctx, stream->codecpar);
      if (params_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec params failed path=%s error=%s",
            path.c_str(),
            ffmpeg_utils::error_string(params_ret).c_str());
        reset();
        return false;
      }
      codec_context.ctx->pkt_timebase = stream->time_base;
      const int codec_open_ret =
          avcodec_open2(codec_context.ctx, decoder, nullptr);
      if (codec_open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec open failed path=%s codec=%s error=%s",
            path.c_str(),
            info.codec_name.c_str(),
            ffmpeg_utils::error_string(codec_open_ret).c_str());
        reset();
        return false;
      }
      info.selected_backend = MediaDecodeBackend::Software;
      if (!forced_fallback_reason.empty()) {
        failure_reasons.push_back(forced_fallback_reason);
      }
      info.fallback_reason = join_failure_reasons(failure_reasons);
      selected_hw_format = AV_PIX_FMT_NONE;
    }

    packet.packet = av_packet_alloc();
    decode_frame.frame = av_frame_alloc();
    transfer_frame.frame = av_frame_alloc();
    candidate_frame.frame = av_frame_alloc();
    if (!packet.packet || !decode_frame.frame || !transfer_frame.frame ||
        !candidate_frame.frame) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::openVideoFile - packet/frame allocation failed path=%s",
          path.c_str());
      reset();
      return false;
    }

    ENGINE_LOG(
        "MediaDecodeSession::openVideoFile - path=%s codec=%s stream=%d backend=%s size=%ux%u fallback=%s",
        path.c_str(),
        info.codec_name.c_str(),
        resolved_stream_index,
        media_decode_backend_name(info.selected_backend),
        info.width,
        info.height,
        info.fallback_reason.empty() ? "<none>" : info.fallback_reason.c_str());
    return true;
  }

  bool decodeFrameAtIndex(
      std::int64_t source_frame_index,
      ImageRgba8* out_image) {
    if (source_frame_index < 0 || info.source_fps_num == 0u ||
        info.source_fps_den == 0u) {
      return false;
    }
    return decodeFrameAtSeconds(
        frame_index_to_seconds(
            source_frame_index, info.source_fps_num, info.source_fps_den),
        out_image);
  }

  bool decodeFrameAtSeconds(double seconds, ImageRgba8* out_image) {
    return decodeFrameAtSecondsInternal(seconds, out_image, true);
  }

  bool decodeFrameAtSecondsInternal(
      double seconds,
      ImageRgba8* out_image,
      bool allow_runtime_fallback) {
    if (!isOpen() || !out_image || !std::isfinite(seconds)) {
      return false;
    }
    const auto decode_start = std::chrono::steady_clock::now();
    info.last_decoded_frame_count = 0u;
    info.last_converted_frame_count = 0u;
    info.last_seek_performed = false;
    const double target_seconds = std::max(0.0, seconds);
    const std::int64_t target_frame_index = seconds_to_frame_index(
        target_seconds, info.source_fps_num, info.source_fps_den);

    if (target_frame_index >= 0 &&
        current_frame.valid &&
        current_frame.frame_index == target_frame_index) {
      *out_image = current_frame.image;
      info.last_requested_seconds = target_seconds;
      info.last_resolved_seconds = current_frame.seconds;
      info.last_resolved_frame_index = current_frame.frame_index;
      info.last_decode_millis =
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - decode_start)
              .count();
      return true;
    }

    const bool target_before_pending =
        target_is_before_frame(target_seconds, target_frame_index, pending_frame);
    if (target_before_pending &&
        current_frame.valid &&
        target_seconds >= current_frame.seconds - kTimeEpsilon) {
      *out_image = current_frame.image;
      info.last_requested_seconds = target_seconds;
      info.last_resolved_seconds = current_frame.seconds;
      info.last_resolved_frame_index = current_frame.frame_index;
      info.last_decode_millis =
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - decode_start)
              .count();
      return true;
    }

    if (pending_frame.valid && !target_before_pending) {
      current_frame = std::move(pending_frame);
      pending_frame.clear();
      if (target_frame_index >= 0 &&
          current_frame.frame_index == target_frame_index) {
        *out_image = current_frame.image;
        info.last_requested_seconds = target_seconds;
        info.last_resolved_seconds = current_frame.seconds;
        info.last_resolved_frame_index = current_frame.frame_index;
        info.last_decode_millis =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - decode_start)
                .count();
        return true;
      }
    }

    if (shouldSeek(target_seconds, target_frame_index) &&
        !seekToSeconds(target_seconds)) {
      return false;
    }

    av_frame_unref(candidate_frame.frame);
    bool candidate_valid = false;
    double candidate_seconds = 0.0;
    std::int64_t candidate_frame_index = -1;
    while (true) {
      AVFrame* frame = nullptr;
      double frame_seconds = 0.0;
      std::int64_t frame_index = -1;
      const FrameReadStatus read_status =
          readNextDecodedFrame(&frame, &frame_seconds, &frame_index);
      if (read_status == FrameReadStatus::Error) {
        av_frame_unref(candidate_frame.frame);
        if (allow_runtime_fallback &&
            fallbackToSoftware(
                "runtime " +
                std::string(media_decode_backend_name(info.selected_backend)) +
                " failure: " + last_error_message)) {
          return decodeFrameAtSecondsInternal(seconds, out_image, false);
        }
        return false;
      }
      if (read_status == FrameReadStatus::Eof) {
        break;
      }

      if ((current_frame.valid || candidate_valid) &&
          frame_seconds > target_seconds + kTimeEpsilon) {
        ImageRgba8 pending_image;
        if (!convertFrameToRgba(*frame, &pending_image)) {
          if (allow_runtime_fallback &&
              fallbackToSoftware(
                  "runtime " +
                  std::string(media_decode_backend_name(info.selected_backend)) +
                  " failure: " + last_error_message)) {
            return decodeFrameAtSecondsInternal(seconds, out_image, false);
          }
          return false;
        }
        pending_frame.valid = true;
        pending_frame.image = std::move(pending_image);
        pending_frame.seconds = frame_seconds;
        pending_frame.frame_index = frame_index;
        break;
      }

      av_frame_unref(candidate_frame.frame);
      const int ref_ret = av_frame_ref(candidate_frame.frame, frame);
      av_frame_unref(decode_frame.frame);
      if (ref_ret < 0) {
        last_error_message =
            "frame ref failed: " + ffmpeg_utils::error_string(ref_ret);
        return false;
      }
      candidate_valid = true;
      candidate_seconds = frame_seconds;
      candidate_frame_index = frame_index;
      pending_frame.clear();
      if (candidate_seconds > target_seconds + kTimeEpsilon) {
        break;
      }
    }

    if (candidate_valid) {
      ImageRgba8 image;
      if (!convertFrameToRgba(*candidate_frame.frame, &image)) {
        av_frame_unref(candidate_frame.frame);
        if (allow_runtime_fallback &&
            fallbackToSoftware(
                "runtime " +
                std::string(media_decode_backend_name(info.selected_backend)) +
                " failure: " + last_error_message)) {
          return decodeFrameAtSecondsInternal(seconds, out_image, false);
        }
        return false;
      }
      current_frame.valid = true;
      current_frame.image = std::move(image);
      current_frame.seconds = candidate_seconds;
      current_frame.frame_index = candidate_frame_index;
      av_frame_unref(candidate_frame.frame);
    }

    if (!current_frame.valid) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::decodeFrameAtSeconds - no decodable frame path=%s target=%.6f",
          info.source_path.c_str(),
          target_seconds);
      return false;
    }

    *out_image = current_frame.image;
    info.last_requested_seconds = target_seconds;
    info.last_resolved_seconds = current_frame.seconds;
    info.last_resolved_frame_index = current_frame.frame_index;
    info.last_decode_millis =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - decode_start)
            .count();
#ifndef NDEBUG
    ENGINE_LOG(
        "MediaDecodeSession::decodeFrameAtSeconds - path=%s target=%.6f resolved=%.6f frame=%lld backend=%s decode_ms=%.3f decoded=%u converted=%u seek=%d",
        info.source_path.c_str(),
        target_seconds,
        info.last_resolved_seconds,
        static_cast<long long>(info.last_resolved_frame_index),
        media_decode_backend_name(info.selected_backend),
        info.last_decode_millis,
        info.last_decoded_frame_count,
        info.last_converted_frame_count,
        info.last_seek_performed ? 1 : 0);
#endif
    return true;
  }

 private:
  enum class FrameReadStatus : std::uint8_t {
    Frame = 0u,
    Eof = 1u,
    Error = 2u,
  };

  bool shouldSeek(double target_seconds, std::int64_t target_frame_index) const {
    if (!current_frame.valid) {
      return target_frame_index >= 0 &&
             target_frame_index > kMaxSequentialFrameAdvance;
    }
    if (target_seconds + kTimeEpsilon < current_frame.seconds) {
      return true;
    }
    if (target_frame_index >= 0 && current_frame.frame_index >= 0) {
      return target_frame_index - current_frame.frame_index >
             kMaxSequentialFrameAdvance;
    }
    return false;
  }

  bool fallbackToSoftware(const std::string& reason) {
    if (!is_hardware_media_decode_backend(info.selected_backend)) {
      return false;
    }
    const std::string source_path = info.source_path;
    const std::int64_t requested_stream = info.stream_index;
    ENGINE_LOG_WARN(
        "MediaDecodeSession::fallbackToSoftware - reopening path=%s reason=%s",
        source_path.c_str(),
        reason.c_str());
    return openVideoFile(source_path, requested_stream, false, reason);
  }

  bool seekToSeconds(double target_seconds) {
    if (!format_context.ctx || !codec_context.ctx) {
      return false;
    }
    const std::int64_t seek_target = stream_start_pts + av_rescale_q(
        static_cast<std::int64_t>(std::llround(target_seconds * 1000000.0)),
        AVRational{1, 1000000},
        stream_time_base);
    const int seek_ret = av_seek_frame(
        format_context.ctx, stream_index, seek_target, AVSEEK_FLAG_BACKWARD);
    if (seek_ret < 0) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::seekToSeconds - seek failed path=%s target=%.6f error=%s",
          info.source_path.c_str(),
          target_seconds,
          ffmpeg_utils::error_string(seek_ret).c_str());
      return false;
    }
    avcodec_flush_buffers(codec_context.ctx);
    eof_sent = false;
    current_frame.clear();
    pending_frame.clear();
    av_frame_unref(decode_frame.frame);
    av_frame_unref(transfer_frame.frame);
    av_frame_unref(candidate_frame.frame);
    av_packet_unref(packet.packet);
    info.last_seek_performed = true;
    return true;
  }

  FrameReadStatus readNextDecodedFrame(
      AVFrame** out_frame,
      double* out_seconds,
      std::int64_t* out_frame_index) {
    if (!out_frame || !out_seconds || !out_frame_index || !codec_context.ctx ||
        !format_context.ctx) {
      return FrameReadStatus::Error;
    }

    while (true) {
      const int receive_ret =
          avcodec_receive_frame(codec_context.ctx, decode_frame.frame);
      if (receive_ret == 0) {
        ++info.last_decoded_frame_count;
        *out_frame = decode_frame.frame;
        *out_seconds = frameSeconds(*decode_frame.frame);
        *out_frame_index = seconds_to_frame_index(
            *out_seconds, info.source_fps_num, info.source_fps_den);
        return FrameReadStatus::Frame;
      }
      if (receive_ret != AVERROR(EAGAIN)) {
        if (receive_ret == AVERROR_EOF) {
          return FrameReadStatus::Eof;
        }
        last_error_message =
            "receive frame failed: " + ffmpeg_utils::error_string(receive_ret);
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::readNextDecodedFrame - receive failed path=%s error=%s",
            info.source_path.c_str(),
            ffmpeg_utils::error_string(receive_ret).c_str());
        return FrameReadStatus::Error;
      }

      if (eof_sent) {
        return FrameReadStatus::Eof;
      }

      while (true) {
        const int read_ret = av_read_frame(format_context.ctx, packet.packet);
        if (read_ret < 0) {
          const int flush_ret = avcodec_send_packet(codec_context.ctx, nullptr);
          if (flush_ret < 0 && flush_ret != AVERROR_EOF &&
              flush_ret != AVERROR(EAGAIN)) {
            last_error_message =
                "flush failed: " + ffmpeg_utils::error_string(flush_ret);
            ENGINE_LOG_ERROR(
                "MediaDecodeSession::readNextDecodedFrame - flush failed path=%s error=%s",
                info.source_path.c_str(),
                ffmpeg_utils::error_string(flush_ret).c_str());
            return FrameReadStatus::Error;
          }
          eof_sent = true;
          break;
        }
        if (packet.packet->stream_index != stream_index) {
          av_packet_unref(packet.packet);
          continue;
        }
        const int send_ret =
            avcodec_send_packet(codec_context.ctx, packet.packet);
        av_packet_unref(packet.packet);
        if (send_ret == AVERROR(EAGAIN)) {
          break;
        }
        if (send_ret < 0) {
          last_error_message =
              "send packet failed: " + ffmpeg_utils::error_string(send_ret);
          ENGINE_LOG_ERROR(
              "MediaDecodeSession::readNextDecodedFrame - send packet failed path=%s error=%s",
              info.source_path.c_str(),
              ffmpeg_utils::error_string(send_ret).c_str());
          return FrameReadStatus::Error;
        }
        break;
      }
    }
  }

  double frameSeconds(const AVFrame& frame) const {
    std::int64_t timestamp = frame.best_effort_timestamp;
    if (timestamp == AV_NOPTS_VALUE) {
      timestamp = frame.pts;
    }
    if (timestamp == AV_NOPTS_VALUE) {
      timestamp = frame.pkt_dts;
    }
    if (timestamp == AV_NOPTS_VALUE || stream_time_base.den <= 0 ||
        stream_time_base.num <= 0) {
      return current_frame.valid ? current_frame.seconds : 0.0;
    }
    const double seconds =
        static_cast<double>(timestamp - stream_start_pts) *
        av_q2d(stream_time_base);
    return std::max(0.0, seconds);
  }

  bool convertFrameToRgba(const AVFrame& decoded_frame, ImageRgba8* out_image) {
    if (!out_image) {
      return false;
    }
    AVFrame* source_frame = const_cast<AVFrame*>(&decoded_frame);
    if (is_hardware_media_decode_backend(info.selected_backend) &&
        decoded_frame.format == selected_hw_format) {
      av_frame_unref(transfer_frame.frame);
      const int transfer_ret =
          av_hwframe_transfer_data(transfer_frame.frame, &decoded_frame, 0);
      if (transfer_ret < 0) {
        last_error_message =
            "hw transfer failed: " + ffmpeg_utils::error_string(transfer_ret);
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::convertFrameToRgba - hw transfer failed path=%s backend=%s error=%s",
            info.source_path.c_str(),
            media_decode_backend_name(info.selected_backend),
            ffmpeg_utils::error_string(transfer_ret).c_str());
        return false;
      }
      source_frame = transfer_frame.frame;
    }

    const int width = source_frame->width;
    const int height = source_frame->height;
    if (width <= 0 || height <= 0) {
      return false;
    }

    const AVPixelFormat source_format =
        static_cast<AVPixelFormat>(source_frame->format);
    if (!ensureSwsContext(width, height, source_format)) {
      return false;
    }

    out_image->width = width;
    out_image->height = height;
    out_image->pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
            4u,
        0u);

    std::uint8_t* dest_planes[4] = {
        out_image->pixels.data(), nullptr, nullptr, nullptr};
    int dest_strides[4] = {width * 4, 0, 0, 0};
    const int scale_ret = sws_scale(
        sws_context.ctx,
        const_cast<const std::uint8_t* const*>(source_frame->data),
        source_frame->linesize,
        0,
        height,
        dest_planes,
        dest_strides);
    if (scale_ret != height) {
      last_error_message = "sws scale failed";
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::convertFrameToRgba - sws scale failed path=%s got=%d expected=%d",
          info.source_path.c_str(),
          scale_ret,
          height);
      return false;
    }
    ++info.last_converted_frame_count;

    const AVPixFmtDescriptor* descriptor = av_pix_fmt_desc_get(source_format);
    const bool has_alpha =
        descriptor != nullptr &&
        (descriptor->flags & AV_PIX_FMT_FLAG_ALPHA) != 0;
    if (!has_alpha) {
      for (std::size_t index = 3u; index < out_image->pixels.size();
           index += 4u) {
        out_image->pixels[index] = 255u;
      }
    }

    av_frame_unref(decode_frame.frame);
    av_frame_unref(transfer_frame.frame);
    return true;
  }

  bool ensureSwsContext(
      int width,
      int height,
      AVPixelFormat source_format) {
    if (sws_context.ctx != nullptr &&
        sws_context.src_width == width &&
        sws_context.src_height == height &&
        sws_context.src_format == source_format) {
      return true;
    }
    SwsContext* next = sws_getCachedContext(
        sws_context.ctx,
        width,
        height,
        source_format,
        width,
        height,
        AV_PIX_FMT_RGBA,
        SWS_BILINEAR,
        nullptr,
        nullptr,
        nullptr);
    if (!next) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::ensureSwsContext - sws context failed size=%dx%d format=%d",
          width,
          height,
          static_cast<int>(source_format));
      return false;
    }
    sws_context.ctx = next;
    sws_context.src_width = width;
    sws_context.src_height = height;
    sws_context.src_format = source_format;
    return true;
  }
};

MediaDecodeSession::MediaDecodeSession() : m_impl(std::make_unique<Impl>()) {}

MediaDecodeSession::~MediaDecodeSession() = default;

MediaDecodeSession::MediaDecodeSession(MediaDecodeSession&&) noexcept = default;

MediaDecodeSession& MediaDecodeSession::operator=(MediaDecodeSession&&) noexcept =
    default;

bool MediaDecodeSession::openVideoFile(
    const std::string& path,
    std::int64_t stream_index) {
  return m_impl->openVideoFile(path, stream_index, true);
}

bool MediaDecodeSession::decodeFrameAtSeconds(
    double seconds,
    ImageRgba8* out_image) {
  return m_impl->decodeFrameAtSeconds(seconds, out_image);
}

bool MediaDecodeSession::decodeFrameAtIndex(
    std::int64_t source_frame_index,
    ImageRgba8* out_image) {
  return m_impl->decodeFrameAtIndex(source_frame_index, out_image);
}

void MediaDecodeSession::reset() { m_impl->reset(); }

bool MediaDecodeSession::isOpen() const { return m_impl->isOpen(); }

const MediaDecodeSessionInfo& MediaDecodeSession::info() const {
  return m_impl->info;
}

}  // namespace AnimationAPP
