#include "io/media/image_sequence_source.h"

#include "io/media/media_importer.h"
#include "io/media/media_probe.h"
#include "common/log.h"
#include "common/utilities.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
}

namespace fs = std::filesystem;

namespace AnimationAPP {

namespace {

bool is_digit_byte(char c) {
  return c >= '0' && c <= '9';
}

std::string read_extension(const std::string& filename) {
  const std::size_t dot = filename.find_last_of('.');
  if (dot == std::string::npos || dot + 1u >= filename.size()) {
    return std::string();
  }
  return filename.substr(dot);
}

bool ff_guess_image_filename(const std::string& filename) {
  const std::string extension = read_extension(filename);
  return !extension.empty() && is_supported_image_extension(extension.c_str());
}

AssetFileRevision read_file_revision(const fs::path& path) {
  AssetFileRevision rev;
  std::error_code ec;
  if (!fs::is_regular_file(path, ec) || ec) {
    return rev;
  }
  const auto size = fs::file_size(path, ec);
  if (ec) {
    return rev;
  }
  const auto mtime = fs::last_write_time(path, ec);
  if (ec) {
    return rev;
  }
  rev.valid = true;
  rev.size_bytes = static_cast<std::uint64_t>(size);
  rev.mtime_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     mtime.time_since_epoch())
                     .count();
  return rev;
}

}  // namespace

std::string SequencePattern::toFfmpegPattern() const {
  if (!isValid()) {
    return std::string();
  }
  if (padding > 32u) {
    return std::string();
  }
  char format_buffer[256] = {};
  std::snprintf(format_buffer, sizeof(format_buffer), "%%0%ud%s",
                static_cast<unsigned>(padding), suffix.c_str());
  return prefix + std::string(format_buffer) + extension;
}

std::string SequencePattern::toDisplayString() const {
  if (!isValid()) {
    return std::string();
  }
  if (padding > 32u) {
    return std::string();
  }
  char format_buffer[256] = {};
  std::snprintf(format_buffer, sizeof(format_buffer), "%%0%uld%s",
                static_cast<unsigned>(padding), suffix.c_str());
  char buffer[256] = {};
  std::snprintf(buffer, sizeof(buffer), format_buffer,
                static_cast<long long>(first_index));
  return prefix + std::string(buffer) + extension;
}

bool detect_numbered_frame(
    const std::string& filename,
    SequencePattern* out_pattern,
    std::int64_t* out_index) {
  if (filename.empty()) {
    return false;
  }
  const std::string extension = read_extension(filename);
  if (extension.empty()) {
    return false;
  }
  const std::size_t stem_end = filename.size() - extension.size();
  if (stem_end == 0u) {
    return false;
  }
  // Find the LAST contiguous run of digits in the stem. The run may be
  // anywhere inside the stem; the characters between the run and the
  // extension become the suffix.
  std::size_t run_end = 0u;
  std::size_t run_start = 0u;
  std::size_t scan = 0u;
  while (scan < stem_end) {
    if (is_digit_byte(filename[scan])) {
      const std::size_t block_start = scan;
      while (scan < stem_end && is_digit_byte(filename[scan])) {
        ++scan;
      }
      run_start = block_start;
      run_end = scan;
    } else {
      ++scan;
    }
  }
  if (run_start == run_end) {
    return false;
  }
  // Reject a run that consumes the entire stem; "123.png" is just a digit
  // filename, not a numbered sequence. We want a real prefix or suffix.
  if (run_start == 0u && run_end == stem_end) {
    return false;
  }
  const std::size_t numeric_length = run_end - run_start;
  if (numeric_length == 0u || numeric_length > 32u) {
    return false;
  }
  std::string numeric_run = filename.substr(run_start, numeric_length);
  // Strip leading zeros while keeping at least one digit.
  std::size_t first_nonzero = 0u;
  while (first_nonzero + 1u < numeric_run.size() &&
         numeric_run[first_nonzero] == '0') {
    ++first_nonzero;
  }
  numeric_run = numeric_run.substr(first_nonzero);
  long long parsed = 0;
  try {
    parsed = std::stoll(numeric_run);
  } catch (...) {
    return false;
  }
  if (out_pattern) {
    out_pattern->prefix = filename.substr(0u, run_start);
    out_pattern->suffix = filename.substr(run_end, stem_end - run_end);
    out_pattern->extension = extension;
    out_pattern->padding = static_cast<std::uint32_t>(numeric_length);
    out_pattern->first_index = parsed;
    out_pattern->last_index = parsed;
  }
  if (out_index) {
    *out_index = parsed;
  }
  return true;
}

bool filename_is_supported_still_image(const std::string& filename) {
  if (filename.empty()) {
    return false;
  }
  return ff_guess_image_filename(filename);
}

std::vector<ImageSequenceSource> scan_folder_sequences(
    const std::string& folder_path) {
  std::vector<ImageSequenceSource> result;
  if (folder_path.empty()) {
    return result;
  }
  std::error_code ec;
  const fs::path folder = fs::path(folder_path);
  if (!fs::is_directory(folder, ec) || ec) {
    return result;
  }
  // Bucket filenames by pattern signature (prefix+suffix+extension+padding)
  // so we can group siblings later.
  struct Bucket {
    SequencePattern template_pattern;
    std::vector<std::pair<std::int64_t, std::string>> items;
  };
  std::vector<Bucket> buckets;
  fs::directory_iterator iter(folder, ec);
  if (ec) {
    return result;
  }
  for (const auto& entry : iter) {
    std::error_code local_ec;
    if (!entry.is_regular_file(local_ec) || local_ec) {
      continue;
    }
    const std::string filename = entry.path().filename().string();
    if (!ff_guess_image_filename(filename)) {
      continue;
    }
    SequencePattern pattern;
    std::int64_t index = 0;
    if (!detect_numbered_frame(filename, &pattern, &index)) {
      continue;
    }
    if (!pattern.isValid()) {
      continue;
    }
    bool placed = false;
    for (auto& bucket : buckets) {
      if (bucket.template_pattern.prefix == pattern.prefix &&
          bucket.template_pattern.suffix == pattern.suffix &&
          bucket.template_pattern.extension == pattern.extension &&
          bucket.template_pattern.padding == pattern.padding) {
        bucket.items.push_back(
            {index, entry.path().lexically_normal().string()});
        placed = true;
        break;
      }
    }
    if (!placed) {
      Bucket new_bucket;
      new_bucket.template_pattern = pattern;
      new_bucket.items.push_back(
          {index, entry.path().lexically_normal().string()});
      buckets.push_back(std::move(new_bucket));
    }
  }
  for (const auto& bucket : buckets) {
    if (bucket.items.size() < 2u) {
      // Phase 4 only groups true sequences; a single numbered image is
      // treated as a static image by the caller.
      continue;
    }
    std::vector<std::pair<std::int64_t, std::string>> sorted_items =
        bucket.items;
    std::sort(sorted_items.begin(), sorted_items.end(),
              [](const auto& lhs, const auto& rhs) {
                return lhs.first < rhs.first;
              });
    bool has_gap = false;
    for (std::size_t i = 1u; i < sorted_items.size(); ++i) {
      if (sorted_items[i].first != sorted_items[i - 1u].first + 1) {
        has_gap = true;
        break;
      }
    }
    if (has_gap) {
      continue;
    }
    if (sorted_items.size() < 2u) {
      continue;
    }
    ImageSequenceSource source;
    source.folder_path = folder.lexically_normal().string();
    source.pattern = bucket.template_pattern;
    source.pattern.first_index = sorted_items.front().first;
    source.pattern.last_index = sorted_items.back().first;
    source.entries.reserve(sorted_items.size());
    for (const auto& item : sorted_items) {
      const fs::path file_path(item.second);
      const AssetFileRevision rev = read_file_revision(file_path);
      ImageSequenceEntry entry;
      entry.index = item.first;
      entry.path = item.second;
      entry.size_bytes = rev.size_bytes;
      entry.mtime_ns = rev.mtime_ns;
      source.entries.push_back(std::move(entry));
    }
    ImageRgba8 sample;
    if (!read_image_rgba8(source.entries.front().path.c_str(), &sample)) {
      continue;
    }
    if (sample.width <= 0 || sample.height <= 0) {
      continue;
    }
    source.width = static_cast<std::uint32_t>(sample.width);
    source.height = static_cast<std::uint32_t>(sample.height);
    if (!source.isValid()) {
      continue;
    }
    result.push_back(std::move(source));
  }
  return result;
}

}  // namespace AnimationAPP
