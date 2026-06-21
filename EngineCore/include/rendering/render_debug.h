#pragma once

#include "gpu/gl_includes.h"

namespace AnimationAPP {

bool render_debug_enabled();
bool debug_force_render_enabled();
bool input_debug_enabled();
bool onion_skin_debug_enabled();
bool render_debug_texture_summary_enabled();
// Playback hot-path tracing. When enabled, the engine emits per-tick
// logs covering the preview-task queue, the PBO ring outcome, and the
// engine_render_frame readback. Toggle on with
// ANIMATIONAPP_PLAYBACK_TRACE=1 (or true/yes/on). The companion
// Dart-side flag is read from the same name through Platform.environment.
bool playback_trace_enabled();
// Brush workspace lifecycle tracing. When enabled, the engine emits
// per-call logs around PaintLayerRuntime init/shutdown, paint targets
// initialize, bounded workspace rebuilds, and runtime-table workspace
// acquire/release so the cost of brush stroke commits and any per-frame
// teardown can be diagnosed from a single env var toggle.
// Set ANIMATIONAPP_BRUSH_WORKSPACE_DEBUG=1 to enable.
bool brush_workspace_debug_enabled();
void render_debug_push_gl_group(const char* label);
void render_debug_pop_gl_group();
void render_debug_label_gl_object(GLenum identifier, GLuint name, const char* label);
void render_debug_log_gl_errors(const char* scope); 
void render_debug_log_gl_state(const char* scope);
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
