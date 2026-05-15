#pragma once

#include "io/png_io.h"
#include "project/project_document.h"

#include <cstdint>

namespace AnimationAPP {

struct ProjectRuntimeRasterSource {
    void* user_context = nullptr;
    bool (*read_layer_rgba8)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t payload_index,
        ImageRgba8* out_image) = nullptr;
};

struct ProjectRuntimeRasterSink {
    void* user_context = nullptr;
    bool (*write_layer_rgba8)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t payload_index,
        const ImageRgba8& image) = nullptr;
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
