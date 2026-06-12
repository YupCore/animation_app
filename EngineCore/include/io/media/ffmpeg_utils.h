#pragma once

#include "io/media/codec_capability_probe.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <cmath>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/buffer.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libavutil/mem.h>
#include <libavutil/hwcontext.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace AnimationAPP::ffmpeg_utils {

inline void init_once() {
  static std::once_flag flag;
  std::call_once(flag, []() { av_log_set_level(AV_LOG_ERROR); });
}

inline std::string error_string(int error_code) {
  char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
  if (av_strerror(error_code, buffer, sizeof(buffer)) < 0) {
    return std::to_string(error_code);
  }
  return buffer;
}
constexpr int kProbeWidth = 256;
constexpr int kProbeHeight = 256;
constexpr int kProbeFps = 30;

constexpr double kTimeEpsilon = 1e-6;
constexpr std::int64_t kMaxSequentialFrameAdvance = 120;

inline bool rational_to_uint32(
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

inline double rational_to_double(std::uint32_t num, std::uint32_t den) {
  if (num == 0u || den == 0u) {
    return 0.0;
  }
  return static_cast<double>(num) / static_cast<double>(den);
}

inline std::int64_t seconds_to_frame_index(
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

inline double frame_index_to_seconds(
    std::int64_t frame_index,
    std::uint32_t fps_num,
    std::uint32_t fps_den) {
  if (frame_index < 0 || fps_num == 0u || fps_den == 0u) {
    return 0.0;
  }
  return static_cast<double>(frame_index) /
         rational_to_double(fps_num, fps_den);
}

inline AVCodecID to_av_codec_id(media::CodecId codec_id) {
  switch (codec_id) {
    case media::CodecId::H264:
      return AV_CODEC_ID_H264;
    case media::CodecId::HEVC:
      return AV_CODEC_ID_HEVC;
    case media::CodecId::VP8:
      return AV_CODEC_ID_VP8;
    case media::CodecId::VP9:
      return AV_CODEC_ID_VP9;
    case media::CodecId::AV1:
      return AV_CODEC_ID_AV1;
    case media::CodecId::None:
    default:
      return AV_CODEC_ID_NONE;
  }
}

inline media::CodecId codec_id_from_av(AVCodecID codec_id) {
  switch (codec_id) {
    case AV_CODEC_ID_H264:
      return media::CodecId::H264;
    case AV_CODEC_ID_HEVC:
      return media::CodecId::HEVC;
    case AV_CODEC_ID_VP8:
      return media::CodecId::VP8;
    case AV_CODEC_ID_VP9:
      return media::CodecId::VP9;
    case AV_CODEC_ID_AV1:
      return media::CodecId::AV1;
    default:
      return media::CodecId::None;
  }
}

inline const AVCodecHWConfig* find_hw_config_for_device(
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

struct FfmpegInputFormatContext {
  AVFormatContext* ctx = nullptr;

  FfmpegInputFormatContext() = default;
  explicit FfmpegInputFormatContext(AVFormatContext* value) : ctx(value) {}

  FfmpegInputFormatContext(const FfmpegInputFormatContext&) = delete;
  FfmpegInputFormatContext& operator=(const FfmpegInputFormatContext&) = delete;

  FfmpegInputFormatContext(FfmpegInputFormatContext&& other) noexcept
      : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegInputFormatContext& operator=(FfmpegInputFormatContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegInputFormatContext() { reset(); }

  void reset() {
    if (ctx) {
      avformat_close_input(&ctx);
    }
  }
};

struct FfmpegOutputFormatContext {
  AVFormatContext* ctx = nullptr;

  FfmpegOutputFormatContext() = default;
  explicit FfmpegOutputFormatContext(AVFormatContext* value) : ctx(value) {}

  FfmpegOutputFormatContext(const FfmpegOutputFormatContext&) = delete;
  FfmpegOutputFormatContext& operator=(const FfmpegOutputFormatContext&) = delete;

  FfmpegOutputFormatContext(FfmpegOutputFormatContext&& other) noexcept
      : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegOutputFormatContext& operator=(FfmpegOutputFormatContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegOutputFormatContext() { reset(); }

  void reset() {
    if (!ctx) {
      return;
    }
    if (!(ctx->oformat->flags & AVFMT_NOFILE) && ctx->pb) {
      avio_closep(&ctx->pb);
    }
    avformat_free_context(ctx);
    ctx = nullptr;
  }
};

struct FfmpegCodecContext {
  AVCodecContext* ctx = nullptr;

  FfmpegCodecContext() = default;
  explicit FfmpegCodecContext(AVCodecContext* value) : ctx(value) {}

  FfmpegCodecContext(const FfmpegCodecContext&) = delete;
  FfmpegCodecContext& operator=(const FfmpegCodecContext&) = delete;

  FfmpegCodecContext(FfmpegCodecContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegCodecContext& operator=(FfmpegCodecContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegCodecContext() { reset(); }

  void reset() {
    if (ctx) {
      avcodec_free_context(&ctx);
    }
  }
};

struct FfmpegPacket {
  AVPacket* packet = nullptr;

  FfmpegPacket() = default;
  explicit FfmpegPacket(AVPacket* value) : packet(value) {}

  FfmpegPacket(const FfmpegPacket&) = delete;
  FfmpegPacket& operator=(const FfmpegPacket&) = delete;

  FfmpegPacket(FfmpegPacket&& other) noexcept : packet(other.packet) {
    other.packet = nullptr;
  }

  FfmpegPacket& operator=(FfmpegPacket&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    packet = other.packet;
    other.packet = nullptr;
    return *this;
  }

  ~FfmpegPacket() { reset(); }

  void reset() {
    if (packet) {
      av_packet_free(&packet);
    }
  }
};

struct FfmpegFrame {
  AVFrame* frame = nullptr;

  FfmpegFrame() = default;
  explicit FfmpegFrame(AVFrame* value) : frame(value) {}

  FfmpegFrame(const FfmpegFrame&) = delete;
  FfmpegFrame& operator=(const FfmpegFrame&) = delete;

  FfmpegFrame(FfmpegFrame&& other) noexcept : frame(other.frame) {
    other.frame = nullptr;
  }

  FfmpegFrame& operator=(FfmpegFrame&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    frame = other.frame;
    other.frame = nullptr;
    return *this;
  }

  ~FfmpegFrame() { reset(); }

  void reset() {
    if (frame) {
      av_frame_free(&frame);
    }
  }
};

struct FfmpegSwsContext {
  SwsContext* ctx = nullptr;

  FfmpegSwsContext() = default;
  explicit FfmpegSwsContext(SwsContext* value) : ctx(value) {}

  FfmpegSwsContext(const FfmpegSwsContext&) = delete;
  FfmpegSwsContext& operator=(const FfmpegSwsContext&) = delete;

  FfmpegSwsContext(FfmpegSwsContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegSwsContext& operator=(FfmpegSwsContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegSwsContext() { reset(); }

  void reset() {
    if (ctx) {
      sws_freeContext(ctx);
      ctx = nullptr;
    }
  }
};

struct FfmpegSwrContext {
  SwrContext* ctx = nullptr;

  FfmpegSwrContext() = default;
  explicit FfmpegSwrContext(SwrContext* value) : ctx(value) {}

  FfmpegSwrContext(const FfmpegSwrContext&) = delete;
  FfmpegSwrContext& operator=(const FfmpegSwrContext&) = delete;

  FfmpegSwrContext(FfmpegSwrContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegSwrContext& operator=(FfmpegSwrContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegSwrContext() { reset(); }

  void reset() {
    if (ctx) {
      swr_free(&ctx);
    }
  }
};

struct FfmpegBufferRef {
  AVBufferRef* ref = nullptr;

  FfmpegBufferRef() = default;
  explicit FfmpegBufferRef(AVBufferRef* value) : ref(value) {}

  FfmpegBufferRef(const FfmpegBufferRef&) = delete;
  FfmpegBufferRef& operator=(const FfmpegBufferRef&) = delete;

  FfmpegBufferRef(FfmpegBufferRef&& other) noexcept : ref(other.ref) {
    other.ref = nullptr;
  }

  FfmpegBufferRef& operator=(FfmpegBufferRef&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ref = other.ref;
    other.ref = nullptr;
    return *this;
  }

  ~FfmpegBufferRef() { reset(); }

  void reset() {
    if (ref) {
      av_buffer_unref(&ref);
    }
  }
};

struct FfmpegAvioContext {
  AVIOContext* ctx = nullptr;

  FfmpegAvioContext() = default;
  explicit FfmpegAvioContext(AVIOContext* value) : ctx(value) {}

  FfmpegAvioContext(const FfmpegAvioContext&) = delete;
  FfmpegAvioContext& operator=(const FfmpegAvioContext&) = delete;

  FfmpegAvioContext(FfmpegAvioContext&& other) noexcept : ctx(other.ctx) {
    other.ctx = nullptr;
  }

  FfmpegAvioContext& operator=(FfmpegAvioContext&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    ctx = other.ctx;
    other.ctx = nullptr;
    return *this;
  }

  ~FfmpegAvioContext() { reset(); }

  void reset() {
    if (ctx) {
      av_freep(&ctx->buffer);
      avio_context_free(&ctx);
    }
  }
};

struct FfmpegAvOwnedBuffer {
  std::uint8_t* data = nullptr;

  FfmpegAvOwnedBuffer() = default;

  FfmpegAvOwnedBuffer(const FfmpegAvOwnedBuffer&) = delete;
  FfmpegAvOwnedBuffer& operator=(const FfmpegAvOwnedBuffer&) = delete;

  FfmpegAvOwnedBuffer(FfmpegAvOwnedBuffer&& other) noexcept : data(other.data) {
    other.data = nullptr;
  }

  FfmpegAvOwnedBuffer& operator=(FfmpegAvOwnedBuffer&& other) noexcept {
    if (this == &other) {
      return *this;
    }
    reset();
    data = other.data;
    other.data = nullptr;
    return *this;
  }

  ~FfmpegAvOwnedBuffer() { reset(); }

  void reset() {
    if (data) {
      av_freep(&data);
    }
  }
};

}  // namespace AnimationAPP::ffmpeg_utils
