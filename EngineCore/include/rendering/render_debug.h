#pragma once

#include "core/gl_includes.h"

namespace AnimationAPP {

bool render_debug_enabled();
bool input_debug_enabled();
bool render_debug_texture_summary_enabled();
bool render_debug_gl_verbose_enabled();
void render_debug_initialize_gl_debug_output();
void render_debug_insert_gl_message(const char* message);
void render_debug_push_gl_group(const char* label);
void render_debug_pop_gl_group();
void render_debug_label_gl_object(GLenum identifier, GLuint name, const char* label);
void render_debug_log_gl_errors(const char* scope);
void render_debug_log_texture_summary(
    const char* label,
    GLuint texture_id,
    int width,
    int height);
void render_debug_log_texture_summary_for_test(
    const char* label,
    GLuint texture_id,
    int width,
    int height);

} // namespace AnimationAPP
