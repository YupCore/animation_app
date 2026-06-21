#include "rendering/render_debug.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace AnimationAPP {

namespace {

template <size_t N>
bool cached_env_truthy(const char (&name)[N]) {
    static const bool enabled = envTruthy(std::getenv(name));
    return enabled;
}

const char* gl_error_name(GLenum error) {
    switch (error) {
    case GL_INVALID_ENUM:
        return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:
        return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION:
        return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION:
        return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY:
        return "GL_OUT_OF_MEMORY";
    default:
        return "UNKNOWN_GL_ERROR";
    }
}

GLsizei bounded_debug_string_length(const char* text, GLint max_length) {
    if (!text) {
        return 0;
    }
    const GLint usable_max = max_length > 1 ? max_length - 1 : 255;
    GLsizei length = 0;
    while (length < usable_max && text[length] != '\0') {
        ++length;
    }
    return length;
}

} // namespace

bool render_debug_enabled() {
    return cached_env_truthy("ANIMATIONAPP_RENDER_DEBUG");
}

bool debug_force_render_enabled() {
    return cached_env_truthy("ANIMATIONAPP_DEBUG_FORCE_RENDER");
}

bool playback_trace_enabled() {
    return cached_env_truthy("ANIMATIONAPP_PLAYBACK_TRACE");
}

bool brush_workspace_debug_enabled() {
    return cached_env_truthy("ANIMATIONAPP_BRUSH_WORKSPACE_DEBUG");
}

bool input_debug_enabled() {
    return cached_env_truthy("ANIMATIONAPP_INPUT_DEBUG");
}

bool onion_skin_debug_enabled() {
    return cached_env_truthy("ANIMATIONAPP_ONION_SKIN_DEBUG");
}

bool render_debug_texture_summary_enabled() {
    return render_debug_enabled() &&
           cached_env_truthy("ANIMATIONAPP_RENDER_DEBUG_TEXTURES");
}

void render_debug_push_gl_group(const char* label) {
    if (!render_debug_enabled() || !label) {
        return;
    }

#ifdef USING_DESKTOP_GL
    if (!GLAD_GL_KHR_debug) {
        return;
    }
    GLint max_length = 256;
    glGetIntegerv(GL_MAX_DEBUG_MESSAGE_LENGTH, &max_length);
    const GLsizei length = bounded_debug_string_length(label, max_length);
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, length, label);
#else
    (void)label;
#endif
}

void render_debug_pop_gl_group() {
    if (!render_debug_enabled()) {
        return;
    }

#ifdef USING_DESKTOP_GL
    if (GLAD_GL_KHR_debug) {
        glPopDebugGroup();
    }
#endif
}

void render_debug_label_gl_object(GLenum identifier, GLuint name, const char* label) {
    if (!render_debug_enabled() || name == 0 || !label) {
        return;
    }

#ifdef USING_DESKTOP_GL
    if (!GLAD_GL_KHR_debug) {
        return;
    }
    GLint max_length = 256;
    glGetIntegerv(GL_MAX_LABEL_LENGTH, &max_length);
    const GLsizei length = bounded_debug_string_length(label, max_length);
    glObjectLabel(identifier, name, length, label);
#else
    (void)identifier;
    (void)name;
    (void)label;
#endif
}

void render_debug_log_gl_errors(const char* scope) {
    if (!render_debug_enabled()) {
        return;
    }

    bool had_error = false;
    GLenum error = GL_NO_ERROR;
    while ((error = glGetError()) != GL_NO_ERROR) {
        had_error = true;
        ENGINE_LOG_ERROR(
            "[render.debug] GL error scope=%s code=0x%x name=%s",
            scope ? scope : "<null>",
            error,
            gl_error_name(error));
    }

    if (!had_error) {
        ENGINE_LOG("[render.debug] GL ok scope=%s", scope ? scope : "<null>");
    }
}

void render_debug_log_gl_state(const char* scope) {
    if (!render_debug_enabled()) {
        return;
    }

    GLint current_program = 0;
    GLint read_fbo = 0;
    GLint draw_fbo = 0;
    GLint viewport[4] = {};
    GLint array_buffer = 0;
    GLint uniform_buffer = 0;
    GLint pack_buffer = 0;
    GLint unpack_buffer = 0;
    GLint active_texture = 0;
    GLint source_texture = 0;
    GLint scratch_texture = 0;
    GLint noise_texture = 0;
    GLint canvas_state_texture = 0;

    glGetIntegerv(GL_CURRENT_PROGRAM, &current_program);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_buffer);
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &uniform_buffer);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack_buffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active_texture);

    const auto texture_binding_for_unit = [](GLuint unit) {
        GLint previous_active = 0;
        GLint texture = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previous_active);
        glActiveTexture(GL_TEXTURE0 + unit);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glActiveTexture(static_cast<GLenum>(previous_active));
        return texture;
    };

    source_texture = texture_binding_for_unit(GlHelpers::kSourceTextureUnit);
    scratch_texture = texture_binding_for_unit(GlHelpers::kScratchTextureUnit);
    noise_texture = texture_binding_for_unit(GlHelpers::kNoiseTextureUnit);
    canvas_state_texture =
        texture_binding_for_unit(GlHelpers::kCanvasStateTextureUnit);

    ENGINE_LOG(
        "[render.debug] GL state scope=%s program=%d read_fbo=%d draw_fbo=%d "
        "viewport=(%d,%d %dx%d) array_buffer=%d uniform_buffer=%d "
        "pack_buffer=%d unpack_buffer=%d active_texture=0x%x "
        "tex2d[source=%d scratch=%d noise=%d canvas_state=%d]",
        scope ? scope : "<null>",
        current_program,
        read_fbo,
        draw_fbo,
        viewport[0],
        viewport[1],
        viewport[2],
        viewport[3],
        array_buffer,
        uniform_buffer,
        pack_buffer,
        unpack_buffer,
        active_texture,
        source_texture,
        scratch_texture,
        noise_texture,
        canvas_state_texture);

    render_debug_log_gl_errors(scope);
}

namespace {

void log_texture_summary_impl(
    const char* label,
    GLuint texture_id,
    int width,
    int height) {
    if (texture_id == 0 || width <= 0 || height <= 0) {
        ENGINE_LOG(
            "[render.debug] texture label=%s invalid texture=%u size=%dx%d",
            label ? label : "<null>",
            texture_id,
            width,
            height);
        return;
    }

    if (!GlHelpers::bindScratchFramebuffer(texture_id)) {
        ENGINE_LOG_ERROR(
            "[render.debug] texture label=%s scratch fbo unavailable texture=%u size=%dx%d",
            label ? label : "<null>",
            texture_id,
            width,
            height);
        return;
    }

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        ENGINE_LOG_ERROR(
            "[render.debug] texture label=%s fbo incomplete status=0x%x texture=%u size=%dx%d",
            label ? label : "<null>",
            status,
            texture_id,
            width,
            height);
        GlHelpers::unbindScratchFramebuffer();
        render_debug_log_gl_errors("render_debug_log_texture_summary incomplete");
        return;
    }

    constexpr int kGridX = 9;
    constexpr int kGridY = 9;
    int samples = 0;
    int dark_samples = 0;
    int transparent_samples = 0;
    int opaque_white_samples = 0;
    int nonwhite_samples = 0;
    float min_a = 1.0f;
    float max_a = 0.0f;
    float sum_a = 0.0f;
    float sum_r = 0.0f;
    float sum_g = 0.0f;
    float sum_b = 0.0f;
    float center[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    {
        const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
        const ScopedPackAlignment pack_alignment(1);
        for (int gy = 0; gy < kGridY; ++gy) {
            const int y = kGridY == 1
                ? 0
                : (gy * (height - 1)) / (kGridY - 1);
            for (int gx = 0; gx < kGridX; ++gx) {
                const int x = kGridX == 1
                    ? 0
                    : (gx * (width - 1)) / (kGridX - 1);
                float rgba[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                glReadPixels(x, y, 1, 1, GL_RGBA, GL_FLOAT, rgba);

            if (gx == kGridX / 2 && gy == kGridY / 2) {
                center[0] = rgba[0];
                center[1] = rgba[1];
                center[2] = rgba[2];
                center[3] = rgba[3];
            }

            ++samples;
            min_a = std::min(min_a, rgba[3]);
            max_a = std::max(max_a, rgba[3]);
            sum_r += rgba[0];
            sum_g += rgba[1];
            sum_b += rgba[2];
            sum_a += rgba[3];

            const float brightness = (rgba[0] + rgba[1] + rgba[2]) / 3.0f;
            if (rgba[3] <= 0.01f) {
                ++transparent_samples;
            }
            if (rgba[3] > 0.01f && brightness < 0.25f) {
                ++dark_samples;
            }
            if (rgba[3] >= 0.99f &&
                rgba[0] >= 0.95f &&
                rgba[1] >= 0.95f &&
                rgba[2] >= 0.95f) {
                ++opaque_white_samples;
            }
            if (rgba[3] > 0.01f &&
                (rgba[0] < 0.95f || rgba[1] < 0.95f || rgba[2] < 0.95f)) {
                ++nonwhite_samples;
            }
        }
    }
    }

    GlHelpers::unbindScratchFramebuffer();

    const float inv_samples = samples > 0 ? 1.0f / static_cast<float>(samples) : 0.0f;
    ENGINE_LOG(
        "[render.debug] texture label=%s id=%u size=%dx%d samples=%d "
        "avg_rgba=(%.3f,%.3f,%.3f,%.3f) alpha_minmax=(%.3f,%.3f) "
        "center_rgba=(%.3f,%.3f,%.3f,%.3f) dark=%d transparent=%d "
        "opaque_white=%d nonwhite=%d",
        label ? label : "<null>",
        texture_id,
        width,
        height,
        samples,
        sum_r * inv_samples,
        sum_g * inv_samples,
        sum_b * inv_samples,
        sum_a * inv_samples,
        min_a,
        max_a,
        center[0],
        center[1],
        center[2],
        center[3],
        dark_samples,
        transparent_samples,
        opaque_white_samples,
        nonwhite_samples);
}

} // namespace

void render_debug_log_texture_summary(
    const char* label,
    GLuint texture_id,
    int width,
    int height) {
    if (!render_debug_texture_summary_enabled()) {
        return;
    }
    log_texture_summary_impl(label, texture_id, width, height);
}

void render_debug_log_texture_summary_for_test(
    const char* label,
    GLuint texture_id,
    int width,
    int height) {
    log_texture_summary_impl(label, texture_id, width, height);
}

} // namespace AnimationAPP
