#include "rendering/media/nv12_to_rgba_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "utils/utilities.h"

#include <string>

namespace AnimationAPP {

namespace {

GLint to_matrix_uniform(Nv12ColorMatrix matrix) {
    return matrix == Nv12ColorMatrix::BT709 ? 1 : 0;
}

GLint to_range_uniform(Nv12ColorRange range) {
    return range == Nv12ColorRange::Full ? 1 : 0;
}

GLint to_transfer_uniform(Nv12ColorTransfer transfer) {
    return static_cast<GLint>(transfer);
}

} // namespace

bool Nv12ToRgbaPass::initialize() {
    if (!m_triangle.initialize()) {
        ENGINE_LOG_ERROR(
            "Nv12ToRgbaPass::initialize - failed to allocate fullscreen triangle");
        return false;
    }
    return loadShaders();
}

void Nv12ToRgbaPass::shutdown() {
    m_shader.destroy();
    m_u_y_texture = -1;
    m_u_uv_texture = -1;
    m_u_v_texture = -1;
    m_u_planar_chroma = -1;
    m_u_color_matrix = -1;
    m_u_color_range = -1;
    m_u_color_transfer = -1;
    m_u_uv_swapped = -1;
    m_u_bits_per_sample = -1;
    m_triangle.shutdown();
}

bool Nv12ToRgbaPass::recreate() {
    if (!m_triangle.recreate()) {
        ENGINE_LOG_ERROR(
            "Nv12ToRgbaPass::recreate - failed to allocate fullscreen triangle");
        return false;
    }
    if (!m_shader.isValid()) {
        return loadShaders();
    }
    if (!m_shader.recreate()) {
        ENGINE_LOG_ERROR(
            "Nv12ToRgbaPass::recreate - failed to recreate shader program");
        return false;
    }
    return refreshUniformLocations("Nv12ToRgbaPass::recreate");
}

bool Nv12ToRgbaPass::reloadShaders() {
    ENGINE_LOG("Nv12ToRgbaPass::reloadShaders - reloading shader from disk");
    m_shader.destroy();
    m_u_y_texture = -1;
    m_u_uv_texture = -1;
    m_u_v_texture = -1;
    m_u_planar_chroma = -1;
    m_u_color_matrix = -1;
    m_u_color_range = -1;
    m_u_color_transfer = -1;
    m_u_uv_swapped = -1;
    m_u_bits_per_sample = -1;
    return loadShaders();
}

bool Nv12ToRgbaPass::convert(
    GLuint y_texture,
    GLuint uv_texture,
    Nv12ColorMatrix matrix,
    Nv12ColorRange range,
    Nv12ColorTransfer transfer,
    bool uv_swapped,
    int bits_per_sample,
    const Framebuffer& dst) {
    return convertInternal(
        y_texture,
        uv_texture,
        0u,
        false,
        matrix,
        range,
        transfer,
        uv_swapped,
        bits_per_sample,
        dst);
}

bool Nv12ToRgbaPass::convertPlanar(
    GLuint y_texture,
    GLuint u_texture,
    GLuint v_texture,
    Nv12ColorMatrix matrix,
    Nv12ColorRange range,
    Nv12ColorTransfer transfer,
    bool uv_swapped,
    int bits_per_sample,
    const Framebuffer& dst) {
    return convertInternal(
        y_texture,
        u_texture,
        v_texture,
        true,
        matrix,
        range,
        transfer,
        uv_swapped,
        bits_per_sample,
        dst);
}

bool Nv12ToRgbaPass::convertInternal(
    GLuint y_texture,
    GLuint uv_texture,
    GLuint v_texture,
    bool planar_chroma,
    Nv12ColorMatrix matrix,
    Nv12ColorRange range,
    Nv12ColorTransfer transfer,
    bool uv_swapped,
    int bits_per_sample,
    const Framebuffer& dst) {
    if (!m_shader.isValid() || !m_triangle.isValid()) {
        return false;
    }
    if (!dst.isValid()) {
        return false;
    }
    if (y_texture == 0u || uv_texture == 0u ||
        (planar_chroma && v_texture == 0u)) {
        return false;
    }

    const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
        {GlHelpers::kSourceTextureUnit, y_texture},
        {GlHelpers::kScratchTextureUnit, uv_texture},
        {GlHelpers::kNoiseTextureUnit, v_texture},
    };
    const int texture_count = planar_chroma ? 3 : 2;
    return GlHelpers::runFullscreenPass(
        m_triangle,
        dst,
        GlHelpers::BlendMode::Overwrite,
        tex_bindings,
        texture_count,
        [&]() {
            m_shader.use();
            m_shader.setInt(m_u_y_texture, 0);
            m_shader.setInt(m_u_uv_texture, 1);
            m_shader.setInt(m_u_v_texture, 2);
            m_shader.setInt(m_u_planar_chroma, planar_chroma ? 1 : 0);
            m_shader.setInt(m_u_color_matrix, to_matrix_uniform(matrix));
            m_shader.setInt(m_u_color_range, to_range_uniform(range));
            m_shader.setInt(m_u_color_transfer, to_transfer_uniform(transfer));
            m_shader.setInt(m_u_uv_swapped, uv_swapped ? 1 : 0);
            m_shader.setInt(m_u_bits_per_sample, bits_per_sample);
        });
}

bool Nv12ToRgbaPass::loadShaders() {
    std::string vertex_source;
    std::string fragment_source;
    if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
        !Utilities::LoadString("assets/shaders/nv12_to_rgba.frag", fragment_source)) {
        ENGINE_LOG_ERROR("Nv12ToRgbaPass::loadShaders - failed to load shader source");
        return false;
    }
    m_shader.setName("Nv12ToRgbaPass");
    m_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/nv12_to_rgba.frag");
    if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
        ENGINE_LOG_ERROR(
            "Nv12ToRgbaPass::loadShaders - shader compile/link failed");
        return false;
    }
    if (!refreshUniformLocations("Nv12ToRgbaPass::loadShaders")) {
        return false;
    }
    m_shader.use();
    m_shader.setInt(m_u_y_texture, 0);
    m_shader.setInt(m_u_uv_texture, 1);
    m_shader.setInt(m_u_v_texture, 2);
    m_shader.setInt(m_u_planar_chroma, 0);
    m_shader.setInt(m_u_uv_swapped, 0);
    m_shader.setInt(m_u_bits_per_sample, 8);
    return true;
}

bool Nv12ToRgbaPass::refreshUniformLocations(const char* context) {
    m_u_y_texture = m_shader.requireUniform("uYTexture", context);
    m_u_uv_texture = m_shader.requireUniform("uUvTexture", context);
    m_u_v_texture = m_shader.requireUniform("uVTexture", context);
    m_u_planar_chroma = m_shader.requireUniform("uPlanarChroma", context);
    m_u_color_matrix = m_shader.requireUniform("uColorMatrix", context);
    m_u_color_range = m_shader.requireUniform("uColorRange", context);
    m_u_color_transfer = m_shader.requireUniform("uColorTransfer", context);
    m_u_uv_swapped = m_shader.requireUniform("uUvSwapped", context);
    m_u_bits_per_sample = m_shader.requireUniform("uBitsPerSample", context);
    if (m_u_y_texture < 0 || m_u_uv_texture < 0 ||
        m_u_v_texture < 0 || m_u_planar_chroma < 0 ||
        m_u_color_matrix < 0 || m_u_color_range < 0 || m_u_color_transfer < 0 ||
        m_u_uv_swapped < 0 || m_u_bits_per_sample < 0) {
        ENGINE_LOG_ERROR("%s - required uniform missing", context);
        return false;
    }
    return true;
}

} // namespace AnimationAPP
