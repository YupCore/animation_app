#pragma once

#include "common/linear_rgba_image.h"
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
    LinearRgba16Image stored_image;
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

} // namespace AnimationAPP
