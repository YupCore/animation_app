#pragma once

#include "io/media/image_sequence_source.h"
#include "io/media/media_importer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace AnimationAPP {

namespace media { struct HardwareCapabilities; }

enum class MediaDecodeBackend : std::uint8_t {
  None = 0u,
  Software = 1u,
  D3D11VA = 2u,
  D3D12VA = 3u,
  DXVA2 = 4u,
  QSV = 5u,
  CUDA = 6u,
};

const char* media_decode_backend_name(MediaDecodeBackend backend);
bool is_hardware_media_decode_backend(MediaDecodeBackend backend);

struct MediaDecodeOpenOptions {
  std::int64_t stream_index = -1;
  MediaDecodeBackend preferred_backend = MediaDecodeBackend::None;
  const media::HardwareCapabilities* hardware_caps = nullptr;
};

// Color range and matrix used by the decoded source. The renderer uses
// these to pick the right YUV->RGB matrix and offset in the conversion
// shader. They are best-effort hints derived from AVFrame color metadata;
// when the codec did not tag the stream they fall back to BT.709 limited
// (the typical HDTV default).
enum class MediaColorRange : std::uint8_t {
  Limited = 0u,
  Full = 1u,
};

enum class MediaColorMatrix : std::uint8_t {
  BT601 = 0u,
  BT709 = 1u,
};

// Inverse OETF the renderer should apply after the YUV->RGB matrix. The
// decode session maps ffmpeg's AVColorTransferCharacteristic onto this enum
// and forwards it to the NV12 conversion shader, so the stored RGBA matches
// the linear-RGB-throughout contract used by the rest of the renderer's
// composition pipeline. Sources tagged with transfers we don't model (PQ,
// HLG, BT.2020 10/12, Log) fall through to Unknown and pick up the sRGB
// inverse as a best-effort default.
enum class MediaColorTransfer : std::uint8_t {
  Unknown = 0u,
  Linear = 1u,
  Srgb = 2u,
  Bt709 = 3u,
};

struct MediaDecodeSessionInfo {
  std::string source_path;
  std::string codec_name;
  std::int64_t stream_index = -1;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  std::uint32_t source_fps_num = 0u;
  std::uint32_t source_fps_den = 0u;
  MediaDecodeBackend selected_backend = MediaDecodeBackend::None;
  std::string fallback_reason;
  // Time spent doing the exact decode/extract batch for the last request.
  // Excludes caller-side idle time between decode polls.
  double last_decode_millis = 0.0;
  // Split of last_decode_millis. Raw decode is demux/send/receive work;
  // hardware transfer is hwframe download; materialize is CPU-side frame copy.
  double last_raw_decode_millis = 0.0;
  double last_hw_transfer_millis = 0.0;
  double last_materialize_millis = 0.0;
  // Full wall-clock time for the last request, including seeks, frame reuse,
  // and any blocking inside the decode path.
  double last_wall_millis = 0.0;
  double last_requested_seconds = 0.0;
  double last_resolved_seconds = 0.0;
  std::int64_t last_resolved_frame_index = -1;
  std::uint32_t last_decoded_frame_count = 0u;
  std::uint32_t last_converted_frame_count = 0u;
  bool last_seek_performed = false;
};

// A single decoded video frame produced by MediaDecodeSession. The struct
// holds the raw frame data as it comes out of ffmpeg without doing any CPU
// pixel conversion:
//   * For YUV planar / semi-planar sources (NV12, YUV420P, P010) the data
//     is stored as raw plane bytes, ready to be uploaded to two separate
//     GL textures for in-shader conversion to RGBA.
//   * For sources that the decoder already produced in an RGBA-equivalent
//     format the bytes live in `pixels` as a tightly packed RGBA8 buffer.
//
// Callers that need a CPU-side RGBA8 copy can use the explicit
// `decoded_frame_to_rgba8` helper (used by tests).
struct DecodedVideoFrame {
  int width = 0;
  int height = 0;
  int source_format = 0; // AVPixelFormat value, opaque to non-ffmpeg callers

  // True when `plane_data` describes YUV planes (NV12/YUV420P/P010 etc).
  // False when `pixels` holds tightly packed RGBA8 bytes.
  bool has_yuv_planes = false;
  MediaColorRange color_range = MediaColorRange::Limited;
  MediaColorMatrix color_matrix = MediaColorMatrix::BT709;
  MediaColorTransfer color_transfer = MediaColorTransfer::Unknown;

  // YUV plane data. `plane_offsets[i]` and `plane_strides[i]` describe
  // plane i. For NV12, plane 0 is Y (width x height) and plane 1 is the
  // interleaved UV plane (width/2 x height/2). For YUV420P, planes 0..2
  // are Y, U, V. `plane_data` is the owned/tight fallback. Video decode may
  // instead retain the FFmpeg frame and expose the original plane pointers.
  std::vector<std::uint8_t> plane_data;
  std::shared_ptr<void> external_frame_owner;
  std::array<const std::uint8_t*, 4> plane_ptrs{};
  std::array<std::size_t, 4> plane_offsets{};
  std::array<int, 4> plane_strides{};
  std::array<int, 4> plane_widths{};
  std::array<int, 4> plane_heights{};
  int yuv_sample_bytes = 1;
  int yuv_bits_per_sample = 8;
  bool yuv_uv_swapped = false;

  // RGBA8 fallback path used when the source format is already RGBA-like.
  std::vector<std::uint8_t> pixels;
  const std::uint8_t* rgba_ptr = nullptr;
  int rgba_stride = 0;

  const std::uint8_t* planeData(int plane) const {
    if (plane < 0 || plane >= static_cast<int>(plane_ptrs.size())) {
      return nullptr;
    }
    if (plane_ptrs[static_cast<std::size_t>(plane)]) {
      return plane_ptrs[static_cast<std::size_t>(plane)];
    }
    const std::size_t offset = plane_offsets[static_cast<std::size_t>(plane)];
    return offset < plane_data.size() ? plane_data.data() + offset : nullptr;
  }

  const std::uint8_t* rgbaData() const {
    return rgba_ptr ? rgba_ptr : pixels.data();
  }

  std::size_t payloadByteSize() const {
    if (!plane_data.empty()) {
      return plane_data.size();
    }
    if (!pixels.empty()) {
      return pixels.size();
    }
    std::size_t total = 0u;
    if (has_yuv_planes) {
      for (std::size_t plane = 0; plane < plane_ptrs.size(); ++plane) {
        if (plane_ptrs[plane] && plane_strides[plane] > 0 &&
            plane_heights[plane] > 0) {
          total += static_cast<std::size_t>(plane_strides[plane]) *
                   static_cast<std::size_t>(plane_heights[plane]);
        }
      }
    } else if (rgba_ptr && rgba_stride > 0 && height > 0) {
      total = static_cast<std::size_t>(rgba_stride) *
              static_cast<std::size_t>(height);
    }
    return total;
  }
};

// Read one numbered image-sequence frame as RGBA8 into `out_image`.
bool read_image_sequence_frame_rgba8(
    const ImageSequenceSource& source,
    std::int64_t source_frame_index,
    ImageRgba8* out_image);

// Stateful video decode owner for imported media. It keeps FFmpeg decoder
// state, prefers hardware-backed decode when the pinned build and current
// machine support it, and falls back to software decode when hardware device
// creation fails.
//
// Decoded frames are returned as DecodedVideoFrame (raw plane bytes for
// YUV sources). Color conversion to RGBA happens later in the upload cache
// via a fragment shader, not in the decode session.
class MediaDecodeSession {
 public:
  MediaDecodeSession();
  ~MediaDecodeSession();

  MediaDecodeSession(MediaDecodeSession&&) noexcept;
  MediaDecodeSession& operator=(MediaDecodeSession&&) noexcept;

  MediaDecodeSession(const MediaDecodeSession&) = delete;
  MediaDecodeSession& operator=(const MediaDecodeSession&) = delete;

  bool openVideoFile(
      const std::string& path,
      const MediaDecodeOpenOptions& options = {});
  bool decodeFrameAtSeconds(double seconds, DecodedVideoFrame* out_frame);
  bool decodeFrameAtIndex(std::int64_t source_frame_index, DecodedVideoFrame* out_frame);
  bool decodeFrameAtSecondsShared(
      double seconds,
      std::shared_ptr<const DecodedVideoFrame>* out_frame);
  bool decodeFrameAtIndexShared(
      std::int64_t source_frame_index,
      std::shared_ptr<const DecodedVideoFrame>* out_frame);

  void reset();
  bool isOpen() const;
  const MediaDecodeSessionInfo& info() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace AnimationAPP
