#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class ImageSequenceExpandResult : std::uint8_t {
  NotSequence = 0u,
  SingleFrameStill = 1u,
  Sequence = 2u,
  InvalidSequence = 3u,
  DecodeFailed = 4u,
};

// Describes the numbered-frame template for an image sequence family. Given a
// stem like "frame_0001.png" the parser fills:
//   prefix     = "frame_"
//   suffix     = ""
//   extension  = ".png"
//   padding    = 4
//   first_index = 0
//   last_index  = N - 1
//
// `first_index` and `last_index` are populated by the sequence scanner; the
// raw pattern detection only cares about the stem/padding shape.
struct SequencePattern {
  std::string prefix;
  std::string suffix;
  std::string extension;
  std::uint32_t padding = 0u;
  std::int64_t first_index = 0;
  std::int64_t last_index = 0;

  bool isValid() const {
    return !extension.empty() && padding > 0u &&
           !prefix.empty() + !suffix.empty() >= 1u;
  }

  // Render the pattern into an FFmpeg-style printf string suitable for
  // `av_get_frame_filename` and the `image2` demuxer, e.g. "frame_%04d.png".
  // Returns an empty string when the pattern is malformed.
  std::string toFfmpegPattern() const;

  // Render a short human-readable description that preserves padding width,
  // e.g. "frame_0001.png" (using first_index). Returns an empty string when
  // the pattern is malformed.
  std::string toDisplayString() const;
};

// One resolved file in a numbered sequence. `index` is the integer parsed
// from the stem; `path` is the resolved filesystem path; the timestamp and
// size mirror `AssetFileRevision` for callers that want to embed revision
// fingerprints in cache keys.
struct ImageSequenceEntry {
  std::int64_t index = 0;
  std::string path;
  std::uint64_t size_bytes = 0u;
  std::int64_t mtime_ns = 0u;
};

struct ImageSequenceSource {
  SequencePattern pattern;
  std::vector<ImageSequenceEntry> entries;
  std::string folder_path;
  std::uint32_t width = 0u;
  std::uint32_t height = 0u;
  // Default FPS used to interpret the sequence when the timeline is the
  // source of truth (MediaTimingMode::UseCompositionFps). Set by the caller;
  // the scanner does not mutate this field. The phase 4 default mirrors a
  // standard 24 fps composition rate; callers can override before persisting
  // the sequence into a MediaLayerContent.
  std::uint32_t interpret_fps_num = 24u;
  std::uint32_t interpret_fps_den = 1u;

  bool isValid() const {
    if (!pattern.isValid() || entries.empty()) {
      return false;
    }
    if (entries.size() == 1u) {
      return true;
    }
    std::int64_t previous = entries.front().index;
    for (std::size_t i = 1u; i < entries.size(); ++i) {
      const std::int64_t current = entries[i].index;
      if (current <= previous) {
        return false;
      }
      if (current - previous != 1) {
        // Phase 4 rejects gaps. A future gap-policy option can relax this.
        return false;
      }
      previous = current;
    }
    return true;
  }

  std::size_t frameCount() const { return entries.size(); }

  std::int64_t firstFrameIndex() const {
    return entries.empty() ? 0 : entries.front().index;
  }

  std::int64_t lastFrameIndex() const {
    return entries.empty() ? 0 : entries.back().index;
  }
};

// Detect the last numeric run in `filename` and split it into the parts of a
// SequencePattern. The numeric run is the rightmost contiguous run of ASCII
// digits in the stem; leading zeros determine padding. The extension (after
// the last dot) is preserved verbatim. Returns false when the file name has
// no numeric run or has an empty extension.
//
// Example: "frame_0001.png" -> prefix="frame_", padding=4, suffix="",
// extension=".png", index=1.
bool detect_numbered_frame(
    const std::string& filename,
    SequencePattern* out_pattern,
    std::int64_t* out_index);

// Given a single numbered frame on disk, expand to all siblings in the same
// folder that match the detected pattern. Sorting is by numeric index, not
// lexicographic string order. The first implementation rejects gaps in the
// numeric run; a future gap-policy flag can relax that constraint.
//
// `file_path` may be a relative or absolute path; the resolved folder and
// entries are absolute.
//
// Result meanings:
// - `NotSequence`: no numbered-family candidate was found
// - `SingleFrameStill`: numbered file exists but has no numbered siblings
// - `Sequence`: valid contiguous numbered family; `out_source` is filled
// - `InvalidSequence`: numbered-family siblings exist but the family violates
//   phase 4 rules, such as gaps
// - `DecodeFailed`: the anchor image could not be decoded for dimensions
ImageSequenceExpandResult expand_sequence_from_file_detailed(
    const std::string& file_path,
    ImageSequenceSource* out_source);

inline bool expand_sequence_from_file(
    const std::string& file_path,
    ImageSequenceSource* out_source) {
  return expand_sequence_from_file_detailed(file_path, out_source) ==
         ImageSequenceExpandResult::Sequence;
}

// Scan `folder_path` for regular files and group them into numbered
// sequences. Each returned source passes `isValid()`. Unrelated files (no
// numeric run, or numeric run not shared with any sibling) are silently
// ignored. A folder that does not exist or is not a directory returns an
// empty vector.
std::vector<ImageSequenceSource> scan_folder_sequences(
    const std::string& folder_path);

// True if `filename` looks like a still image based on its extension. The
// list is provided by FFmpeg's `image2` demuxer so it stays in sync with
// the actual build instead of a hard-coded PNG/JPEG list. The comparison is
// case-insensitive and the leading dot is optional.
bool filename_is_supported_still_image(const std::string& filename);

}  // namespace AnimationAPP
