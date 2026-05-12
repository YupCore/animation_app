#pragma once
#include <cstddef>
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

#define ENGINE_POINTER_EVENT_VERSION_1 1u

typedef struct {
    uint32_t size;      // sizeof(EnginePointerEvent)
    uint16_t version;   // ENGINE_POINTER_EVENT_VERSION_1
    uint16_t reserved;  // Must be zero.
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

static inline EnginePointerEvent engine_pointer_event_v1_defaults(void) {
    EnginePointerEvent event = {0};
    event.size = sizeof(EnginePointerEvent);
    event.version = ENGINE_POINTER_EVENT_VERSION_1;
    event.reserved = 0;
    event.type = ENGINE_POINTER_MOVE;
    event.kind = ENGINE_POINTER_KIND_MOUSE;
    event.coordinate_space = ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS;
    event.pressure = 1.0f;
    return event;
}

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
    ENGINE_STATUS_OK = 0,
    ENGINE_STATUS_INVALID_ARGUMENT = 1,
    ENGINE_STATUS_INVALID_HANDLE = 2,
    ENGINE_STATUS_ENGINE_FAILURE = 3,
    ENGINE_STATUS_UNSUPPORTED = 4,
} EngineStatus;

typedef enum {
    ENGINE_COMMAND_BRUSH_SETTINGS_GET = 0,
    ENGINE_COMMAND_BRUSH_SETTINGS_SET = 1,
    ENGINE_COMMAND_BRUSH_PRESET_LIST = 2,
    ENGINE_COMMAND_BRUSH_PRESET_LOAD = 3,
} EngineCommandType;

typedef struct {
    int statusCode; // 0 = success, nonzero = error code
    const uint8_t* payload; // Command payload bytes (ownership stays in engine)
    size_t payload_size; // Size of payload in bytes
} EngineResponse;

void*        engine_create(const EngineInitParams* params);
void         engine_destroy(void* handle);

EngineStatus engine_resize(void* handle, int width, int height);

// Copy the last rendered frame into dst. dst must be at least width*height*4 bytes.
void         engine_read_pixels(void* handle, void* dst, int stride);

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride);

EngineStatus engine_post_movement(void* handle, const EnginePointerEvent* event);
void         engine_post_key(void* handle, const EngineKeyEvent* event);

EngineStatus engine_save(void* handle, const char* path);
EngineStatus engine_load(void* handle, const char* path);

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const uint8_t* payload, size_t payload_size);

const char* engine_last_error(void);
size_t engine_last_error_copy(char* out_buffer, size_t out_buffer_size);

#ifdef __cplusplus
}
#endif
