#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct ImageRgba8 {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

bool read_png_rgba8(const char* path, ImageRgba8* out_image);
bool read_png_rgba8(ImageRgba8& out_image, const char* path);
bool read_png_rgba8(
    const std::uint8_t* png_bytes,
    std::size_t png_size,
    ImageRgba8* out_image);
bool write_png_rgba8(const char* path, const ImageRgba8& image);
bool write_png_rgba8(const ImageRgba8& image, const char* path);
bool write_png_rgba8(std::vector<std::uint8_t>* out_png_bytes, const ImageRgba8& image);

} // namespace AnimationAPP
