#include "rendering/thumbnail_renderer.h"

#include "platform/log.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "utils/utilities.h"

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

}  // namespace

void ThumbnailRenderer::shutdown()
{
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

const Framebuffer* ThumbnailRenderer::renderRasterPayloadSource(
    const RasterLayerRuntimeState& source_state,
    LayerCompositePass* layer_composite_pass)
{
    if (!layer_composite_pass) {
        return nullptr;
    }

    if (source_state.tiled_runtime &&
        source_state.tiled_runtime->isInitialized()) {
        const int source_width = static_cast<int>(source_state.width);
        const int source_height = static_cast<int>(source_state.height);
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
        LayerCompositeState tile_state;
        tile_state.source_width = source_state.width;
        tile_state.source_height = source_state.height;
        tile_state.opacity = 1.0f;
        for (const RasterTileRuntime& tile : source_state.tiled_runtime->tiles()) {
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
            tile_state.source_origin =
                glm::vec2(static_cast<float>(bounds.x), static_cast<float>(bounds.y));
            tile_state.source_texture_width =
                static_cast<std::uint32_t>(bounds.width);
            tile_state.source_texture_height =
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

    if (source_state.paint_workspace &&
        source_state.paint_workspace->isValid() &&
        !source_state.paint_workspace->usesBoundedWorkspace()) {
        return source_state.paint_workspace->getDisplayFramebuffer();
    }

    return nullptr;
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
        m_canvasUniform = glGetUniformLocation(m_shader.getProgram(), "uCanvas");
        m_cropMinUniform = glGetUniformLocation(m_shader.getProgram(), "uCropMin");
        m_cropMaxUniform = glGetUniformLocation(m_shader.getProgram(), "uCropMax");
        m_sourceSizeUniform =
            glGetUniformLocation(m_shader.getProgram(), "uSourceSize");
        if (m_canvasUniform < 0 ||
            m_cropMinUniform < 0 ||
            m_cropMaxUniform < 0 ||
            m_sourceSizeUniform < 0) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureResources - shader uniform missing");
            return false;
        }
        m_shader.use();
        glUniform1i(m_canvasUniform, 0);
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

    GlRenderDevice::bindFramebuffer(m_outputFBO, true);
    GlRenderDevice::setOverwriteState(false);
    m_shader.use();
    glUniform1i(m_canvasUniform, 0);
    glUniform2f(
        m_cropMinUniform,
        static_cast<float>(crop_bounds.min_x) / static_cast<float>(source_width),
        static_cast<float>(crop_bounds.min_y) / static_cast<float>(source_height));
    glUniform2f(
        m_cropMaxUniform,
        static_cast<float>(crop_bounds.max_x_exclusive) /
            static_cast<float>(source_width),
        static_cast<float>(crop_bounds.max_y_exclusive) /
            static_cast<float>(source_height));
    glUniform2f(
        m_sourceSizeUniform,
        static_cast<float>(source_width),
        static_cast<float>(source_height));
    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kSourceTextureUnit, source_texture->getID());
    m_triangle.draw();
    render_debug_log_gl_errors("ThumbnailRenderer::renderFromFramebuffer draw");

    return readFramebufferPixels(m_outputFBO, out_pixels, output_size * 4);
}

bool ThumbnailRenderer::readFramebufferPixels(
    Framebuffer& framebuffer,
    void* dst,
    int stride)
{
    if (!dst || !framebuffer.isValid()) {
        return false;
    }

    const int width = framebuffer.getWidth();
    const int height = framebuffer.getHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }

    const int row_bytes = (stride > 0) ? stride : width * 4;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer.getID());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    if (!m_readbackBuffer.ensure_size(width, height, 4)) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    std::uint8_t* scratch = m_readbackBuffer.data();
    if (!scratch) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, scratch);
    const bool copied = m_readbackBuffer.copy_to(dst, width, height, 4, row_bytes);

    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return copied;
}

}  // namespace AnimationAPP


