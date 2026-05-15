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
    return frame.frame_index >= start_frame &&
           frame.frame_index < end_frame_exclusive;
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

