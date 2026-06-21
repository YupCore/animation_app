#include "rendering/raster/bucket_fill.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>
#include <glm.hpp>
#include <gtc/packing.hpp>

namespace {

std::uint16_t half(float v) {
    return glm::packHalf1x16(v);
}

struct FillImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint16_t> pixels;
    // Pixels are stored top-to-bottom (intuitive test layout). The bucket
    // fill algorithm uses GL row order (bottom-to-top), so we flip into
    // and out of that order in the test helpers below.
};

FillImage make_image(int w, int h) {
    FillImage img;
    img.width = w;
    img.height = h;
    img.pixels.assign(static_cast<std::size_t>(w) * h * 4u, 0u);
    return img;
}

void set_pixel(FillImage& img, int x, int y, float r, float g, float b, float a) {
    if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
    const std::size_t i = (static_cast<std::size_t>(y) * img.width + x) * 4u;
    img.pixels[i + 0u] = half(r);
    img.pixels[i + 1u] = half(g);
    img.pixels[i + 2u] = half(b);
    img.pixels[i + 3u] = half(a);
}

void get_pixel(const FillImage& img, int x, int y, float& r, float& g, float& b, float& a) {
    if (x < 0 || y < 0 || x >= img.width || y >= img.height) {
        r = g = b = a = 0.0f;
        return;
    }
    const std::size_t i = (static_cast<std::size_t>(y) * img.width + x) * 4u;
    r = glm::unpackHalf1x16(img.pixels[i + 0u]);
    g = glm::unpackHalf1x16(img.pixels[i + 1u]);
    b = glm::unpackHalf1x16(img.pixels[i + 2u]);
    a = glm::unpackHalf1x16(img.pixels[i + 3u]);
}

bool pixels_match(const FillImage& img, int x, int y, float r, float g, float b, float a, float epsilon) {
    float pr, pg, pb, pa;
    get_pixel(img, x, y, pr, pg, pb, pa);
    return std::abs(pr - r) <= epsilon &&
           std::abs(pg - g) <= epsilon &&
           std::abs(pb - b) <= epsilon &&
           std::abs(pa - a) <= epsilon;
}

std::vector<std::uint16_t> to_gl_row_order(const FillImage& img) {
    std::vector<std::uint16_t> out(img.pixels.size());
    for (int y = 0; y < img.height; ++y) {
        const int gl_y = img.height - 1 - y;
        for (int x = 0; x < img.width; ++x) {
            const std::size_t src =
                (static_cast<std::size_t>(y) * img.width + x) * 4u;
            const std::size_t dst =
                (static_cast<std::size_t>(gl_y) * img.width + x) * 4u;
            out[dst + 0u] = img.pixels[src + 0u];
            out[dst + 1u] = img.pixels[src + 1u];
            out[dst + 2u] = img.pixels[src + 2u];
            out[dst + 3u] = img.pixels[src + 3u];
        }
    }
    return out;
}

void from_gl_row_order(const std::vector<std::uint16_t>& gl, FillImage& img) {
    for (int y = 0; y < img.height; ++y) {
        const int gl_y = img.height - 1 - y;
        for (int x = 0; x < img.width; ++x) {
            const std::size_t src =
                (static_cast<std::size_t>(gl_y) * img.width + x) * 4u;
            const std::size_t dst =
                (static_cast<std::size_t>(y) * img.width + x) * 4u;
            img.pixels[dst + 0u] = gl[src + 0u];
            img.pixels[dst + 1u] = gl[src + 1u];
            img.pixels[dst + 2u] = gl[src + 2u];
            img.pixels[dst + 3u] = gl[src + 3u];
        }
    }
}

AnimationAPP::RasterIntRect run_fill(
    FillImage& img,
    int seed_x,
    int seed_y,
    float tolerance,
    bool contiguous,
    float r, float g, float b, float a) {
    auto gl = to_gl_row_order(img);
    const float clamped_tolerance = std::clamp(tolerance, 0.0f, 1.0f);
    const float threshold = clamped_tolerance * clamped_tolerance * 4.0f;
    const auto bounds = AnimationAPP::run_bucket_fill_scanline(
        gl, img.width, img.height, seed_x, seed_y, threshold, contiguous,
        half(r), half(g), half(b), half(a));
    from_gl_row_order(gl, img);
    return bounds;
}

} // namespace

TEST(BucketFillScanline, ReplacesConnectedRegion) {
    FillImage img = make_image(8, 6);
    // White background with a single blue pixel and a red box in the middle.
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 1.0f, 1.0f, 1.0f, 1.0f);
        }
    }
    set_pixel(img, 1, 1, 0.0f, 0.0f, 1.0f, 1.0f);
    for (int y = 2; y < 5; ++y) {
        for (int x = 3; x < 6; ++x) {
            set_pixel(img, x, y, 1.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    const auto bounds = run_fill(
        img, /*seed_x=*/1, /*seed_y=*/1, /*tolerance=*/0.0f, /*contiguous=*/true,
        0.0f, 0.5f, 0.0f, 1.0f);
    EXPECT_EQ(bounds.x, 1);
    EXPECT_EQ(bounds.y, 1);
    EXPECT_EQ(bounds.width, 1);
    EXPECT_EQ(bounds.height, 1);
    // The lone blue pixel is now green.
    EXPECT_TRUE(pixels_match(img, 1, 1, 0.0f, 0.5f, 0.0f, 1.0f, 0.01f));
    // The red box and the white background are untouched.
    EXPECT_TRUE(pixels_match(img, 4, 3, 1.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 0, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0.01f));
}

TEST(BucketFillScanline, ReplacesEnclosedRedRegion) {
    FillImage img = make_image(8, 8);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    // Red square from (2,2) to (5,5) inclusive.
    for (int y = 2; y < 6; ++y) {
        for (int x = 2; x < 6; ++x) {
            set_pixel(img, x, y, 1.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    const auto bounds = run_fill(
        img, /*seed_x=*/3, /*seed_y=*/3, /*tolerance=*/0.0f, /*contiguous=*/true,
        0.0f, 1.0f, 0.0f, 1.0f);
    EXPECT_EQ(bounds.x, 2);
    EXPECT_EQ(bounds.y, 2);
    EXPECT_EQ(bounds.width, 4);
    EXPECT_EQ(bounds.height, 4);
    for (int y = 2; y < 6; ++y) {
        for (int x = 2; x < 6; ++x) {
            EXPECT_TRUE(pixels_match(img, x, y, 0.0f, 1.0f, 0.0f, 1.0f, 0.01f))
                << "green expected at (" << x << ", " << y << ")";
        }
    }
    // Surrounding black ring is untouched.
    EXPECT_TRUE(pixels_match(img, 0, 0, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 6, 6, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 1, 3, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f));
}

TEST(BucketFillScanline, GlobalModeReplacesAllMatches) {
    FillImage img = make_image(8, 8);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    set_pixel(img, 1, 1, 1.0f, 0.0f, 0.0f, 1.0f);
    set_pixel(img, 5, 1, 1.0f, 0.0f, 0.0f, 1.0f);
    set_pixel(img, 3, 6, 1.0f, 0.0f, 0.0f, 1.0f);
    const auto bounds = run_fill(
        img, /*seed_x=*/1, /*seed_y=*/1, /*tolerance=*/0.0f, /*contiguous=*/false,
        0.0f, 0.0f, 1.0f, 1.0f);
    EXPECT_EQ(bounds.x, 1);
    EXPECT_EQ(bounds.y, 1);
    EXPECT_EQ(bounds.width, 5);
    EXPECT_EQ(bounds.height, 6);
    EXPECT_TRUE(pixels_match(img, 1, 1, 0.0f, 0.0f, 1.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 5, 1, 0.0f, 0.0f, 1.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 3, 6, 0.0f, 0.0f, 1.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 0, 0, 0.0f, 0.0f, 0.0f, 1.0f, 0.01f));
}

TEST(BucketFillScanline, ToleranceMatchesNearColors) {
    FillImage img = make_image(6, 6);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            // Mostly white with a small darker patch.
            set_pixel(img, x, y, 0.95f, 0.95f, 0.95f, 1.0f);
        }
    }
    set_pixel(img, 2, 2, 0.92f, 0.92f, 0.92f, 1.0f);
    set_pixel(img, 3, 2, 0.93f, 0.93f, 0.93f, 1.0f);
    set_pixel(img, 2, 3, 0.94f, 0.94f, 0.94f, 1.0f);
    set_pixel(img, 3, 3, 0.93f, 0.93f, 0.93f, 1.0f);
    // Tolerance 0.20 gives threshold 0.04, sum-of-squared-deltas for (0.05,
    // 0.05, 0.05, 0) is 0.0075, well within threshold; the entire 6x6 fills.
    const auto bounds = run_fill(
        img, /*seed_x=*/0, /*seed_y=*/0, /*tolerance=*/0.20f, /*contiguous=*/true,
        0.2f, 0.4f, 0.8f, 1.0f);
    EXPECT_EQ(bounds.width, 6);
    EXPECT_EQ(bounds.height, 6);
    EXPECT_TRUE(pixels_match(img, 0, 0, 0.2f, 0.4f, 0.8f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 3, 3, 0.2f, 0.4f, 0.8f, 1.0f, 0.01f));
}

TEST(BucketFillScanline, ZeroToleranceDoesNotMatchSlightlyDifferentPixel) {
    FillImage img = make_image(4, 4);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.5f, 0.5f, 0.5f, 1.0f);
        }
    }
    set_pixel(img, 1, 1, 0.51f, 0.5f, 0.5f, 1.0f);
    const auto bounds = run_fill(
        img, /*seed_x=*/0, /*seed_y=*/0, /*tolerance=*/0.0f, /*contiguous=*/true,
        1.0f, 0.0f, 0.0f, 1.0f);
    // The seed at (0,0) is 0.5 across the board; the 0.51 pixel does not
    // match, so the region is the entire layer except that pixel.
    EXPECT_FALSE(pixels_match(img, 1, 1, 1.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 0, 0, 1.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 3, 3, 1.0f, 0.0f, 0.0f, 1.0f, 0.01f));
    // The 0.51 pixel stays.
    EXPECT_TRUE(pixels_match(img, 1, 1, 0.51f, 0.5f, 0.5f, 1.0f, 0.01f));
    EXPECT_GE(bounds.x, 0);
    EXPECT_GE(bounds.y, 0);
    EXPECT_LE(bounds.x + bounds.width, 4);
    EXPECT_LE(bounds.y + bounds.height, 4);
}

TEST(BucketFillScanline, OutOfBoundsSeedIsRejected) {
    FillImage img = make_image(4, 4);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    const auto bounds = run_fill(
        img, /*seed_x=*/10, /*seed_y=*/10, /*tolerance=*/0.0f, /*contiguous=*/true,
        1.0f, 1.0f, 1.0f, 1.0f);
    EXPECT_TRUE(AnimationAPP::raster_rect_empty(bounds));
}

TEST(BucketFillScanline, NoMatchingSeedLeavesLayerUntouched) {
    FillImage img = make_image(4, 4);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.0f, 0.0f, 0.0f, 1.0f);
        }
    }
    set_pixel(img, 2, 2, 0.5f, 0.5f, 0.5f, 1.0f);
    const auto bounds = run_fill(
        img, /*seed_x=*/0, /*seed_y=*/0, /*tolerance=*/0.0f, /*contiguous=*/true,
        1.0f, 1.0f, 1.0f, 1.0f);
    // Seed at (0,0) is black; the connected region of black wraps around the
    // single (2,2) gray pixel and covers the whole layer except (2,2).
    EXPECT_EQ(bounds.x, 0);
    EXPECT_EQ(bounds.y, 0);
    EXPECT_EQ(bounds.width, 4);
    EXPECT_EQ(bounds.height, 4);
    EXPECT_TRUE(pixels_match(img, 2, 2, 0.5f, 0.5f, 0.5f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 0, 0, 1.0f, 1.0f, 1.0f, 1.0f, 0.01f));
    EXPECT_TRUE(pixels_match(img, 3, 3, 1.0f, 1.0f, 1.0f, 1.0f, 0.01f));
}

TEST(BucketFillScanline, SameColorFillIsNoOp) {
    FillImage img = make_image(4, 4);
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            set_pixel(img, x, y, 0.5f, 0.5f, 0.5f, 1.0f);
        }
    }
    const auto bounds = run_fill(
        img, /*seed_x=*/2, /*seed_y=*/2, /*tolerance=*/0.0f, /*contiguous=*/true,
        0.5f, 0.5f, 0.5f, 1.0f);
    EXPECT_TRUE(AnimationAPP::raster_rect_empty(bounds));
}
