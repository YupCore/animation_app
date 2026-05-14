#pragma once

#include <array>
#include <cstdint>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

struct ProjectSettings {
  friend zpp::serializer::access;

  std::uint32_t width = 1920u;
  std::uint32_t height = 1080u;
  std::uint32_t fps_num = 60u;
  std::uint32_t fps_den = 1u;
  std::uint32_t duration_frames = 600u;
  std::array<float, 4> bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.width,
            self.height,
            self.fps_num,
            self.fps_den,
            self.duration_frames,
            self.bg_rgba);
  }
};

}  // namespace AnimationAPP
