#include "rendering/media/rgba_to_linear_pass.h"

#include "common/log.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"

#include <string>

namespace AnimationAPP {

namespace {

GLint to_transfer_uniform(MediaColorTransfer transfer) {
    return static_cast<GLint>(transfer);
}

} // namespace

bool RgbaToLinearPass::initialize() {
    if (!m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "RgbaToLinearPass::initialize - failed to allocate fullscreen triangle");
        return false;
    }
    return loadShaders();
}

void RgbaToLinearPass::shutdown() {
    m_shader.destroy();
    m_u_rgba_texture = -1;
    m_u_color_transfer = -1;
    m_u_flip_y = -1;
    m_triangle.shutdown();
}

bool RgbaToLinearPass::recreate() {
    if (!m_triangle.recreate()) {
        ENGINE_LOG_ERROR(
            "RgbaToLinearPass::recreate - failed to allocate fullscreen triangle");
        return false;
    }
    if (!m_shader.isValid()) {
        return loadShaders();
    }
    if (!m_shader.recreate()) {
        ENGINE_LOG_ERROR(
            "RgbaToLinearPass::recreate - failed to recreate shader program");
        return false;
    }
    return refreshUniformLocations("RgbaToLinearPass::recreate");
}

bool RgbaToLinearPass::reloadShaders() {
    ENGINE_LOG("RgbaToLinearPass::reloadShaders - reloading shader from disk");
    m_shader.destroy();
    m_u_rgba_texture = -1;
    m_u_color_transfer = -1;
    m_u_flip_y = -1;
    return loadShaders();
}

bool RgbaToLinearPass::convert(
    GLuint rgba_texture,
    MediaColorTransfer transfer,
    bool flip_y,
    const Framebuffer& dst) {
    if (!m_shader.isValid() || !m_triangle.isValid() || !dst.isValid()) {
        return false;
    }
    if (rgba_texture == 0u) {
        return false;
    }

    const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
        {GlHelpers::kSourceTextureUnit, rgba_texture},
    };
    return GlHelpers::runFullscreenPass(
        m_triangle,
        dst,
        GlHelpers::BlendMode::Overwrite,
        tex_bindings,
        1,
        [&]() {
            m_shader.use();
            m_shader.setInt(m_u_rgba_texture, 0);
            m_shader.setInt(
                m_u_color_transfer,
                to_transfer_uniform(transfer));
            m_shader.setInt(m_u_flip_y, flip_y ? 1 : 0);
        });
}

bool RgbaToLinearPass::loadShaders() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/rgba_to_linear.frag", fragment_source)) {
        ENGINE_LOG_ERROR("RgbaToLinearPass::loadShaders - failed to load shader source");
        return false;
    }
    m_shader.setName("RgbaToLinearPass");
    m_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/rgba_to_linear.frag");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR(
            "RgbaToLinearPass::loadShaders - shader compile/link failed");
        return false;
    }
    if (!refreshUniformLocations("RgbaToLinearPass::loadShaders")) {
        return false;
    }
    m_shader.use();
    m_shader.setInt(m_u_rgba_texture, 0);
    m_shader.setInt(m_u_color_transfer, 2);
    m_shader.setInt(m_u_flip_y, 1);
    return true;
}

bool RgbaToLinearPass::refreshUniformLocations(const char* context) {
    m_u_rgba_texture = m_shader.requireUniform("uRgbaTexture", context);
    m_u_color_transfer = m_shader.requireUniform("uColorTransfer", context);
    m_u_flip_y = m_shader.requireUniform("uFlipY", context);
    if (m_u_rgba_texture < 0 || m_u_color_transfer < 0 || m_u_flip_y < 0) {
        ENGINE_LOG_ERROR("%s - required uniform missing", context);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
