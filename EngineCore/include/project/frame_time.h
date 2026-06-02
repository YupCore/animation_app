#pragma once

#include <cmath>
#include <cstdint>

namespace AnimationAPP {

struct FrameTime {
  static constexpr std::uint32_t kSubframeResolution = 1000000u;

  std::int64_t frame_index = 0;
  std::uint32_t subframe = 0u;

  constexpr FrameTime() = default;

  constexpr explicit FrameTime(
      std::int64_t frame_index_value,
      std::uint32_t subframe_value = 0u)
      : frame_index(frame_index_value),
        subframe(subframe_value < kSubframeResolution ? subframe_value : 0u) {}

  static FrameTime from_frame_units(std::int64_t frame_units) {
    FrameTime frame;
    frame.frame_index =
        frame_units / static_cast<std::int64_t>(kSubframeResolution);
    std::int64_t remainder =
        frame_units % static_cast<std::int64_t>(kSubframeResolution);
    if (remainder < 0) {
      remainder += static_cast<std::int64_t>(kSubframeResolution);
      frame.frame_index -= 1;
    }
    frame.subframe = static_cast<std::uint32_t>(remainder);
    return frame;
  }

  static FrameTime from_frame_double(double frame_value) {
    if (!std::isfinite(frame_value)) {
      return {};
    }
    const double scaled = frame_value * static_cast<double>(kSubframeResolution);
    return from_frame_units(static_cast<std::int64_t>(std::llround(scaled)));
  }

  static FrameTime from_seconds(
      double seconds,
      std::uint32_t fps_num,
      std::uint32_t fps_den) {
    if (fps_num == 0u || fps_den == 0u) {
      return {};
    }
    const double fps =
        static_cast<double>(fps_num) / static_cast<double>(fps_den);
    return from_frame_double(seconds * fps);
  }

  std::int64_t to_frame_units() const {
    return frame_index * static_cast<std::int64_t>(kSubframeResolution) +
           static_cast<std::int64_t>(subframe);
  }

  double to_frame_double() const {
    return static_cast<double>(frame_index) +
           static_cast<double>(subframe) /
               static_cast<double>(kSubframeResolution);
  }

  bool is_frame_aligned() const {
    return subframe == 0u;
  }

  double to_seconds(std::uint32_t fps_num, std::uint32_t fps_den) const {
    if (fps_num == 0u || fps_den == 0u) {
      return 0.0;
    }
    const double fps =
        static_cast<double>(fps_num) / static_cast<double>(fps_den);
    if (fps <= 0.0) {
      return 0.0;
    }
    return to_frame_double() / fps;
  }
};

}  // namespace AnimationAPP
