#pragma once

#include "io/media/ffmpeg_utils.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace AnimationAPP {

class FfmpegMemoryFormat {
public:
  struct MemoryInput {
    const std::uint8_t* bytes = nullptr;
    std::size_t size = 0u;
    std::size_t offset = 0u;
  };

  FfmpegMemoryFormat() = default;
  FfmpegMemoryFormat(const FfmpegMemoryFormat&) = delete;
  FfmpegMemoryFormat& operator=(const FfmpegMemoryFormat&) = delete;
  FfmpegMemoryFormat(FfmpegMemoryFormat&& other) noexcept;
  FfmpegMemoryFormat& operator=(FfmpegMemoryFormat&& other) noexcept;
  ~FfmpegMemoryFormat();

  bool open(
      const std::uint8_t* bytes,
      std::size_t size,
      const char* source_name_hint,
      std::string* out_error);

  AVFormatContext* context() const { return m_format.ctx; }
  const std::string& sourceName() const { return m_sourceName; }

private:
  void reset();

  MemoryInput m_input;
  ffmpeg_utils::FfmpegAvioContext m_avio;
  ffmpeg_utils::FfmpegInputFormatContext m_format;
  std::string m_sourceName;
};

}  // namespace AnimationAPP
