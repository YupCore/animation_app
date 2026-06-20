#pragma once

#include "common/image_rgba8.h"
#include "common/linear_rgba_image.h"
#include "rendering/color_space.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <gtc/packing.hpp>

namespace AnimationAPP {

inline bool linear_rgba16_words_to_srgb_rgba8(
    const std::uint16_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom,
    std::vector<std::uint8_t>* out_pixels_top_to_bottom) {
    if (!pixels || !out_pixels_top_to_bottom || width <= 0 || height <= 0) {
        return false;
    }
    out_pixels_top_to_bottom->assign(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = pixels_top_to_bottom ? y : (height - 1 - y);
        const int dst_y = y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src =
                (static_cast<std::size_t>(src_y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) * 4u;
            const std::size_t dst =
                (static_cast<std::size_t>(dst_y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) * 4u;
            (*out_pixels_top_to_bottom)[dst + 0u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 0u])),
                        0.0f,
                        1.0f) * 255.0f));
            (*out_pixels_top_to_bottom)[dst + 1u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 1u])),
                        0.0f,
                        1.0f) * 255.0f));
            (*out_pixels_top_to_bottom)[dst + 2u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 2u])),
                        0.0f,
                        1.0f) * 255.0f));
            (*out_pixels_top_to_bottom)[dst + 3u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        glm::unpackHalf1x16(pixels[src + 3u]),
                        0.0f,
                        1.0f) * 255.0f));
        }
    }
    return true;
}

inline bool srgb_rgba8_to_linear_rgba16_words(
    const std::uint8_t* pixels_top_to_bottom,
    int width,
    int height,
    bool out_pixels_top_to_bottom,
    std::vector<std::uint16_t>* out_pixels) {
    if (!pixels_top_to_bottom || !out_pixels || width <= 0 || height <= 0) {
        return false;
    }
    out_pixels->assign(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = y;
        const int dst_y = out_pixels_top_to_bottom ? y : (height - 1 - y);
        for (int x = 0; x < width; ++x) {
            const std::size_t src =
                (static_cast<std::size_t>(src_y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) * 4u;
            const std::size_t dst =
                (static_cast<std::size_t>(dst_y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) * 4u;
            const float r = color_space::srgb_to_linear_channel(
                static_cast<float>(pixels_top_to_bottom[src + 0u]) / 255.0f);
            const float g = color_space::srgb_to_linear_channel(
                static_cast<float>(pixels_top_to_bottom[src + 1u]) / 255.0f);
            const float b = color_space::srgb_to_linear_channel(
                static_cast<float>(pixels_top_to_bottom[src + 2u]) / 255.0f);
            const float a =
                static_cast<float>(pixels_top_to_bottom[src + 3u]) / 255.0f;
            (*out_pixels)[dst + 0u] = glm::packHalf1x16(r);
            (*out_pixels)[dst + 1u] = glm::packHalf1x16(g);
            (*out_pixels)[dst + 2u] = glm::packHalf1x16(b);
            (*out_pixels)[dst + 3u] = glm::packHalf1x16(a);
        }
    }
    return true;
}

inline bool linear_rgba16_to_image_rgba8(
    const LinearRgba16Image& image,
    ImageRgba8* out_image) {
    if (!out_image || !linear_rgba16_image_layout_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    return linear_rgba16_words_to_srgb_rgba8(
        image.pixels.data(),
        image.width,
        image.height,
        /*pixels_top_to_bottom=*/false,
        &out_image->pixels);
}

inline bool image_rgba8_to_linear_rgba16(
    const ImageRgba8& image,
    LinearRgba16Image* out_image) {
    if (!out_image || !image_rgba8_layout_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    return srgb_rgba8_to_linear_rgba16_words(
        image.pixels.data(),
        image.width,
        image.height,
        /*out_pixels_top_to_bottom=*/false,
        &out_image->pixels);
}

} // namespace AnimationAPP
