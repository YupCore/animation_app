#include "rendering/renderer.h"

#include <algorithm>

namespace AnimationAPP
{

bool Renderer::renderRasterPayloadThumbnailRgba8(
    const EngineRasterPayloadThumbnailRequest& request,
    std::uint8_t* out_pixels,
    std::size_t out_pixel_bytes,
    EngineRasterPayloadThumbnailResult* out_result)
{
    if (!m_projectSession.m_hasActiveProject ||
        !out_pixels ||
        request.struct_size != sizeof(EngineRasterPayloadThumbnailRequest) ||
        request.version != ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1 ||
        request.output_size == 0u ||
        request.output_size > 1024u) {
        return false;
    }

    const int output_size = static_cast<int>(request.output_size);
    const DrawingId drawing_id = static_cast<DrawingId>(request.payload_id);
    if (drawing_id == kInvalidDrawingId) {
        return false;
    }
    if (!m_projectSession.hydrateThumbnailPayload(drawing_id)) {
        return false;
    }
    const RasterLayerRuntimeState* source_state =
        m_projectSession.m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!source_state) {
        return false;
    }
    const Framebuffer* source_framebuffer = m_thumbnailRenderer.renderRasterPayloadSource(
        *source_state,
        &m_layerCompositePass);
    if (!source_framebuffer) {
        return false;
    }

    if (!source_framebuffer ||
        !m_thumbnailRenderer.renderFromFramebuffer(
            *source_framebuffer,
            true,
            output_size,
            out_pixels,
            out_pixel_bytes)) {
        return false;
    }

    if (out_result) {
        *out_result = engine_raster_payload_thumbnail_result_defaults_v1();
        out_result->width = static_cast<std::uint32_t>(output_size);
        out_result->height = static_cast<std::uint32_t>(output_size);
        out_result->content_revision = 0u;
    }
    return true;
}

} // namespace AnimationAPP
