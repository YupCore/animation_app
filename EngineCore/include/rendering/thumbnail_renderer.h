#pragma once

#include "engine_api.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/raster_layer_runtime.h"
#include "rendering/readback_buffer.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

class ThumbnailRenderer {
public:
    struct AlphaBounds {
        int min_x = 0;
        int min_y = 0;
        int max_x_exclusive = 0;
        int max_y_exclusive = 0;
        bool has_pixels = false;
    };

    void shutdown();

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
    std::vector<Framebuffer> m_boundsFBOs;
    FullscreenTriangle m_triangle;
    Shader m_shader;
    Shader m_boundsInitShader;
    Shader m_boundsReduceShader;
    ReadbackBuffer m_readbackBuffer;
    GLint m_canvasUniform = -1;
    GLint m_cropMinUniform = -1;
    GLint m_cropMaxUniform = -1;
    GLint m_sourceSizeUniform = -1;
    GLint m_boundsInitCanvasUniform = -1;
    GLint m_boundsInitSourceSizeUniform = -1;
    GLint m_boundsReduceSourceUniform = -1;
    GLint m_boundsReduceSourceSizeUniform = -1;

    bool ensureResources(int output_size);
    bool ensureBoundsResources(int source_width, int source_height);
    bool findAlphaBoundsGpu(
        const Framebuffer& source_framebuffer,
        AlphaBounds* out_bounds);
    bool readFramebufferPixels(
        Framebuffer& framebuffer,
        void* dst,
        int stride);
};

}  // namespace AnimationAPP
