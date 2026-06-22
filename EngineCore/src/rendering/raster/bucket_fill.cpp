#include "rendering/raster/bucket_fill.h"

#include "common/log.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <queue>
#include <vector>

#include <glm.hpp>
#include <gtc/packing.hpp>

namespace AnimationAPP {
namespace {

inline float half_to_float(std::uint16_t v) {
    return glm::unpackHalf1x16(v);
}

inline std::uint16_t half_from_float(float v) {
    return glm::packHalf1x16(v);
}

// Returns true if the pixel at `index` matches the seed color within
// `threshold` (squared per-channel sum, with sum already scaled by 4).
inline bool pixel_matches(
    const std::uint16_t* pixels,
    std::size_t index,
    float seed_r,
    float seed_g,
    float seed_b,
    float seed_a,
    float threshold) {
    const float dr = half_to_float(pixels[index + 0u]) - seed_r;
    const float dg = half_to_float(pixels[index + 1u]) - seed_g;
    const float db = half_to_float(pixels[index + 2u]) - seed_b;
    const float da = half_to_float(pixels[index + 3u]) - seed_a;
    const float d2 = dr * dr + dg * dg + db * db + da * da;
    return d2 <= threshold;
}

inline void write_fill(
    std::uint16_t* pixels,
    std::size_t index,
    std::uint16_t r,
    std::uint16_t g,
    std::uint16_t b,
    std::uint16_t a) {
    pixels[index + 0u] = r;
    pixels[index + 1u] = g;
    pixels[index + 2u] = b;
    pixels[index + 3u] = a;
}

} // namespace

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
    std::uint16_t fill_a) {
    if (width <= 0 || height <= 0) {
        return RasterIntRect{};
    }
    if (seed_x < 0 || seed_x >= width || seed_y < 0 || seed_y >= height) {
        return RasterIntRect{};
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (pixels.size() < pixel_count * 4u) {
        return RasterIntRect{};
    }

    // Pixels are stored in GL row order (bottom-to-top). Convert the
    // top-left `seed_y` to the matching GL row index once.
    const int gl_seed_y = height - 1 - seed_y;
    const std::size_t seed_index =
        (static_cast<std::size_t>(gl_seed_y) * static_cast<std::size_t>(width) +
         static_cast<std::size_t>(seed_x)) *
        4u;
    const float seed_r = half_to_float(pixels[seed_index + 0u]);
    const float seed_g = half_to_float(pixels[seed_index + 1u]);
    const float seed_b = half_to_float(pixels[seed_index + 2u]);
    const float seed_a = half_to_float(pixels[seed_index + 3u]);

    // If the seed already matches the fill color exactly, nothing changes.
    if (fill_r == pixels[seed_index + 0u] &&
        fill_g == pixels[seed_index + 1u] &&
        fill_b == pixels[seed_index + 2u] &&
        fill_a == pixels[seed_index + 3u] && tolerance_threshold <= 0.0f) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[bucket.fill] scanline early-return seed-equals-fill "
                "seed=(%d,%d) layer=%dx%d tolerance=%.3f contiguous=%d",
                seed_x, seed_y, width, height, tolerance_threshold, contiguous ? 1 : 0);
        }
        return RasterIntRect{};
    }

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[bucket.fill] scanline start seed=(%d,%d) layer=%dx%d "
            "tolerance=%.3f contiguous=%d fill_rgba=(0x%04x,0x%04x,0x%04x,0x%04x) "
            "seed_rgba=(%.3f,%.3f,%.3f,%.3f)",
            seed_x, seed_y, width, height, tolerance_threshold, contiguous ? 1 : 0,
            static_cast<unsigned>(fill_r), static_cast<unsigned>(fill_g),
            static_cast<unsigned>(fill_b), static_cast<unsigned>(fill_a),
            seed_r, seed_g, seed_b, seed_a);
    }

    // Output bounds (in top-left coords) track the smallest enclosing
    // rectangle of every replaced pixel.
    RasterIntRect bounds{seed_x, seed_y, 1, 1};
    bool any_replaced = false;

    auto grow_bounds = [&](int top_left_x, int top_left_y) {
        const int x0 = std::min(bounds.x, top_left_x);
        const int y0 = std::min(bounds.y, top_left_y);
        const int x1 = std::max(bounds.x + bounds.width, top_left_x + 1);
        const int y1 = std::max(bounds.y + bounds.height, top_left_y + 1);
        bounds = RasterIntRect{x0, y0, x1 - x0, y1 - y0};
    };

    auto replace_pixel = [&](int top_left_x, int top_left_y) {
        const int gl_y = height - 1 - top_left_y;
        const std::size_t index =
            (static_cast<std::size_t>(gl_y) * static_cast<std::size_t>(width) +
             static_cast<std::size_t>(top_left_x)) *
            4u;
        write_fill(
            pixels.data(), index, fill_r, fill_g, fill_b, fill_a);
        grow_bounds(top_left_x, top_left_y);
        any_replaced = true;
    };

    if (!contiguous) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t index =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(x)) *
                    4u;
                if (pixel_matches(
                        pixels.data(), index, seed_r, seed_g, seed_b, seed_a,
                        tolerance_threshold)) {
                    // `y` here is the GL row index; convert to top-left Y
                    // for the bounds tracking.
                    replace_pixel(x, height - 1 - y);
                }
            }
        }
        if (!any_replaced) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[bucket.fill] scanline global no-match seed=(%d,%d) layer=%dx%d",
                    seed_x, seed_y, width, height);
            }
            return RasterIntRect{};
        }
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[bucket.fill] scanline global done seed=(%d,%d) layer=%dx%d "
                "bounds=(%d,%d %dx%d)",
                seed_x, seed_y, width, height,
                bounds.x, bounds.y, bounds.width, bounds.height);
        }
        return bounds;
    }

    // 4-connected scanline flood fill. Uses a stack (vector) instead of
    // recursion to avoid stack overflow on large regions.
    std::vector<std::array<int, 2>> stack;
    stack.reserve(256);
    stack.push_back({seed_x, seed_y});
    while (!stack.empty()) {
        const auto top = stack.back();
        stack.pop_back();
        const int x0 = top[0];
        const int y0 = top[1];
        if (x0 < 0 || x0 >= width || y0 < 0 || y0 >= height) {
            continue;
        }
        const int gl_y0 = height - 1 - y0;
        const std::size_t start_index =
            (static_cast<std::size_t>(gl_y0) * static_cast<std::size_t>(width) +
             static_cast<std::size_t>(x0)) *
            4u;
        if (!pixel_matches(
                pixels.data(), start_index, seed_r, seed_g, seed_b, seed_a,
                tolerance_threshold)) {
            continue;
        }

        // Walk left along the scanline.
        int xl = x0;
        while (xl >= 0) {
            const std::size_t idx =
                (static_cast<std::size_t>(gl_y0) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(xl)) *
                4u;
            if (!pixel_matches(
                    pixels.data(), idx, seed_r, seed_g, seed_b, seed_a,
                    tolerance_threshold)) {
                break;
            }
            --xl;
        }
        ++xl;
        // Walk right along the scanline.
        int xr = x0;
        while (xr < width) {
            const std::size_t idx =
                (static_cast<std::size_t>(gl_y0) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(xr)) *
                4u;
            if (!pixel_matches(
                    pixels.data(), idx, seed_r, seed_g, seed_b, seed_a,
                    tolerance_threshold)) {
                break;
            }
            ++xr;
        }
        --xr;

        // Replace the run, then enqueue the two rows above/below that
        // intersect this run and need a scan there.
        for (int x = xl; x <= xr; ++x) {
            replace_pixel(x, y0);
        }

        auto enqueue_row = [&](int y_other) {
            if (y_other < 0 || y_other >= height) {
                return;
            }
            const int gl_y_other = height - 1 - y_other;
            int in_span = 0;
            for (int x = xl; x <= xr; ++x) {
                const std::size_t idx =
                    (static_cast<std::size_t>(gl_y_other) *
                         static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(x)) *
                    4u;
                if (pixel_matches(
                        pixels.data(), idx, seed_r, seed_g, seed_b, seed_a,
                        tolerance_threshold)) {
                    if (!in_span) {
                        stack.push_back({x, y_other});
                        in_span = 1;
                    }
                } else {
                    in_span = 0;
                }
            }
        };
        enqueue_row(y0 - 1);
        enqueue_row(y0 + 1);
    }

    if (!any_replaced) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[bucket.fill] scanline flood no-match seed=(%d,%d) layer=%dx%d",
                seed_x, seed_y, width, height);
        }
        return RasterIntRect{};
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[bucket.fill] scanline flood done seed=(%d,%d) layer=%dx%d "
            "bounds=(%d,%d %dx%d)",
            seed_x, seed_y, width, height,
            bounds.x, bounds.y, bounds.width, bounds.height);
    }
    return bounds;
}

} // namespace AnimationAPP
