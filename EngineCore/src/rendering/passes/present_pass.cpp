#include "rendering/passes/present_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <string>

namespace AnimationAPP {

bool PresentPass::initialize() {
    if (!m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "PresentPass::initialize - failed to allocate fullscreen triangle");
        return false;
    }
    return loadShader();
}

bool PresentPass::recreate() {
    if (!m_triangle.recreate()) {
        ENGINE_LOG_ERROR(
            "PresentPass::recreate - failed to allocate fullscreen triangle");
        return false;
    }
    if (m_shader.isValid()) {
        if (!m_shader.recreate()) {
            return false;
        }
        if (!refreshUniformLocations("PresentPass::recreate")) {
            return false;
        }
        m_shader.use();
        m_shader.setInt(m_uCanvas, 0);
        return true;
    }
    return loadShader();
}

void PresentPass::shutdown() {
    m_shader.destroy();
    m_uCanvas = -1;
    m_uSourceSize = -1;
    m_uDestRect = -1;
    m_uSamplingMode = -1;
    m_uTransparencyBackgroundMode = -1;
    m_uTransparencyBackgroundColor = -1;
    m_triangle.shutdown();
}

void PresentPass::setTransparencyBackground(
    TransparencyBackgroundMode mode,
    float r,
    float g,
    float b) {
    m_transparency_background_mode = mode;
    m_transparency_background_color[0] = r;
    m_transparency_background_color[1] = g;
    m_transparency_background_color[2] = b;
}

bool PresentPass::presentToOutput(
    const Framebuffer& composition_output,
    Framebuffer& output_target,
    const PresentOutputRect* output_rect) {
    if (!m_shader.isValid() || !m_triangle.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] PresentPass::present invalid shader=%d triangle=%d",
                m_shader.isValid() ? 1 : 0,
                m_triangle.isValid() ? 1 : 0);
        }
        return false;
    }
    if (!composition_output.isValid() || !output_target.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR(
                "[render.debug] PresentPass::present invalid fbo composition_valid=%d output_valid=%d",
                composition_output.isValid() ? 1 : 0,
                output_target.isValid() ? 1 : 0);
        }
        return false;
    }

    const Texture* source_texture = composition_output.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG_ERROR("[render.debug] PresentPass::present invalid source texture");
        }
        return false;
    }

    if (render_debug_enabled()) {
        const GLenum status = GlHelpers::checkBoundFramebuffer();
        ENGINE_LOG(
            "[render.debug] PresentPass::presentToOutput source_tex=%u source_size=%dx%d output_fbo=%u output_size=%dx%d status=0x%x",
            source_texture->getID(),
            composition_output.getWidth(),
            composition_output.getHeight(),
            output_target.getID(),
            output_target.getWidth(),
            output_target.getHeight(),
            status);
    }

    const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
        {GlHelpers::kSourceTextureUnit, source_texture->getID()},
    };
    GlHelpers::runFullscreenPass(
        m_triangle,
        output_target, GlHelpers::BlendMode::Overwrite,
        tex_bindings, 1,
        [&]() {
            m_shader.use();
            m_shader.setInt(m_uCanvas, 0);
            m_shader.setInt(
                m_uSamplingMode,
                m_sampling_mode == ViewportSamplingMode::Filtered ? 1 : 0);
            m_shader.setInt(
                m_uTransparencyBackgroundMode,
                m_transparency_background_mode == TransparencyBackgroundMode::Solid
                    ? 1
                    : 0);
            m_shader.setVec3(
                m_uTransparencyBackgroundColor,
                m_transparency_background_color[0],
                m_transparency_background_color[1],
                m_transparency_background_color[2]);
            m_shader.setVec2(
                m_uSourceSize,
                static_cast<float>(composition_output.getWidth()),
                static_cast<float>(composition_output.getHeight()));

            PresentOutputRect dest = {
                0, 0,
                output_target.getWidth(),
                output_target.getHeight(),
            };
            if (output_rect && output_rect->isValid()) {
                dest = *output_rect;
            }
            m_shader.setVec4(
                m_uDestRect,
                static_cast<float>(dest.left),
                static_cast<float>(dest.bottom),
                static_cast<float>(dest.width),
                static_cast<float>(dest.height));
        });
    render_debug_log_gl_errors("PresentPass::presentToOutput draw");

    return true;
}

bool PresentPass::presentToScreen(
    const Framebuffer& source_output,
    int screen_width,
    int screen_height) {
    if (!m_shader.isValid() || !m_triangle.isValid()) {
        return false;
    }
    if (!source_output.isValid() || screen_width <= 0 || screen_height <= 0) {
        return false;
    }
    const Texture* source_texture = source_output.getColorTexture();
    if (!source_texture || !source_texture->isValid()) {
        return false;
    }

    GlHelpers::bindDefaultFramebuffer(screen_width, screen_height);
    const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);

    m_shader.use();
    m_shader.setInt(m_uCanvas, 0);
    m_shader.setInt(
        m_uSamplingMode,
        m_sampling_mode == ViewportSamplingMode::Filtered ? 1 : 0);
    m_shader.setInt(
        m_uTransparencyBackgroundMode,
        m_transparency_background_mode == TransparencyBackgroundMode::Solid
            ? 1
            : 0);
    m_shader.setVec3(
        m_uTransparencyBackgroundColor,
        m_transparency_background_color[0],
        m_transparency_background_color[1],
        m_transparency_background_color[2]);
    m_shader.setVec2(
        m_uSourceSize,
        static_cast<float>(source_output.getWidth()),
        static_cast<float>(source_output.getHeight()));
    m_shader.setVec4(
        m_uDestRect,
        0.0f,
        0.0f,
        static_cast<float>(screen_width),
        static_cast<float>(screen_height));

    GlHelpers::bindTexture2D(
        GlHelpers::kSourceTextureUnit, source_texture->getID());
    m_triangle.draw();
    render_debug_log_gl_errors("PresentPass::presentToScreen draw");
    return true;
}

bool PresentPass::reloadShaders() {
    ENGINE_LOG("PresentPass::reloadShaders - reloading shader from disk");
    m_shader.destroy();
    m_uCanvas = -1;
    m_uSourceSize = -1;
    m_uDestRect = -1;
    m_uSamplingMode = -1;
    m_uTransparencyBackgroundMode = -1;
    m_uTransparencyBackgroundColor = -1;
    return loadShader();
}

bool PresentPass::loadShader() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/present.frag", fragment_source)) {
        ENGINE_LOG_ERROR("PresentPass::loadShader - failed to load shader source from assets");
        return false;
    }

    m_shader.setName("PresentPass");
    m_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/present.frag");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR("PresentPass::loadShader - shader compile/link failed");
        return false;
    }

    if (!refreshUniformLocations("PresentPass::loadShader")) {
        return false;
    }

    m_shader.use();
    m_shader.setInt(m_uCanvas, 0);
    return true;
}

bool PresentPass::refreshUniformLocations(const char* context) {
    m_uCanvas = m_shader.requireUniform("uCanvas", context);
    m_uSourceSize = m_shader.requireUniform("uSourceSize", context);
    m_uDestRect = m_shader.requireUniform("uDestRect", context);
    m_uSamplingMode = m_shader.requireUniform("uSamplingMode", context);
    m_uTransparencyBackgroundMode =
        m_shader.requireUniform("uTransparencyBackgroundMode", context);
    m_uTransparencyBackgroundColor =
        m_shader.requireUniform("uTransparencyBackgroundColor", context);
    if (m_uCanvas < 0 ||
        m_uSourceSize < 0 ||
        m_uDestRect < 0 ||
        m_uSamplingMode < 0 ||
        m_uTransparencyBackgroundMode < 0 ||
        m_uTransparencyBackgroundColor < 0) {
        ENGINE_LOG_ERROR("%s - required uniform missing", context);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
