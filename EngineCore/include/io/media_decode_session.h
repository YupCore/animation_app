#pragma once

#include "io/image_sequence_source.h"
#include "io/media_decoder.h"

#include <cstdint>
#include <memory>
#include <string>

namespace AnimationAPP {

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
  double last_decode_millis = 0.0;
  double last_requested_seconds = 0.0;
  double last_resolved_seconds = 0.0;
  std::int64_t last_resolved_frame_index = -1;
  std::uint32_t last_decoded_frame_count = 0u;
  std::uint32_t last_converted_frame_count = 0u;
  bool last_seek_performed = false;
};

// Decode one requested frame from a numbered image sequence by absolute source
// frame index. The caller is expected to pass the numeric frame index stored in
// ImageSequenceEntry::index rather than a zero-based offset.
bool read_image_sequence_frame_rgba8(
    const ImageSequenceSource& source,
    std::int64_t source_frame_index,
    ImageRgba8* out_image);

// Stateful video decode owner for imported media. It keeps FFmpeg decoder
// state, prefers hardware-backed decode when the pinned build and current
// machine support it, and falls back to software decode when hardware device
// creation fails.
class MediaDecodeSession {
 public:
  MediaDecodeSession();
  ~MediaDecodeSession();

  MediaDecodeSession(MediaDecodeSession&&) noexcept;
  MediaDecodeSession& operator=(MediaDecodeSession&&) noexcept;

  MediaDecodeSession(const MediaDecodeSession&) = delete;
  MediaDecodeSession& operator=(const MediaDecodeSession&) = delete;

  bool openVideoFile(const std::string& path, std::int64_t stream_index = -1);
  bool decodeFrameAtSeconds(double seconds, ImageRgba8* out_image);
  bool decodeFrameAtIndex(std::int64_t source_frame_index, ImageRgba8* out_image);

  void reset();
  bool isOpen() const;
  const MediaDecodeSessionInfo& info() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

}  // namespace AnimationAPP
