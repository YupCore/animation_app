#include "io/media_probe.h"

#include "io/media_decoder.h"
#include "platform/log.h"
#include "utils/utilities.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>
#include <libavutil/log.h>
#include <libavutil/pixfmt.h>
#include <libavutil/rational.h>
}

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

// One-time ffmpeg logging setup. The image demuxer is verbose when its
// pattern parser cannot find a match, so we suppress info-level output.
void init_ffmpeg_once() {
  static bool s_initialized = false;
  if (s_initialized) {
    return;
  }
  s_initialized = true;
  av_log_set_level(AV_LOG_ERROR);
}

std::string ffmpeg_error_string(int error_code) {
  char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
  if (av_strerror(error_code, buffer, sizeof(buffer)) < 0) {
    return std::to_string(error_code);
  }
  return buffer;
}

const char* to_string(MediaProbeKind kind) {
  switch (kind) {
    case MediaProbeKind::StaticImage:
      return "StaticImage";
    case MediaProbeKind::ImageSequence:
      return "ImageSequence";
    case MediaProbeKind::Video:
      return "Video";
    case MediaProbeKind::Unknown:
      return "Unknown";
  }
  return "Unknown";
}

bool ff_guess_image_extension(const std::string& extension_lower_no_dot) {
  if (extension_lower_no_dot.empty()) {
    return false;
  }
  // Mirror the pinned FFmpeg 8.1.1 `ff_img_tags` table in
  // libavformat/img2.c. The table is not exported, so phase 4 keeps one
  // explicit list here and tests key entries against the vendored build.
  return av_match_ext(
      (std::string(".") + extension_lower_no_dot).c_str(),
      "jpeg,jpg,jps,mpo,ljpg,jls,png,pns,mng,ppm,pnm,pgm,pgmyuv,pbm,pam,pfm,"
      "phm,cri,pix,dds,mpg1-img,mpg2-img,mpg4-img,y,raw,bmp,tga,tiff,tif,dng,"
      "sgi,ptx,pcd,pcx,pic,pct,pict,sun,ras,rs,im1,im8,im24,im32,sunras,svg,"
      "svgz,j2c,jp2,jpc,j2k,dpx,exr,yuv10,webp,xbm,xpm,xface,xwd,img,ximg,"
      "timg,vbn,jxl,jxs,qoi,hdr,wbmp");
}

std::string read_extension(const std::string& filename) {
  const std::size_t dot = filename.find_last_of('.');
  if (dot == std::string::npos || dot + 1u >= filename.size()) {
    return std::string();
  }
  return filename.substr(dot);
}

std::string to_lower_copy(const std::string& s) {
  std::string out = s;
  for (char& c : out) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

bool reduce_rational(std::int64_t num, std::int64_t den,
                     std::uint32_t* out_num, std::uint32_t* out_den) {
  if (!out_num || !out_den) {
    return false;
  }
  if (num <= 0 || den <= 0) {
    return false;
  }
  // Cap the values to fit uint32 and the FFmpeg 32-bit rational range.
  std::int64_t n = num;
  std::int64_t d = den;
  constexpr std::int64_t kMax = 1'000'000'000LL;
  while (n > kMax || d > kMax) {
    n /= 2;
    d /= 2;
    if (n == 0 || d == 0) {
      return false;
    }
  }
  if (n > static_cast<std::int64_t>(
              (std::numeric_limits<std::uint32_t>::max)())) {
    return false;
  }
  if (d > static_cast<std::int64_t>(
              (std::numeric_limits<std::uint32_t>::max)())) {
    return false;
  }
  *out_num = static_cast<std::uint32_t>(n);
  *out_den = static_cast<std::uint32_t>(d);
  return true;
}

bool rational_to_fps(const AVRational& r, std::uint32_t* out_num,
                     std::uint32_t* out_den) {
  if (!out_num || !out_den) {
    return false;
  }
  if (r.den <= 0 || r.num < 0) {
    return false;
  }
  return reduce_rational(r.num, r.den, out_num, out_den);
}

struct FfmpegFormatContext {
  AVFormatContext* ctx = nullptr;
  FfmpegFormatContext() = default;
  explicit FfmpegFormatContext(AVFormatContext* c) : ctx(c) {}
  FfmpegFormatContext(const FfmpegFormatContext&) = delete;
  FfmpegFormatContext& operator=(const FfmpegFormatContext&) = delete;
  ~FfmpegFormatContext() {
    if (ctx) {
      avformat_close_input(&ctx);
    }
  }
};

// Owns the AVIO buffer + context for a custom-IO probe. avformat_close_input
// does NOT free the avio buffer when AVFMT_FLAG_CUSTOM_IO is set (per
// avformat_close_input's own logic in demux.c, which nulls pb before calling
// ff_format_io_close). This wrapper mirrors the FFmpeg avio_read_callback.c
// sample: free the current buffer pointer (in case the demuxer reallocated
// it), then free the AVIOContext itself.
struct FfmpegCustomIO {
  AVIOContext* ctx = nullptr;
  ~FfmpegCustomIO() {
    if (ctx) {
      // avio_context_free does not free ctx->buffer; we must.
      av_freep(&ctx->buffer);
      avio_context_free(&ctx);
    }
  }
};

struct MemoryInput {
  const std::uint8_t* bytes = nullptr;
  std::size_t size = 0u;
  std::size_t offset = 0u;
};

int memory_read_packet(void* opaque, std::uint8_t* buf, int buf_size) {
  if (!opaque || !buf || buf_size <= 0) {
    return AVERROR(EINVAL);
  }
  auto* in = static_cast<MemoryInput*>(opaque);
  if (in->offset >= in->size) {
    return AVERROR_EOF;
  }
  const std::size_t remaining = in->size - in->offset;
  const std::size_t to_read = std::min<std::size_t>(
      remaining, static_cast<std::size_t>(buf_size));
  std::memcpy(buf, in->bytes + in->offset, to_read);
  in->offset += to_read;
  return static_cast<int>(to_read);
}

int64_t memory_seek(void* opaque, int64_t offset, int whence) {
  if (!opaque) {
    return -1;
  }
  auto* in = static_cast<MemoryInput*>(opaque);
  if (whence == AVSEEK_SIZE) {
    return static_cast<int64_t>(in->size);
  }
  std::size_t new_offset = in->offset;
  if (whence == SEEK_SET) {
    if (offset < 0 || static_cast<std::size_t>(offset) > in->size) {
      return -1;
    }
    new_offset = static_cast<std::size_t>(offset);
  } else if (whence == SEEK_CUR) {
    const int64_t current = static_cast<int64_t>(in->offset);
    if (offset < 0 && -offset > current) {
      return -1;
    }
    const int64_t target = current + offset;
    if (target < 0 || static_cast<std::size_t>(target) > in->size) {
      return -1;
    }
    new_offset = static_cast<std::size_t>(target);
  } else if (whence == SEEK_END) {
    if (offset > 0) {
      return -1;
    }
    const std::size_t back = static_cast<std::size_t>(-offset);
    if (back > in->size) {
      return -1;
    }
    new_offset = in->size - back;
  } else {
    return -1;
  }
  in->offset = new_offset;
  return static_cast<int64_t>(new_offset);
}

// Populate a MediaProbeResult from an already-opened format context. Picks
// the best video stream, copies dimensions, FPS, duration, and codec name.
// Returns false on any decode failure or when no usable stream is found.
bool populate_probe(
    FfmpegFormatContext& fmt,
    MediaProbeResult* out_result) {
  if (!out_result || !fmt.ctx) {
    return false;
  }
  const int stream_info_ret = avformat_find_stream_info(fmt.ctx, nullptr);
  if (stream_info_ret < 0) {
    ENGINE_LOG_WARN(
        "MediaProbe::populate_probe - stream info failed: %s",
        ffmpeg_error_string(stream_info_ret).c_str());
    return false;
  }
  const int stream_index = av_find_best_stream(
      fmt.ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (stream_index < 0) {
    ENGINE_LOG_WARN(
        "MediaProbe::populate_probe - no video/image stream: %s",
        ffmpeg_error_string(stream_index).c_str());
    return false;
  }
  AVStream* stream = fmt.ctx->streams[stream_index];
  if (!stream || !stream->codecpar) {
    return false;
  }
  if (stream->codecpar->codec_type != AVMEDIA_TYPE_VIDEO) {
    return false;
  }
  if (stream->codecpar->width <= 0 || stream->codecpar->height <= 0) {
    return false;
  }
  out_result->width = static_cast<std::uint32_t>(stream->codecpar->width);
  out_result->height = static_cast<std::uint32_t>(stream->codecpar->height);
  out_result->stream_index = stream_index;
  out_result->nb_frames = stream->nb_frames;
  if (fmt.ctx->iformat) {
    out_result->format_name = fmt.ctx->iformat->long_name
                                  ? fmt.ctx->iformat->long_name
                                  : (fmt.ctx->iformat->name
                                         ? fmt.ctx->iformat->name
                                         : "");
  }
  const AVCodec* codec =
      avcodec_find_decoder(stream->codecpar->codec_id);
  if (codec && codec->name) {
    out_result->codec_name = codec->name;
  } else {
    out_result->codec_name =
        avcodec_get_name(stream->codecpar->codec_id);
  }
  // Source FPS: prefer avg_frame_rate, fall back to r_frame_rate.
  AVRational fps = stream->avg_frame_rate;
  if (fps.den <= 0 || fps.num <= 0) {
    fps = stream->r_frame_rate;
  }
  std::uint32_t fps_num = 0;
  std::uint32_t fps_den = 0;
  if (rational_to_fps(fps, &fps_num, &fps_den)) {
    out_result->source_fps_num = fps_num;
    out_result->source_fps_den = fps_den;
  }
  // Duration: prefer stream duration in stream timebase, fall back to
  // format duration in AV_TIME_BASE units.
  if (stream->duration > 0 && stream->time_base.num > 0) {
    if (stream->time_base.den <= 0) {
      return false;
    }
    out_result->duration_seconds =
        static_cast<double>(stream->duration) *
        av_q2d(stream->time_base);
  } else if (fmt.ctx->duration > 0) {
    out_result->duration_seconds =
        static_cast<double>(fmt.ctx->duration) /
        static_cast<double>(AV_TIME_BASE);
  }
  if (fmt.ctx->start_time != AV_NOPTS_VALUE) {
    out_result->start_time_units = fmt.ctx->start_time;
  }
  return true;
}

}  // namespace

bool is_supported_image_extension(const char* extension) {
  if (!extension || !*extension) {
    return false;
  }
  // Allow leading dot or no leading dot.
  std::string ext(extension);
  if (!ext.empty() && ext[0] == '.') {
    ext.erase(0u, 1u);
  }
  if (ext.empty()) {
    return false;
  }
  return ff_guess_image_extension(to_lower_copy(ext));
}

bool path_has_supported_image_extension(const std::string& path) {
  if (path.empty()) {
    return false;
  }
  const std::string filename =
      fs::path(path).filename().string();
  if (filename.empty()) {
    return false;
  }
  const std::string extension = read_extension(filename);
  if (extension.size() < 2u) {
    return false;
  }
  return ff_guess_image_extension(to_lower_copy(extension.substr(1u)));
}

bool filename_is_numbered_sequence_pattern(const std::string& path) {
  if (path.empty()) {
    return false;
  }
  return av_filename_number_test(path.c_str()) != 0;
}

MediaProbeResult probe_media_file(const std::string& path) {
  init_ffmpeg_once();
  MediaProbeResult result;
  if (path.empty()) {
    return result;
  }
  std::error_code ec;
  if (!fs::is_regular_file(path, ec) || ec) {
    ENGINE_LOG_WARN(
        "MediaProbe::probe_media_file - missing file path=%s",
        path.c_str());
    return result;
  }
  FfmpegFormatContext fmt;
  const int open_ret = avformat_open_input(&fmt.ctx, path.c_str(), nullptr, nullptr);
  if (open_ret < 0) {
    ENGINE_LOG_WARN(
        "MediaProbe::probe_media_file - open failed path=%s error=%s",
        path.c_str(),
        ffmpeg_error_string(open_ret).c_str());
    return result;
  }
  if (!populate_probe(fmt, &result)) {
    return result;
  }
  // Classify the probe: image2 demuxer + single stream + no FPS + single
  // visible frame is a static image. Image sequences are detected when the
  // resolved family expands to more than one file.
  const bool is_image2 = fmt.ctx->iformat &&
                         fmt.ctx->iformat->name &&
                         std::strcmp(fmt.ctx->iformat->name, "image2") == 0;
  if (is_image2 || path_has_supported_image_extension(path)) {
    const ImageSequenceExpandResult expand_result =
        expand_sequence_from_file_detailed(path, &result.sequence);
    if (expand_result == ImageSequenceExpandResult::Sequence) {
      result.kind = MediaProbeKind::ImageSequence;
    } else if (expand_result == ImageSequenceExpandResult::InvalidSequence ||
               expand_result == ImageSequenceExpandResult::DecodeFailed) {
      ENGINE_LOG_WARN(
          "MediaProbe::probe_media_file - rejected numbered image source path=%s expand_result=%d",
          path.c_str(),
          static_cast<int>(expand_result));
      return MediaProbeResult{};
    } else {
      ImageRgba8 sample;
      if (read_image_rgba8(path.c_str(), &sample) && sample.width > 0 &&
          sample.height > 0) {
        result.width = static_cast<std::uint32_t>(sample.width);
        result.height = static_cast<std::uint32_t>(sample.height);
        result.kind = MediaProbeKind::StaticImage;
        result.stream_index = 0;
      }
    }
  } else {
    // Video path: keep the probed metadata as-is. Phase 4's exit criteria
    // only require that videos classify as Video with a non-zero FPS and
    // duration when those fields are present in the container.
    if (result.source_fps_num == 0u || result.source_fps_den == 0u) {
      // Some formats report 0 FPS until frames are read; not a failure.
    }
    result.kind = MediaProbeKind::Video;
  }
  ENGINE_LOG(
      "MediaProbe::probe_media_file - kind=%s path=%s size=%ux%u fps=%u/%u "
      "duration=%.3f frames=%lld stream=%lld",
      to_string(result.kind),
      path.c_str(),
      result.width,
      result.height,
      result.source_fps_num,
      result.source_fps_den,
      result.duration_seconds,
      static_cast<long long>(result.nb_frames),
      static_cast<long long>(result.stream_index));
  return result;
}

MediaProbeResult probe_media_bytes(
    const std::uint8_t* bytes,
    std::size_t size,
    const char* source_name_hint) {
  init_ffmpeg_once();
  MediaProbeResult result;
  if (!bytes || size == 0u) {
    return result;
  }
  MemoryInput input{bytes, size, 0u};
  constexpr int kBufferSize = 4096;
  // The buffer is owned by the avio context once avio_alloc_context stores
  // it; we hand ownership to FfmpegCustomIO and never free it manually.
  std::uint8_t* io_buffer =
      static_cast<std::uint8_t*>(av_malloc(kBufferSize));
  if (!io_buffer) {
    return result;
  }
  FfmpegCustomIO custom_io;
  custom_io.ctx = avio_alloc_context(
      io_buffer, kBufferSize, 0, &input, &memory_read_packet, nullptr,
      &memory_seek);
  if (!custom_io.ctx) {
    // custom_io.ctx is null; FfmpegCustomIO destructor will be a no-op.
    // Free the buffer directly since no one else owns it.
    av_free(io_buffer);
    return result;
  }
  FfmpegFormatContext fmt;
  fmt.ctx = avformat_alloc_context();
  if (!fmt.ctx) {
    // Fmt is empty; FfmpegFormatContext destructor will be a no-op.
    // FfmpegCustomIO destructor will free the avio + buffer.
    return result;
  }
  fmt.ctx->pb = custom_io.ctx;
  // avformat_open_input sets AVFMT_FLAG_CUSTOM_IO when pb is set; we set
  // it explicitly so cleanup code does not depend on that side effect.
  fmt.ctx->flags |= AVFMT_FLAG_CUSTOM_IO;
  const char* probe_name =
      (source_name_hint && *source_name_hint) ? source_name_hint : "<memory>";
  const int open_ret = avformat_open_input(
      &fmt.ctx, probe_name, nullptr, nullptr);
  if (open_ret < 0) {
    ENGINE_LOG_WARN(
        "MediaProbe::probe_media_bytes - open failed source=%s size=%zu error=%s",
        probe_name,
        size,
        ffmpeg_error_string(open_ret).c_str());
    // fmt.ctx is now NULL (avformat_open_input sets *ps to NULL on failure);
    // FfmpegFormatContext destructor is a no-op. FfmpegCustomIO destructor
    // still owns the avio and its buffer.
    return result;
  }
  if (!populate_probe(fmt, &result)) {
    // FfmpegFormatContext destructor calls avformat_close_input which
    // does NOT free the avio for custom IO. FfmpegCustomIO destructor
    // still owns the avio + buffer.
    return result;
  }
  // Classification for the in-memory path: the image2 demuxer requires a
  // file extension to identify image payloads from a custom IO context, so
  // also fall back on the source name hint's extension when present.
  const bool is_image2 = fmt.ctx->iformat &&
                         fmt.ctx->iformat->name &&
                         std::strcmp(fmt.ctx->iformat->name, "image2") == 0;
  const bool hint_image_ext =
      probe_name && *probe_name &&
      path_has_supported_image_extension(probe_name);
  if (is_image2 || hint_image_ext) {
    // The memory path can probe a single frame's metadata; we treat the
    // buffer as a static image (one frame). Sequence detection requires a
    // filesystem path and is the caller's responsibility.
    result.kind = MediaProbeKind::StaticImage;
  } else {
    result.kind = MediaProbeKind::Video;
  }
  ENGINE_LOG(
      "MediaProbe::probe_media_bytes - kind=%s source=%s size=%zu dims=%ux%u fps=%u/%u",
      to_string(result.kind),
      probe_name,
      size,
      result.width,
      result.height,
      result.source_fps_num,
      result.source_fps_den);
  return result;
}

}  // namespace AnimationAPP
