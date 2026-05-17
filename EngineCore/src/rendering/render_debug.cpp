#include "rendering/render_debug.h"

#include "platform/log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace AnimationAPP {

namespace {

bool env_truthy(const char* value) {
    if (!value || value[0] == '\0') {
        return false;
    }
    return std::strcmp(value, "1") == 0 ||
           std::strcmp(value, "true") == 0 ||
           std::strcmp(value, "TRUE") == 0 ||
           std::strcmp(value, "yes") == 0 ||
           std::strcmp(value, "YES") == 0 ||
           std::strcmp(value, "on") == 0 ||
           std::strcmp(value, "ON") == 0;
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

const char* debug_source_name(GLenum source) {
    switch (source) {
    case GL_DEBUG_SOURCE_API:
        return "api";
    case GL_DEBUG_SOURCE_WINDOW_SYSTEM:
        return "window";
    case GL_DEBUG_SOURCE_SHADER_COMPILER:
        return "shader_compiler";
    case GL_DEBUG_SOURCE_THIRD_PARTY:
        return "third_party";
    case GL_DEBUG_SOURCE_APPLICATION:
        return "application";
    case GL_DEBUG_SOURCE_OTHER:
        return "other";
    default:
        return "unknown";
    }
}

const char* debug_type_name(GLenum type) {
    switch (type) {
    case GL_DEBUG_TYPE_ERROR:
        return "error";
    case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR:
        return "deprecated";
    case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:
        return "undefined";
    case GL_DEBUG_TYPE_PORTABILITY:
        return "portability";
    case GL_DEBUG_TYPE_PERFORMANCE:
        return "performance";
    case GL_DEBUG_TYPE_MARKER:
        return "marker";
    case GL_DEBUG_TYPE_PUSH_GROUP:
        return "push_group";
    case GL_DEBUG_TYPE_POP_GROUP:
        return "pop_group";
    case GL_DEBUG_TYPE_OTHER:
        return "other";
    default:
        return "unknown";
    }
}

const char* debug_severity_name(GLenum severity) {
    switch (severity) {
    case GL_DEBUG_SEVERITY_HIGH:
        return "high";
    case GL_DEBUG_SEVERITY_MEDIUM:
        return "medium";
    case GL_DEBUG_SEVERITY_LOW:
        return "low";
    case GL_DEBUG_SEVERITY_NOTIFICATION:
        return "notification";
    default:
        return "unknown";
    }
}

bool debug_message_is_noise(GLenum type, GLuint id, GLenum severity) {
    if (severity != GL_DEBUG_SEVERITY_LOW &&
        severity != GL_DEBUG_SEVERITY_NOTIFICATION) {
        return false;
    }
    if (type != GL_DEBUG_TYPE_OTHER && type != GL_DEBUG_TYPE_PERFORMANCE) {
        return false;
    }

    // NVIDIA emits these for optional sampler units and buffer residency hints.
    return id == 131204u || id == 131185u;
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

#ifdef USING_DESKTOP_GL
void APIENTRY gl_debug_message_callback(
    GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei length,
    const GLchar* message,
    const void* userParam) {
    (void)userParam;
    if (!render_debug_gl_verbose_enabled() &&
        debug_message_is_noise(type, id, severity)) {
        return;
    }
    const int message_length =
        length > 0 ? static_cast<int>(length) : static_cast<int>(std::strlen(message ? message : ""));
    if (severity == GL_DEBUG_SEVERITY_HIGH) {
        ENGINE_LOG_ERROR(
            "[gl.debug] source=%s type=%s severity=%s id=%u message=%.*s",
            debug_source_name(source),
            debug_type_name(type),
            debug_severity_name(severity),
            id,
            message_length,
            message ? message : "");
    } else if (severity == GL_DEBUG_SEVERITY_MEDIUM ||
               severity == GL_DEBUG_SEVERITY_LOW) {
        ENGINE_LOG_WARN(
            "[gl.debug] source=%s type=%s severity=%s id=%u message=%.*s",
            debug_source_name(source),
            debug_type_name(type),
            debug_severity_name(severity),
            id,
            message_length,
            message ? message : "");
    } else {
        ENGINE_LOG(
            "[gl.debug] source=%s type=%s severity=%s id=%u message=%.*s",
            debug_source_name(source),
            debug_type_name(type),
            debug_severity_name(severity),
            id,
            message_length,
            message ? message : "");
    }
}
#endif

} // namespace

bool render_debug_enabled() {
    static const bool enabled = env_truthy(std::getenv("ANIMATIONAPP_RENDER_DEBUG"));
    return enabled;
}

bool render_debug_texture_summary_enabled() {
    static const bool enabled =
        render_debug_enabled() &&
        env_truthy(std::getenv("ANIMATIONAPP_RENDER_DEBUG_TEXTURES"));
    return enabled;
}

bool render_debug_gl_verbose_enabled() {
    static const bool enabled =
        render_debug_enabled() &&
        env_truthy(std::getenv("ANIMATIONAPP_RENDER_DEBUG_GL_VERBOSE"));
    return enabled;
}

void render_debug_initialize_gl_debug_output() {
    if (!render_debug_enabled()) {
        return;
    }

#ifdef USING_DESKTOP_GL
    const bool has_khr_debug = GLAD_GL_KHR_debug != 0;
    const bool has_arb_debug_output = GLAD_GL_ARB_debug_output != 0;
    ENGINE_LOG(
        "[render.debug] GL debug support KHR_debug=%d ARB_debug_output=%d",
        has_khr_debug ? 1 : 0,
        has_arb_debug_output ? 1 : 0);

    if (has_khr_debug) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(gl_debug_message_callback, nullptr);
        glDebugMessageControl(
            GL_DONT_CARE,
            GL_DONT_CARE,
            GL_DONT_CARE,
            0,
            nullptr,
            GL_TRUE);
        render_debug_insert_gl_message("AnimationAPP KHR_debug enabled");
        return;
    }

    if (has_arb_debug_output) {
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS_ARB);
        glDebugMessageCallbackARB(
            reinterpret_cast<GLDEBUGPROCARB>(gl_debug_message_callback),
            nullptr);
        glDebugMessageControlARB(
            GL_DONT_CARE,
            GL_DONT_CARE,
            GL_DONT_CARE,
            0,
            nullptr,
            GL_TRUE);
        render_debug_insert_gl_message("AnimationAPP ARB_debug_output enabled");
        return;
    }

    ENGINE_LOG("[render.debug] GL debug output unavailable on this context");
#else
    ENGINE_LOG("[render.debug] GL debug output unavailable on this build");
#endif
}

void render_debug_insert_gl_message(const char* message) {
    if (!render_debug_enabled() || !message) {
        return;
    }

#ifdef USING_DESKTOP_GL
    GLint max_length = 256;
    if (GLAD_GL_KHR_debug) {
        glGetIntegerv(GL_MAX_DEBUG_MESSAGE_LENGTH, &max_length);
        const GLsizei length = bounded_debug_string_length(message, max_length);
        glDebugMessageInsert(
            GL_DEBUG_SOURCE_APPLICATION,
            GL_DEBUG_TYPE_MARKER,
            0,
            GL_DEBUG_SEVERITY_NOTIFICATION,
            length,
            message);
    } else if (GLAD_GL_ARB_debug_output) {
        glGetIntegerv(GL_MAX_DEBUG_MESSAGE_LENGTH_ARB, &max_length);
        const GLsizei length = bounded_debug_string_length(message, max_length);
        glDebugMessageInsertARB(
            GL_DEBUG_SOURCE_APPLICATION_ARB,
            GL_DEBUG_TYPE_OTHER_ARB,
            0,
            GL_DEBUG_SEVERITY_LOW_ARB,
            length,
            message);
    }
#endif
}

void render_debug_push_gl_group(const char* label) {
    if (!render_debug_enabled() || !label) {
        return;
    }

#ifdef USING_DESKTOP_GL
    if (GLAD_GL_KHR_debug) {
        GLint max_length = 256;
        glGetIntegerv(GL_MAX_DEBUG_MESSAGE_LENGTH, &max_length);
        const GLsizei length = bounded_debug_string_length(label, max_length);
        glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, length, label);
    } else if (GLAD_GL_ARB_debug_output) {
        char message[256] = {};
        const int written = std::snprintf(
            message,
            sizeof(message),
            "begin %s",
            label);
        if (written > 0) {
            render_debug_insert_gl_message(message);
        }
    }
#endif
}

void render_debug_pop_gl_group() {
    if (!render_debug_enabled()) {
        return;
    }

#ifdef USING_DESKTOP_GL
    if (GLAD_GL_KHR_debug) {
        glPopDebugGroup();
    } else if (GLAD_GL_ARB_debug_output) {
        render_debug_insert_gl_message("end debug group");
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

void render_debug_log_texture_summary(
    const char* label,
    GLuint texture_id,
    int width,
    int height) {
    if (!render_debug_texture_summary_enabled()) {
        return;
    }
    if (texture_id == 0 || width <= 0 || height <= 0) {
        ENGINE_LOG(
            "[render.debug] texture label=%s invalid texture=%u size=%dx%d",
            label ? label : "<null>",
            texture_id,
            width,
            height);
        return;
    }

    GLint previous_read_fbo = 0;
    GLint previous_draw_fbo = 0;
    GLint previous_viewport[4] = {0, 0, 0, 0};
    GLint previous_pack_alignment = 4;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous_draw_fbo);
    glGetIntegerv(GL_VIEWPORT, previous_viewport);
    glGetIntegerv(GL_PACK_ALIGNMENT, &previous_pack_alignment);

    GLuint probe_fbo = 0;
    glGenFramebuffers(1, &probe_fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, probe_fbo);
    glFramebufferTexture2D(
        GL_READ_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        texture_id,
        0);

    const GLenum status = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        ENGINE_LOG_ERROR(
            "[render.debug] texture label=%s fbo incomplete status=0x%x texture=%u size=%dx%d",
            label ? label : "<null>",
            status,
            texture_id,
            width,
            height);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous_read_fbo));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous_draw_fbo));
        glViewport(
            previous_viewport[0],
            previous_viewport[1],
            previous_viewport[2],
            previous_viewport[3]);
        glPixelStorei(GL_PACK_ALIGNMENT, previous_pack_alignment);
        glDeleteFramebuffers(1, &probe_fbo);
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

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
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
            const GLenum read_error = glGetError();
            if (read_error != GL_NO_ERROR) {
                ENGINE_LOG_ERROR(
                    "[render.debug] texture label=%s read failed x=%d y=%d code=0x%x name=%s",
                    label ? label : "<null>",
                    x,
                    y,
                    read_error,
                    gl_error_name(read_error));
                glPixelStorei(GL_PACK_ALIGNMENT, previous_pack_alignment);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous_read_fbo));
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous_draw_fbo));
                glViewport(
                    previous_viewport[0],
                    previous_viewport[1],
                    previous_viewport[2],
                    previous_viewport[3]);
                glDeleteFramebuffers(1, &probe_fbo);
                return;
            }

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

    glPixelStorei(GL_PACK_ALIGNMENT, previous_pack_alignment);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previous_read_fbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previous_draw_fbo));
    glViewport(
        previous_viewport[0],
        previous_viewport[1],
        previous_viewport[2],
        previous_viewport[3]);
    glDeleteFramebuffers(1, &probe_fbo);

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

} // namespace AnimationAPP
