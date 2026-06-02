#include "rendering/raster/paint_layer_pixel_io.h"
#include "rendering/raster/raster_tile.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/color_space.h"

#include <cstring>

namespace AnimationAPP {

namespace {
    std::uint64_t g_paintLayerGpuReadbackCount = 0u;
}

std::vector<float> srgbBytesToLinearFloats(const unsigned char* pixels, int width, int height)
{
    std::vector<float> linear(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
    for (std::size_t i = 0; i < linear.size(); i += 4) {
        linear[i + 0] = color_space::srgb_byte_to_linear_float(pixels[i + 0]);
        linear[i + 1] = color_space::srgb_byte_to_linear_float(pixels[i + 1]);
        linear[i + 2] = color_space::srgb_byte_to_linear_float(pixels[i + 2]);
        linear[i + 3] = static_cast<float>(pixels[i + 3]) / 255.0f;
    }
    return linear;
}

std::vector<unsigned char> linearFloatsToSrgbBytes(const float* pixels, int width, int height)
{
    std::vector<unsigned char> srgb(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
    for (std::size_t i = 0; i < srgb.size(); i += 4) {
        srgb[i + 0] = color_space::linear_float_to_srgb_byte(pixels[i + 0]);
        srgb[i + 1] = color_space::linear_float_to_srgb_byte(pixels[i + 1]);
        srgb[i + 2] = color_space::linear_float_to_srgb_byte(pixels[i + 2]);
        srgb[i + 3] = color_space::unorm8_from_float(pixels[i + 3]);
    }
    return srgb;
}

std::vector<float> readLinearPaintLayerPixels(const Framebuffer* source, int width, int height)
{
    const auto pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    std::vector<float> pixels(pixel_count);
    ++g_paintLayerGpuReadbackCount;
    if (!GlHelpers::readFramebufferFloatRgbaRect(*source, 0, 0, width, height, pixels.data())) {
        pixels.clear();
    }
    return pixels;
}

std::vector<float> readLinearPaintLayerPixelsRect(
    const Framebuffer* source,
    int framebuffer_width,
    int framebuffer_height,
    RasterIntRect rect)
{
    if (!source || framebuffer_width <= 0 || framebuffer_height <= 0 ||
        rect.width <= 0 || rect.height <= 0) {
        return {};
    }
    rect = raster_rect_intersection(
        rect,
        raster_layer_bounds(framebuffer_width, framebuffer_height));
    if (raster_rect_empty(rect)) {
        return {};
    }
    std::vector<float> pixels(
        static_cast<std::size_t>(rect.width) *
        static_cast<std::size_t>(rect.height) *
        4u);
    const GlHelpers::GlRect gl_rect = GlHelpers::topLeftRectToGlRect(
        framebuffer_height,
        rect.x,
        rect.y,
        rect.width,
        rect.height);
    ++g_paintLayerGpuReadbackCount;
    if (!GlHelpers::readFramebufferFloatRgbaRect(
            *source,
            gl_rect.x, gl_rect.y,
            gl_rect.width, gl_rect.height,
            pixels.data())) {
        pixels.clear();
    }
    return pixels;
}

std::vector<unsigned char> linearFloatsGlRectToSrgbTopToBottom(
    const float* pixels,
    int width,
    int height)
{
    if (!pixels || width <= 0 || height <= 0) {
        return {};
    }
    std::vector<unsigned char> srgb(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        4u);
    for (int y = 0; y < height; ++y) {
        const int gl_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src =
                static_cast<std::size_t>((gl_y * width + x) * 4);
            const std::size_t dst =
                static_cast<std::size_t>((y * width + x) * 4);
            srgb[dst + 0u] = color_space::linear_float_to_srgb_byte(pixels[src + 0u]);
            srgb[dst + 1u] = color_space::linear_float_to_srgb_byte(pixels[src + 1u]);
            srgb[dst + 2u] = color_space::linear_float_to_srgb_byte(pixels[src + 2u]);
            srgb[dst + 3u] = color_space::unorm8_from_float(pixels[src + 3u]);
        }
    }
    return srgb;
}

void flip_rows_rgba8(std::vector<std::uint8_t>* pixels, int width, int height)
{
    if (!pixels || width <= 0 || height <= 1) {
        return;
    }
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
    std::vector<std::uint8_t> temp(row_bytes);
    for (int y = 0; y < height / 2; ++y) {
        const std::size_t top = static_cast<std::size_t>(y) * row_bytes;
        const std::size_t bottom =
            static_cast<std::size_t>(height - 1 - y) * row_bytes;
        std::memcpy(temp.data(), pixels->data() + top, row_bytes);
        std::memcpy(pixels->data() + top, pixels->data() + bottom, row_bytes);
        std::memcpy(pixels->data() + bottom, temp.data(), row_bytes);
    }
}

void debugPaintLayerGpuReadbackCountReset()
{
    g_paintLayerGpuReadbackCount = 0u;
}

std::uint64_t debugPaintLayerGpuReadbackCount()
{
    return g_paintLayerGpuReadbackCount;
}

} // namespace AnimationAPP
