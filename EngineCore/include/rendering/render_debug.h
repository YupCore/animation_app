#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP {

bool render_debug_enabled();
void render_debug_log_gl_errors(const char* scope);
void render_debug_log_texture_summary(
    const char* label,
    GLuint texture_id,
    int width,
    int height);

} // namespace AnimationAPP
