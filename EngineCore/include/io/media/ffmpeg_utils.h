#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/buffer.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libavutil/mem.h>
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
