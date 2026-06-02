#pragma once

#include "io/media_decoder.h"
#include "project/project_document.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

struct LoadedPaintPayload {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    ImageRgba8 image;
};

bool save_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::string& path);

bool load_project_runtime_payloads(
    const std::string& path,
    ProjectDocument* out_document,
    std::vector<LoadedPaintPayload>* out_payloads);

bool import_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::vector<LoadedPaintPayload>& payloads);

bool import_png_to_active_paint_payload(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const char* path,
    bool fit_to_layer_bounds);

} // namespace AnimationAPP
