#include "rendering/renderer.h"

#include <algorithm>

namespace AnimationAPP
{

namespace {

RasterProxyLevel choose_thumbnail_proxy_level(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t output_size) {
    if (width == 0u || height == 0u || output_size == 0u) {
        return RasterProxyLevel::Full;
    }
    const std::uint32_t max_dimension = (std::max)(width, height);
    if (max_dimension >= output_size * 4u) {
        return RasterProxyLevel::Quarter;
    }
    if (max_dimension >= output_size * 3u) {
        return RasterProxyLevel::Third;
    }
    if (max_dimension >= output_size * 2u) {
        return RasterProxyLevel::Half;
    }
    return RasterProxyLevel::Full;
}

bool find_payload_dimensions(
    const ProjectDocument& document,
    DrawingId drawing_id,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (drawing_id == kInvalidDrawingId || !out_width || !out_height) {
        return false;
    }
    for (const RasterPayloadDescriptor& descriptor : document.raster_payloads) {
        if (descriptor.drawing_id != drawing_id) {
            continue;
        }
        *out_width = descriptor.width;
        *out_height = descriptor.height;
        return descriptor.width > 0u && descriptor.height > 0u;
    }
    return false;
}

} // namespace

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
    std::uint32_t payload_width = 0u;
    std::uint32_t payload_height = 0u;
    if (!find_payload_dimensions(
            m_projectSession.m_projectDocument,
            drawing_id,
            &payload_width,
            &payload_height)) {
        return false;
    }
    const RasterProxyLevel proxy_level = choose_thumbnail_proxy_level(
        payload_width,
        payload_height,
        request.output_size);
    if (!m_projectSession.hydrateThumbnailPayload(drawing_id, proxy_level)) {
        return false;
    }
    const RasterLayerRuntimeState* source_state =
        m_projectSession.m_rasterLayerRuntimes.findByDrawingId(drawing_id);
    if (!source_state) {
        return false;
    }
    const Framebuffer* source_framebuffer = m_thumbnailRenderer.renderRasterPayloadSource(
        *source_state,
        &m_layerCompositePass,
        raster_proxy_quality_tier(proxy_level));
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
