#pragma once

#include "io/project/raster_payload_store.h"
#include "project/project_document.h"

#include <cstdint>

namespace AnimationAPP {

struct ProjectRuntimeRasterSource {
    void* user_context = nullptr;
    bool (*read_layer_tiles)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        RasterPayloadManifest* out_manifest,
        std::vector<RasterPayloadTilePixels>* out_tiles) = nullptr;
};

struct ProjectRuntimeRasterSink {
    void* user_context = nullptr;
    bool (*write_layer_tiles)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        const RasterPayloadManifest& manifest,
        const std::vector<RasterPayloadTilePixels>& tiles) = nullptr;
};

bool save_project(
    const ProjectDocument& document,
    const ProjectRuntimeRasterSource& raster_source,
    const char* path);
bool load_project(
    ProjectDocument* document,
    const ProjectRuntimeRasterSink& raster_sink,
    const char* path);

} // namespace AnimationAPP
