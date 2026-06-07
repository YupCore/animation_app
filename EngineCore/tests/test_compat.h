#pragma once

#include "common/linear_rgba_image.h"
#include "io/media/media_importer.h"
#include "project/renderer_project_session.h"
#include "rendering/color_space.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/raster/tiled_raster_runtime.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

float srgb_byte_to_linear_float_for_test(std::uint8_t value);
std::uint8_t linear_float_to_srgb_byte_for_test(float value);
std::uint8_t unorm8_from_float_for_test(float value);

bool write_image_rgba8_for_test(
    std::vector<std::uint8_t>* out_bytes,
    const ImageRgba8& image,
    const char* format_hint = "png");
bool write_image_rgba8_for_test(
    const char* path,
    const ImageRgba8& image,
    const char* format_hint = "png");
bool image_rgba8_to_linear_rgba16_for_test(
    const ImageRgba8& image,
    LinearRgba16Image* out_image,
    bool pixels_top_to_bottom = true);
bool linear_rgba16_to_image_rgba8_for_test(
    const LinearRgba16Image& image,
    ImageRgba8* out_image);

bool import_paint_layer_srgb_rgba8_for_test(
    PaintLayerRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom);
bool export_paint_layer_srgb_rgba8_for_test(
    const PaintLayerRuntime& runtime,
    std::vector<std::uint8_t>* out_pixels);

bool import_tiled_raster_runtime_srgb_rgba8_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom);
bool import_tiled_raster_runtime_srgb_rgba8_rect_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom,
    RasterIntRect rect);
bool import_tiled_raster_runtime_srgb_rgba8_subrect_for_test(
    TiledRasterRuntime& runtime,
    const std::uint8_t* pixels,
    int source_width,
    int source_height,
    bool pixels_top_to_bottom,
    RasterIntRect dest_rect);
bool restore_tile_srgb_rgba8_for_test(
    TiledRasterRuntime& runtime,
    RasterTileCoord coord,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom);
bool export_tiled_raster_runtime_srgb_rgba8_for_test(
    const TiledRasterRuntime& runtime,
    std::vector<std::uint8_t>* out_pixels);

bool import_raster_runtime_srgb_rgba8_for_test(
    RasterLayerRuntimeState& runtime,
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom);
bool export_raster_runtime_srgb_rgba8_for_test(
    const RasterLayerRuntimeState& runtime,
    std::vector<std::uint8_t>* out_pixels);

} // namespace AnimationAPP
