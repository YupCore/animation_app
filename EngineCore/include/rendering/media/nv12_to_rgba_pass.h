#pragma once

#include "core/gl_includes.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

#include <cstdint>

namespace AnimationAPP {

// Color matrix and range hints for NV12 -> RGBA shader conversion. The decode
// session picks these from the AVColorRange/AVColorSpace of the source frame
// (or the codec defaults) and forwards them to the pass on every upload.
enum class Nv12ColorMatrix : std::uint8_t {
    BT601 = 0u,
    BT709 = 1u,
};

enum class Nv12ColorRange : std::uint8_t {
    Limited = 0u,
    Full = 1u,
};

// Inverse OETF applied after the YUV->RGB matrix in nv12_to_rgba.frag. The
// decode session picks this from the source frame's AVColorTransferCharacteristic
// and forwards it to the pass on every upload. Values match the enum used by
// the decode session exactly so we can pass them through without remapping.
enum class Nv12ColorTransfer : std::uint8_t {
    Unknown = 0u,
    Linear = 1u,
    Srgb = 2u,
    Bt709 = 3u,
};

// Fullscreen shader pass that converts two plane textures (NV12 luma and
// interleaved chroma) into the destination framebuffer's RGBA8 color
// attachment. It owns a single shader program and a single fullscreen
// triangle; per-call state is bound through transient textures supplied by
// the caller.
class Nv12ToRgbaPass {
public:
    [[nodiscard]] bool initialize();
    void shutdown();
    [[nodiscard]] bool recreate();
    [[nodiscard]] bool reloadShaders();

    [[nodiscard]] bool isInitialized() const {
        return m_triangle.isValid() && m_shader.isValid();
    }
    GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

    // Convert and write to dst. Reads `y_texture` (sized width x height) and
    // `uv_texture` (sized width/2 x height/2) on texture units 0 and 1.
    // The destination must be a same-sized GL_RGBA8 framebuffer. Vertical
    // flip is performed by the shader so the picture ends up right-side-up
    // in the destination's bottom-up convention.
    [[nodiscard]] bool convert(
        GLuint y_texture,
        GLuint uv_texture,
        Nv12ColorMatrix matrix,
        Nv12ColorRange range,
        Nv12ColorTransfer transfer,
        bool uv_swapped,
        int bits_per_sample,
        const Framebuffer& dst);

    [[nodiscard]] bool convertPlanar(
        GLuint y_texture,
        GLuint u_texture,
        GLuint v_texture,
        Nv12ColorMatrix matrix,
        Nv12ColorRange range,
        Nv12ColorTransfer transfer,
        bool uv_swapped,
        int bits_per_sample,
        const Framebuffer& dst);

private:
    [[nodiscard]] bool convertInternal(
        GLuint y_texture,
        GLuint uv_texture,
        GLuint v_texture,
        bool planar_chroma,
        Nv12ColorMatrix matrix,
        Nv12ColorRange range,
        Nv12ColorTransfer transfer,
        bool uv_swapped,
        int bits_per_sample,
        const Framebuffer& dst);
    [[nodiscard]] bool loadShaders();
    [[nodiscard]] bool refreshUniformLocations(const char* context);

    Shader m_shader;
    FullscreenTriangle m_triangle;
    GLint m_u_y_texture = -1;
    GLint m_u_uv_texture = -1;
    GLint m_u_v_texture = -1;
    GLint m_u_planar_chroma = -1;
    GLint m_u_color_matrix = -1;
    GLint m_u_color_range = -1;
    GLint m_u_color_transfer = -1;
    GLint m_u_uv_swapped = -1;
    GLint m_u_bits_per_sample = -1;
};

} // namespace AnimationAPP
