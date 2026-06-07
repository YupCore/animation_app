#pragma once

#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct LinearRgba16Image {
    int width = 0;
    int height = 0;
    // Raw GL row order (bottom-to-top), 4 half-float words per pixel in RGBA order.
    std::vector<std::uint16_t> pixels;
};

inline bool linear_rgba16_image_layout_valid(const LinearRgba16Image& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    return image.pixels.size() == width * height * 4u;
}

} // namespace AnimationAPP
