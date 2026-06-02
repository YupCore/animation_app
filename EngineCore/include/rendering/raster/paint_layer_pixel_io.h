#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

namespace AnimationAPP {

struct RasterIntRect;
class Framebuffer;

std::vector<float> srgbBytesToLinearFloats(const unsigned char* pixels, int width, int height);
std::vector<unsigned char> linearFloatsToSrgbBytes(const float* pixels, int width, int height);
std::vector<float> readLinearPaintLayerPixels(const Framebuffer* source, int width, int height);
std::vector<float> readLinearPaintLayerPixelsRect(
    const Framebuffer* source,
    int framebuffer_width,
    int framebuffer_height,
    RasterIntRect rect);
std::vector<unsigned char> linearFloatsGlRectToSrgbTopToBottom(
    const float* pixels,
    int width,
    int height);
void flip_rows_rgba8(std::vector<std::uint8_t>* pixels, int width, int height);

void debugPaintLayerGpuReadbackCountReset();
std::uint64_t debugPaintLayerGpuReadbackCount();

} // namespace AnimationAPP
