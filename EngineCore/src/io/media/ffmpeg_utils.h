#pragma once

#include <mutex>
#include <string>

extern "C" {
#include <libavutil/error.h>
#include <libavutil/log.h>
}

namespace AnimationAPP::ffmpeg_utils {

inline void init_once() {
  static std::once_flag flag;
  std::call_once(flag, []() { av_log_set_level(AV_LOG_ERROR); });
}

inline std::string error_string(int error_code) {
  char buffer[AV_ERROR_MAX_STRING_SIZE] = {};
  if (av_strerror(error_code, buffer, sizeof(buffer)) < 0) {
    return std::to_string(error_code);
  }
  return buffer;
}

}  // namespace AnimationAPP::ffmpeg_utils
