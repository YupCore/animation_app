#include "rendering/passes/alpha_bounds_gpu_reducer.h"

#include "platform/log.h"

#include "rendering/gl/gl_helpers.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace AnimationAPP {

void AlphaBoundsGpuReducer::shutdown()
{
    m_boundsReduceShader.destroy();
    m_boundsInitShader.destroy();
    m_triangle.shutdown();
    for (Framebuffer& bounds_fbo : m_boundsFBOs) {
        bounds_fbo.destroy();
    }
    m_boundsFBOs.clear();
    m_boundsInitCanvasUniform = -1;
    m_boundsInitSourceSizeUniform = -1;
    m_boundsReduceSourceUniform = -1;
    m_boundsReduceSourceSizeUniform = -1;
}

void AlphaBoundsGpuReducer::reloadShaders()
{
    ENGINE_LOG("AlphaBoundsGpuReducer::reloadShaders - destroying shaders for lazy reload");
    m_boundsInitShader.destroy();
    m_boundsReduceShader.destroy();
    m_boundsInitCanvasUniform = -1;
    m_boundsInitSourceSizeUniform = -1;
    m_boundsReduceSourceUniform = -1;
    m_boundsReduceSourceSizeUniform = -1;
}

bool AlphaBoundsGpuReducer::ensureResources(int source_width, int source_height)
{
    if (source_width <= 0 || source_height <= 0) {
        return false;
    }
    if (!m_triangle.isValid() && !m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "AlphaBoundsGpuReducer::ensureResources - failed to allocate fullscreen triangle");
        return false;
    }

    if (!m_boundsInitShader.isValid()) {
        std::string vertex_source;
        std::string fragment_source;
        if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
            !Utilities::LoadString("assets/shaders/thumbnail_bounds_init.frag", fragment_source)) {
            ENGINE_LOG_ERROR(
                "AlphaBoundsGpuReducer::ensureResources - failed to load init shader");
            return false;
        }
        m_boundsInitShader.setName("AlphaBoundsInit");
        m_boundsInitShader.setSourceNames(
            "assets/shaders/composite.vert",
            "assets/shaders/thumbnail_bounds_init.frag");
        if (!m_boundsInitShader.loadFromSource(vertex_source, fragment_source)) {
            return false;
        }
        m_boundsInitCanvasUniform = m_boundsInitShader.requireUniform(
            "uCanvas", "AlphaBoundsGpuReducer::ensureResources");
        m_boundsInitSourceSizeUniform = m_boundsInitShader.requireUniform(
            "uSourceSize", "AlphaBoundsGpuReducer::ensureResources");
        if (m_boundsInitCanvasUniform < 0 ||
            m_boundsInitSourceSizeUniform < 0) {
            ENGINE_LOG_ERROR(
                "AlphaBoundsGpuReducer::ensureResources - init uniform missing");
            return false;
        }
        m_boundsInitShader.use();
        m_boundsInitShader.setInt(m_boundsInitCanvasUniform, 0);
    }

    if (!m_boundsReduceShader.isValid()) {
        std::string vertex_source;
        std::string fragment_source;
        if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
            !Utilities::LoadString(
                "assets/shaders/thumbnail_bounds_reduce.frag",
                fragment_source)) {
            ENGINE_LOG_ERROR(
                "AlphaBoundsGpuReducer::ensureResources - failed to load reduce shader");
            return false;
        }
        m_boundsReduceShader.setName("AlphaBoundsReduce");
        m_boundsReduceShader.setSourceNames(
            "assets/shaders/composite.vert",
            "assets/shaders/thumbnail_bounds_reduce.frag");
        if (!m_boundsReduceShader.loadFromSource(vertex_source, fragment_source)) {
            return false;
        }
        m_boundsReduceSourceUniform = m_boundsReduceShader.requireUniform(
            "uSource", "AlphaBoundsGpuReducer::ensureResources");
        m_boundsReduceSourceSizeUniform = m_boundsReduceShader.requireUniform(
            "uSourceSize", "AlphaBoundsGpuReducer::ensureResources");
        if (m_boundsReduceSourceUniform < 0 ||
            m_boundsReduceSourceSizeUniform < 0) {
            ENGINE_LOG_ERROR(
                "AlphaBoundsGpuReducer::ensureResources - reduce uniform missing");
            return false;
        }
        m_boundsReduceShader.use();
        m_boundsReduceShader.setInt(m_boundsReduceSourceUniform, 0);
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
        desc.color.sampler.min_filter = GL_NEAREST;
        desc.color.sampler.mag_filter = GL_NEAREST;
        desc.color.sampler.wrap_s = GL_CLAMP_TO_EDGE;
        desc.color.sampler.wrap_t = GL_CLAMP_TO_EDGE;
        if (!fbo.create("AlphaBoundsReduce", desc)) {
            return false;
        }
    }
    return true;
}

bool AlphaBoundsGpuReducer::findAlphaBounds(
    const Framebuffer& source_framebuffer,
    AlphaBoundsRect* out_bounds)
{
    if (!out_bounds || !source_framebuffer.isValid()) {
        return false;
    }
    const int source_width = source_framebuffer.getWidth();
    const int source_height = source_framebuffer.getHeight();
    if (!ensureResources(source_width, source_height) ||
        m_boundsFBOs.empty()) {
        return false;
    }
    const Texture* source_texture = source_framebuffer.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    Framebuffer& first_level = m_boundsFBOs.front();
    const GlHelpers::FullscreenTextureBinding init_bindings[] = {
        {GlHelpers::kSourceTextureUnit, source_texture->getID()},
    };
    GlHelpers::runFullscreenPass(
        m_triangle, first_level, GlHelpers::BlendMode::Overwrite,
        init_bindings, 1,
        [&]() {
            m_boundsInitShader.use();
            m_boundsInitShader.setInt(m_boundsInitCanvasUniform, 0);
            m_boundsInitShader.setVec2(
                m_boundsInitSourceSizeUniform,
                static_cast<float>(source_width),
                static_cast<float>(source_height));
        });

    for (std::size_t index = 1; index < m_boundsFBOs.size(); ++index) {
        Framebuffer& previous = m_boundsFBOs[index - 1u];
        Framebuffer& current = m_boundsFBOs[index];
        const Texture* previous_texture = previous.getColorTexture();
        if (!previous_texture || !previous_texture->isValid()) {
            return false;
        }
        const GlHelpers::FullscreenTextureBinding reduce_bindings[] = {
            {GlHelpers::kSourceTextureUnit, previous_texture->getID()},
        };
        GlHelpers::runFullscreenPass(
            m_triangle, current, GlHelpers::BlendMode::Overwrite,
            reduce_bindings, 1,
            [&]() {
                m_boundsReduceShader.use();
                m_boundsReduceShader.setInt(m_boundsReduceSourceUniform, 0);
                m_boundsReduceShader.setIVec2(
                    m_boundsReduceSourceSizeUniform,
                    previous.getWidth(),
                    previous.getHeight());
            });
    }

    const Framebuffer& final_level = m_boundsFBOs.back();
    float bounds_values[4] = {1.0f, 1.0f, 0.0f, 0.0f};
    GlHelpers::readFramebufferFloatRgbaPixel(final_level, 0, 0, bounds_values);
    render_debug_log_gl_errors("AlphaBoundsGpuReducer::findAlphaBounds readback");

    if (!(bounds_values[2] > bounds_values[0]) ||
        !(bounds_values[3] > bounds_values[1])) {
        *out_bounds = AlphaBoundsRect{0, 0, source_width, source_height, false};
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
    *out_bounds = AlphaBoundsRect{
        min_x,
        min_y,
        std::max(min_x + 1, max_x),
        std::max(min_y + 1, max_y),
        true,
    };
    return true;
}

} // namespace AnimationAPP


