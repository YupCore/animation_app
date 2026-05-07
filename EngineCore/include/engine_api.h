#pragma once
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Opaque engine handle
// ============================================================================
typedef struct EngineCore_* EngineHandle;

// ============================================================================
// Input types
// ============================================================================

typedef enum {
    ENGINE_POINTER_DOWN   = 0,
    ENGINE_POINTER_MOVE   = 1,
    ENGINE_POINTER_UP     = 2,
    ENGINE_POINTER_CANCEL = 3,
} EnginePointerEventType;

typedef enum {
    ENGINE_POINTER_KIND_TOUCH  = 0,
    ENGINE_POINTER_KIND_MOUSE  = 1,
    ENGINE_POINTER_KIND_STYLUS = 2,
} EnginePointerKind;

typedef struct {
    EnginePointerEventType type;
    EnginePointerKind kind;
    float x;
    float y;
    float pressure;  // 0.0 - 1.0
    float tilt_x;    // degrees
    float tilt_y;    // degrees
    int   button;    // mouse button index (0 = left)
} EnginePointerEvent;

typedef struct {
    int   key_code;
    int   modifiers;
    int   is_down;
} EngineKeyEvent;

// ============================================================================
// Init params
// ============================================================================

typedef struct {
    int   viewport_width;
    int   viewport_height;
    const char* assets_path;   // absolute path to the engine assets folder
    const char* docs_path;     // absolute path to user documents / prefs folder
    void  (*log_callback)(int level, const char* msg);
} EngineInitParams;

typedef struct {
    int rendered;  // 1 when dst was updated with a fresh frame, 0 when idle.
    int width;
    int height;
} EngineFrameInfo;

// ============================================================================
// API - Phase 2 will provide implementations
// ============================================================================

EngineHandle engine_create(const EngineInitParams* params);
void         engine_destroy(EngineHandle handle);

void         engine_resize(EngineHandle handle, int width, int height);

// Assumes caller has already bound the appropriate GL context.
void         engine_render(EngineHandle handle, uint64_t frame_id);

// Copy the last rendered frame into dst. dst must be at least width*height*4 bytes.
void         engine_read_pixels(EngineHandle handle, void* dst, int stride);

// Preferred render-thread entry point. Applies queued commands, renders only
// when dirty/active, and copies pixels when a fresh frame exists.
EngineFrameInfo engine_render_frame(EngineHandle handle, uint64_t frame_id, void* dst, int stride);

void         engine_post_pointer(EngineHandle handle, const EnginePointerEvent* event);
void         engine_post_key(EngineHandle handle, const EngineKeyEvent* event);

void         engine_set_log_callback(void (*callback)(int level, const char* msg));
void         engine_set_paths(EngineHandle handle, const char* assets, const char* docs);

// Brush settings — Flutter shell owns the parameter UI; engine applies values each frame.
void         engine_set_brush_color(EngineHandle handle, float r, float g, float b, float a);

// Direct file I/O — Flutter calls these after showing its own file picker.
void         engine_save(EngineHandle handle, const char* path);
void         engine_load(EngineHandle handle, const char* path);

// File dialog integration.
// Flutter calls engine_set_dialog_callback to hook native file-picker requests.
// When the engine needs a file dialog, it fires cb(handle, request_id, is_save, user_data).
// Flutter then shows file_picker and calls engine_deliver_dialog_result with the chosen path.
// path is NULL on cancel.
typedef void (*EngineDialogRequestCallback)(EngineHandle handle, int request_id, int is_save, void* user_data);
void         engine_set_dialog_callback(EngineHandle handle, EngineDialogRequestCallback cb, void* user_data);
void         engine_deliver_dialog_result(EngineHandle handle, int request_id, const char* path);

#ifdef __cplusplus
}
#endif
