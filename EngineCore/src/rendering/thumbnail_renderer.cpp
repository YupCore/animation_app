#include "rendering/thumbnail_renderer.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "utils/utilities.h"

#include <glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace AnimationAPP {
namespace {

ThumbnailRenderer::AlphaBounds padded_alpha_bounds(
    const ThumbnailRenderer::AlphaBounds& bounds,
    int width,
    int height)
{
    if (!bounds.has_pixels) {
        return ThumbnailRenderer::AlphaBounds{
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
    return ThumbnailRenderer::AlphaBounds{min_x, min_y, max_x, max_y, true};
}

}  // namespace

void ThumbnailRenderer::shutdown()
{
    m_boundsReduceShader.destroy();
    m_boundsInitShader.destroy();
    m_shader.destroy();
    m_triangle.shutdown();
    m_outputFBO.destroy();
    m_sourceFBO.destroy();
    for (Framebuffer& bounds_fbo : m_boundsFBOs) {
        bounds_fbo.destroy();
    }
    m_boundsFBOs.clear();
    m_readbackBuffer = ReadbackBuffer{};
    m_canvasUniform = -1;
    m_cropMinUniform = -1;
    m_cropMaxUniform = -1;
    m_sourceSizeUniform = -1;
    m_boundsInitCanvasUniform = -1;
    m_boundsInitSourceSizeUniform = -1;
    m_boundsReduceSourceUniform = -1;
    m_boundsReduceSourceSizeUniform = -1;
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
            const Texture2D* tile_texture = tile.framebuffer.getColorTexture();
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
            if (!layer_composite_pass->compositeRasterLayer(
                    tile_state,
                    tile_texture_id,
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

bool ThumbnailRenderer::ensureBoundsResources(int source_width, int source_height)
{
    if (source_width <= 0 || source_height <= 0) {
        return false;
    }
    if (!m_triangle.isValid() && !m_triangle.initialize()) {
        ENGINE_LOG_ERROR("ThumbnailRenderer::ensureBoundsResources - failed to allocate thumbnail VAO");
        return false;
    }

    if (!m_boundsInitShader.isValid()) {
        std::string vertex_source;
        std::string fragment_source;
        if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
            !Utilities::LoadString("assets/shaders/thumbnail_bounds_init.frag", fragment_source)) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureBoundsResources - failed to load init shader");
            return false;
        }
        m_boundsInitShader.setName("ThumbnailBoundsInit");
        m_boundsInitShader.setSourceNames(
            "assets/shaders/composite.vert",
            "assets/shaders/thumbnail_bounds_init.frag");
        if (!m_boundsInitShader.loadFromSource(vertex_source, fragment_source)) {
            return false;
        }
        m_boundsInitCanvasUniform = glGetUniformLocation(
            m_boundsInitShader.getProgram(),
            "uCanvas");
        m_boundsInitSourceSizeUniform = glGetUniformLocation(
            m_boundsInitShader.getProgram(),
            "uSourceSize");
        if (m_boundsInitCanvasUniform < 0 ||
            m_boundsInitSourceSizeUniform < 0) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureBoundsResources - init uniform missing");
            return false;
        }
        m_boundsInitShader.use();
        glUniform1i(m_boundsInitCanvasUniform, 0);
    }

    if (!m_boundsReduceShader.isValid()) {
        std::string vertex_source;
        std::string fragment_source;
        if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
            !Utilities::LoadString("assets/shaders/thumbnail_bounds_reduce.frag", fragment_source)) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureBoundsResources - failed to load reduce shader");
            return false;
        }
        m_boundsReduceShader.setName("ThumbnailBoundsReduce");
        m_boundsReduceShader.setSourceNames(
            "assets/shaders/composite.vert",
            "assets/shaders/thumbnail_bounds_reduce.frag");
        if (!m_boundsReduceShader.loadFromSource(vertex_source, fragment_source)) {
            return false;
        }
        m_boundsReduceSourceUniform = glGetUniformLocation(
            m_boundsReduceShader.getProgram(),
            "uSource");
        m_boundsReduceSourceSizeUniform = glGetUniformLocation(
            m_boundsReduceShader.getProgram(),
            "uSourceSize");
        if (m_boundsReduceSourceUniform < 0 ||
            m_boundsReduceSourceSizeUniform < 0) {
            ENGINE_LOG_ERROR("ThumbnailRenderer::ensureBoundsResources - reduce uniform missing");
            return false;
        }
        m_boundsReduceShader.use();
        glUniform1i(m_boundsReduceSourceUniform, 0);
    }

    std::vector<std::pair<int, int>> levels;
    int width = source_width;
    int height = source_height;
    while (true) {
        levels.emplace_back(width, height);
        if (width == 1 && height == 1) {
            break;
        }
        width = std::max(1, (width + 1) / 2);
        height = std::max(1, (height + 1) / 2);
    }

    if (m_boundsFBOs.size() != levels.size()) {
        for (Framebuffer& bounds_fbo : m_boundsFBOs) {
            bounds_fbo.destroy();
        }
        m_boundsFBOs.clear();
        m_boundsFBOs.resize(levels.size());
    }

    for (std::size_t index = 0; index < levels.size(); ++index) {
        Framebuffer& fbo = m_boundsFBOs[index];
        if (fbo.isValid() &&
            fbo.getWidth() == levels[index].first &&
            fbo.getHeight() == levels[index].second) {
            continue;
        }
        FramebufferDesc desc;
        desc.with_depth = false;
        desc.color.target = GL_TEXTURE_2D;
        desc.color.width = levels[index].first;
        desc.color.height = levels[index].second;
        desc.color.internal_format = GL_RGBA32F;
        desc.color.format = GL_RGBA;
        desc.color.type = GL_FLOAT;
        desc.color.min_filter = GL_NEAREST;
        desc.color.mag_filter = GL_NEAREST;
        desc.color.wrap_s = GL_CLAMP_TO_EDGE;
        desc.color.wrap_t = GL_CLAMP_TO_EDGE;
        if (!fbo.create("ThumbnailBounds", desc)) {
            return false;
        }
    }
    return true;
}

bool ThumbnailRenderer::findAlphaBoundsGpu(
    const Framebuffer& source_framebuffer,
    AlphaBounds* out_bounds)
{
    if (!out_bounds || !source_framebuffer.isValid()) {
        return false;
    }
    const int source_width = source_framebuffer.getWidth();
    const int source_height = source_framebuffer.getHeight();
    if (!ensureBoundsResources(source_width, source_height) ||
        m_boundsFBOs.empty()) {
        return false;
    }
    const Texture2D* source_texture = source_framebuffer.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    Framebuffer& first_level = m_boundsFBOs.front();
    first_level.bind(true);
    gl_pass::setOverwriteState(false);
    m_boundsInitShader.use();
    glUniform1i(m_boundsInitCanvasUniform, 0);
    glUniform2f(
        m_boundsInitSourceSizeUniform,
        static_cast<float>(source_width),
        static_cast<float>(source_height));
    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture->getID());
    m_triangle.draw();

    for (std::size_t index = 1; index < m_boundsFBOs.size(); ++index) {
        Framebuffer& previous = m_boundsFBOs[index - 1u];
        Framebuffer& current = m_boundsFBOs[index];
        const Texture2D* previous_texture = previous.getColorTexture();
        if (!previous_texture || !previous_texture->isValid()) {
            return false;
        }
        current.bind(true);
        gl_pass::setOverwriteState(false);
        m_boundsReduceShader.use();
        glUniform1i(m_boundsReduceSourceUniform, 0);
        glUniform2i(
            m_boundsReduceSourceSizeUniform,
            previous.getWidth(),
            previous.getHeight());
        gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, previous_texture->getID());
        m_triangle.draw();
    }

    const Framebuffer& final_level = m_boundsFBOs.back();
    float bounds_values[4] = {1.0f, 1.0f, 0.0f, 0.0f};
    glBindFramebuffer(GL_READ_FRAMEBUFFER, final_level.getID());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, bounds_values);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    render_debug_log_gl_errors("ThumbnailRenderer::findAlphaBoundsGpu readback");

    if (!(bounds_values[2] > bounds_values[0]) ||
        !(bounds_values[3] > bounds_values[1])) {
        *out_bounds = AlphaBounds{0, 0, source_width, source_height, false};
        return true;
    }

    const int min_x = std::clamp(
        static_cast<int>(std::floor(bounds_values[0] * source_width)),
        0,
        source_width);
    const int min_y = std::clamp(
        static_cast<int>(std::floor(bounds_values[1] * source_height)),
        0,
        source_height);
    const int max_x = std::clamp(
        static_cast<int>(std::ceil(bounds_values[2] * source_width)),
        0,
        source_width);
    const int max_y = std::clamp(
        static_cast<int>(std::ceil(bounds_values[3] * source_height)),
        0,
        source_height);
    *out_bounds = AlphaBounds{
        min_x,
        min_y,
        std::max(min_x + 1, max_x),
        std::max(min_y + 1, max_y),
        true,
    };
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

    AlphaBounds crop_bounds{0, 0, source_width, source_height, false};
    if (crop_to_alpha) {
        AlphaBounds bounds;
        if (!findAlphaBoundsGpu(source_framebuffer, &bounds)) {
            bounds = AlphaBounds{0, 0, source_width, source_height, false};
        }
        crop_bounds = padded_alpha_bounds(bounds, source_width, source_height);
    }

    const Texture2D* source_texture = source_framebuffer.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    m_outputFBO.bind(true);
    gl_pass::setOverwriteState(false);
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
    gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture->getID());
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

    if (row_bytes == width * 4) {
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, dst);
    } else {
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
        m_readbackBuffer.copy_to(dst, width, height, 4, row_bytes);
    }

    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return true;
}

}  // namespace AnimationAPP
