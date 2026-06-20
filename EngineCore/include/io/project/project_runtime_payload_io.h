#pragma once

#include "io/project/raster_payload_store.h"
#include "project/project_document.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <string>

namespace AnimationAPP {

bool save_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::string& path,
    RasterPayloadStore* session_store = nullptr);

bool load_project_runtime_payloads(
    const std::string& path,
    ProjectDocument* out_document,
    RasterPayloadStore* session_store = nullptr);

bool initialize_project_runtime_payload_store(
    const ProjectDocument& document,
    const RasterLayerRuntimeTable& runtimes,
    const RasterPayloadStore& payload_store);

} // namespace AnimationAPP
