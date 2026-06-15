#pragma once

#include "common/linear_rgba_image.h"
#include "project/project_document.h"

#include <cstdint>

namespace AnimationAPP {

struct ProjectRuntimeRasterSource {
    void* user_context = nullptr;
    bool (*read_layer_linear_rgba16f)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        LinearRgba16Image* out_image) = nullptr;
};

struct ProjectRuntimeRasterSink {
    void* user_context = nullptr;
    bool (*write_layer_linear_rgba16f)(
        void* user_context,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        const LinearRgba16Image& image) = nullptr;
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
