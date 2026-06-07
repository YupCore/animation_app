#include "test_compat.h"

#include <cstring>

namespace {

AnimationAPP::ImageRgba8 copy_rgba8_image(
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    AnimationAPP::ImageRgba8 image;
    if (!pixels || width <= 0 || height <= 0) {
        return image;
    }
    image.width = width;
    image.height = height;
    image.pixels.resize(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u);
    const std::size_t row_bytes = static_cast<std::size_t>(width) * 4u;
    for (int y = 0; y < height; ++y) {
        const int src_y = pixels_top_to_bottom ? y : (height - 1 - y);
        std::memcpy(
            image.pixels.data() + static_cast<std::size_t>(y) * row_bytes,
            pixels + static_cast<std::size_t>(src_y) * row_bytes,
            row_bytes);
    }
    return image;
}

AnimationAPP::ImageRgba8 crop_rgba8_image(
    const AnimationAPP::ImageRgba8& source,
    AnimationAPP::RasterIntRect rect) {
    AnimationAPP::ImageRgba8 cropped;
    if (source.width <= 0 || source.height <= 0 ||
        rect.width <= 0 || rect.height <= 0 ||
        rect.x < 0 || rect.y < 0 ||
        rect.x + rect.width > source.width ||
        rect.y + rect.height > source.height) {
        return cropped;
    }
    cropped.width = rect.width;
    cropped.height = rect.height;
    cropped.pixels.resize(
        static_cast<std::size_t>(rect.width) *
        static_cast<std::size_t>(rect.height) * 4u);
    for (int y = 0; y < rect.height; ++y) {
        for (int x = 0; x < rect.width; ++x) {
            const std::size_t src =
                static_cast<std::size_t>(((rect.y + y) * source.width + (rect.x + x)) * 4);
            const std::size_t dst =
                static_cast<std::size_t>((y * rect.width + x) * 4);
            std::memcpy(cropped.pixels.data() + dst, source.pixels.data() + src, 4u);
        }
    }
    return cropped;
}

} // namespace

namespace AnimationAPP {

bool import_paint_layer_srgb_rgba8_for_test(
    PaintLayerRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    LinearRgba16Image linear;
    return image_rgba8_to_linear_rgba16_for_test(
               copy_rgba8_image(pixels, width, height, pixels_top_to_bottom),
               &linear,
               true) &&
           runtime.importLinearRgba16(linear.pixels.data(), width, height, false);
}

bool export_paint_layer_srgb_rgba8_for_test(
    const PaintLayerRuntime& runtime,
    std::vector<std::uint8_t>* out_pixels) {
    LinearRgba16Image linear;
    if (!runtime.exportLinearRgba16(&linear.pixels)) {
        return false;
    }
    linear.width = runtime.getLayerWidth();
    linear.height = runtime.getLayerHeight();
    const std::size_t layer_words =
        static_cast<std::size_t>(linear.width) *
        static_cast<std::size_t>(linear.height) * 4u;
    if (linear.pixels.size() != layer_words) {
        linear.width = runtime.getWidth();
        linear.height = runtime.getHeight();
    }
    ImageRgba8 image;
    if (!linear_rgba16_to_image_rgba8_for_test(linear, &image)) {
        return false;
    }
    *out_pixels = std::move(image.pixels);
    return true;
}

bool import_tiled_raster_runtime_srgb_rgba8_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    LinearRgba16Image linear;
    return image_rgba8_to_linear_rgba16_for_test(
               copy_rgba8_image(pixels, width, height, pixels_top_to_bottom),
               &linear,
               true) &&
           runtime.importLinearRgba16(linear.pixels.data(), width, height, false);
}

bool import_tiled_raster_runtime_srgb_rgba8_rect_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom,
    RasterIntRect rect) {
    LinearRgba16Image linear;
    return image_rgba8_to_linear_rgba16_for_test(
               copy_rgba8_image(pixels, width, height, pixels_top_to_bottom),
               &linear,
               true) &&
           runtime.importLinearRgba16Rect(
               linear.pixels.data(),
               width,
               height,
               false,
               rect);
}

bool import_tiled_raster_runtime_srgb_rgba8_subrect_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int source_width,
    int source_height,
    bool pixels_top_to_bottom,
    RasterIntRect dest_rect) {
    if (!runtime.isInitialized()) {
        return false;
    }
    const RasterIntRect requested_dest = dest_rect;
    const RasterIntRect clipped_dest = raster_rect_intersection(
        requested_dest,
        raster_layer_bounds(runtime.width(), runtime.height()));
    if (raster_rect_empty(clipped_dest)) {
        return true;
    }
    const int source_x = clipped_dest.x - requested_dest.x;
    const int source_y = clipped_dest.y - requested_dest.y;
    const ImageRgba8 source = copy_rgba8_image(
        pixels,
        source_width,
        source_height,
        pixels_top_to_bottom);
    const ImageRgba8 cropped = crop_rgba8_image(
        source,
        RasterIntRect{source_x, source_y, clipped_dest.width, clipped_dest.height});
    LinearRgba16Image linear;
    return image_rgba8_to_linear_rgba16_for_test(
               cropped,
               &linear,
               true) &&
           runtime.importLinearRgba16Subrect(
               linear.pixels.data(),
               clipped_dest.width,
               clipped_dest.height,
               false,
               clipped_dest);
}

bool restore_tile_srgb_rgba8_for_test(
    TiledRasterRuntime& runtime,
    RasterTileCoord coord,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    LinearRgba16Image linear;
    return image_rgba8_to_linear_rgba16_for_test(
               copy_rgba8_image(pixels, width, height, pixels_top_to_bottom),
               &linear,
               true) &&
           runtime.restoreTileLinearRgba16(
               coord,
               linear.pixels.data(),
               width,
               height,
               false);
}

bool export_tiled_raster_runtime_srgb_rgba8_for_test(
    const TiledRasterRuntime& runtime,
    std::vector<std::uint8_t>* out_pixels) {
    LinearRgba16Image linear;
    linear.width = runtime.width();
    linear.height = runtime.height();
    if (!runtime.exportLinearRgba16(&linear.pixels)) {
        return false;
    }
    ImageRgba8 image;
    if (!linear_rgba16_to_image_rgba8_for_test(linear, &image)) {
        return false;
    }
    *out_pixels = std::move(image.pixels);
    return true;
}

bool import_raster_runtime_srgb_rgba8_for_test(
    RasterLayerRuntimeState& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    runtime.width = static_cast<std::uint32_t>(width);
    runtime.height = static_cast<std::uint32_t>(height);
    if (runtime.paint_workspace) {
        if (!import_paint_layer_srgb_rgba8_for_test(
                *runtime.paint_workspace,
                pixels,
                width,
                height,
                !pixels_top_to_bottom)) {
            return false;
        }
        if (runtime.tiled_runtime) {
            runtime.paint_workspace->setCanonicalRuntime(runtime.tiled_runtime.get());
        }
        return flush_paint_workspace_to_tiled_runtime(runtime);
    }
    LinearRgba16Image linear;
    if (!image_rgba8_to_linear_rgba16_for_test(
            copy_rgba8_image(pixels, width, height, !pixels_top_to_bottom),
            &linear,
            true) ||
        !import_raster_runtime_linear_rgba16f(
               runtime,
               linear.pixels.data(),
               width,
               height,
               false)) {
        return false;
    }
    if (runtime.paint_workspace) {
        return sync_paint_workspace_from_tiled_runtime(runtime);
    }
    return true;
}

bool export_raster_runtime_srgb_rgba8_for_test(
    const RasterLayerRuntimeState& runtime,
    std::vector<std::uint8_t>* out_pixels) {
    LinearRgba16Image linear;
    linear.width = static_cast<int>(runtime.width);
    linear.height = static_cast<int>(runtime.height);
    if (!export_raster_runtime_linear_rgba16f(runtime, &linear.pixels)) {
        return false;
    }
    ImageRgba8 image;
    if (!linear_rgba16_to_image_rgba8_for_test(linear, &image)) {
        return false;
    }
    *out_pixels = std::move(image.pixels);
    return true;
}

} // namespace AnimationAPP
