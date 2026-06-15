#include "io/media/media_decode_session.h"

#include "rendering/render_debug.h"
#include "io/media/ffmpeg_utils.h"
#include "io/media/codec_capability_probe.h"
#include "common/log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/error.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libavutil/rational.h>
}

namespace AnimationAPP {

namespace {

using FfmpegFormatContext = ffmpeg_utils::FfmpegInputFormatContext;
using FfmpegCodecContext = ffmpeg_utils::FfmpegCodecContext;
using FfmpegPacket = ffmpeg_utils::FfmpegPacket;
using FfmpegFrame = ffmpeg_utils::FfmpegFrame;
using FfmpegBufferRef = ffmpeg_utils::FfmpegBufferRef;

std::shared_ptr<void> retain_av_frame(const AVFrame& frame) {
  AVFrame* clone = av_frame_clone(&frame);
  if (!clone) {
    return {};
  }
  return std::shared_ptr<void>(clone, [](void* ptr) {
    AVFrame* owned = static_cast<AVFrame*>(ptr);
    av_frame_free(&owned);
  });
}

struct VideoFrameCache {
  bool valid = false;
  std::shared_ptr<const DecodedVideoFrame> frame;
  double seconds = 0.0;
  std::int64_t frame_index = -1;

  void clear() {
    valid = false;
    frame.reset();
    seconds = 0.0;
    frame_index = -1;
  }
};

struct HwBackendCandidate {
  MediaDecodeBackend backend = MediaDecodeBackend::None;
  AVHWDeviceType device_type = AV_HWDEVICE_TYPE_NONE;
  const char* device_name = nullptr;
};

const std::vector<HwBackendCandidate>& hw_backend_candidates() {
  static const std::vector<HwBackendCandidate> candidates = {
      {MediaDecodeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA, nullptr},
      {MediaDecodeBackend::D3D12VA, AV_HWDEVICE_TYPE_D3D12VA, nullptr},
      {MediaDecodeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA, nullptr},
      {MediaDecodeBackend::DXVA2, AV_HWDEVICE_TYPE_DXVA2, nullptr},
      {MediaDecodeBackend::QSV, AV_HWDEVICE_TYPE_QSV, "auto"},
  };
  return candidates;
}

media::DecodeBackend capability_backend_for_decode_backend(
    MediaDecodeBackend backend) {
  switch (backend) {
    case MediaDecodeBackend::D3D11VA:
      return media::DecodeBackend::D3D11VA;
    case MediaDecodeBackend::D3D12VA:
      return media::DecodeBackend::D3D12VA;
    case MediaDecodeBackend::DXVA2:
      return media::DecodeBackend::DXVA2;
    case MediaDecodeBackend::QSV:
      return media::DecodeBackend::QSV;
    case MediaDecodeBackend::CUDA:
      return media::DecodeBackend::CUDA;
    case MediaDecodeBackend::None:
    case MediaDecodeBackend::Software:
      return media::DecodeBackend::None;
  }
  return media::DecodeBackend::None;
}

const char* generic_decoder_name_for_codec(media::CodecId codec_id) {
  switch (codec_id) {
    case media::CodecId::H264:
      return "h264";
    case media::CodecId::HEVC:
      return "hevc";
    case media::CodecId::VP8:
      return "vp8";
    case media::CodecId::VP9:
      return "vp9";
    case media::CodecId::AV1:
      return "av1";
    case media::CodecId::None:
      return nullptr;
  }
  return nullptr;
}

const char* qsv_decoder_name_for_codec(media::CodecId codec_id) {
  switch (codec_id) {
    case media::CodecId::H264:
      return "h264_qsv";
    case media::CodecId::HEVC:
      return "hevc_qsv";
    case media::CodecId::VP8:
      return "vp8_qsv";
    case media::CodecId::VP9:
      return "vp9_qsv";
    case media::CodecId::AV1:
      return "av1_qsv";
    case media::CodecId::None:
      return nullptr;
  }
  return nullptr;
}

const char* cuvid_decoder_name_for_codec(media::CodecId codec_id) {
  switch (codec_id) {
    case media::CodecId::H264:
      return "h264_cuvid";
    case media::CodecId::HEVC:
      return "hevc_cuvid";
    case media::CodecId::VP8:
      return "vp8_cuvid";
    case media::CodecId::VP9:
      return "vp9_cuvid";
    case media::CodecId::AV1:
      return "av1_cuvid";
    case media::CodecId::None:
      return nullptr;
  }
  return nullptr;
}

std::vector<const AVCodec*> decoder_candidates_for_backend(
    media::CodecId codec_id,
    MediaDecodeBackend backend) {
  std::vector<const AVCodec*> candidates;
  const auto try_add_by_name = [&](const char* decoder_name) {
    if (!decoder_name) {
      return;
    }
    const AVCodec* decoder = avcodec_find_decoder_by_name(decoder_name);
    if (!decoder) {
      return;
    }
    if (std::find(candidates.begin(), candidates.end(), decoder) ==
        candidates.end()) {
      candidates.push_back(decoder);
    }
  };

  switch (backend) {
    case MediaDecodeBackend::QSV:
      try_add_by_name(qsv_decoder_name_for_codec(codec_id));
      break;
    case MediaDecodeBackend::CUDA:
      try_add_by_name(generic_decoder_name_for_codec(codec_id));
      try_add_by_name(cuvid_decoder_name_for_codec(codec_id));
      break;
    case MediaDecodeBackend::D3D11VA:
    case MediaDecodeBackend::D3D12VA:
    case MediaDecodeBackend::DXVA2:
      try_add_by_name(generic_decoder_name_for_codec(codec_id));
      break;
    case MediaDecodeBackend::None:
    case MediaDecodeBackend::Software:
      break;
  }

  if (candidates.empty()) {
    if (const AVCodecID av_codec_id = ffmpeg_utils::to_av_codec_id(codec_id);
        av_codec_id != AV_CODEC_ID_NONE) {
      if (const AVCodec* decoder = avcodec_find_decoder(av_codec_id)) {
        candidates.push_back(decoder);
      }
    }
  }
  return candidates;
}

bool has_backend(
    const std::vector<HwBackendCandidate>& candidates,
    MediaDecodeBackend backend) {
  return std::any_of(
      candidates.begin(),
      candidates.end(),
      [&](const HwBackendCandidate& candidate) {
        return candidate.backend == backend;
      });
}

std::vector<MediaDecodeBackend> preferred_hw_backend_order(
    media::CodecId codec_id) {
  switch (codec_id) {
    case media::CodecId::VP8:
      return {
          MediaDecodeBackend::CUDA,
          MediaDecodeBackend::D3D12VA,
          MediaDecodeBackend::D3D11VA,
          MediaDecodeBackend::DXVA2,
          MediaDecodeBackend::QSV,
      };
    case media::CodecId::H264:
    case media::CodecId::HEVC:
    case media::CodecId::VP9:
    case media::CodecId::AV1:
    case media::CodecId::None:
    default:
      return {
          MediaDecodeBackend::CUDA,
          MediaDecodeBackend::D3D12VA,
          MediaDecodeBackend::D3D11VA,
          MediaDecodeBackend::DXVA2,
          MediaDecodeBackend::QSV,
      };
  }
}

std::vector<HwBackendCandidate> ordered_hw_backend_candidates(
    const media::HardwareCapabilities* hardware_caps,
    media::CodecId codec_id) {
  const std::vector<HwBackendCandidate>& defaults = hw_backend_candidates();
  const std::vector<MediaDecodeBackend> preference =
      preferred_hw_backend_order(codec_id);
  if (!hardware_caps || codec_id == media::CodecId::None) {
    return defaults;
  }

  bool has_rows_for_codec = false;
  std::vector<media::DecodeBackend> supported_backends;
  for (const media::DecodeCapability& cap : hardware_caps->decode) {
    if (cap.codec_id != codec_id) {
      continue;
    }
    has_rows_for_codec = true;
    if (cap.supported &&
        std::find(
            supported_backends.begin(),
            supported_backends.end(),
            cap.backend) == supported_backends.end()) {
      supported_backends.push_back(cap.backend);
    }
  }
  if (!has_rows_for_codec) {
    return defaults;
  }

  std::vector<HwBackendCandidate> ordered;
  ordered.reserve(defaults.size());
  for (const MediaDecodeBackend backend : preference) {
    const media::DecodeBackend capability_backend =
        capability_backend_for_decode_backend(backend);
    if (std::find(
            supported_backends.begin(),
            supported_backends.end(),
            capability_backend) == supported_backends.end()) {
      continue;
    }
    for (const HwBackendCandidate& candidate : defaults) {
      if (candidate.backend == backend) {
        ordered.push_back(candidate);
        break;
      }
    }
  }
  for (const HwBackendCandidate& candidate : defaults) {
    if (!has_backend(ordered, candidate.backend)) {
      ordered.push_back(candidate);
    }
  }
  return ordered;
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

int chroma_plane_count(AVPixelFormat format) {
  switch (format) {
    case AV_PIX_FMT_NV12:
    case AV_PIX_FMT_NV21:
    case AV_PIX_FMT_P010LE:
    case AV_PIX_FMT_P010BE:
      return 1; // single interleaved chroma plane
    case AV_PIX_FMT_YUV420P:
    case AV_PIX_FMT_YUVJ420P:
    case AV_PIX_FMT_YUVA420P:
      return 2; // separate U and V planes
    default:
      return 0;
  }
}

int yuv_sample_bytes(AVPixelFormat format) {
  switch (format) {
    case AV_PIX_FMT_P010LE:
    case AV_PIX_FMT_P010BE:
      return 2;
    default:
      return 1;
  }
}

int yuv_bits_per_sample(AVPixelFormat format) {
  switch (format) {
    case AV_PIX_FMT_P010LE:
    case AV_PIX_FMT_P010BE:
      return 10;
    default:
      return 8;
  }
}

bool yuv_is_420(AVPixelFormat format) {
  switch (format) {
    case AV_PIX_FMT_NV12:
    case AV_PIX_FMT_NV21:
    case AV_PIX_FMT_P010LE:
    case AV_PIX_FMT_P010BE:
    case AV_PIX_FMT_YUV420P:
    case AV_PIX_FMT_YUVJ420P:
    case AV_PIX_FMT_YUVA420P:
      return true;
    default:
      return false;
  }
}

MediaColorRange map_color_range(AVColorRange range) {
  return range == AVCOL_RANGE_JPEG ? MediaColorRange::Full
                                   : MediaColorRange::Limited;
}

MediaColorMatrix map_color_matrix(AVColorSpace space, AVPixelFormat format) {
  // YUVJ formats are always full-range BT.601.
  if (format == AV_PIX_FMT_YUVJ420P) {
    return MediaColorMatrix::BT601;
  }
  switch (space) {
    case AVCOL_SPC_BT470BG:
    case AVCOL_SPC_SMPTE170M:
    case AVCOL_SPC_SMPTE240M:
      return MediaColorMatrix::BT601;
    case AVCOL_SPC_BT709:
    case AVCOL_SPC_UNSPECIFIED:
    default:
      return MediaColorMatrix::BT709;
  }
}

MediaColorTransfer map_color_transfer(AVColorTransferCharacteristic trc) {
  // PQ / HLG / BT.2020 10/12 / Log are not modeled in the renderer; they
  // fall through to Unknown and pick up the sRGB inverse as a best-effort
  // default. This matches the project's "we don't model those" stance and is
  // trivially extensible by adding new enum values + shader dispatch.
  switch (trc) {
    case AVCOL_TRC_LINEAR:
      return MediaColorTransfer::Linear;
    case AVCOL_TRC_BT709:
    case AVCOL_TRC_SMPTE170M:
    case AVCOL_TRC_SMPTE240M:
      return MediaColorTransfer::Bt709;
    case AVCOL_TRC_IEC61966_2_1:
      return MediaColorTransfer::Srgb;
    case AVCOL_TRC_UNSPECIFIED:
    default:
      return MediaColorTransfer::Unknown;
  }
}

bool copy_plane_tight(
    std::vector<std::uint8_t>& out,
    std::size_t out_offset,
    const std::uint8_t* src,
    int src_stride,
    int row_bytes,
    int rows) {
  if (row_bytes < 0 || rows < 0 || src_stride < row_bytes) {
    return false;
  }
  const std::size_t total = static_cast<std::size_t>(row_bytes) *
                            static_cast<std::size_t>(rows);
  if (out.size() < out_offset + total) {
    out.resize(out_offset + total);
  }
  if (src != nullptr && row_bytes > 0 && rows > 0) {
    if (src_stride == row_bytes) {
      std::memcpy(out.data() + out_offset, src, total);
    } else {
      auto* dst = out.data() + out_offset;
      for (int row = 0; row < rows; ++row) {
        std::memcpy(
            dst + static_cast<std::size_t>(row) *
                      static_cast<std::size_t>(row_bytes),
            src + static_cast<std::size_t>(row) *
                      static_cast<std::size_t>(src_stride),
            static_cast<std::size_t>(row_bytes));
      }
    }
  } else {
    std::memset(out.data() + out_offset, 0, total);
  }
  return true;
}

bool extract_planar_frame(
    const AVFrame& source,
    AVPixelFormat format,
    DecodedVideoFrame* out) {
  if (!out) {
    return false;
  }
  const int width = source.width;
  const int height = source.height;
  if (width <= 0 || height <= 0) {
    return false;
  }
  out->width = width;
  out->height = height;
  out->source_format = static_cast<int>(format);
  out->has_yuv_planes = true;
  out->color_range = map_color_range(source.color_range);
  out->color_matrix = map_color_matrix(source.colorspace, format);
  out->color_transfer = map_color_transfer(source.color_trc);
  out->yuv_sample_bytes = yuv_sample_bytes(format);
  out->yuv_bits_per_sample = yuv_bits_per_sample(format);
  out->yuv_uv_swapped = format == AV_PIX_FMT_NV21;
  out->pixels.clear();
  out->rgba_ptr = nullptr;
  out->rgba_stride = 0;
  out->external_frame_owner.reset();
  out->plane_ptrs.fill(nullptr);
  out->plane_data.clear();
  out->plane_offsets.fill(0u);
  out->plane_strides.fill(0);
  out->plane_widths.fill(0);
  out->plane_heights.fill(0);

  const int chroma_planes = chroma_plane_count(format);
  const int horizontal_subsample = yuv_is_420(format) ? 2 : 1;
  const int vertical_subsample = yuv_is_420(format) ? 2 : 1;

  const int chroma_width = (width + horizontal_subsample - 1) / horizontal_subsample;
  const int chroma_height = (height + vertical_subsample - 1) / vertical_subsample;
  const int sample_bytes = out->yuv_sample_bytes == 2 ? 2 : 1;
  const int y_row_bytes = width * sample_bytes;
  const int planar_chroma_row_bytes = chroma_width * sample_bytes;
  const int interleaved_chroma_row_bytes = chroma_width * 2 * sample_bytes;

  out->plane_widths[0] = width;
  out->plane_heights[0] = height;
  out->plane_strides[0] = y_row_bytes;

  if (chroma_planes == 1) {
    // NV12/P010/NV21: one interleaved chroma plane of (Cb, Cr) pairs.
    out->plane_widths[1] = chroma_width;
    out->plane_heights[1] = chroma_height;
    out->plane_offsets[0] = 0u;
    if (!copy_plane_tight(
            out->plane_data,
            out->plane_offsets[0],
            source.data[0],
            source.linesize[0],
            y_row_bytes,
            height)) {
      return false;
    }
    out->plane_strides[1] = interleaved_chroma_row_bytes;
    out->plane_offsets[1] = out->plane_data.size();
    if (!copy_plane_tight(
        out->plane_data,
        out->plane_offsets[1],
        source.data[1],
        source.linesize[1],
        interleaved_chroma_row_bytes,
        chroma_height)) {
      return false;
    }
  } else {
    // YUV420P/YUVJ420P/YUVA420P: separate U and V planes.
    out->plane_widths[1] = chroma_width;
    out->plane_heights[1] = chroma_height;
    out->plane_strides[1] = planar_chroma_row_bytes;
    out->plane_widths[2] = chroma_width;
    out->plane_heights[2] = chroma_height;
    out->plane_strides[2] = planar_chroma_row_bytes;

    out->plane_offsets[0] = 0u;
    if (!copy_plane_tight(
            out->plane_data,
            out->plane_offsets[0],
            source.data[0],
            source.linesize[0],
            y_row_bytes,
            height)) {
      return false;
    }
    out->plane_offsets[1] = out->plane_data.size();
    if (!copy_plane_tight(
        out->plane_data,
        out->plane_offsets[1],
        source.data[1],
        source.linesize[1],
        planar_chroma_row_bytes,
        chroma_height)) {
      return false;
    }
    out->plane_offsets[2] = out->plane_data.size();
    if (!copy_plane_tight(
        out->plane_data,
        out->plane_offsets[2],
        source.data[2],
        source.linesize[2],
        planar_chroma_row_bytes,
        chroma_height)) {
      return false;
    }
  }
  return true;
}

bool extract_rgba_frame(
    const AVFrame& source,
    AVPixelFormat format,
    DecodedVideoFrame* out) {
  if (!out) {
    return false;
  }
  const int width = source.width;
  const int height = source.height;
  if (width <= 0 || height <= 0) {
    return false;
  }
  out->width = width;
  out->height = height;
  out->source_format = static_cast<int>(format);
  out->has_yuv_planes = false;
  out->color_range = map_color_range(source.color_range);
  out->color_matrix = map_color_matrix(source.colorspace, format);
  out->color_transfer = map_color_transfer(source.color_trc);
  out->plane_data.clear();
  out->external_frame_owner.reset();
  out->plane_ptrs.fill(nullptr);
  out->plane_offsets.fill(0u);
  out->plane_strides.fill(0);
  out->plane_widths.fill(0);
  out->plane_heights.fill(0);

  const int row_bytes = width * 4;
  if (source.linesize[0] < row_bytes) {
    return false;
  }
  out->rgba_ptr = nullptr;
  out->rgba_stride = row_bytes;
  const std::size_t total = static_cast<std::size_t>(row_bytes) *
                            static_cast<std::size_t>(height);
  out->pixels.resize(total);
  if (source.data[0] != nullptr) {
    if (source.linesize[0] == row_bytes) {
      std::memcpy(out->pixels.data(), source.data[0], total);
    } else {
      for (int row = 0; row < height; ++row) {
        std::memcpy(
            out->pixels.data() +
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(row_bytes),
            source.data[0] +
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(source.linesize[0]),
            static_cast<std::size_t>(row_bytes));
      }
    }
  } else {
    std::memset(out->pixels.data(), 0, total);
  }
  return true;
}

bool attach_planar_frame_view(
    const AVFrame& source,
    AVPixelFormat format,
    DecodedVideoFrame* out) {
  if (!out) {
    return false;
  }
  const int width = source.width;
  const int height = source.height;
  if (width <= 0 || height <= 0) {
    return false;
  }

  const int chroma_planes = chroma_plane_count(format);
  const int horizontal_subsample = yuv_is_420(format) ? 2 : 1;
  const int vertical_subsample = yuv_is_420(format) ? 2 : 1;
  const int chroma_width =
      (width + horizontal_subsample - 1) / horizontal_subsample;
  const int chroma_height =
      (height + vertical_subsample - 1) / vertical_subsample;
  const int sample_bytes = yuv_sample_bytes(format) == 2 ? 2 : 1;
  const int y_row_bytes = width * sample_bytes;
  const int planar_chroma_row_bytes = chroma_width * sample_bytes;
  const int interleaved_chroma_row_bytes = chroma_width * 2 * sample_bytes;
  if (!source.data[0] || source.linesize[0] < y_row_bytes) {
    return false;
  }
  if (chroma_planes == 1) {
    if (!source.data[1] || source.linesize[1] < interleaved_chroma_row_bytes) {
      return false;
    }
  } else if (!source.data[1] || !source.data[2] ||
             source.linesize[1] < planar_chroma_row_bytes ||
             source.linesize[2] < planar_chroma_row_bytes) {
    return false;
  }

  std::shared_ptr<void> owner = retain_av_frame(source);
  if (!owner) {
    return false;
  }

  out->width = width;
  out->height = height;
  out->source_format = static_cast<int>(format);
  out->has_yuv_planes = true;
  out->color_range = map_color_range(source.color_range);
  out->color_matrix = map_color_matrix(source.colorspace, format);
  out->color_transfer = map_color_transfer(source.color_trc);
  out->yuv_sample_bytes = sample_bytes;
  out->yuv_bits_per_sample = yuv_bits_per_sample(format);
  out->yuv_uv_swapped = format == AV_PIX_FMT_NV21;
  out->pixels.clear();
  out->rgba_ptr = nullptr;
  out->rgba_stride = 0;
  out->plane_data.clear();
  out->plane_offsets.fill(0u);
  out->plane_ptrs.fill(nullptr);
  out->plane_strides.fill(0);
  out->plane_widths.fill(0);
  out->plane_heights.fill(0);
  out->external_frame_owner = std::move(owner);

  out->plane_ptrs[0] = source.data[0];
  out->plane_strides[0] = source.linesize[0];
  out->plane_widths[0] = width;
  out->plane_heights[0] = height;
  if (chroma_planes == 1) {
    out->plane_ptrs[1] = source.data[1];
    out->plane_strides[1] = source.linesize[1];
    out->plane_widths[1] = chroma_width;
    out->plane_heights[1] = chroma_height;
  } else {
    out->plane_ptrs[1] = source.data[1];
    out->plane_ptrs[2] = source.data[2];
    out->plane_strides[1] = source.linesize[1];
    out->plane_strides[2] = source.linesize[2];
    out->plane_widths[1] = chroma_width;
    out->plane_widths[2] = chroma_width;
    out->plane_heights[1] = chroma_height;
    out->plane_heights[2] = chroma_height;
  }
  return true;
}

bool attach_rgba_frame_view(
    const AVFrame& source,
    AVPixelFormat format,
    DecodedVideoFrame* out) {
  if (!out) {
    return false;
  }
  const int width = source.width;
  const int height = source.height;
  if (width <= 0 || height <= 0) {
    return false;
  }
  const int row_bytes = width * 4;
  if (!source.data[0] || source.linesize[0] < row_bytes) {
    return false;
  }
  std::shared_ptr<void> owner = retain_av_frame(source);
  if (!owner) {
    return false;
  }
  out->width = width;
  out->height = height;
  out->source_format = static_cast<int>(format);
  out->has_yuv_planes = false;
  out->color_range = map_color_range(source.color_range);
  out->color_matrix = map_color_matrix(source.colorspace, format);
  out->color_transfer = map_color_transfer(source.color_trc);
  out->plane_data.clear();
  out->plane_offsets.fill(0u);
  out->plane_ptrs.fill(nullptr);
  out->plane_strides.fill(0);
  out->plane_widths.fill(0);
  out->plane_heights.fill(0);
  out->pixels.clear();
  out->rgba_ptr = source.data[0];
  out->rgba_stride = source.linesize[0];
  out->external_frame_owner = std::move(owner);
  return true;
}

bool materialize_owned_frame(
    const DecodedVideoFrame& source,
    DecodedVideoFrame* out) {
  if (!out) {
    return false;
  }
  DecodedVideoFrame owned = source;
  owned.external_frame_owner.reset();

  if (source.has_yuv_planes) {
    owned.plane_data.clear();
    owned.plane_ptrs.fill(nullptr);
    owned.plane_offsets.fill(0u);
    for (std::size_t plane = 0; plane < source.plane_ptrs.size(); ++plane) {
      const std::uint8_t* src = source.planeData(static_cast<int>(plane));
      const int width = source.plane_widths[plane];
      const int height = source.plane_heights[plane];
      const int stride = source.plane_strides[plane];
      if (!src || width <= 0 || height <= 0 || stride <= 0) {
        owned.plane_strides[plane] = 0;
        owned.plane_widths[plane] = 0;
        owned.plane_heights[plane] = 0;
        continue;
      }
      const int channels =
          plane == 1 && chroma_plane_count(
                            static_cast<AVPixelFormat>(source.source_format)) == 1
              ? 2
              : 1;
      const int sample_bytes = source.yuv_sample_bytes == 2 ? 2 : 1;
      const int row_bytes = width * channels * sample_bytes;
      owned.plane_offsets[plane] = owned.plane_data.size();
      owned.plane_strides[plane] = row_bytes;
      if (!copy_plane_tight(
              owned.plane_data,
              owned.plane_offsets[plane],
              src,
              stride,
              row_bytes,
              height)) {
        return false;
      }
    }
    owned.rgba_ptr = nullptr;
    owned.rgba_stride = 0;
    owned.pixels.clear();
  } else {
    const std::uint8_t* src = source.rgbaData();
    if (!src || source.width <= 0 || source.height <= 0 ||
        source.rgba_stride < source.width * 4) {
      return false;
    }
    const int row_bytes = source.width * 4;
    owned.pixels.assign(
        static_cast<std::size_t>(row_bytes) *
            static_cast<std::size_t>(source.height),
        0u);
    for (int row = 0; row < source.height; ++row) {
      std::memcpy(
          owned.pixels.data() +
              static_cast<std::size_t>(row) *
                  static_cast<std::size_t>(row_bytes),
          src + static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(source.rgba_stride),
          static_cast<std::size_t>(row_bytes));
    }
    owned.rgba_ptr = nullptr;
    owned.rgba_stride = row_bytes;
    owned.plane_data.clear();
    owned.plane_ptrs.fill(nullptr);
    owned.plane_offsets.fill(0u);
    owned.plane_strides.fill(0);
    owned.plane_widths.fill(0);
    owned.plane_heights.fill(0);
  }

  *out = std::move(owned);
  return true;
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

bool is_explicit_hardware_backend(MediaDecodeBackend backend) {
  return is_hardware_media_decode_backend(backend);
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
  FfmpegPacket pending_packet;
  FfmpegFrame decode_frame;
  FfmpegFrame transfer_frame;
  FfmpegFrame candidate_stage;
  FfmpegFrame pending_stage;
  FfmpegBufferRef hw_device_context;
  MediaDecodeSessionInfo info;
  int stream_index = -1;
  int frame_width = 0;
  int frame_height = 0;
  AVRational stream_time_base{0, 1};
  std::int64_t stream_start_pts = 0;
  AVPixelFormat selected_hw_format = AV_PIX_FMT_NONE;
  bool eof_sent = false;
  bool pending_packet_valid = false;
  std::string last_error_message;
  VideoFrameCache current_frame;
  VideoFrameCache pending_frame;
  MediaDecodeOpenOptions open_options;
  bool runtime_fallback_to_software = true;

  void reset() {
    pending_frame.clear();
    current_frame.clear();
    eof_sent = false;
    pending_packet_valid = false;
    last_error_message.clear();
    selected_hw_format = AV_PIX_FMT_NONE;
    open_options = MediaDecodeOpenOptions{};
    runtime_fallback_to_software = true;
    stream_start_pts = 0;
    stream_time_base = AVRational{0, 1};
    frame_width = 0;
    frame_height = 0;
    stream_index = -1;
    info = MediaDecodeSessionInfo{};
    hw_device_context = FfmpegBufferRef{};
    pending_stage = FfmpegFrame{};
    candidate_stage = FfmpegFrame{};
    transfer_frame = FfmpegFrame{};
    decode_frame = FfmpegFrame{};
    pending_packet = FfmpegPacket{};
    packet = FfmpegPacket{};
    codec_context = FfmpegCodecContext{};
    format_context = FfmpegFormatContext{};
  }

  bool isOpen() const {
    return format_context.ctx != nullptr && codec_context.ctx != nullptr &&
           packet.packet != nullptr && decode_frame.frame != nullptr &&
           transfer_frame.frame != nullptr && pending_packet.packet != nullptr &&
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
      const MediaDecodeOpenOptions& requested_options,
      bool allow_hardware,
      const std::string& forced_fallback_reason = std::string()) {
    MediaDecodeOpenOptions effective_options = requested_options;
    if (effective_options.preferred_backend == MediaDecodeBackend::Software) {
      allow_hardware = false;
    }
    const media::HardwareCapabilities* hardware_caps =
        effective_options.hardware_caps;
    const std::int64_t requested_stream_index = effective_options.stream_index;
    const bool allow_runtime_fallback =
        effective_options.preferred_backend == MediaDecodeBackend::None;
    reset();
    open_options = effective_options;
    runtime_fallback_to_software = allow_runtime_fallback;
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

    const media::CodecId codec_id =
        ffmpeg_utils::codec_id_from_av(stream->codecpar->codec_id);
    info.source_path = path;
    info.codec_name =
        decoder->name ? decoder->name : avcodec_get_name(stream->codecpar->codec_id);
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
    ffmpeg_utils::rational_to_uint32(
        source_fps, &info.source_fps_num, &info.source_fps_den);
    const AVCodec* software_decoder =
        avcodec_find_decoder(ffmpeg_utils::to_av_codec_id(codec_id));
    stream_index = resolved_stream_index;
    stream_time_base = stream->time_base;
    stream_start_pts =
        stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
    frame_width = stream->codecpar->width;
    frame_height = stream->codecpar->height;

    std::vector<std::string> failure_reasons;
    bool opened_codec = false;
    const bool prefer_software_first =
        effective_options.preferred_backend == MediaDecodeBackend::None &&
        codec_id == media::CodecId::VP8;
    const auto open_software_codec = [&]() -> bool {
      const AVCodec* decoder_for_software =
          software_decoder ? software_decoder : decoder;
      codec_context.reset();
      codec_context.ctx = avcodec_alloc_context3(decoder_for_software);
      if (!codec_context.ctx) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec allocation failed path=%s",
            path.c_str());
        return false;
      }
      const int params_ret =
          avcodec_parameters_to_context(codec_context.ctx, stream->codecpar);
      if (params_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec params failed path=%s error=%s",
            path.c_str(),
            ffmpeg_utils::error_string(params_ret).c_str());
        codec_context.reset();
        return false;
      }
      codec_context.ctx->pkt_timebase = stream->time_base;
      const int codec_open_ret =
          avcodec_open2(codec_context.ctx, decoder_for_software, nullptr);
      if (codec_open_ret < 0) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - software codec open failed path=%s error=%s",
            path.c_str(),
            ffmpeg_utils::error_string(codec_open_ret).c_str());
        codec_context.reset();
        return false;
      }
      info.codec_name = decoder_for_software->name
                            ? decoder_for_software->name
                            : info.codec_name;
      info.selected_backend = MediaDecodeBackend::Software;
      if (!forced_fallback_reason.empty()) {
        failure_reasons.push_back(forced_fallback_reason);
      }
      info.fallback_reason = join_failure_reasons(failure_reasons);
      selected_hw_format = AV_PIX_FMT_NONE;
      hw_device_context.reset();
      opened_codec = true;
      return true;
    };
    if (prefer_software_first) {
      (void)open_software_codec();
    }
    if (allow_hardware && !opened_codec) {
      const std::vector<HwBackendCandidate> candidates =
          ordered_hw_backend_candidates(hardware_caps, codec_id);
      std::vector<HwBackendCandidate> filtered_candidates;
      if (effective_options.preferred_backend != MediaDecodeBackend::None &&
          effective_options.preferred_backend != MediaDecodeBackend::Software) {
        for (const HwBackendCandidate& candidate : candidates) {
          if (candidate.backend == effective_options.preferred_backend) {
            filtered_candidates.push_back(candidate);
            break;
          }
        }
      } else {
        filtered_candidates = candidates;
      }
      const auto record_backend_failure =
          [&](const HwBackendCandidate& candidate, const std::string& reason) {
            const std::string backend_name =
                media_decode_backend_name(candidate.backend);
            failure_reasons.push_back(backend_name + " " + reason);
            ENGINE_LOG_WARN(
                "MediaDecodeSession::openVideoFile - backend failed path=%s codec=%s backend=%s reason=%s",
                path.c_str(),
                info.codec_name.c_str(),
                backend_name.c_str(),
                reason.c_str());
          };
      for (const HwBackendCandidate& candidate : filtered_candidates) {
        const std::vector<const AVCodec*> decoder_candidates =
            decoder_candidates_for_backend(codec_id, candidate.backend);
        bool backend_attempted = false;
        for (const AVCodec* candidate_decoder : decoder_candidates) {
          if (!candidate_decoder) {
            continue;
          }
          backend_attempted = true;
          const AVCodecHWConfig* config =
              ffmpeg_utils::find_hw_config_for_device(
                  candidate_decoder, candidate.device_type);
          if (!config) {
            record_backend_failure(
                candidate,
                std::string("decoder ") + candidate_decoder->name +
                    " does not advertise " +
                    media_decode_backend_name(candidate.backend));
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
            record_backend_failure(
                candidate,
                "device init failed: " + ffmpeg_utils::error_string(device_ret));
            continue;
          }

          FfmpegCodecContext candidate_context;
          candidate_context.ctx = avcodec_alloc_context3(candidate_decoder);
          if (!candidate_context.ctx) {
            record_backend_failure(
                candidate,
                std::string("codec allocation failed for ") +
                    candidate_decoder->name);
            continue;
          }
          const int params_ret = avcodec_parameters_to_context(
              candidate_context.ctx, stream->codecpar);
          if (params_ret < 0) {
            record_backend_failure(
                candidate,
                "codec params failed: " + ffmpeg_utils::error_string(params_ret));
            continue;
          }
          candidate_context.ctx->pkt_timebase = stream->time_base;
          selected_hw_format = config->pix_fmt;
          candidate_context.ctx->opaque = this;
          candidate_context.ctx->get_format = &Impl::get_hw_format;
          candidate_context.ctx->hw_device_ctx = av_buffer_ref(device_context.ref);
          if (!candidate_context.ctx->hw_device_ctx) {
            record_backend_failure(candidate, "device ref failed");
            continue;
          }

          const int codec_open_ret =
              avcodec_open2(candidate_context.ctx, candidate_decoder, nullptr);
          if (codec_open_ret < 0) {
            record_backend_failure(
                candidate,
                std::string("codec ") + candidate_decoder->name +
                    " open failed: " + ffmpeg_utils::error_string(codec_open_ret));
            continue;
          }

          decoder = candidate_decoder;
          codec_context = std::move(candidate_context);
          hw_device_context = std::move(device_context);
          info.codec_name = candidate_decoder->name
                                ? candidate_decoder->name
                                : info.codec_name;
          info.selected_backend = candidate.backend;
          info.fallback_reason = join_failure_reasons(failure_reasons);
          opened_codec = true;
          break;
        }
        if (!backend_attempted) {
          record_backend_failure(candidate, "no matching FFmpeg decoder found");
        }
        if (opened_codec) {
          break;
        }
      }
    }

    if (!opened_codec) {
      if (is_explicit_hardware_backend(effective_options.preferred_backend)) {
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::openVideoFile - forced backend unavailable path=%s backend=%s reason=%s",
            path.c_str(),
            media_decode_backend_name(effective_options.preferred_backend),
            join_failure_reasons(failure_reasons).c_str());
        reset();
        return false;
      }
      if (prefer_software_first) {
        reset();
        return false;
      }
      if (!open_software_codec()) {
        reset();
        return false;
      }
    }

    packet.packet = av_packet_alloc();
    pending_packet.packet = av_packet_alloc();
    decode_frame.frame = av_frame_alloc();
    transfer_frame.frame = av_frame_alloc();
    candidate_stage.frame = av_frame_alloc();
    pending_stage.frame = av_frame_alloc();
    if (!packet.packet || !pending_packet.packet || !decode_frame.frame ||
        !transfer_frame.frame ||
        !candidate_stage.frame || !pending_stage.frame) {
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
      std::shared_ptr<const DecodedVideoFrame>* out_frame) {
    if (source_frame_index < 0 || info.source_fps_num == 0u ||
        info.source_fps_den == 0u) {
      return false;
    }
    return decodeFrameAtSeconds(
        ffmpeg_utils::frame_index_to_seconds(
            source_frame_index, info.source_fps_num, info.source_fps_den),
        out_frame);
  }

  bool decodeFrameAtSeconds(
      double seconds,
      std::shared_ptr<const DecodedVideoFrame>* out_frame) {
    return decodeFrameAtSecondsInternal(seconds, out_frame, true);
  }

  bool decodeFrameAtSecondsInternal(
      double seconds,
      std::shared_ptr<const DecodedVideoFrame>* out_frame,
      bool allow_runtime_fallback) {
    if (!isOpen() || !out_frame || !std::isfinite(seconds)) {
      return false;
    }
    const auto request_start = std::chrono::steady_clock::now();
    const auto finish_wall_millis = [&]() {
      return std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - request_start)
          .count();
    };
    info.last_decoded_frame_count = 0u;
    info.last_converted_frame_count = 0u;
    info.last_seek_performed = false;
    info.last_decode_millis = 0.0;
    info.last_raw_decode_millis = 0.0;
    info.last_hw_transfer_millis = 0.0;
    info.last_materialize_millis = 0.0;
    info.last_wall_millis = 0.0;
    const double target_seconds = std::max(0.0, seconds);
    const std::int64_t target_frame_index = ffmpeg_utils::seconds_to_frame_index(
        target_seconds, info.source_fps_num, info.source_fps_den);

    if (target_frame_index >= 0 &&
        current_frame.valid &&
        current_frame.frame_index == target_frame_index) {
      *out_frame = current_frame.frame;
      info.last_requested_seconds = target_seconds;
      info.last_resolved_seconds = current_frame.seconds;
      info.last_resolved_frame_index = current_frame.frame_index;
      info.last_wall_millis = finish_wall_millis();
      return true;
    }

    const bool target_before_pending =
        pending_frame.valid &&
         ((target_frame_index >= 0 && pending_frame.frame_index >= 0)
              ? target_frame_index < pending_frame.frame_index
              : target_seconds < pending_frame.seconds - ffmpeg_utils::kTimeEpsilon);

    if (target_before_pending &&
        current_frame.valid &&
        target_seconds >= current_frame.seconds - ffmpeg_utils::kTimeEpsilon) {

          *out_frame = current_frame.frame;
          info.last_requested_seconds = target_seconds;
          info.last_resolved_seconds = current_frame.seconds;
          info.last_resolved_frame_index = current_frame.frame_index;
          info.last_wall_millis = finish_wall_millis();
          return true;
    }

    if (pending_frame.valid && !target_before_pending) {
      current_frame = std::move(pending_frame);
      pending_frame.clear();
      if (target_frame_index >= 0 &&
          current_frame.frame_index == target_frame_index) {
        *out_frame = current_frame.frame;
        info.last_requested_seconds = target_seconds;
        info.last_resolved_seconds = current_frame.seconds;
        info.last_resolved_frame_index = current_frame.frame_index;
        info.last_wall_millis = finish_wall_millis();
        return true;
      }
    }

    if (shouldSeek(target_seconds, target_frame_index) &&
        !seekToSeconds(target_seconds)) {
      return false;
    }

    DecodedVideoFrame decoded_pending;
    bool have_pending = false;
    bool have_candidate = false;
    double candidate_seconds = 0.0;
    std::int64_t candidate_frame_index = -1;
    double pending_seconds = 0.0;
    std::int64_t pending_frame_index = -1;
    double raw_decode_millis = 0.0;

    // We hold the most recently decoded AVFrame in one of two staging
    // frames so that we can extract the plane bytes only for the *final*
    // candidate and the *pending* frame, not for every intermediate
    // candidate that gets overwritten on the next receive. av_frame_move_ref
    // is zero-overhead, so the intermediate frames just hand off their
    // buffer references without copying.
    av_frame_unref(candidate_stage.frame);
    av_frame_unref(pending_stage.frame);

    while (true) {
      AVFrame* frame = nullptr;
      double frame_seconds = 0.0;
      std::int64_t frame_index = -1;
      const auto read_start = std::chrono::steady_clock::now();
      const FrameReadStatus read_status =
          readNextDecodedFrame(&frame, &frame_seconds, &frame_index);
      raw_decode_millis +=
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - read_start)
              .count();
      if (read_status == FrameReadStatus::Error) {
        decoded_pending = DecodedVideoFrame{};
        av_frame_unref(candidate_stage.frame);
        av_frame_unref(pending_stage.frame);
        if (allow_runtime_fallback &&
            fallbackToSoftware(
                "runtime " +
                std::string(media_decode_backend_name(info.selected_backend)) +
                " failure: " + last_error_message)) {
          return decodeFrameAtSecondsInternal(seconds, out_frame, false);
        }
        return false;
      }
      if (read_status == FrameReadStatus::Eof) {
        break;
      }

      if ((current_frame.valid || have_candidate) &&
          frame_seconds > target_seconds + ffmpeg_utils::kTimeEpsilon) {
        // Hand the decoded frame off to the pending stage; we'll extract
        // its plane data after the loop so we don't pay the conversion
        // cost for it more than once.
        av_frame_unref(pending_stage.frame);
        av_frame_move_ref(pending_stage.frame, frame);
        pending_seconds = frame_seconds;
        pending_frame_index = frame_index;
        have_pending = true;
        break;
      }

      // Hand the decoded frame off to the candidate stage. The previous
      // candidate must be explicitly released before av_frame_move_ref.
      av_frame_unref(candidate_stage.frame);
      av_frame_move_ref(candidate_stage.frame, frame);
      have_candidate = true;
      candidate_seconds = frame_seconds;
      candidate_frame_index = frame_index;
      if (candidate_seconds > target_seconds + ffmpeg_utils::kTimeEpsilon) {
        break;
      }
    }

    if (have_pending) {
      const bool extracted_pending =
          extractDecodedFrame(*pending_stage.frame, &decoded_pending);
      if (!extracted_pending) {
        av_frame_unref(candidate_stage.frame);
        av_frame_unref(pending_stage.frame);
        if (allow_runtime_fallback &&
            fallbackToSoftware(
                "runtime " +
                std::string(media_decode_backend_name(info.selected_backend)) +
                " failure: " + last_error_message)) {
          return decodeFrameAtSecondsInternal(seconds, out_frame, false);
        }
        return false;
      }
      pending_frame.valid = true;
      pending_frame.frame = std::make_shared<DecodedVideoFrame>(
          std::move(decoded_pending));
      pending_frame.seconds = pending_seconds;
      pending_frame.frame_index = pending_frame_index;
    } else {
      // No new pending frame this round; release any staged buffers we
      // accumulated so memory does not grow across requests.
      av_frame_unref(pending_stage.frame);
    }

    if (have_candidate) {
      DecodedVideoFrame decoded_current;
      const bool extracted_candidate =
          extractDecodedFrame(*candidate_stage.frame, &decoded_current);
      if (!extracted_candidate) {
        av_frame_unref(candidate_stage.frame);
        if (allow_runtime_fallback &&
            fallbackToSoftware(
                "runtime " +
                std::string(media_decode_backend_name(info.selected_backend)) +
                " failure: " + last_error_message)) {
          return decodeFrameAtSecondsInternal(seconds, out_frame, false);
        }
        return false;
      }
      current_frame.valid = true;
      current_frame.frame = std::make_shared<DecodedVideoFrame>(
          std::move(decoded_current));
      current_frame.seconds = candidate_seconds;
      current_frame.frame_index = candidate_frame_index;
      av_frame_unref(candidate_stage.frame);
    } else {
      av_frame_unref(candidate_stage.frame);
    }

    if (!current_frame.valid) {
      ENGINE_LOG_ERROR(
          "MediaDecodeSession::decodeFrameAtSeconds - no decodable frame path=%s target=%.6f",
          info.source_path.c_str(),
          target_seconds);
      return false;
    }

    *out_frame = current_frame.frame;
    info.last_requested_seconds = target_seconds;
    info.last_resolved_seconds = current_frame.seconds;
    info.last_resolved_frame_index = current_frame.frame_index;
    // decode_ms should reflect the exact frame batch work done inside this
    // request, not caller-side scheduling gaps between decode polls.
    info.last_raw_decode_millis = raw_decode_millis;
    info.last_decode_millis =
        info.last_raw_decode_millis +
        info.last_hw_transfer_millis +
        info.last_materialize_millis;
    info.last_wall_millis = finish_wall_millis();
    if (playback_trace_enabled()) {
      ENGINE_LOG(
          "MediaDecodeSession::decodeFrameAtSeconds - path=%s target=%.6f resolved=%.6f frame=%lld backend=%s decode_ms=%.3f raw_ms=%.3f hw_transfer_ms=%.3f materialize_ms=%.3f wall_ms=%.3f decoded=%u converted=%u seek=%d",
          info.source_path.c_str(),
          target_seconds,
          info.last_resolved_seconds,
          static_cast<long long>(info.last_resolved_frame_index),
          media_decode_backend_name(info.selected_backend),
          info.last_decode_millis,
          info.last_raw_decode_millis,
          info.last_hw_transfer_millis,
          info.last_materialize_millis,
          info.last_wall_millis,
          info.last_decoded_frame_count,
          info.last_converted_frame_count,
          info.last_seek_performed ? 1 : 0);
    }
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
             target_frame_index > ffmpeg_utils::kMaxSequentialFrameAdvance;
    }
    if (target_seconds + ffmpeg_utils::kTimeEpsilon < current_frame.seconds) {
      return true;
    }
    if (target_frame_index >= 0 && current_frame.frame_index >= 0) {
      return target_frame_index - current_frame.frame_index >
             ffmpeg_utils::kMaxSequentialFrameAdvance;
    }
    return false;
  }

  bool fallbackToSoftware(const std::string& reason) {
    // Trade-off: a transient hardware glitch blows away the current decoder
    // state (the current decoded frame, pending_frame, and any in-flight
    // GPU upload slot). We re-open the file as software and lose the
    // in-progress scrub. Acceptable because hw failures are rare and
    // graceful, and a parallel software context would be wasteful.
    if (!runtime_fallback_to_software ||
        !is_hardware_media_decode_backend(info.selected_backend)) {
      return false;
    }
    const std::string source_path = info.source_path;
    MediaDecodeOpenOptions fallback_options = open_options;
    fallback_options.stream_index = info.stream_index;
    fallback_options.preferred_backend = MediaDecodeBackend::Software;
    fallback_options.hardware_caps = nullptr;
    ENGINE_LOG_WARN(
        "MediaDecodeSession::fallbackToSoftware - reopening path=%s reason=%s",
        source_path.c_str(),
        reason.c_str());
    return openVideoFile(source_path, fallback_options, false, reason);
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
    av_frame_unref(candidate_stage.frame);
    av_frame_unref(pending_stage.frame);
    av_packet_unref(packet.packet);
    av_packet_unref(pending_packet.packet);
    pending_packet_valid = false;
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
        *out_frame_index = ffmpeg_utils::seconds_to_frame_index(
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
        if (pending_packet_valid) {
          const int retry_ret =
              avcodec_send_packet(codec_context.ctx, pending_packet.packet);
          if (retry_ret == AVERROR(EAGAIN)) {
            last_error_message =
                "decoder returned EAGAIN while retrying retained packet";
            ENGINE_LOG_ERROR(
                "MediaDecodeSession::readNextDecodedFrame - retry packet stalled path=%s",
                info.source_path.c_str());
            return FrameReadStatus::Error;
          }
          if (retry_ret < 0) {
            last_error_message =
                "send retained packet failed: " +
                ffmpeg_utils::error_string(retry_ret);
            ENGINE_LOG_ERROR(
                "MediaDecodeSession::readNextDecodedFrame - retained packet send failed path=%s error=%s",
                info.source_path.c_str(),
                ffmpeg_utils::error_string(retry_ret).c_str());
            return FrameReadStatus::Error;
          }
          av_packet_unref(pending_packet.packet);
          pending_packet_valid = false;
          break;
        }

        const int read_ret = av_read_frame(format_context.ctx, packet.packet);
        if (read_ret < 0) {
          const int flush_ret = avcodec_send_packet(codec_context.ctx, nullptr);
          if (flush_ret == AVERROR(EAGAIN)) {
            last_error_message =
                "flush requested output but receive returned EAGAIN";
            ENGINE_LOG_ERROR(
                "MediaDecodeSession::readNextDecodedFrame - flush stalled path=%s",
                info.source_path.c_str());
            return FrameReadStatus::Error;
          }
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
        if (send_ret == AVERROR(EAGAIN)) {
          av_packet_move_ref(pending_packet.packet, packet.packet);
          pending_packet_valid = true;
          break;
        }
        av_packet_unref(packet.packet);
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

  // Resolve a raw decoded AVFrame into a DecodedVideoFrame. The output keeps
  // the original FFmpeg pixel format and retains the AVFrame buffers so the
  // upload-cache shader pass can read the original planes directly. No CPU
  // color conversion, alpha-fill, or tight frame copy happens here.
  bool extractDecodedFrame(const AVFrame& frame, DecodedVideoFrame* out) {
    if (!out) {
      return false;
    }
    const bool is_hw =
        is_hardware_media_decode_backend(info.selected_backend) &&
        frame.format == selected_hw_format;
    const AVFrame* source = &frame;
    if (is_hw) {
      av_frame_unref(transfer_frame.frame);
      const auto transfer_start = std::chrono::steady_clock::now();
      const int transfer_ret =
          av_hwframe_transfer_data(transfer_frame.frame, &frame, 0);
      info.last_hw_transfer_millis +=
          std::chrono::duration<double, std::milli>(
              std::chrono::steady_clock::now() - transfer_start)
              .count();
      if (transfer_ret < 0) {
        last_error_message =
            "hw transfer failed: " + ffmpeg_utils::error_string(transfer_ret);
        ENGINE_LOG_ERROR(
            "MediaDecodeSession::extractDecodedFrame - hw transfer failed path=%s backend=%s error=%s",
            info.source_path.c_str(),
            media_decode_backend_name(info.selected_backend),
            ffmpeg_utils::error_string(transfer_ret).c_str());
        return false;
      }
      av_frame_copy_props(transfer_frame.frame, &frame);
      source = transfer_frame.frame;
    }

    const AVPixelFormat source_format =
        static_cast<AVPixelFormat>(source->format);
    if (source->width <= 0 || source->height <= 0) {
      last_error_message = "decoded frame has invalid dimensions";
      return false;
    }

    const auto materialize_start = std::chrono::steady_clock::now();
    if (chroma_plane_count(source_format) > 0) {
      if (!attach_planar_frame_view(*source, source_format, out)) {
        last_error_message = "planar frame extraction failed";
        return false;
      }
    } else {
      // The codec already produced a packed format (RGBA, BGRA, BGR0, ...).
      // Copy the bytes verbatim. If the format is not exactly RGBA, callers
      // detect it by `source_format` and can reroute through their own
      // conversion path; the renderer does not currently request such
      // codecs via the video source.
      if (!attach_rgba_frame_view(*source, source_format, out)) {
        last_error_message = "rgba frame extraction failed";
        return false;
      }
    }
    info.last_materialize_millis +=
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - materialize_start)
            .count();
    ++info.last_converted_frame_count;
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
    const MediaDecodeOpenOptions& options) {
  return m_impl->openVideoFile(path, options, true);
}

bool MediaDecodeSession::decodeFrameAtSeconds(
    double seconds,
    DecodedVideoFrame* out_frame) {
  if (!out_frame) {
    return false;
  }
  std::shared_ptr<const DecodedVideoFrame> shared_frame;
  if (!decodeFrameAtSecondsShared(seconds, &shared_frame) || !shared_frame) {
    return false;
  }
  return materialize_owned_frame(*shared_frame, out_frame);
}

bool MediaDecodeSession::decodeFrameAtIndex(
    std::int64_t source_frame_index,
    DecodedVideoFrame* out_frame) {
  if (!out_frame) {
    return false;
  }
  std::shared_ptr<const DecodedVideoFrame> shared_frame;
  if (!decodeFrameAtIndexShared(source_frame_index, &shared_frame) ||
      !shared_frame) {
    return false;
  }
  return materialize_owned_frame(*shared_frame, out_frame);
}

bool MediaDecodeSession::decodeFrameAtSecondsShared(
    double seconds,
    std::shared_ptr<const DecodedVideoFrame>* out_frame) {
  return m_impl->decodeFrameAtSeconds(seconds, out_frame);
}

bool MediaDecodeSession::decodeFrameAtIndexShared(
    std::int64_t source_frame_index,
    std::shared_ptr<const DecodedVideoFrame>* out_frame) {
  return m_impl->decodeFrameAtIndex(source_frame_index, out_frame);
}

void MediaDecodeSession::reset() { m_impl->reset(); }

bool MediaDecodeSession::isOpen() const { return m_impl->isOpen(); }

const MediaDecodeSessionInfo& MediaDecodeSession::info() const {
  return m_impl->info;
}

}  // namespace AnimationAPP
