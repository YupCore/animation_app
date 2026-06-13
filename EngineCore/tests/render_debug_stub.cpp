#include "rendering/render_debug.h"

namespace AnimationAPP {

bool render_debug_enabled() { return false; }
bool debug_force_render_enabled() { return false; }
bool input_debug_enabled() { return false; }
bool onion_skin_debug_enabled() { return false; }
bool render_debug_texture_summary_enabled() { return false; }
bool playback_trace_enabled() { return false; }
void render_debug_push_gl_group(const char* /*label*/) {}
void render_debug_pop_gl_group() {}
void render_debug_label_gl_object(
    GLenum /*identifier*/,
    GLuint /*name*/,
    const char* /*label*/) {}
void render_debug_log_gl_errors(const char* /*scope*/) {}
void render_debug_log_texture_summary(
    const char* /*label*/,
    GLuint /*texture_id*/,
    int /*width*/,
    int /*height*/) {}
void render_debug_log_texture_summary_for_test(
    const char* /*label*/,
    GLuint /*texture_id*/,
    int /*width*/,
    int /*height*/) {}

}  // namespace AnimationAPP
