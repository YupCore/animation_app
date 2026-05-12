#pragma once
#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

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

typedef enum {
    ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS = 0,
    ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS = 1,
} EnginePointerCoordinateSpace;

typedef struct {
    EnginePointerEventType type;
    EnginePointerKind kind;
    EnginePointerCoordinateSpace coordinate_space;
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
    uint64_t readback_time_us; // engine readback duration when rendered == 1
} EngineFrameInfo;

typedef enum {
    ENGINE_COMMAND_BRUSH_SETTINGS_GET = 0,
    ENGINE_COMMAND_BRUSH_SETTINGS_SET = 1,
    ENGINE_COMMAND_BRUSH_PRESET_LIST = 2,
    ENGINE_COMMAND_BRUSH_PRESET_LOAD = 3,
} EngineCommandType;

typedef struct {
    int statusCode; // 0 = success, nonzero = error code
    const char* json_payload; // Command payload bytes (ownership stays in engine)
    size_t payload_size;      // Size of json_payload in bytes
} EngineResponse;

void*        engine_create(const EngineInitParams* params);
void         engine_destroy(void* handle);

void         engine_resize(void* handle, int width, int height);

// Copy the last rendered frame into dst. dst must be at least width*height*4 bytes.
void         engine_read_pixels(void* handle, void* dst, int stride);

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride);

void         engine_post_movement(void* handle, const EnginePointerEvent* event);
void         engine_post_key(void* handle, const EngineKeyEvent* event);

void         engine_save(void* handle, const char* path);
void         engine_load(void* handle, const char* path);

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const char* json_command, size_t payload_size);

#ifdef __cplusplus
}
#endif
