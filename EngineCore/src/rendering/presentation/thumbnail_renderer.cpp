#include "rendering/presentation/thumbnail_renderer.h"

#include "common/log.h"

#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/raster/raster_proxy_level.h"
#include "common/utilities.h"

#include <glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace AnimationAPP {
namespace {

AlphaBoundsRect padded_alpha_bounds(
    const AlphaBoundsRect& bounds,
    int width,
    int height)
{
    if (!bounds.has_pixels) {
        return AlphaBoundsRect{
            0,
            0,
            std::max(1, width),
            std::max(1, height),
            false,
        };
    }

    const int painted_width = bounds.max_x_exclusive - bounds.min_x;
    const int painted_height = bounds.max_y_exclusive - bounds.min_y;
    const int padding = std::max(
        2,
        static_cast<int>(std::round(
            static_cast<double>(std::max(painted_width, painted_height)) * 0.08)));
    const int min_x = std::max(0, bounds.min_x - padding);
    const int min_y = std::max(0, bounds.min_y - padding);
    const int max_x = std::min(width, bounds.max_x_exclusive + padding);
    const int max_y = std::min(height, bounds.max_y_exclusive + padding);
    return AlphaBoundsRect{min_x, min_y, max_x, max_y, true};
}

RasterIntRect alpha_bounds_to_top_left_local_rect(
    const AlphaBoundsRect& bounds,
    const RasterIntRect& full_local_rect) {
    RasterIntRect visible_local_rect = full_local_rect;
    if (!bounds.has_pixels) {
        return visible_local_rect;
    }

    const int min_x = std::clamp(bounds.min_x, 0, full_local_rect.width);
    const int max_x = std::clamp(
        bounds.max_x_exclusive,
        0,
        full_local_rect.width);
    const int gl_min_y = std::clamp(bounds.min_y, 0, full_local_rect.height);
    const int gl_max_y = std::clamp(
        bounds.max_y_exclusive,
        0,
        full_local_rect.height);
    visible_local_rect.x = full_local_rect.x + min_x;
    visible_local_rect.y = full_local_rect.y + (full_local_rect.height - gl_max_y);
    visible_local_rect.width = std::max(1, max_x - min_x);
    visible_local_rect.height = std::max(1, gl_max_y - gl_min_y);
    return visible_local_rect;
}

}  // namespace

void ThumbnailRenderer::shutdown()
{
    m_visible_geometry_cache = VisibleGeometryCacheEntry{};
    m_alphaBoundsReducer.shutdown();
    m_shader.destroy();
    m_triangle.shutdown();
    m_outputFBO.destroy();
    m_sourceFBO.destroy();
    m_readbackBuffer = ReadbackBuffer{};
    m_canvasUniform = -1;
    m_cropMinUniform = -1;
    m_cropMaxUniform = -1;
    m_sourceSizeUniform = -1;
}

bool ThumbnailRenderer::reloadShaders()
{
    ENGINE_LOG("ThumbnailRenderer::reloadShaders - destroying shader for lazy reload");
    m_visible_geometry_cache = VisibleGeometryCacheEntry{};
    m_alphaBoundsReducer.reloadShaders();
    m_shader.destroy();
    m_canvasUniform = -1;
    m_cropMinUniform = -1;
    m_cropMaxUniform = -1;
    m_sourceSizeUniform = -1;
    return true;
}

const Framebuffer* ThumbnailRenderer::renderRasterPayloadSource(
    const RasterLayerRuntimeState& source_state,
    LayerCompositePass* layer_composite_pass,
    std::uint32_t quality_tier)
{
    if (!layer_composite_pass) {
        return nullptr;
    }

    const RasterProxyLevel proxy_level =
        raster_proxy_level_from_quality_tier(quality_tier);
    const TiledRasterRuntime* proxy_runtime = nullptr;
    if (!raster_proxy_level_is_full(proxy_level)) {
        const int proxy_index = raster_proxy_storage_index(proxy_level);
        if (proxy_index >= 0) {
            proxy_runtime =
                source_state.proxy_runtimes[static_cast<std::size_t>(proxy_index)].get();
        }
    }
    const TiledRasterRuntime* source_runtime =
        proxy_runtime ? proxy_runtime : source_state.tiled_runtime.get();
    const int source_width = proxy_runtime
        ? proxy_runtime->width()
        : static_cast<int>(source_state.width);
    const int source_height = proxy_runtime
        ? proxy_runtime->height()
        : static_cast<int>(source_state.height);

    if (source_runtime && source_runtime->isInitialized()) {
        if (source_width <= 0 || source_height <= 0) {
            return nullptr;
        }
        if (!m_sourceFBO.isValid() ||
            m_sourceFBO.getWidth() != source_width ||
            m_sourceFBO.getHeight() != source_height) {
            m_sourceFBO.destroy();
            if (!m_sourceFBO.create(
                    "ThumbnailRasterSource",
                    make_linear_canvas_desc(source_width, source_height))) {
                return nullptr;
            }
        }
        layer_composite_pass->beginCompositionTarget(
            m_sourceFBO,
            glm::vec4(0.0f));
        LayerRenderTransform tile_state;
        tile_state.source_geometry.full_local_rect = RasterIntRect{
            0,
            0,
            source_width,
            source_height,
        };
        tile_state.source_geometry.visible_local_rect =
            tile_state.source_geometry.full_local_rect;
        tile_state.opacity = 1.0f;
        for (const RasterTileRuntime& tile : source_runtime->tiles()) {
            if (!tile.framebuffer.isValid()) {
                continue;
            }
            const Texture* tile_texture = tile.framebuffer.getColorTexture();
            const GLuint tile_texture_id =
                tile_texture ? tile_texture->getID() : 0u;
            if (tile_texture_id == 0u) {
                continue;
            }
            const RasterIntRect bounds =
                raster_tile_bounds(tile.coord, source_width, source_height);
            tile_state.source_geometry.sample_local_rect = bounds;
            tile_state.source_geometry.texture_width =
                static_cast<std::uint32_t>(bounds.width);
            tile_state.source_geometry.texture_height =
                static_cast<std::uint32_t>(bounds.height);
            if (!layer_composite_pass->compositeRasterLayerOverColor(
                    tile_state,
                    tile_texture_id,
                    glm::vec4(0.0f),
                    m_sourceFBO)) {
                return nullptr;
            }
        }
        return &m_sourceFBO;
    }

    if (!proxy_runtime &&
        source_state.paint_workspace &&
        source_state.paint_workspace->isValid() &&
        !source_state.paint_workspace->usesBoundedWorkspace()) {
        return source_state.paint_workspace->getDisplayFramebuffer();
    }

    return nullptr;
}

bool ThumbnailRenderer::updateVisibleSourceGeometry(
    std::uint64_t source_revision,
    const Framebuffer& source_framebuffer,
    ResolvedSourceGeometry* source_geometry) {
    if (!source_geometry ||
        !source_framebuffer.isValid() ||
        source_geometry->full_local_rect.width <= 0 ||
        source_geometry->full_local_rect.height <= 0) {
        return false;
    }
    source_geometry->source_revision = source_revision;
    source_geometry->texture_width =
        static_cast<std::uint32_t>(source_framebuffer.getWidth());
    source_geometry->texture_height =
        static_cast<std::uint32_t>(source_framebuffer.getHeight());
    source_geometry->sample_local_rect = source_geometry->full_local_rect;
    source_geometry->clip_local_rect = RasterIntRect{0, 0, 0, 0};

    if (m_visible_geometry_cache.valid &&
        m_visible_geometry_cache.source_revision == source_revision &&
        m_visible_geometry_cache.framebuffer_width == source_framebuffer.getWidth() &&
        m_visible_geometry_cache.framebuffer_height == source_framebuffer.getHeight() &&
        m_visible_geometry_cache.full_local_rect.x == source_geometry->full_local_rect.x &&
        m_visible_geometry_cache.full_local_rect.y == source_geometry->full_local_rect.y &&
        m_visible_geometry_cache.full_local_rect.width ==
            source_geometry->full_local_rect.width &&
        m_visible_geometry_cache.full_local_rect.height ==
            source_geometry->full_local_rect.height) {
        source_geometry->visible_local_rect =
            m_visible_geometry_cache.visible_local_rect;
        source_geometry->has_visible_content =
            m_visible_geometry_cache.has_visible_content;
        return true;
    }

    AlphaBoundsRect alpha_bounds;
    if (!m_alphaBoundsReducer.findAlphaBounds(source_framebuffer, &alpha_bounds)) {
        return false;
    }

    source_geometry->visible_local_rect = alpha_bounds_to_top_left_local_rect(
        alpha_bounds,
        source_geometry->full_local_rect);
    source_geometry->has_visible_content = alpha_bounds.has_pixels;

    m_visible_geometry_cache.source_revision = source_revision;
    m_visible_geometry_cache.framebuffer_width = source_framebuffer.getWidth();
    m_visible_geometry_cache.framebuffer_height = source_framebuffer.getHeight();
    m_visible_geometry_cache.full_local_rect = source_geometry->full_local_rect;
    m_visible_geometry_cache.visible_local_rect = source_geometry->visible_local_rect;
    m_visible_geometry_cache.has_visible_content = source_geometry->has_visible_content;
    m_visible_geometry_cache.valid = true;
    return true;
}

bool ThumbnailRenderer::ensureResources(int output_size)
{
    if (output_size <= 0 || output_size > 2048) {
        return false;
    }

    if (!m_triangle.isValid() && !m_triangle.initialize()) {
        ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - failed to allocate thumbnail VAO");
        return false;
    }

    if (!m_shader.isValid()) {
        std::string vertex_source;
        std::string fragment_source;
        if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
            !Utilities::LoadString("assets/shaders/thumbnail.frag", fragment_source)) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - failed to load shader source");
            return false;
        }
        m_shader.setName("ThumbnailPass");
        m_shader.setSourceNames(
            "assets/shaders/composite.vert",
            "assets/shaders/thumbnail.frag");
        if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - shader compile/link failed");
            return false;
        }
        m_canvasUniform = m_shader.requireUniform("uCanvas", "ThumbnailRenderer::ensureResources");
        m_cropMinUniform = m_shader.requireUniform("uCropMin", "ThumbnailRenderer::ensureResources");
        m_cropMaxUniform = m_shader.requireUniform("uCropMax", "ThumbnailRenderer::ensureResources");
        m_sourceSizeUniform =
            m_shader.requireUniform("uSourceSize", "ThumbnailRenderer::ensureResources");
        if (m_canvasUniform < 0 ||
            m_cropMinUniform < 0 ||
            m_cropMaxUniform < 0 ||
            m_sourceSizeUniform < 0) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - shader uniform missing");
            return false;
        }
        m_shader.use();
        m_shader.setInt(m_canvasUniform, 0);
    }

    if (!m_outputFBO.isValid() ||
        m_outputFBO.getWidth() != output_size ||
        m_outputFBO.getHeight() != output_size) {
        m_outputFBO.destroy();
        if (!m_outputFBO.create(
                "ThumbnailOutput",
                make_output_rgba8_desc(output_size, output_size))) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - failed to create thumbnail FBO");
            return false;
        }
    }

    return true;
}

bool ThumbnailRenderer::renderFromFramebuffer(
    const Framebuffer& source_framebuffer,
    bool crop_to_alpha,
    int output_size,
    std::uint8_t* out_pixels,
    std::size_t out_pixel_bytes)
{
    if (!source_framebuffer.isValid() ||
        output_size <= 0 ||
        !out_pixels ||
        out_pixel_bytes <
            static_cast<std::size_t>(output_size) *
                static_cast<std::size_t>(output_size) * 4u) {
        return false;
    }

    if (!ensureResources(output_size)) {
        return false;
    }

    const int source_width = source_framebuffer.getWidth();
    const int source_height = source_framebuffer.getHeight();
    if (source_width <= 0 || source_height <= 0) {
        return false;
    }

    AlphaBoundsRect crop_bounds{0, 0, source_width, source_height, false};
    if (crop_to_alpha) {
        AlphaBoundsRect bounds;
        if (!m_alphaBoundsReducer.findAlphaBounds(source_framebuffer, &bounds)) {
            bounds = AlphaBoundsRect{0, 0, source_width, source_height, false};
        }
        crop_bounds = padded_alpha_bounds(bounds, source_width, source_height);
    }

    const Texture* source_texture = source_framebuffer.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
        {GlHelpers::kSourceTextureUnit, source_texture->getID()},
    };
    GlHelpers::runFullscreenPass(
        m_triangle, m_outputFBO, GlHelpers::BlendMode::Overwrite,
        tex_bindings, 1,
        [&]() {
            m_shader.use();
            m_shader.setInt(m_canvasUniform, 0);
            m_shader.setVec2(
                m_cropMinUniform,
                static_cast<float>(crop_bounds.min_x) / static_cast<float>(source_width),
                static_cast<float>(crop_bounds.min_y) / static_cast<float>(source_height));
            m_shader.setVec2(
                m_cropMaxUniform,
                static_cast<float>(crop_bounds.max_x_exclusive) /
                    static_cast<float>(source_width),
                static_cast<float>(crop_bounds.max_y_exclusive) /
                    static_cast<float>(source_height));
            m_shader.setVec2(
                m_sourceSizeUniform,
                static_cast<float>(source_width),
                static_cast<float>(source_height));
        });
    render_debug_log_gl_errors("ThumbnailRenderer::renderFromFramebuffer draw");

    return readFramebufferPixels(m_outputFBO, out_pixels, output_size * 4);
}

bool ThumbnailRenderer::readFramebufferPixels(
    Framebuffer& framebuffer,
    void* dst,
    int stride)
{
    return GlHelpers::readFramebufferRgba8TopToBottom(
        framebuffer, m_readbackBuffer, dst, stride);
}

}  // namespace AnimationAPP
