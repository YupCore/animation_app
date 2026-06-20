#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct ImageRgba8 {
    int width = 0;
    int height = 0;
    // Display/storage row order (top-to-bottom), tightly packed RGBA bytes.
    std::vector<std::uint8_t> pixels;
};

inline bool image_rgba8_layout_valid(const ImageRgba8& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    return image.pixels.size() == width * height * 4u;
}

} // namespace AnimationAPP
