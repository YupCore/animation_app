#pragma once

#include "io/media/image_sequence_source.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

// High-level classification for a media source. `Unknown` is set when the probe
// could not identify a usable stream; callers should treat it as a hard error.
enum class MediaProbeKind : std::uint8_t {
  Unknown = 0u,
  StaticImage = 1u,
  ImageSequence = 2u,
  Video = 3u,
  Audio = 4u,
};

inline bool is_supported_media_probe_kind(MediaProbeKind kind) {
  switch (kind) {
    case MediaProbeKind::StaticImage:
    case MediaProbeKind::ImageSequence:
    case MediaProbeKind::Video:
    case MediaProbeKind::Audio:
      return true;
    case MediaProbeKind::Unknown:
      return false;
  }
  return false;
}

// Result returned by a single media probe. The `kind` field drives how the
// caller should interpret the rest of the struct:
//   - StaticImage: one frame, `width`/`height` are populated, fps fields stay 0.
//   - ImageSequence: same as StaticImage plus `sequence.entries` filled and
//     `sequence.pattern` describing the numbered family.
//   - Video: width/height, source_fps_*, and duration fields populated.
//
// `isValid()` returns true only when `kind` is one of the three supported
// kinds. `stream_index` is the AVStream index used as the best video stream
// or selected stream for the returned source kind. For audio probes, the
// sample-rate/channel-count/audio-duration fields are populated instead of
// width/height.
struct MediaProbeResult {
  MediaProbeKind kind = MediaProbeKind::Unknown;
  std::string format_name;
  std::string codec_name;

  std::uint32_t width = 0u;
  std::uint32_t height = 0u;

  std::uint32_t source_fps_num = 0u;
  std::uint32_t source_fps_den = 0u;
  double duration_seconds = 0.0;
  std::int64_t nb_frames = 0;
  std::int64_t start_time_units = 0;
  std::int64_t stream_index = -1;
  std::int64_t audio_stream_index = -1;
  bool has_video = false;
  bool has_audio = false;
  std::uint32_t audio_sample_rate = 0u;
  std::uint32_t audio_channel_count = 0u;
  double audio_duration_seconds = 0.0;

  // Only populated when `kind == ImageSequence`. Members are empty otherwise.
  ImageSequenceSource sequence;

  bool isValid() const {
    if (!is_supported_media_probe_kind(kind)) {
      return false;
    }
    if (kind == MediaProbeKind::Audio) {
      return has_audio && audio_sample_rate > 0u && audio_channel_count > 0u;
    }
    return width > 0u && height > 0u;
  }
};

// Probe a media file at `path`. For image files, FFmpeg opens the file
// directly; for image sequences the probe is upgraded by re-running
// `expand_sequence_from_file` once the static-image kind is detected.
//
// Returns a result with `kind == MediaProbeKind::Unknown` on any failure:
// missing file, unsupported format, no usable video stream, or unreadable
// bytes. The caller is expected to surface the failure as a structured
// missing-media state.
MediaProbeResult probe_media_file(const std::string& path);

// Probe a media payload from a memory buffer. `source_name_hint` is a
// path-like name (for example "frame_0001.png") used to guide FFmpeg's
// demuxer probing. It is safe to pass nullptr, but standalone image byte
// streams may need an extension-style hint because FFmpeg's image pipe
// demuxers rely on that metadata in some builds.
MediaProbeResult probe_media_bytes(
    const std::uint8_t* bytes,
    std::size_t size,
    const char* source_name_hint);

// Returns true if `extension` (with or without leading dot) matches one of
// the still-image codecs FFmpeg's `image2` demuxer family accepts. Comparison
// is case-insensitive. Pass nullptr or an empty string to get false. The
// supported list is derived from FFmpeg's `ff_img_tags` table, not hard-coded
// in this engine.
bool is_supported_image_extension(const char* extension);

// Convenience: parse the extension from `path` (case-insensitive) and test it
// against the supported still-image list. Paths with no extension return
// false. The check never touches the filesystem.
bool path_has_supported_image_extension(const std::string& path);

// True when the file name has the printf-style `%d` / `%0nd` numbered frame
// pattern FFmpeg uses to demux image sequences. Thin wrapper over
// `av_filename_number_test`.
bool filename_is_numbered_sequence_pattern(const std::string& path);

}  // namespace AnimationAPP
