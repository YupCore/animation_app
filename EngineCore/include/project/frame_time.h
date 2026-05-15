#pragma once

#include <cmath>
#include <cstdint>

namespace AnimationAPP {

struct FrameTime {
  std::int64_t frame_index = 0;

  static FrameTime from_seconds(
      double seconds,
      std::uint32_t fps_num,
      std::uint32_t fps_den) {
    if (fps_num == 0u || fps_den == 0u) {
      return {};
    }
    const double fps =
        static_cast<double>(fps_num) / static_cast<double>(fps_den);
    FrameTime frame;
    frame.frame_index = static_cast<std::int64_t>(std::llround(seconds * fps));
    return frame;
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
    return static_cast<double>(frame_index) / fps;
  }
};

}  // namespace AnimationAPP

