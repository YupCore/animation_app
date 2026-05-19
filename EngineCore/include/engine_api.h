#pragma once
#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
#include <cstring>
#else
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#endif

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

#define ENGINE_POINTER_EVENT_VERSION_2 2u
#define ENGINE_POINTER_INPUT_FLAG_HAS_ORIENTATION_RADIANS (1u << 0)
#define ENGINE_POINTER_INPUT_FLAG_HAS_TILT_RADIANS (1u << 1)
#define ENGINE_INPUT_BATCH_MAGIC_V2 0x32545049u
#define ENGINE_INPUT_BATCH_VERSION_2 2u

typedef struct {
    uint32_t size;      // sizeof(EnginePointerEvent)
    uint16_t version;   // ENGINE_POINTER_EVENT_VERSION_2
    uint16_t phase;      // EnginePointerEventType
    uint16_t kind;       // EnginePointerKind
    uint16_t coordinate_space;  // EnginePointerCoordinateSpace
    uint32_t layout_padding0;   // Keeps pointer_id 8-byte aligned in wire ABI.
    int64_t pointer_id;
    double timestamp_seconds;
    float x;
    float y;
    float pressure;  // 0.0 - 1.0
    float tilt_x;    // degrees
    float tilt_y;    // degrees
    float orientation_radians;  // stylus orientation/ascension direction
    float tilt_radians;         // stylus tilt inclination magnitude
    uint32_t buttons;
    uint32_t modifiers;
    uint32_t input_flags; // ENGINE_POINTER_INPUT_FLAG_*
} EnginePointerEvent;

static inline EnginePointerEvent engine_pointer_event_v2_defaults(void) {
    EnginePointerEvent event = {0};
    event.size = sizeof(EnginePointerEvent);
    event.version = ENGINE_POINTER_EVENT_VERSION_2;
    event.phase = (uint16_t)ENGINE_POINTER_MOVE;
    event.kind = (uint16_t)ENGINE_POINTER_KIND_MOUSE;
    event.coordinate_space = (uint16_t)ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS;
    event.layout_padding0 = 0;
    event.pointer_id = 0;
    event.timestamp_seconds = 0.0;
    event.pressure = 1.0f;
    event.buttons = 0;
    event.modifiers = 0;
    event.input_flags = 0;
    return event;
}

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t event_size;
    uint32_t event_count;
} EngineInputBatchHeaderV2;

typedef struct {
    EngineInputBatchHeaderV2 header;
    const uint8_t* events_bytes;
} EngineInputBatchViewV2;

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

#define ENGINE_PROJECT_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS (1u << 0)
#define ENGINE_COMPOSITION_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1 1u
#define ENGINE_LAYER_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_PROJECT_SNAPSHOT_VERSION_1 1u
#define ENGINE_COMPOSITION_SUMMARY_VERSION_1 1u
#define ENGINE_COMPOSITION_LAYER_LIST_VERSION_1 1u
#define ENGINE_LAYER_SUMMARY_VERSION_1 1u
#define ENGINE_ONION_SKIN_SETTINGS_VERSION_1 1u
#define ENGINE_COMPOSITION_TIMELINE_VERSION_1 1u
#define ENGINE_RASTER_LAYER_TIMELINE_VERSION_1 1u
#define ENGINE_EXPOSURE_SPAN_SUMMARY_VERSION_1 1u
#define ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1 1u
#define ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1 1u
#define ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1 1u
#define ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY 128u
#define ENGINE_LAYER_SUMMARY_NAME_CAPACITY 128u

typedef enum {
    ENGINE_LAYER_KIND_RASTER = 0,
    ENGINE_LAYER_KIND_COMPOSITION = 7,
} EngineLayerKind;

typedef enum {
    ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT = 0,
    ENGINE_EXPOSURE_CREATION_SINGLE_FRAME = 1,
    ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE = 2,
} EngineExposureCreationMode;

typedef enum {
    ENGINE_PRE_POST_NONE = 0,
    ENGINE_PRE_POST_HOLD = 1,
    ENGINE_PRE_POST_LOOP = 2,
    ENGINE_PRE_POST_PING_PONG = 3,
} EnginePrePostBehavior;

typedef enum {
    ENGINE_ONION_SKIN_BY_TIMELINE_FRAME = 0,
    ENGINE_ONION_SKIN_BY_DISTINCT_DRAWING = 1,
} EngineOnionSkinSampling;

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t fps_numerator;
    uint32_t fps_denominator;
    uint32_t duration_frames;
    float background_rgba[4];
} EngineProjectCreateParams;

static inline EngineProjectCreateParams engine_project_create_params_defaults_v1(void) {
    EngineProjectCreateParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineProjectCreateParams);
    params.version = ENGINE_PROJECT_CREATE_PARAMS_VERSION_1;
    params.width = 1920u;
    params.height = 1080u;
    params.fps_numerator = 60u;
    params.fps_denominator = 1u;
    params.duration_frames = 600u;
    params.background_rgba[0] = 1.0f;
    params.background_rgba[1] = 1.0f;
    params.background_rgba[2] = 1.0f;
    params.background_rgba[3] = 1.0f;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t width;
    uint32_t height;
    uint32_t fps_numerator;
    uint32_t fps_denominator;
    uint32_t duration_frames;
    float background_rgba[4];
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineCompositionSettingsParams;

static inline EngineCompositionSettingsParams engine_composition_settings_params_defaults_v1(void) {
    EngineCompositionSettingsParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineCompositionSettingsParams);
    params.version = ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1;
    params.composition_id = 0u;
    params.width = 1920u;
    params.height = 1080u;
    params.fps_numerator = 60u;
    params.fps_denominator = 1u;
    params.duration_frames = 600u;
    params.background_rgba[0] = 1.0f;
    params.background_rgba[1] = 1.0f;
    params.background_rgba[2] = 1.0f;
    params.background_rgba[3] = 1.0f;
    params.reserved0 = 0u;
    params.reserved1 = 0u;
    params.reserved2 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t duration_frames;
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineCompositionCreateParams;

static inline EngineCompositionCreateParams engine_composition_create_params_defaults_v1(void) {
    EngineCompositionCreateParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineCompositionCreateParams);
    params.version = ENGINE_COMPOSITION_CREATE_PARAMS_VERSION_1;
    params.width = 1920u;
    params.height = 1080u;
    params.duration_frames = 600u;
    params.reserved0 = 0u;
    params.reserved1 = 0u;
    params.reserved2 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t default_composition_id;
    uint32_t active_composition_id;
    uint32_t composition_count;
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineProjectSnapshot;

static inline EngineProjectSnapshot engine_project_snapshot_defaults_v1(void) {
    EngineProjectSnapshot snapshot = {0};
    snapshot.struct_size = (uint32_t)sizeof(EngineProjectSnapshot);
    snapshot.version = ENGINE_PROJECT_SNAPSHOT_VERSION_1;
    snapshot.default_composition_id = 0u;
    snapshot.active_composition_id = 0u;
    snapshot.composition_count = 0u;
    snapshot.reserved0 = 0u;
    snapshot.reserved1 = 0u;
    snapshot.reserved2 = 0u;
    return snapshot;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t width;
    uint32_t height;
    uint32_t fps_numerator;
    uint32_t fps_denominator;
    uint32_t duration_frames;
    float background_rgba[4];
    char name[ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY];
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineCompositionSummary;

static inline EngineCompositionSummary engine_composition_summary_defaults_v1(void) {
    EngineCompositionSummary summary = {0};
    summary.struct_size = (uint32_t)sizeof(EngineCompositionSummary);
    summary.version = ENGINE_COMPOSITION_SUMMARY_VERSION_1;
    summary.composition_id = 0u;
    summary.width = 0u;
    summary.height = 0u;
    summary.fps_numerator = 0u;
    summary.fps_denominator = 0u;
    summary.duration_frames = 0u;
    summary.background_rgba[0] = 0.0f;
    summary.background_rgba[1] = 0.0f;
    summary.background_rgba[2] = 0.0f;
    summary.background_rgba[3] = 0.0f;
    summary.name[0] = '\0';
    summary.reserved0 = 0u;
    summary.reserved1 = 0u;
    summary.reserved2 = 0u;
    return summary;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_count;
    uint32_t active_layer_id;
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineCompositionLayerList;

static inline EngineCompositionLayerList engine_composition_layer_list_defaults_v1(void) {
    EngineCompositionLayerList list = {0};
    list.struct_size = (uint32_t)sizeof(EngineCompositionLayerList);
    list.version = ENGINE_COMPOSITION_LAYER_LIST_VERSION_1;
    list.composition_id = 0u;
    list.layer_count = 0u;
    list.active_layer_id = 0u;
    list.reserved0 = 0u;
    list.reserved1 = 0u;
    list.reserved2 = 0u;
    return list;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    uint32_t order;
    uint32_t kind;
    uint32_t visible;
    uint32_t locked;
    uint32_t fx_count;
    uint32_t source_composition_id;
    char name[ENGINE_LAYER_SUMMARY_NAME_CAPACITY];
    uint32_t reserved0;
    int64_t start_frame;
    int64_t end_frame_exclusive;
} EngineLayerSummary;

static inline EngineLayerSummary engine_layer_summary_defaults_v1(void) {
    EngineLayerSummary summary = {0};
    summary.struct_size = (uint32_t)sizeof(EngineLayerSummary);
    summary.version = ENGINE_LAYER_SUMMARY_VERSION_1;
    summary.composition_id = 0u;
    summary.layer_id = 0u;
    summary.order = 0u;
    summary.kind = 0u;
    summary.visible = 1u;
    summary.locked = 0u;
    summary.fx_count = 0u;
    summary.source_composition_id = 0u;
    summary.name[0] = '\0';
    summary.reserved0 = 0u;
    summary.start_frame = 0;
    summary.end_frame_exclusive = 1;
    return summary;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t source_composition_id;
    uint32_t creation_mode; // EngineExposureCreationMode for raster layers.
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineLayerCreateParams;

static inline EngineLayerCreateParams engine_layer_create_params_defaults_v1(void) {
    EngineLayerCreateParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineLayerCreateParams);
    params.version = ENGINE_LAYER_CREATE_PARAMS_VERSION_1;
    params.composition_id = 0u;
    params.source_composition_id = 0u;
    params.creation_mode = (uint32_t)ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT;
    params.reserved0 = 0u;
    params.reserved1 = 0u;
    params.reserved2 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t enabled;
    uint32_t previous_count;
    uint32_t next_count;
    float previous_opacity;
    float next_opacity;
    float previous_tint_rgba[4];
    float next_tint_rgba[4];
    uint32_t sampling;
    uint32_t reserved0;
    uint64_t reserved1;
    uint64_t reserved2;
} EngineOnionSkinSettingsParams;

static inline EngineOnionSkinSettingsParams engine_onion_skin_settings_defaults_v1(void) {
    EngineOnionSkinSettingsParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineOnionSkinSettingsParams);
    params.version = ENGINE_ONION_SKIN_SETTINGS_VERSION_1;
    params.composition_id = 0u;
    params.enabled = 0u;
    params.previous_count = 1u;
    params.next_count = 1u;
    params.previous_opacity = 0.35f;
    params.next_opacity = 0.35f;
    params.previous_tint_rgba[0] = 1.0f;
    params.previous_tint_rgba[1] = 0.3f;
    params.previous_tint_rgba[2] = 0.3f;
    params.previous_tint_rgba[3] = 1.0f;
    params.next_tint_rgba[0] = 0.3f;
    params.next_tint_rgba[1] = 0.5f;
    params.next_tint_rgba[2] = 1.0f;
    params.next_tint_rgba[3] = 1.0f;
    params.sampling = (uint32_t)ENGINE_ONION_SKIN_BY_DISTINCT_DRAWING;
    params.reserved0 = 0u;
    params.reserved1 = 0u;
    params.reserved2 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t active_layer_id;
    int64_t active_frame;
    uint32_t duration_frames;
    uint32_t fps_numerator;
    uint32_t fps_denominator;
    uint32_t raster_layer_count;
    uint32_t exposure_count;
    uint32_t onion_enabled;
    uint32_t onion_previous_count;
    uint32_t onion_next_count;
    uint32_t onion_sampling;
    float onion_previous_opacity;
    float onion_next_opacity;
    float onion_previous_tint_rgba[4];
    float onion_next_tint_rgba[4];
    uint32_t reserved0;
    uint64_t reserved1;
} EngineCompositionTimeline;

static inline EngineCompositionTimeline engine_composition_timeline_defaults_v1(void) {
    EngineCompositionTimeline timeline = {0};
    timeline.struct_size = (uint32_t)sizeof(EngineCompositionTimeline);
    timeline.version = ENGINE_COMPOSITION_TIMELINE_VERSION_1;
    timeline.composition_id = 0u;
    timeline.active_layer_id = 0u;
    timeline.active_frame = 0;
    timeline.duration_frames = 0u;
    timeline.fps_numerator = 0u;
    timeline.fps_denominator = 0u;
    timeline.raster_layer_count = 0u;
    timeline.exposure_count = 0u;
    timeline.onion_enabled = 0u;
    timeline.onion_previous_count = 1u;
    timeline.onion_next_count = 1u;
    timeline.onion_sampling = (uint32_t)ENGINE_ONION_SKIN_BY_DISTINCT_DRAWING;
    timeline.onion_previous_opacity = 0.35f;
    timeline.onion_next_opacity = 0.35f;
    timeline.onion_previous_tint_rgba[0] = 1.0f;
    timeline.onion_previous_tint_rgba[1] = 0.3f;
    timeline.onion_previous_tint_rgba[2] = 0.3f;
    timeline.onion_previous_tint_rgba[3] = 1.0f;
    timeline.onion_next_tint_rgba[0] = 0.3f;
    timeline.onion_next_tint_rgba[1] = 0.5f;
    timeline.onion_next_tint_rgba[2] = 1.0f;
    timeline.onion_next_tint_rgba[3] = 1.0f;
    timeline.reserved0 = 0u;
    timeline.reserved1 = 0u;
    return timeline;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    uint32_t creation_mode;
    uint32_t fixed_exposure_length;
    uint32_t pre_behavior;
    uint32_t post_behavior;
    uint32_t exposure_start_index;
    uint32_t exposure_count;
    uint64_t reserved0;
    uint64_t reserved1;
} EngineRasterLayerTimeline;

static inline EngineRasterLayerTimeline engine_raster_layer_timeline_defaults_v1(void) {
    EngineRasterLayerTimeline layer = {0};
    layer.struct_size = (uint32_t)sizeof(EngineRasterLayerTimeline);
    layer.version = ENGINE_RASTER_LAYER_TIMELINE_VERSION_1;
    layer.composition_id = 0u;
    layer.layer_id = 0u;
    layer.creation_mode = (uint32_t)ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT;
    layer.fixed_exposure_length = 1u;
    layer.pre_behavior = (uint32_t)ENGINE_PRE_POST_NONE;
    layer.post_behavior = (uint32_t)ENGINE_PRE_POST_NONE;
    layer.exposure_start_index = 0u;
    layer.exposure_count = 0u;
    layer.reserved0 = 0u;
    layer.reserved1 = 0u;
    return layer;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    int64_t start;
    int64_t length;
    uint64_t drawing_id;
    uint32_t is_blank;
    uint32_t reserved0;
} EngineExposureSpanSummary;

static inline EngineExposureSpanSummary engine_exposure_span_summary_defaults_v1(void) {
    EngineExposureSpanSummary span = {0};
    span.struct_size = (uint32_t)sizeof(EngineExposureSpanSummary);
    span.version = ENGINE_EXPOSURE_SPAN_SUMMARY_VERSION_1;
    span.composition_id = 0u;
    span.layer_id = 0u;
    span.start = 0;
    span.length = 0;
    span.drawing_id = 0u;
    span.is_blank = 0u;
    span.reserved0 = 0u;
    return span;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    uint32_t creation_mode;
    uint32_t fixed_exposure_length;
    uint32_t pre_behavior;
    uint32_t post_behavior;
    uint64_t reserved1;
    uint64_t reserved2;
} EnginePaintLayerExposureOptionsParams;

static inline EnginePaintLayerExposureOptionsParams engine_paint_layer_exposure_options_defaults_v1(void) {
    EnginePaintLayerExposureOptionsParams params = {0};
    params.struct_size = (uint32_t)sizeof(EnginePaintLayerExposureOptionsParams);
    params.version = ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1;
    params.composition_id = 0u;
    params.layer_id = 0u;
    params.creation_mode = (uint32_t)ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT;
    params.fixed_exposure_length = 1u;
    params.pre_behavior = (uint32_t)ENGINE_PRE_POST_NONE;
    params.post_behavior = (uint32_t)ENGINE_PRE_POST_NONE;
    params.reserved1 = 0u;
    params.reserved2 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    int64_t start_frame;
    int64_t end_frame_exclusive;
    uint64_t reserved0;
} EngineLayerFrameRangeParams;

static inline EngineLayerFrameRangeParams engine_layer_frame_range_params_defaults_v1(void) {
    EngineLayerFrameRangeParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineLayerFrameRangeParams);
    params.version = ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1;
    params.composition_id = 0u;
    params.layer_id = 0u;
    params.start_frame = 0;
    params.end_frame_exclusive = 1;
    params.reserved0 = 0u;
    return params;
}

typedef struct {
    uint32_t struct_size;
    uint32_t version;
    uint32_t composition_id;
    uint32_t layer_id;
    int64_t original_start_frame;
    int64_t start_frame;
    int64_t end_frame_exclusive;
    uint64_t reserved0;
} EngineExposureFrameRangeParams;

static inline EngineExposureFrameRangeParams engine_exposure_frame_range_params_defaults_v1(void) {
    EngineExposureFrameRangeParams params = {0};
    params.struct_size = (uint32_t)sizeof(EngineExposureFrameRangeParams);
    params.version = ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1;
    params.composition_id = 0u;
    params.layer_id = 0u;
    params.original_start_frame = 0;
    params.start_frame = 0;
    params.end_frame_exclusive = 1;
    params.reserved0 = 0u;
    return params;
}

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

static inline EngineStatus engine_validate_input_batch_v2(
    const uint8_t* payload,
    size_t payload_size,
    EngineInputBatchViewV2* out_view) {
    if (!out_view) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    memset(&out_view->header, 0, sizeof(out_view->header));
    out_view->events_bytes = nullptr;

    if (!payload || payload_size < sizeof(EngineInputBatchHeaderV2)) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    EngineInputBatchHeaderV2 header = {0};
    memcpy(&header, payload, sizeof(header));

    if (header.magic != ENGINE_INPUT_BATCH_MAGIC_V2) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (header.version != ENGINE_INPUT_BATCH_VERSION_2) {
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (header.event_size != sizeof(EnginePointerEvent)) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const size_t max_event_count =
        ((size_t)-1 - sizeof(EngineInputBatchHeaderV2)) /
        (size_t)header.event_size;
    if (header.event_count > max_event_count) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const size_t events_size =
        (size_t)header.event_count *
        (size_t)header.event_size;
    const size_t expected_size = sizeof(EngineInputBatchHeaderV2) + events_size;
    if (expected_size != payload_size) {
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const uint8_t* events_bytes = payload + sizeof(EngineInputBatchHeaderV2);
    for (size_t i = 0; i < header.event_count; ++i) {
        EnginePointerEvent event = {0};
        memcpy(
            &event,
            events_bytes + i * (size_t)header.event_size,
            sizeof(event));
        if (event.size != sizeof(EnginePointerEvent)) {
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if (event.version != ENGINE_POINTER_EVENT_VERSION_2) {
            return ENGINE_STATUS_UNSUPPORTED;
        }
        if (event.layout_padding0 != 0u) {
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if (event.phase > (uint16_t)ENGINE_POINTER_CANCEL) {
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if (event.kind > (uint16_t)ENGINE_POINTER_KIND_STYLUS) {
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if (event.coordinate_space >
            (uint16_t)ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }

    out_view->header = header;
    out_view->events_bytes = events_bytes;
    return ENGINE_STATUS_OK;
}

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
EngineStatus engine_decode_input_batch_v2(const uint8_t* payload, size_t payload_size, EngineInputBatchViewV2* out_view);
void         engine_post_key(void* handle, const EngineKeyEvent* event);

EngineStatus engine_save(void* handle, const char* path);
EngineStatus engine_load(void* handle, const char* path);
EngineStatus engine_create_project(void* handle, const EngineProjectCreateParams* params);
EngineStatus engine_get_project_settings(void* handle, EngineProjectCreateParams* out_params);
EngineStatus engine_get_project_snapshot(void* handle, EngineProjectSnapshot* out_snapshot, EngineCompositionSummary* out_compositions, uint32_t composition_capacity);
EngineStatus engine_update_project_settings(void* handle, const EngineProjectCreateParams* params);
EngineStatus engine_save_project(void* handle, const char* path);
EngineStatus engine_load_project(void* handle, const char* path);
EngineStatus engine_import_image(void* handle, const char* path, uint32_t flags);
EngineStatus engine_create_composition(void* handle, const EngineCompositionCreateParams* params, uint32_t* out_composition_id);
EngineStatus engine_update_composition_settings(void* handle, const EngineCompositionSettingsParams* params);
EngineStatus engine_rename_composition(void* handle, uint32_t composition_id, const char* name);
EngineStatus engine_delete_composition(void* handle, uint32_t composition_id);
EngineStatus engine_set_default_composition(void* handle, uint32_t composition_id);
EngineStatus engine_create_raster_layer(void* handle, const EngineLayerCreateParams* params, uint32_t* out_layer_id);
EngineStatus engine_create_composition_layer(void* handle, const EngineLayerCreateParams* params, uint32_t* out_layer_id);
EngineStatus engine_set_active_composition(void* handle, uint32_t composition_id);
EngineStatus engine_set_active_layer(void* handle, uint32_t composition_id, uint32_t layer_id);
EngineStatus engine_set_active_frame(void* handle, uint32_t composition_id, int64_t frame_index);
EngineStatus engine_create_blank_frame(void* handle, uint32_t composition_id, uint32_t layer_id, int64_t frame_index);
EngineStatus engine_duplicate_drawing(void* handle, uint32_t composition_id, uint32_t layer_id, int64_t frame_index);
EngineStatus engine_duplicate_linked_drawing(void* handle, uint32_t composition_id, uint32_t layer_id, int64_t frame_index);
EngineStatus engine_insert_hold_frame(void* handle, uint32_t composition_id, uint32_t layer_id, int64_t frame_index);
EngineStatus engine_clear_exposure(void* handle, uint32_t composition_id, uint32_t layer_id, int64_t frame_index);
EngineStatus engine_set_onion_skin_settings(void* handle, const EngineOnionSkinSettingsParams* params);
EngineStatus engine_set_paint_layer_exposure_options(void* handle, const EnginePaintLayerExposureOptionsParams* params);
EngineStatus engine_set_raster_exposure_frame_range(void* handle, const EngineExposureFrameRangeParams* params);
EngineStatus engine_get_composition_layers(void* handle, uint32_t composition_id, EngineCompositionLayerList* out_list, EngineLayerSummary* out_layers, uint32_t layer_capacity);
EngineStatus engine_get_composition_timeline(void* handle, uint32_t composition_id, EngineCompositionTimeline* out_timeline, EngineRasterLayerTimeline* out_layers, uint32_t layer_capacity, EngineExposureSpanSummary* out_exposures, uint32_t exposure_capacity);
EngineStatus engine_rename_layer(void* handle, uint32_t composition_id, uint32_t layer_id, const char* name);
EngineStatus engine_set_layer_visible(void* handle, uint32_t composition_id, uint32_t layer_id, uint32_t visible);
EngineStatus engine_set_layer_frame_range(void* handle, const EngineLayerFrameRangeParams* params);
EngineStatus engine_delete_layer(void* handle, uint32_t composition_id, uint32_t layer_id);
EngineStatus engine_move_layer(void* handle, uint32_t composition_id, uint32_t layer_id, uint32_t before_layer_id);

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const uint8_t* payload, size_t payload_size);

const char* engine_last_error(void);
size_t engine_last_error_copy(char* out_buffer, size_t out_buffer_size);

#ifdef __cplusplus
}
#endif
