#pragma once

#include "engine_api.h"
#include "rendering/passes/alpha_bounds_gpu_reducer.h"
#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/presentation/readback_buffer.h"

#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

class ThumbnailRenderer {
public:
    void shutdown();
    bool reloadShaders();

    const Framebuffer* renderRasterPayloadSource(
        const RasterLayerRuntimeState& source_state,
        LayerCompositePass* layer_composite_pass,
        std::uint32_t quality_tier = 0u);
    bool updateVisibleSourceGeometry(
        std::uint64_t source_revision,
        const Framebuffer& source_framebuffer,
        ResolvedSourceGeometry* source_geometry);
    bool renderFromFramebuffer(
        const Framebuffer& source_framebuffer,
        bool crop_to_alpha,
        int output_size,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes);

private:
    Framebuffer m_outputFBO;
    Framebuffer m_sourceFBO;
    FullscreenTriangle m_triangle;
    Shader m_shader;
    AlphaBoundsGpuReducer m_alphaBoundsReducer;
    ReadbackBuffer m_readbackBuffer;
    GLint m_canvasUniform = -1;
    GLint m_cropMinUniform = -1;
    GLint m_cropMaxUniform = -1;
    GLint m_sourceSizeUniform = -1;
    struct VisibleGeometryCacheEntry {
        std::uint64_t source_revision = 0u;
        int framebuffer_width = 0;
        int framebuffer_height = 0;
        RasterIntRect full_local_rect = {0, 0, 0, 0};
        RasterIntRect visible_local_rect = {0, 0, 0, 0};
        bool has_visible_content = false;
        bool valid = false;
    } m_visible_geometry_cache;

    bool ensureResources(int output_size);
    bool readFramebufferPixels(
        Framebuffer& framebuffer,
        void* dst,
        int stride);
};

}  // namespace AnimationAPP
