#include "rendering/renderer.h"

#include <algorithm>

namespace AnimationAPP
{

bool Renderer::renderThumbnailRgba8(
    const EngineThumbnailRequest& request,
    std::uint8_t* out_pixels,
    std::size_t out_pixel_bytes,
    EngineThumbnailResult* out_result)
{
    if (!m_projectSession.m_hasActiveProject ||
        !out_pixels ||
        request.struct_size != sizeof(EngineThumbnailRequest) ||
        request.version != ENGINE_THUMBNAIL_REQUEST_VERSION_1 ||
        request.output_size == 0u ||
        request.output_size > 1024u) {
        return false;
    }

    const int output_size = static_cast<int>(request.output_size);
    const Framebuffer* source_framebuffer = nullptr;
    bool crop_to_alpha =
        request.crop_mode == ENGINE_THUMBNAIL_CROP_ALPHA_BOUNDS;

    if (request.source_kind == ENGINE_THUMBNAIL_SOURCE_RASTER_PAYLOAD) {
        const DrawingId drawing_id = static_cast<DrawingId>(request.source_id);
        if (drawing_id == kInvalidDrawingId) {
            return false;
        }
        const RasterLayerRuntimeState* source_state =
            m_projectSession.m_rasterLayerRuntimes.findByDrawingId(drawing_id);
        if (!source_state) {
            return false;
        }
        source_framebuffer = m_thumbnailRenderer.renderRasterPayloadSource(
            *source_state,
            &m_layerCompositePass);
        if (!source_framebuffer) {
            return false;
        }
    } else if (request.source_kind == ENGINE_THUMBNAIL_SOURCE_COMPOSITION) {
        const std::uint32_t composition_id =
            static_cast<std::uint32_t>(request.source_id);
        const Composition* composition =
            find_composition_by_id(m_projectSession.m_projectDocument, composition_id);
        if (!composition) {
            return false;
        }
        FrameTime frame;
        frame.frame_index = std::clamp<std::int64_t>(
            request.frame_index,
            0,
            std::max<std::int64_t>(
                0,
                static_cast<std::int64_t>(composition->duration_frames) - 1));
        const RasterLayerRuntimeLookup lookup =
            m_projectSession.m_rasterLayerRuntimes.lookup();
        if (!m_compositionRenderer.renderComposition(
                m_projectSession.m_projectDocument,
                composition_id,
                frame,
                lookup)) {
            return false;
        }
        source_framebuffer = m_compositionRenderer.currentOutput();
        crop_to_alpha = false;
    } else {
        return false;
    }

    if (!source_framebuffer ||
        !m_thumbnailRenderer.renderFromFramebuffer(
            *source_framebuffer,
            crop_to_alpha,
            output_size,
            out_pixels,
            out_pixel_bytes)) {
        return false;
    }

    if (out_result) {
        *out_result = engine_thumbnail_result_defaults_v1();
        out_result->width = static_cast<std::uint32_t>(output_size);
        out_result->height = static_cast<std::uint32_t>(output_size);
        out_result->content_revision = 0u;
    }
    return true;
}

} // namespace AnimationAPP
