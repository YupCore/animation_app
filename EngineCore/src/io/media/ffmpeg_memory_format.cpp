#include "io/media/ffmpeg_memory_format.h"

#include "io/media/ffmpeg_utils.h"

#include <algorithm>
#include <cstring>
#include <utility>

extern "C" {
#include <libavutil/error.h>
#include <libavutil/mem.h>
}

namespace AnimationAPP {

namespace {

int memory_read_packet(void* opaque, std::uint8_t* buf, int buf_size) {
  if (!opaque || !buf || buf_size <= 0) {
    return AVERROR(EINVAL);
  }
  auto* in = static_cast<FfmpegMemoryFormat::MemoryInput*>(opaque);
  if (in->offset >= in->size) {
    return AVERROR_EOF;
  }
  const std::size_t remaining = in->size - in->offset;
  const std::size_t to_read =
      std::min<std::size_t>(remaining, static_cast<std::size_t>(buf_size));
  std::memcpy(buf, in->bytes + in->offset, to_read);
  in->offset += to_read;
  return static_cast<int>(to_read);
}

int64_t memory_seek(void* opaque, int64_t offset, int whence) {
  if (!opaque) {
    return AVERROR(EINVAL);
  }
  auto* in = static_cast<FfmpegMemoryFormat::MemoryInput*>(opaque);
  if (whence == AVSEEK_SIZE) {
    return static_cast<int64_t>(in->size);
  }

  int64_t target = 0;
  if (whence == SEEK_SET) {
    target = offset;
  } else if (whence == SEEK_CUR) {
    target = static_cast<int64_t>(in->offset) + offset;
  } else if (whence == SEEK_END) {
    target = static_cast<int64_t>(in->size) + offset;
  } else {
    return AVERROR(EINVAL);
  }
  if (target < 0 || target > static_cast<int64_t>(in->size)) {
    return AVERROR(EINVAL);
  }
  in->offset = static_cast<std::size_t>(target);
  return target;
}

}  // namespace

FfmpegMemoryFormat::FfmpegMemoryFormat(FfmpegMemoryFormat&& other) noexcept {
  *this = std::move(other);
}

FfmpegMemoryFormat& FfmpegMemoryFormat::operator=(
    FfmpegMemoryFormat&& other) noexcept {
  if (this == &other) {
    return *this;
  }
  reset();
  m_input = other.m_input;
  m_avio = std::move(other.m_avio);
  m_format = std::move(other.m_format);
  m_sourceName = std::move(other.m_sourceName);
  if (m_avio.ctx) {
    m_avio.ctx->opaque = &m_input;
  }
  other.m_input = {};
  other.m_sourceName.clear();
  return *this;
}

FfmpegMemoryFormat::~FfmpegMemoryFormat() {
  reset();
}

bool FfmpegMemoryFormat::open(
    const std::uint8_t* bytes,
    std::size_t size,
    const char* source_name_hint,
    std::string* out_error) {
  reset();
  if (!bytes || size == 0u) {
    if (out_error) {
      *out_error = "invalid memory media buffer";
    }
    return false;
  }

  m_sourceName =
      (source_name_hint && *source_name_hint) ? source_name_hint : "memory";
  m_input = MemoryInput{bytes, size, 0u};

  constexpr int kAvioBufferSize = 64 * 1024;
  std::uint8_t* io_buffer =
      static_cast<std::uint8_t*>(av_malloc(kAvioBufferSize));
  if (!io_buffer) {
    if (out_error) {
      *out_error = "av_malloc failed";
    }
    reset();
    return false;
  }
  m_avio.ctx = avio_alloc_context(
      io_buffer,
      kAvioBufferSize,
      0,
      &m_input,
      &memory_read_packet,
      nullptr,
      &memory_seek);
  if (!m_avio.ctx) {
    av_free(io_buffer);
    if (out_error) {
      *out_error = "avio_alloc_context failed";
    }
    reset();
    return false;
  }

  m_format.ctx = avformat_alloc_context();
  if (!m_format.ctx) {
    if (out_error) {
      *out_error = "avformat_alloc_context failed";
    }
    reset();
    return false;
  }
  m_format.ctx->pb = m_avio.ctx;
  m_format.ctx->flags |= AVFMT_FLAG_CUSTOM_IO;

  const char* url_hint = m_sourceName.empty() ? "memory" : m_sourceName.c_str();
  const int open_ret = avformat_open_input(
      &m_format.ctx,
      url_hint,
      nullptr,
      nullptr);
  if (open_ret < 0) {
    if (out_error) {
      *out_error = ffmpeg_utils::error_string(open_ret);
    }
    // FFmpeg may free a caller-supplied AVFormatContext on open failure.
    m_format.ctx = nullptr;
    reset();
    return false;
  }
  return true;
}

void FfmpegMemoryFormat::reset() {
  m_format = ffmpeg_utils::FfmpegInputFormatContext{};
  m_avio = ffmpeg_utils::FfmpegAvioContext{};
  m_input = {};
  m_sourceName.clear();
}

}  // namespace AnimationAPP
