#pragma once

#include "rendering/raster/raster_tile.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

/**
 * @brief CPU flood-fill algorithm. Mutates `pixels` in place.
 *
 * `pixels` is a half-float RGBA image in GL row order (bottom-to-top): 4
 * half-float words per pixel. `width` and `height` are the image size.
 *
 * `seed_x` and `seed_y` are the click point in top-left pixel coordinates.
 * The matching region is the set of pixels whose squared per-channel RGBA
 * difference from the seed is at most `tolerance_threshold` (precomputed by
 * the caller as `(tolerance * tolerance) * 4`, so `0.0` means exact match).
 *
 * When `contiguous` is true, the match is restricted to a 4-connected
 * region; otherwise every matching pixel on the layer is replaced.
 *
 * Returns the bounding rect of the changed region. The bounding rect may
 * be empty when nothing matched the seed color.
 */
RasterIntRect run_bucket_fill_scanline(
    std::vector<std::uint16_t>& pixels,
    int width,
    int height,
    int seed_x,
    int seed_y,
    float tolerance_threshold,
    bool contiguous,
    std::uint16_t fill_r,
    std::uint16_t fill_g,
    std::uint16_t fill_b,
    std::uint16_t fill_a);

} // namespace AnimationAPP
