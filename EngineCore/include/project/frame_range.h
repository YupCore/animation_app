#pragma once

#include "project/frame_time.h"

#include <cstdint>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct FrameRange {
  friend zpp::serializer::access;

  std::int64_t start_frame = 0;
  std::int64_t end_frame_exclusive = 1;

  bool contains(FrameTime frame) const {
    const std::int64_t frame_units = frame.to_frame_units();
    const std::int64_t start_units =
        start_frame * static_cast<std::int64_t>(FrameTime::kSubframeResolution);
    const std::int64_t end_units =
        end_frame_exclusive *
        static_cast<std::int64_t>(FrameTime::kSubframeResolution);
    return frame_units >= start_units && frame_units < end_units;
  }

  bool is_valid() const {
    return end_frame_exclusive > start_frame;
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.start_frame, self.end_frame_exclusive);
  }
};

}  // namespace AnimationAPP
