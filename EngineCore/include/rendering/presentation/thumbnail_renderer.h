#pragma once

#include "engine_api.h"
#include "rendering/passes/alpha_bounds_gpu_reducer.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"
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
        LayerCompositePass* layer_composite_pass);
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

    bool ensureResources(int output_size);
    bool readFramebufferPixels(
        Framebuffer& framebuffer,
        void* dst,
        int stride);
};

}  // namespace AnimationAPP
