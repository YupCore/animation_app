#pragma once

#include "io/media/media_importer.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

bool write_image_rgba8_for_test(
    std::vector<std::uint8_t>* out_bytes,
    const ImageRgba8& image,
    const char* format_hint = "png");
bool write_image_rgba8_for_test(
    const char* path,
    const ImageRgba8& image,
    const char* format_hint = "png");

} // namespace AnimationAPP
