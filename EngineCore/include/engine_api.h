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

#include "common/engine_defaults.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Input types
// ============================================================================

typedef enum {
  ENGINE_POINTER_DOWN = 0,
  ENGINE_POINTER_MOVE = 1,
  ENGINE_POINTER_UP = 2,
  ENGINE_POINTER_CANCEL = 3,
  ENGINE_POINTER_HOVER = 4,
} EnginePointerEventType;

typedef enum {
  ENGINE_POINTER_KIND_TOUCH = 0,
  ENGINE_POINTER_KIND_MOUSE = 1,
  ENGINE_POINTER_KIND_STYLUS = 2,
} EnginePointerKind;

typedef enum {
  ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS = 1,
  ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS = 2,
} EnginePointerCoordinateSpace;

typedef enum {
  ENGINE_VIEWPORT_SAMPLING_PIXELATED = 0,
  ENGINE_VIEWPORT_SAMPLING_FILTERED = 1,
} EngineViewportSamplingMode;

typedef enum {
  ENGINE_VIEWPORT_PROXY_FULL = 0,
  ENGINE_VIEWPORT_PROXY_HALF = 1,
  ENGINE_VIEWPORT_PROXY_THIRD = 2,
  ENGINE_VIEWPORT_PROXY_QUARTER = 3,
} EngineViewportProxyLevel;

#define ENGINE_POINTER_EVENT_VERSION_2 2u
#define ENGINE_POINTER_INPUT_FLAG_HAS_ORIENTATION_RADIANS (1u << 0)
#define ENGINE_POINTER_INPUT_FLAG_HAS_TILT_RADIANS (1u << 1)
#define ENGINE_INPUT_BATCH_MAGIC_V2 0x32545049u
#define ENGINE_INPUT_BATCH_VERSION_2 2u

typedef struct {
  uint32_t size;             // sizeof(EnginePointerEvent)
  uint16_t version;          // ENGINE_POINTER_EVENT_VERSION_2
  uint16_t phase;            // EnginePointerEventType
  uint16_t kind;             // EnginePointerKind
  uint16_t coordinate_space; // EnginePointerCoordinateSpace
  uint32_t layout_padding0;  // Keeps pointer_id 8-byte aligned in wire ABI.
  int64_t pointer_id;
  double timestamp_seconds;
  float x;
  float y;
  float pressure;            // 0.0 - 1.0
  float tilt_x;              // degrees
  float tilt_y;              // degrees
  float orientation_radians; // stylus orientation/ascension direction
  float tilt_radians;        // stylus tilt inclination magnitude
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
  event.coordinate_space =
      (uint16_t)ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS;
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
  const uint8_t *events_bytes;
} EngineInputBatchViewV2;

// ============================================================================
// Init params
// ============================================================================

typedef struct {
  int viewport_width;
  int viewport_height;
  const char *assets_path; // absolute path to the engine assets folder
  const char *docs_path;   // absolute base path for app preferences/cache
  const char *user_effects_path; // absolute user-writable effect package root
  void (*log_callback)(int level, const char *msg);
} EngineInitParams;

#define ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1 1u
#define ENGINE_LAYER_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1 1u
#define ENGINE_MEDIA_IMPORT_FOLDER_PARAMS_VERSION_1 1u
#define ENGINE_MEDIA_IMPORT_FILES_PARAMS_VERSION_1 1u
#define ENGINE_PAINT_LAYER_IMPORT_FILE_PARAMS_VERSION_1 1u
#define ENGINE_PAINT_LAYER_IMPORT_FOLDER_PARAMS_VERSION_1 1u
#define ENGINE_IMPORTED_MEDIA_SUMMARY_VERSION_1 1u
#define ENGINE_IMPORTED_MEDIA_BATCH_VERSION_1 1u
#define ENGINE_MISSING_MEDIA_SUMMARY_VERSION_1 1u
#define ENGINE_MISSING_MEDIA_BATCH_VERSION_1 1u
#define ENGINE_MEDIA_LAYER_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_AUDIO_LAYER_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_SOLID_LAYER_CREATE_PARAMS_VERSION_1 1u
#define ENGINE_LAYER_SOLID_COLOR_PARAMS_VERSION_1 1u
#define ENGINE_TRANSFORM_OVERRIDE_VERSION_1 1u
#define ENGINE_ADD_LAYER_EFFECT_PARAMS_VERSION_1 1u
#define ENGINE_UPDATE_LAYER_EFFECT_PARAMS_VERSION_1 1u
#define ENGINE_PROJECT_SNAPSHOT_VERSION_1 1u
#define ENGINE_COMPOSITION_SUMMARY_VERSION_1 1u
#define ENGINE_COMPOSITION_LAYER_LIST_VERSION_1 1u
#define ENGINE_LAYER_SUMMARY_VERSION_1 1u
#define ENGINE_ONION_SKIN_SETTINGS_VERSION_1 1u
#define ENGINE_COMPOSITION_TIMELINE_VERSION_1 1u
#define ENGINE_RASTER_LAYER_TIMELINE_VERSION_1 1u
#define ENGINE_ANIMATED_PROPERTY_GROUP_VERSION_1 1u
#define ENGINE_ANIMATED_PROPERTY_CHANNEL_VERSION_1 1u
#define ENGINE_ANIMATION_KEYFRAME_SUMMARY_VERSION_1 1u
#define ENGINE_EXPOSURE_SPAN_SUMMARY_VERSION_1 1u
#define ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1 1u
#define ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1 1u
#define ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1 1u
#define ENGINE_VIEWPORT_CAMERA_CONTEXT_VERSION_1 1u
#define ENGINE_VIEWPORT_CAMERA_SNAPSHOT_VERSION_1 1u
#define ENGINE_TRANSFORM_OVERLAY_SETTINGS_VERSION_1 1u
#define ENGINE_VIEWPORT_TRANSFORM_PICK_RESULT_VERSION_1 1u
#define ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY 128u
#define ENGINE_LAYER_SUMMARY_NAME_CAPACITY 128u

typedef enum {
  ENGINE_LAYER_KIND_RASTER = 0,
  ENGINE_LAYER_KIND_MEDIA = 1,
  ENGINE_LAYER_KIND_COMPOSITION = 2,
  ENGINE_LAYER_KIND_AUDIO = 3,
  ENGINE_LAYER_KIND_ADJUSTMENT = 4,
  ENGINE_LAYER_KIND_SOLID = 5,
} EngineLayerKind;

typedef enum {
  ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE = 0,
  ENGINE_MEDIA_SOURCE_TYPE_IMAGE_SEQUENCE = 1,
  ENGINE_MEDIA_SOURCE_TYPE_VIDEO = 2,
  ENGINE_MEDIA_SOURCE_TYPE_AUDIO = 3,
} EngineMediaSourceType;

typedef enum {
  ENGINE_MEDIA_ALPHA_MODE_OPAQUE = 0,
  ENGINE_MEDIA_ALPHA_MODE_STRAIGHT = 1,
  ENGINE_MEDIA_ALPHA_MODE_PREMULTIPLIED = 2,
} EngineMediaAlphaMode;

typedef enum {
  ENGINE_MEDIA_TIMING_MODE_PRESERVE_SOURCE_TIMING = 0,
  ENGINE_MEDIA_TIMING_MODE_USE_COMPOSITION_FPS = 1,
  ENGINE_MEDIA_TIMING_MODE_INTERPRET_AS_FPS = 2,
  ENGINE_MEDIA_TIMING_MODE_STRETCH_TO_LAYER_RANGE = 3,
} EngineMediaTimingMode;

typedef enum {
  ENGINE_BLEND_MODE_NORMAL = 0,
  ENGINE_BLEND_MODE_DISSOLVE = 1,
  ENGINE_BLEND_MODE_DARKEN = 2,
  ENGINE_BLEND_MODE_MULTIPLY = 3,
  ENGINE_BLEND_MODE_COLOR_BURN = 4,
  ENGINE_BLEND_MODE_LINEAR_BURN = 5,
  ENGINE_BLEND_MODE_DARKER_COLOR = 6,
  ENGINE_BLEND_MODE_LIGHTEN = 7,
  ENGINE_BLEND_MODE_SCREEN = 8,
  ENGINE_BLEND_MODE_COLOR_DODGE = 9,
  ENGINE_BLEND_MODE_LINEAR_DODGE = 10,
  ENGINE_BLEND_MODE_LIGHTER_COLOR = 11,
  ENGINE_BLEND_MODE_OVERLAY = 12,
  ENGINE_BLEND_MODE_SOFT_LIGHT = 13,
  ENGINE_BLEND_MODE_HARD_LIGHT = 14,
  ENGINE_BLEND_MODE_VIVID_LIGHT = 15,
  ENGINE_BLEND_MODE_LINEAR_LIGHT = 16,
  ENGINE_BLEND_MODE_PIN_LIGHT = 17,
  ENGINE_BLEND_MODE_HARD_MIX = 18,
  ENGINE_BLEND_MODE_DIFFERENCE = 19,
  ENGINE_BLEND_MODE_EXCLUSION = 20,
  ENGINE_BLEND_MODE_SUBTRACT = 21,
  ENGINE_BLEND_MODE_DIVIDE = 22,
  ENGINE_BLEND_MODE_HUE = 23,
  ENGINE_BLEND_MODE_SATURATION = 24,
  ENGINE_BLEND_MODE_COLOR = 25,
  ENGINE_BLEND_MODE_LUMINOSITY = 26,
} EngineBlendMode;

typedef enum {
  ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT = 0,
  ENGINE_EXPOSURE_CREATION_SINGLE_FRAME = 1,
  ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE = 2,
  ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE = 3,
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

typedef enum {
  ENGINE_ONION_SKIN_COLOR = 0,
  ENGINE_ONION_SKIN_HALF_COLOR = 1,
  ENGINE_ONION_SKIN_MONOCHROME = 2,
} EngineOnionSkinColorMode;

typedef enum {
  ENGINE_VIEWPORT_ZOOM_MODE_FIT = 0,
  ENGINE_VIEWPORT_ZOOM_MODE_MANUAL = 1,
} EngineViewportZoomMode;

typedef enum {
  ENGINE_TRANSFORM_OVERLAY_MODE_RECT = 0,
  ENGINE_TRANSFORM_OVERLAY_MODE_TRANSLATE = 1,
  ENGINE_TRANSFORM_OVERLAY_MODE_ROTATE = 2,
  ENGINE_TRANSFORM_OVERLAY_MODE_SCALE = 3,
} EngineTransformOverlayMode;

typedef enum {
  ENGINE_TRANSFORM_OVERLAY_SPACE_LOCAL = 0,
  ENGINE_TRANSFORM_OVERLAY_SPACE_WORLD = 1,
} EngineTransformOverlaySpace;

typedef enum {
  ENGINE_TRANSFORM_TARGET_LAYER = 0,
  ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE = 1,
} EngineTransformTargetKind;

typedef enum {
  ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME = 0,
  ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK = 1,
} EngineViewportTransformPickScope;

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

static inline EngineCompositionSettingsParams
engine_composition_settings_params_defaults_v1(void) {
  EngineCompositionSettingsParams params = {0};
  const auto &defaults = AnimationAPP::EngineDefaults::kDefaultsV2;
  const auto &composition = defaults.new_project_composition;
  params.struct_size = (uint32_t)sizeof(EngineCompositionSettingsParams);
  params.version = ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.width = composition.width;
  params.height = composition.height;
  params.fps_numerator = composition.fps_numerator;
  params.fps_denominator = composition.fps_denominator;
  params.duration_frames = composition.duration_frames;
  params.background_rgba[0] = composition.background_rgba[0];
  params.background_rgba[1] = composition.background_rgba[1];
  params.background_rgba[2] = composition.background_rgba[2];
  params.background_rgba[3] = composition.background_rgba[3];
  params.reserved0 = 0u;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t source_type;
  uint32_t match_source_type;
  const char *primary_uri;
  const char *sequence_pattern;
  uint64_t reserved0;
} EngineImportedMediaRemoveParams;

static inline EngineImportedMediaRemoveParams
engine_imported_media_remove_params_defaults_v1(void) {
  EngineImportedMediaRemoveParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineImportedMediaRemoveParams);
  params.version = ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1;
  params.source_type = (uint32_t)ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE;
  params.match_source_type = 1u;
  params.primary_uri = NULL;
  params.sequence_pattern = NULL;
  params.reserved0 = 0u;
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

static inline EngineCompositionSummary
engine_composition_summary_defaults_v1(void) {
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

static inline EngineCompositionLayerList
engine_composition_layer_list_defaults_v1(void) {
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
  uint32_t kind; // EngineLayerKind
  uint32_t visible;
  uint32_t fx_count;
  uint32_t blend_mode; // EngineBlendMode
  uint32_t source_composition_id;
  uint32_t media_source_type; // EngineMediaSourceType for media layers.
  uint32_t media_width;
  uint32_t media_height;
  uint32_t media_duration_frames;
  uint32_t media_fps_numerator;
  uint32_t media_fps_denominator;
  uint32_t media_resolved;
  uint32_t media_missing;
  char name[ENGINE_LAYER_SUMMARY_NAME_CAPACITY];
  uint32_t label_slot;
  uint32_t audio_enabled;
  int64_t start_frame;
  int64_t end_frame_exclusive;
  float position_x;
  float position_y;
  float scale_x;
  float scale_y;
  float rotation_degrees;
  float anchor_x;
  float anchor_y;
  float opacity;
  // Phase 3 mask summary. `mask_count` is the number of mask slots
  // owned by the layer (Phase 2 caps this at 1). `is_mask_source` is
  // non-zero when this layer is referenced as the source by some
  // other layer's mask slot in the same composition. When
  // `is_mask_source` is non-zero, `mask_target_layer_id` is the id
  // of the target layer. Detailed ordered slot fields live in
  // EngineLayerMaskSlotSummary via engine_get_layer_mask_slots.
  uint32_t mask_count;
  uint32_t is_mask_source;
  uint32_t mask_target_layer_id;
  // Solid-color payload for LayerKind::Solid. `has_solid_color` is
  // non-zero when this layer carries an active solid color (mirrors
  // `kind == ENGINE_LAYER_KIND_SOLID`). `solid_rgba` is the straight
  // sRGB UI color in [0, 1] (r, g, b, a). The renderer decodes to
  // linear at the layer-composite boundary.
  uint32_t has_solid_color;
  float solid_rgba[4];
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
  summary.fx_count = 0u;
  summary.blend_mode = ENGINE_BLEND_MODE_NORMAL;
  summary.source_composition_id = 0u;
  summary.media_source_type = ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE;
  summary.media_width = 0u;
  summary.media_height = 0u;
  summary.media_duration_frames = 0u;
  summary.media_fps_numerator = 0u;
  summary.media_fps_denominator = 0u;
  summary.media_resolved = 0u;
  summary.media_missing = 0u;
  summary.name[0] = '\0';
  summary.label_slot = 0u;
  summary.audio_enabled = 1u;
  summary.start_frame = 0;
  summary.end_frame_exclusive = 1;
  summary.position_x = 0.0f;
  summary.position_y = 0.0f;
  summary.scale_x = 1.0f;
  summary.scale_y = 1.0f;
  summary.rotation_degrees = 0.0f;
  summary.anchor_x = 0.0f;
  summary.anchor_y = 0.0f;
  summary.opacity = 1.0f;
  summary.mask_count = 0u;
  summary.is_mask_source = 0u;
  summary.mask_target_layer_id = 0u;
  summary.has_solid_color = 0u;
  summary.solid_rgba[0] = 0.0f;
  summary.solid_rgba[1] = 0.0f;
  summary.solid_rgba[2] = 0.0f;
  summary.solid_rgba[3] = 0.0f;
  return summary;
}

// Phase 8 ordered stack payload. One summary row describes one mask slot.
#define ENGINE_LAYER_MASK_LIST_VERSION_1 1u
#define ENGINE_LAYER_MASK_SLOT_VERSION_2 2u

typedef enum {
  ENGINE_LAYER_MASK_MODE_NONE = 0u,
  ENGINE_LAYER_MASK_MODE_ADD = 1u,
  ENGINE_LAYER_MASK_MODE_SUBTRACT = 2u,
  ENGINE_LAYER_MASK_MODE_INTERSECT = 3u,
  ENGINE_LAYER_MASK_MODE_LIGHTEN = 4u,
  ENGINE_LAYER_MASK_MODE_DARKEN = 5u,
  ENGINE_LAYER_MASK_MODE_DIFFERENCE = 6u
} EngineLayerMaskMode;

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t target_layer_id;
  uint32_t slot_count;
  uint32_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineLayerMaskList;

static inline EngineLayerMaskList engine_layer_mask_list_defaults_v1(void) {
  EngineLayerMaskList list = {0};
  list.struct_size = (uint32_t)sizeof(EngineLayerMaskList);
  list.version = ENGINE_LAYER_MASK_LIST_VERSION_1;
  list.composition_id = 0u;
  list.target_layer_id = 0u;
  list.slot_count = 0u;
  list.reserved0 = 0u;
  list.reserved1 = 0u;
  list.reserved2 = 0u;
  return list;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t target_layer_id;
  uint32_t order;
  uint32_t source_layer_id;
  uint32_t enabled;
  uint32_t inverted;
  uint64_t slot_id;
  float opacity;
  float feather_radius;
  uint32_t mode;
  uint32_t reserved1;
  uint64_t reserved2;
} EngineLayerMaskSlotSummary;

static inline EngineLayerMaskSlotSummary
engine_layer_mask_slot_defaults_v1(void) {
  EngineLayerMaskSlotSummary summary = {0};
  summary.struct_size = (uint32_t)sizeof(EngineLayerMaskSlotSummary);
  summary.version = ENGINE_LAYER_MASK_SLOT_VERSION_2;
  summary.composition_id = 0u;
  summary.target_layer_id = 0u;
  summary.order = 0u;
  summary.source_layer_id = 0u;
  summary.enabled = 1u;
  summary.inverted = 0u;
  summary.slot_id = 0u;
  summary.opacity = 1.0f;
  summary.feather_radius = 0.0f;
  summary.mode = (uint32_t)ENGINE_LAYER_MASK_MODE_ADD;
  summary.reserved1 = 0u;
  summary.reserved2 = 0u;
  return summary;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t source_composition_id;
  uint32_t creation_mode; // EngineExposureCreationMode for raster layers.
  uint32_t label_slot;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineLayerCreateParams;

static inline EngineLayerCreateParams
engine_layer_create_params_defaults_v1(void) {
  EngineLayerCreateParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineLayerCreateParams);
  params.version = ENGINE_LAYER_CREATE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.source_composition_id = 0u;
  params.creation_mode = (uint32_t)ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT;
  params.label_slot = 0u;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t reserved0;
  const char *path;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineMediaImportFileParams;

static inline EngineMediaImportFileParams
engine_media_import_file_params_defaults_v1(void) {
  EngineMediaImportFileParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineMediaImportFileParams);
  params.version = ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.reserved0 = 0u;
  params.path = NULL;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t reserved0;
  const char *folder_path;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineMediaImportFolderParams;

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t path_count;
  const char *const *paths;
  uint64_t reserved0;
  uint64_t reserved1;
} EngineMediaImportFilesParams;

static inline EngineMediaImportFolderParams
engine_media_import_folder_params_defaults_v1(void) {
  EngineMediaImportFolderParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineMediaImportFolderParams);
  params.version = ENGINE_MEDIA_IMPORT_FOLDER_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.reserved0 = 0u;
  params.folder_path = NULL;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

static inline EngineMediaImportFilesParams
engine_media_import_files_params_defaults_v1(void) {
  EngineMediaImportFilesParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineMediaImportFilesParams);
  params.version = ENGINE_MEDIA_IMPORT_FILES_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.path_count = 0u;
  params.paths = NULL;
  params.reserved0 = 0u;
  params.reserved1 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t label_slot;
  int64_t start_frame;
  uint32_t reserved0;
  const char *path;
  uint64_t reserved1;
  uint64_t reserved2;
} EnginePaintLayerImportFileParams;

static inline EnginePaintLayerImportFileParams
engine_paint_layer_import_file_params_defaults_v1(void) {
  EnginePaintLayerImportFileParams params = {0};
  params.struct_size = (uint32_t)sizeof(EnginePaintLayerImportFileParams);
  params.version = ENGINE_PAINT_LAYER_IMPORT_FILE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.label_slot = 0u;
  params.start_frame = 0;
  params.reserved0 = 0u;
  params.path = NULL;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t label_slot;
  int64_t start_frame;
  uint32_t reserved0;
  const char *folder_path;
  uint64_t reserved1;
  uint64_t reserved2;
} EnginePaintLayerImportFolderParams;

static inline EnginePaintLayerImportFolderParams
engine_paint_layer_import_folder_params_defaults_v1(void) {
  EnginePaintLayerImportFolderParams params = {0};
  params.struct_size = (uint32_t)sizeof(EnginePaintLayerImportFolderParams);
  params.version = ENGINE_PAINT_LAYER_IMPORT_FOLDER_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.label_slot = 0u;
  params.start_frame = 0;
  params.reserved0 = 0u;
  params.folder_path = NULL;
  params.reserved1 = 0u;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t source_type;
  uint32_t timing_mode;
  uint32_t alpha_mode;
  uint32_t stream_index;
  uint32_t width;
  uint32_t height;
  uint32_t source_fps_numerator;
  uint32_t source_fps_denominator;
  uint32_t interpret_fps_numerator;
  uint32_t interpret_fps_denominator;
  uint32_t duration_frames;
  uint32_t default_layer_duration_frames;
  uint64_t source_id;
  uint32_t has_video;
  uint32_t has_audio;
  uint32_t can_create_media_layer;
  uint32_t can_create_audio_layer;
  uint32_t audio_stream_index;
  uint32_t audio_sample_rate;
  uint32_t audio_channel_count;
  uint32_t sequence_entry_count;
  uint32_t reserved0;
  int64_t source_in_frame;
  int64_t source_out_frame_exclusive;
  double source_in_seconds;
  double source_out_seconds;
  double audio_duration_seconds;
  float playback_rate;
  uint32_t reserved1;
  uint64_t source_revision;
  const char *primary_uri;
  const char *display_name;
  const char *sequence_pattern;
  const char *const *sequence_entries;
} EngineImportedMediaSummary;

static inline EngineImportedMediaSummary
engine_imported_media_summary_defaults_v1(void) {
  EngineImportedMediaSummary summary = {0};
  summary.struct_size = (uint32_t)sizeof(EngineImportedMediaSummary);
  summary.version = ENGINE_IMPORTED_MEDIA_SUMMARY_VERSION_1;
  summary.source_type = (uint32_t)ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE;
  summary.timing_mode = (uint32_t)ENGINE_MEDIA_TIMING_MODE_USE_COMPOSITION_FPS;
  summary.alpha_mode = (uint32_t)ENGINE_MEDIA_ALPHA_MODE_STRAIGHT;
  summary.stream_index = 0u;
  summary.width = 0u;
  summary.height = 0u;
  summary.source_fps_numerator = 0u;
  summary.source_fps_denominator = 0u;
  summary.interpret_fps_numerator = 0u;
  summary.interpret_fps_denominator = 0u;
  summary.duration_frames = 0u;
  summary.default_layer_duration_frames = 0u;
  summary.source_id = 0u;
  summary.has_video = 0u;
  summary.has_audio = 0u;
  summary.can_create_media_layer = 0u;
  summary.can_create_audio_layer = 0u;
  summary.audio_stream_index = 0u;
  summary.audio_sample_rate = 0u;
  summary.audio_channel_count = 0u;
  summary.sequence_entry_count = 0u;
  summary.reserved0 = 0u;
  summary.source_in_frame = 0;
  summary.source_out_frame_exclusive = 0;
  summary.source_in_seconds = 0.0;
  summary.source_out_seconds = 0.0;
  summary.audio_duration_seconds = 0.0;
  summary.playback_rate = 1.0f;
  summary.reserved1 = 0u;
  summary.source_revision = 0u;
  summary.primary_uri = NULL;
  summary.display_name = NULL;
  summary.sequence_pattern = NULL;
  summary.sequence_entries = NULL;
  return summary;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  EngineImportedMediaSummary *items;
  uint32_t item_count;
  uint32_t reserved0;
  uint64_t reserved1;
} EngineImportedMediaBatch;

static inline EngineImportedMediaBatch
engine_imported_media_batch_defaults_v1(void) {
  EngineImportedMediaBatch batch = {0};
  batch.struct_size = (uint32_t)sizeof(EngineImportedMediaBatch);
  batch.version = ENGINE_IMPORTED_MEDIA_BATCH_VERSION_1;
  batch.items = NULL;
  batch.item_count = 0u;
  batch.reserved0 = 0u;
  batch.reserved1 = 0u;
  return batch;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  const char *layer_name;
  const char *source_uri;
  uint32_t reserved0;
  uint64_t reserved1;
} EngineMissingMediaSummary;

static inline EngineMissingMediaSummary
engine_missing_media_summary_defaults_v1(void) {
  EngineMissingMediaSummary summary = {0};
  summary.struct_size = (uint32_t)sizeof(EngineMissingMediaSummary);
  summary.version = ENGINE_MISSING_MEDIA_SUMMARY_VERSION_1;
  summary.composition_id = 0u;
  summary.layer_id = 0u;
  summary.layer_name = NULL;
  summary.source_uri = NULL;
  summary.reserved0 = 0u;
  summary.reserved1 = 0u;
  return summary;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  EngineMissingMediaSummary *items;
  uint32_t item_count;
  uint32_t reserved0;
  uint64_t reserved1;
} EngineMissingMediaBatch;

static inline EngineMissingMediaBatch
engine_missing_media_batch_defaults_v1(void) {
  EngineMissingMediaBatch batch = {0};
  batch.struct_size = (uint32_t)sizeof(EngineMissingMediaBatch);
  batch.version = ENGINE_MISSING_MEDIA_BATCH_VERSION_1;
  batch.items = NULL;
  batch.item_count = 0u;
  batch.reserved0 = 0u;
  batch.reserved1 = 0u;
  return batch;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t label_slot;
  int64_t start_frame;
  uint32_t layer_duration_frames;
  uint32_t source_type;
  uint32_t timing_mode;
  uint32_t alpha_mode;
  uint32_t stream_index;
  uint32_t width;
  uint32_t height;
  uint32_t source_fps_numerator;
  uint32_t source_fps_denominator;
  uint32_t interpret_fps_numerator;
  uint32_t interpret_fps_denominator;
  uint32_t duration_frames;
  uint32_t sequence_entry_count;
  int64_t source_in_frame;
  int64_t source_out_frame_exclusive;
  double source_in_seconds;
  double source_out_seconds;
  float playback_rate;
  uint32_t reserved0;
  uint64_t source_revision;
  const char *primary_uri;
  const char *name;
  const char *sequence_pattern;
  const char *const *sequence_entries;
} EngineMediaLayerCreateParams;

static inline EngineMediaLayerCreateParams
engine_media_layer_create_params_defaults_v1(void) {
  EngineMediaLayerCreateParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineMediaLayerCreateParams);
  params.version = ENGINE_MEDIA_LAYER_CREATE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.label_slot = 0u;
  params.start_frame = 0;
  params.layer_duration_frames = 0u;
  params.source_type = (uint32_t)ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE;
  params.timing_mode = (uint32_t)ENGINE_MEDIA_TIMING_MODE_USE_COMPOSITION_FPS;
  params.alpha_mode = (uint32_t)ENGINE_MEDIA_ALPHA_MODE_STRAIGHT;
  params.stream_index = 0u;
  params.width = 0u;
  params.height = 0u;
  params.source_fps_numerator = 0u;
  params.source_fps_denominator = 0u;
  params.interpret_fps_numerator = 0u;
  params.interpret_fps_denominator = 0u;
  params.duration_frames = 0u;
  params.sequence_entry_count = 0u;
  params.source_in_frame = 0;
  params.source_out_frame_exclusive = 0;
  params.source_in_seconds = 0.0;
  params.source_out_seconds = 0.0;
  params.playback_rate = 1.0f;
  params.reserved0 = 0u;
  params.source_revision = 0u;
  params.primary_uri = NULL;
  params.name = NULL;
  params.sequence_pattern = NULL;
  params.sequence_entries = NULL;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t label_slot;
  uint32_t stream_index;
  uint32_t reserved0;
  uint64_t source_id;
  int64_t start_frame;
  uint32_t layer_duration_frames;
  uint32_t reserved1;
  int64_t source_start_sample;
  int64_t source_length_samples;
  float gain;
  float pan;
  uint32_t muted;
  uint32_t solo;
  const char *name;
  uint64_t reserved2;
} EngineAudioLayerCreateParams;

static inline EngineAudioLayerCreateParams
engine_audio_layer_create_params_defaults_v1(void) {
  EngineAudioLayerCreateParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineAudioLayerCreateParams);
  params.version = ENGINE_AUDIO_LAYER_CREATE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.label_slot = 0u;
  params.stream_index = 0u;
  params.reserved0 = 0u;
  params.source_id = 0u;
  params.start_frame = 0;
  params.layer_duration_frames = 0u;
  params.reserved1 = 0u;
  params.source_start_sample = 0;
  params.source_length_samples = 0;
  params.gain = 1.0f;
  params.pan = 0.0f;
  params.muted = 0u;
  params.solo = 0u;
  params.name = NULL;
  params.reserved2 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t label_slot;
  float solid_rgba[4]; // straight sRGB UI color in [0, 1]
  uint32_t reserved0;
  const char *name;    // optional; NULL or empty => default "Solid <id>"
  uint64_t reserved1;
} EngineSolidLayerCreateParams;

static inline EngineSolidLayerCreateParams
engine_solid_layer_create_params_defaults_v1(void) {
  EngineSolidLayerCreateParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineSolidLayerCreateParams);
  params.version = ENGINE_SOLID_LAYER_CREATE_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.label_slot = 0u;
  params.solid_rgba[0] = 1.0f; // default to opaque white
  params.solid_rgba[1] = 1.0f;
  params.solid_rgba[2] = 1.0f;
  params.solid_rgba[3] = 1.0f;
  params.reserved0 = 0u;
  params.name = NULL;
  params.reserved1 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  float solid_rgba[4];
  uint32_t reserved0;
  uint64_t reserved1;
} EngineLayerSolidColorParams;

static inline EngineLayerSolidColorParams
engine_layer_solid_color_params_defaults_v1(void) {
  EngineLayerSolidColorParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineLayerSolidColorParams);
  params.version = ENGINE_LAYER_SOLID_COLOR_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.layer_id = 0u;
  params.solid_rgba[0] = 1.0f;
  params.solid_rgba[1] = 1.0f;
  params.solid_rgba[2] = 1.0f;
  params.solid_rgba[3] = 1.0f;
  params.reserved0 = 0u;
  params.reserved1 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  uint64_t source_id;
  uint32_t stream_index;
  uint32_t muted;
  uint32_t solo;
  int64_t source_start_sample;
  int64_t source_length_samples;
  float gain;
  float pan;
  uint64_t reserved0;
  uint64_t reserved1;
} EngineAudioLayerProperties;

static inline EngineAudioLayerProperties
engine_audio_layer_properties_defaults_v1(void) {
  EngineAudioLayerProperties properties = {0};
  properties.struct_size = (uint32_t)sizeof(EngineAudioLayerProperties);
  properties.version = ENGINE_AUDIO_LAYER_CREATE_PARAMS_VERSION_1;
  properties.composition_id = 0u;
  properties.layer_id = 0u;
  properties.source_id = 0u;
  properties.stream_index = 0u;
  properties.muted = 0u;
  properties.solo = 0u;
  properties.source_start_sample = 0;
  properties.source_length_samples = 0;
  properties.gain = 1.0f;
  properties.pan = 0.0f;
  properties.reserved0 = 0u;
  properties.reserved1 = 0u;
  return properties;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  const char *package_id;
  const char *version_override; // nullable, empty = package manifest version
  const char *parameters_json;  // nullable, empty = manifest defaults
  uint32_t enabled;
  uint32_t reserved0;
  uint64_t reserved1;
} EngineAddLayerEffectParams;

static inline EngineAddLayerEffectParams
engine_add_layer_effect_params_defaults_v1(void) {
  EngineAddLayerEffectParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineAddLayerEffectParams);
  params.version = ENGINE_ADD_LAYER_EFFECT_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.layer_id = 0u;
  params.package_id = NULL;
  params.version_override = NULL;
  params.parameters_json = NULL;
  params.enabled = 1u;
  params.reserved0 = 0u;
  params.reserved1 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  uint64_t effect_instance_id;
  const char *parameters_json; // nullable, empty = no overrides
  uint64_t reserved0;
} EngineUpdateLayerEffectParams;

static inline EngineUpdateLayerEffectParams
engine_update_layer_effect_params_defaults_v1(void) {
  EngineUpdateLayerEffectParams params = {0};
  params.struct_size = (uint32_t)sizeof(EngineUpdateLayerEffectParams);
  params.version = ENGINE_UPDATE_LAYER_EFFECT_PARAMS_VERSION_1;
  params.composition_id = 0u;
  params.layer_id = 0u;
  params.effect_instance_id = 0u;
  params.parameters_json = NULL;
  params.reserved0 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t enabled;
  uint32_t previous_count;
  uint32_t next_count;
  uint32_t color_mode;
  uint32_t opacity_levels_enabled;
  float opacity_start;
  float opacity_step;
  float previous_tint_rgba[4];
  float next_tint_rgba[4];
  uint32_t sampling;
  uint32_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineOnionSkinSettingsParams;

static inline EngineOnionSkinSettingsParams
engine_onion_skin_settings_defaults_v1(void) {
  EngineOnionSkinSettingsParams params = {0};
  const auto &onion = AnimationAPP::EngineDefaults::kDefaultsV2.onion_skin;
  params.struct_size = (uint32_t)sizeof(EngineOnionSkinSettingsParams);
  params.version = ENGINE_ONION_SKIN_SETTINGS_VERSION_1;
  params.composition_id = 0u;
  params.enabled = onion.enabled;
  params.previous_count = onion.previous_count;
  params.next_count = onion.next_count;
  params.color_mode = onion.color_mode;
  params.opacity_levels_enabled = onion.opacity_levels_enabled;
  params.opacity_start = onion.opacity_start;
  params.opacity_step = onion.opacity_step;
  params.previous_tint_rgba[0] = onion.previous_tint_rgba[0];
  params.previous_tint_rgba[1] = onion.previous_tint_rgba[1];
  params.previous_tint_rgba[2] = onion.previous_tint_rgba[2];
  params.previous_tint_rgba[3] = onion.previous_tint_rgba[3];
  params.next_tint_rgba[0] = onion.next_tint_rgba[0];
  params.next_tint_rgba[1] = onion.next_tint_rgba[1];
  params.next_tint_rgba[2] = onion.next_tint_rgba[2];
  params.next_tint_rgba[3] = onion.next_tint_rgba[3];
  params.sampling = onion.sampling;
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
  uint32_t onion_color_mode;
  uint32_t onion_opacity_levels_enabled;
  float onion_opacity_start;
  float onion_opacity_step;
  float onion_previous_tint_rgba[4];
  float onion_next_tint_rgba[4];
  uint32_t animated_property_group_count;
  uint32_t animated_property_channel_count;
  uint32_t keyframe_count;
} EngineCompositionTimeline;

static inline EngineCompositionTimeline
engine_composition_timeline_defaults_v1(void) {
  EngineCompositionTimeline timeline = {0};
  const auto &onion = AnimationAPP::EngineDefaults::kDefaultsV2.onion_skin;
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
  timeline.onion_enabled = onion.enabled;
  timeline.onion_previous_count = onion.previous_count;
  timeline.onion_next_count = onion.next_count;
  timeline.onion_sampling = onion.sampling;
  timeline.onion_color_mode = onion.color_mode;
  timeline.onion_opacity_levels_enabled = onion.opacity_levels_enabled;
  timeline.onion_opacity_start = onion.opacity_start;
  timeline.onion_opacity_step = onion.opacity_step;
  timeline.onion_previous_tint_rgba[0] = onion.previous_tint_rgba[0];
  timeline.onion_previous_tint_rgba[1] = onion.previous_tint_rgba[1];
  timeline.onion_previous_tint_rgba[2] = onion.previous_tint_rgba[2];
  timeline.onion_previous_tint_rgba[3] = onion.previous_tint_rgba[3];
  timeline.onion_next_tint_rgba[0] = onion.next_tint_rgba[0];
  timeline.onion_next_tint_rgba[1] = onion.next_tint_rgba[1];
  timeline.onion_next_tint_rgba[2] = onion.next_tint_rgba[2];
  timeline.onion_next_tint_rgba[3] = onion.next_tint_rgba[3];
  timeline.animated_property_group_count = 0u;
  timeline.animated_property_channel_count = 0u;
  timeline.keyframe_count = 0u;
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

static inline EngineRasterLayerTimeline
engine_raster_layer_timeline_defaults_v1(void) {
  EngineRasterLayerTimeline layer = {0};
  const auto &exposure = AnimationAPP::EngineDefaults::kDefaultsV2.exposure;
  layer.struct_size = (uint32_t)sizeof(EngineRasterLayerTimeline);
  layer.version = ENGINE_RASTER_LAYER_TIMELINE_VERSION_1;
  layer.composition_id = 0u;
  layer.layer_id = 0u;
  layer.creation_mode = exposure.creation_mode;
  layer.fixed_exposure_length = exposure.fixed_exposure_length;
  layer.pre_behavior = exposure.pre_behavior;
  layer.post_behavior = exposure.post_behavior;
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
  uint32_t domain;
  uint32_t slot_index;
  uint32_t channel_start_index;
  uint32_t channel_count;
  uint64_t reserved0;
} EngineAnimatedPropertyGroup;

static inline EngineAnimatedPropertyGroup
engine_animated_property_group_defaults_v1(void) {
  EngineAnimatedPropertyGroup group = {0};
  group.struct_size = (uint32_t)sizeof(EngineAnimatedPropertyGroup);
  group.version = ENGINE_ANIMATED_PROPERTY_GROUP_VERSION_1;
  group.composition_id = 0u;
  group.layer_id = 0u;
  group.domain = 0u;
  group.slot_index = 0u;
  group.channel_start_index = 0u;
  group.channel_count = 0u;
  group.reserved0 = 0u;
  return group;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  uint32_t domain;
  uint32_t slot_index;
  uint32_t component_index;
  uint32_t keyframe_start_index;
  uint32_t keyframe_count;
  uint32_t reserved0;
} EngineAnimatedPropertyChannel;

static inline EngineAnimatedPropertyChannel
engine_animated_property_channel_defaults_v1(void) {
  EngineAnimatedPropertyChannel channel = {0};
  channel.struct_size = (uint32_t)sizeof(EngineAnimatedPropertyChannel);
  channel.version = ENGINE_ANIMATED_PROPERTY_CHANNEL_VERSION_1;
  channel.composition_id = 0u;
  channel.layer_id = 0u;
  channel.domain = 0u;
  channel.slot_index = 0u;
  channel.component_index = 0u;
  channel.keyframe_start_index = 0u;
  channel.keyframe_count = 0u;
  channel.reserved0 = 0u;
  return channel;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  uint32_t domain;
  uint32_t slot_index;
  uint32_t component_index;
  int64_t frame_index;
  uint32_t subframe;
  uint32_t reserved0;
  float value;
  uint32_t interpolation;
  uint32_t in_tangent_mode;
  uint32_t out_tangent_mode;
  float in_tangent_slope;
  float out_tangent_slope;
  float in_tangent_frame_delta;
  float out_tangent_frame_delta;
} EngineAnimationKeyframeSummary;

static inline EngineAnimationKeyframeSummary
engine_animation_keyframe_summary_defaults_v1(void) {
  EngineAnimationKeyframeSummary summary = {0};
  summary.struct_size = (uint32_t)sizeof(EngineAnimationKeyframeSummary);
  summary.version = ENGINE_ANIMATION_KEYFRAME_SUMMARY_VERSION_1;
  summary.composition_id = 0u;
  summary.layer_id = 0u;
  summary.domain = 0u;
  summary.slot_index = 0u;
  summary.component_index = 0u;
  summary.frame_index = 0;
  summary.subframe = 0u;
  summary.reserved0 = 0u;
  summary.value = 0.0f;
  summary.interpolation = 0u;
  summary.in_tangent_mode = 0u;
  summary.out_tangent_mode = 0u;
  summary.in_tangent_slope = 0.0f;
  summary.out_tangent_slope = 0.0f;
  summary.in_tangent_frame_delta = 0.0f;
  summary.out_tangent_frame_delta = 0.0f;
  return summary;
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

static inline EngineExposureSpanSummary
engine_exposure_span_summary_defaults_v1(void) {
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

static inline EnginePaintLayerExposureOptionsParams
engine_paint_layer_exposure_options_defaults_v1(void) {
  EnginePaintLayerExposureOptionsParams params = {0};
  const auto &exposure = AnimationAPP::EngineDefaults::kDefaultsV2.exposure;
  params.struct_size = (uint32_t)sizeof(EnginePaintLayerExposureOptionsParams);
  params.version = ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1;
  params.composition_id = 0u;
  params.layer_id = 0u;
  params.creation_mode = exposure.creation_mode;
  params.fixed_exposure_length = exposure.fixed_exposure_length;
  params.pre_behavior = exposure.pre_behavior;
  params.post_behavior = exposure.post_behavior;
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

static inline EngineLayerFrameRangeParams
engine_layer_frame_range_params_defaults_v1(void) {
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

static inline EngineExposureFrameRangeParams
engine_exposure_frame_range_params_defaults_v1(void) {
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
  uint32_t struct_size;
  uint32_t version;
  uint32_t viewport_width;
  uint32_t viewport_height;
  uint32_t composition_width;
  uint32_t composition_height;
  float device_pixel_ratio;
  uint32_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineViewportCameraContext;

static inline EngineViewportCameraContext
engine_viewport_camera_context_defaults_v1(void) {
  EngineViewportCameraContext context = {0};
  context.struct_size = (uint32_t)sizeof(EngineViewportCameraContext);
  context.version = ENGINE_VIEWPORT_CAMERA_CONTEXT_VERSION_1;
  context.viewport_width = 1u;
  context.viewport_height = 1u;
  context.composition_width = 1u;
  context.composition_height = 1u;
  context.device_pixel_ratio = 1.0f;
  context.reserved0 = 0u;
  context.reserved1 = 0u;
  context.reserved2 = 0u;
  return context;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t valid;
  uint32_t viewport_width;
  uint32_t viewport_height;
  uint32_t composition_width;
  uint32_t composition_height;
  uint32_t zoom_mode;
  float manual_scale;
  float pan_x;
  float pan_y;
  float device_pixel_ratio;
  float fit_scale;
  float display_scale;
  float canvas_left;
  float canvas_top;
  float canvas_width;
  float canvas_height;
  uint32_t presentation_width;
  uint32_t presentation_height;
  uint32_t reserved0;
  uint64_t reserved1;
} EngineViewportCameraSnapshot;

static inline EngineViewportCameraSnapshot
engine_viewport_camera_snapshot_defaults_v1(void) {
  EngineViewportCameraSnapshot snapshot = {0};
  snapshot.struct_size = (uint32_t)sizeof(EngineViewportCameraSnapshot);
  snapshot.version = ENGINE_VIEWPORT_CAMERA_SNAPSHOT_VERSION_1;
  snapshot.valid = 0u;
  snapshot.viewport_width = 0u;
  snapshot.viewport_height = 0u;
  snapshot.composition_width = 0u;
  snapshot.composition_height = 0u;
  snapshot.zoom_mode = (uint32_t)ENGINE_VIEWPORT_ZOOM_MODE_FIT;
  snapshot.manual_scale = 1.0f;
  snapshot.pan_x = 0.0f;
  snapshot.pan_y = 0.0f;
  snapshot.device_pixel_ratio = 1.0f;
  snapshot.fit_scale = 1.0f;
  snapshot.display_scale = 1.0f;
  snapshot.canvas_left = 0.0f;
  snapshot.canvas_top = 0.0f;
  snapshot.canvas_width = 0.0f;
  snapshot.canvas_height = 0.0f;
  snapshot.presentation_width = 1u;
  snapshot.presentation_height = 1u;
  snapshot.reserved0 = 0u;
  snapshot.reserved1 = 0u;
  return snapshot;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t enabled;
  uint32_t mode;
  uint32_t active_composition_id;
  uint32_t active_layer_id;
  uint32_t target_kind;
  uint32_t space;
  uint32_t pivot_compensation_enabled;
  uint32_t snap_enabled;
  uint32_t maintain_aspect_ratio_enabled;
  float translate_snap;
  float rotate_snap_degrees;
  float scale_snap;
} EngineTransformOverlaySettings;

static inline EngineTransformOverlaySettings
engine_transform_overlay_settings_defaults_v1(void) {
  EngineTransformOverlaySettings settings = {0};
  settings.struct_size = (uint32_t)sizeof(EngineTransformOverlaySettings);
  settings.version = ENGINE_TRANSFORM_OVERLAY_SETTINGS_VERSION_1;
  settings.enabled = 0u;
  settings.mode = (uint32_t)ENGINE_TRANSFORM_OVERLAY_MODE_RECT;
  settings.active_composition_id = 0u;
  settings.active_layer_id = 0u;
  settings.target_kind = (uint32_t)ENGINE_TRANSFORM_TARGET_LAYER;
  settings.space = (uint32_t)ENGINE_TRANSFORM_OVERLAY_SPACE_LOCAL;
  settings.pivot_compensation_enabled = 1u;
  settings.snap_enabled = 0u;
  settings.maintain_aspect_ratio_enabled = 0u;
  settings.translate_snap = 8.0f;
  settings.rotate_snap_degrees = 15.0f;
  settings.scale_snap = 0.1f;
  return settings;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t layer_id;
  uint32_t target_kind;
  uint32_t reserved0;
  uint64_t source_instance_id;
  float anchor[2];
  float position[2];
  float scale[2];
  float rotation_radians;
  uint64_t reserved1;
} EngineTransformOverride;

static inline EngineTransformOverride
engine_transform_override_defaults_v1(void) {
  EngineTransformOverride transform = {0};
  transform.struct_size = (uint32_t)sizeof(EngineTransformOverride);
  transform.version = ENGINE_TRANSFORM_OVERRIDE_VERSION_1;
  transform.composition_id = 0u;
  transform.layer_id = 0u;
  transform.target_kind = (uint32_t)ENGINE_TRANSFORM_TARGET_LAYER;
  transform.reserved0 = 0u;
  transform.source_instance_id = 0u;
  transform.anchor[0] = 0.0f;
  transform.anchor[1] = 0.0f;
  transform.position[0] = 0.0f;
  transform.position[1] = 0.0f;
  transform.scale[0] = 1.0f;
  transform.scale[1] = 1.0f;
  transform.rotation_radians = 0.0f;
  transform.reserved1 = 0u;
  return transform;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t hit;
  uint32_t composition_id;
  uint32_t layer_id;
  uint32_t layer_kind; // EngineLayerKind
  uint32_t scope;
  uint32_t target_kind;
  uint64_t source_instance_id;
  uint64_t drawing_id;
  uint64_t reserved1;
} EngineViewportTransformPickResult;

static inline EngineViewportTransformPickResult
engine_viewport_transform_pick_result_defaults_v1(void) {
  EngineViewportTransformPickResult result = {0};
  result.struct_size = (uint32_t)sizeof(EngineViewportTransformPickResult);
  result.version = ENGINE_VIEWPORT_TRANSFORM_PICK_RESULT_VERSION_1;
  result.hit = 0u;
  result.composition_id = 0u;
  result.layer_id = 0u;
  result.layer_kind = (uint32_t)ENGINE_LAYER_KIND_RASTER;
  result.scope = (uint32_t)ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME;
  result.target_kind = (uint32_t)ENGINE_TRANSFORM_TARGET_LAYER;
  result.source_instance_id = 0u;
  result.drawing_id = 0u;
  result.reserved1 = 0u;
  return result;
}

typedef struct {
  int rendered; // 1 when dst was updated with a fresh frame, 0 when idle.
  int width;
  int height;
  uint64_t readback_time_us; // engine readback duration when rendered == 1
  uint64_t render_time_us;   // renderer render duration when rendered == 1
  uint32_t composition_id;   // active composition rendered into dst
  int64_t frame_index;       // active composition frame rendered into dst
  int content_rendered;
  int overlay_rendered;
  int presentation_published;
  int readback_queued;
} EngineFrameInfo;

typedef struct {
  uint32_t struct_size;
  int playback_active;
  int force_present;
  uint32_t playback_advance_frames;
  int allow_frame_drop;
  uint32_t reserved0;
  uint64_t reserved1;
} EnginePresentationPumpParams;

static inline EnginePresentationPumpParams
engine_presentation_pump_params_defaults(void) {
  EnginePresentationPumpParams params = {0};
  params.struct_size = (uint32_t)sizeof(EnginePresentationPumpParams);
  params.playback_active = 0;
  params.force_present = 0;
  params.playback_advance_frames = 0u;
  params.allow_frame_drop = 1;
  params.reserved0 = 0u;
  params.reserved1 = 0u;
  return params;
}

typedef struct {
  uint32_t struct_size;
  int rendered;
  int content_rendered;
  int overlay_rendered;
  int readback_queued;
  int readback_published;
  int readback_skipped;
  uint32_t queued_composition_id;
  int64_t queued_frame_index;
  uint32_t published_composition_id;
  int64_t published_frame_index;
  uint64_t render_time_us;
  uint64_t readback_time_us;
  int playback_frame_advanced;
  int audio_clock_active;
  int audio_clock_seeked;
} EnginePresentationPumpResult;

#define ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1 1u

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint64_t payload_id;
  uint32_t output_size;
  uint32_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineRasterPayloadThumbnailRequest;

static inline EngineRasterPayloadThumbnailRequest
engine_raster_payload_thumbnail_request_defaults_v1(void) {
  EngineRasterPayloadThumbnailRequest request = {0};
  request.struct_size = (uint32_t)sizeof(EngineRasterPayloadThumbnailRequest);
  request.version = ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1;
  request.payload_id = 0u;
  request.output_size = 128u;
  request.reserved0 = 0u;
  request.reserved1 = 0u;
  request.reserved2 = 0u;
  return request;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t width;
  uint32_t height;
  uint64_t content_revision;
  uint64_t reserved0;
} EngineRasterPayloadThumbnailResult;

static inline EngineRasterPayloadThumbnailResult
engine_raster_payload_thumbnail_result_defaults_v1(void) {
  EngineRasterPayloadThumbnailResult result = {0};
  result.struct_size = (uint32_t)sizeof(EngineRasterPayloadThumbnailResult);
  result.version = ENGINE_RASTER_PAYLOAD_THUMBNAIL_REQUEST_VERSION_1;
  return result;
}

typedef enum {
  ENGINE_AUDIO_PLAYBACK_STATE_STOPPED = 0,
  ENGINE_AUDIO_PLAYBACK_STATE_PLAYING = 1,
  ENGINE_AUDIO_PLAYBACK_STATE_PAUSED = 2,
} EngineAudioPlaybackState;

#define ENGINE_AUDIO_PLAYBACK_STATUS_VERSION_1 1u

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t device_ready;
  uint32_t state;
  int64_t timeline_sample_cursor;
  double timeline_seconds;
  uint64_t underrun_count;
  uint64_t reserved0;
} EngineAudioPlaybackStatus;

static inline EngineAudioPlaybackStatus
engine_audio_playback_status_defaults_v1(void) {
  EngineAudioPlaybackStatus status = {0};
  status.struct_size = (uint32_t)sizeof(EngineAudioPlaybackStatus);
  status.version = ENGINE_AUDIO_PLAYBACK_STATUS_VERSION_1;
  status.device_ready = 0u;
  status.state = (uint32_t)ENGINE_AUDIO_PLAYBACK_STATE_STOPPED;
  status.timeline_sample_cursor = 0;
  status.timeline_seconds = 0.0;
  status.underrun_count = 0u;
  status.reserved0 = 0u;
  return status;
}

typedef enum {
  ENGINE_MEDIA_EXPORT_CONTAINER_MP4 = 1,
  ENGINE_MEDIA_EXPORT_CONTAINER_WEBM = 2,
} EngineMediaExportContainer;

typedef enum {
  ENGINE_MEDIA_EXPORT_CODEC_H264 = 1,
  ENGINE_MEDIA_EXPORT_CODEC_AV1 = 2,
  ENGINE_MEDIA_EXPORT_CODEC_VP8 = 3,
  ENGINE_MEDIA_EXPORT_CODEC_VP9 = 4,
} EngineMediaExportCodec;

typedef enum {
  ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO = 1,
  ENGINE_MEDIA_EXPORT_ENCODER_MODE_HARDWARE = 2,
  ENGINE_MEDIA_EXPORT_ENCODER_MODE_SOFTWARE = 3,
} EngineMediaExportEncoderMode;

typedef enum {
  ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR = 1,
  ENGINE_MEDIA_EXPORT_RATE_CONTROL_VBR = 2,
  ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ = 3,
} EngineMediaExportRateControl;

typedef enum {
  ENGINE_MEDIA_EXPORT_STATE_IDLE = 0,
  ENGINE_MEDIA_EXPORT_STATE_ACTIVE = 1,
  ENGINE_MEDIA_EXPORT_STATE_COMPLETED = 2,
  ENGINE_MEDIA_EXPORT_STATE_FAILED = 3,
} EngineMediaExportState;

#define ENGINE_MEDIA_EXPORT_CAPABILITIES_VERSION_1 1u
#define ENGINE_MEDIA_EXPORT_CAPABILITY_VERSION_1 1u
#define ENGINE_MEDIA_EXPORT_REQUEST_VERSION_1 1u
#define ENGINE_MEDIA_EXPORT_PROGRESS_VERSION_1 1u
#define ENGINE_MEDIA_EXPORT_ENCODER_ID_MAX 32u
#define ENGINE_MEDIA_EXPORT_ENCODER_NAME_MAX 64u
#define ENGINE_MEDIA_EXPORT_PATH_MAX 1024u
#define ENGINE_MEDIA_EXPORT_ERROR_TEXT_MAX 256u
#define ENGINE_HARDWARE_CAPS_REPROBE_VERSION_1 1u
#define ENGINE_HARDWARE_CAPS_REPROBE_REASON_MAX 512u
#define ENGINE_HARDWARE_CAPS_PROGRESS_VERSION_1 1u

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t capability_count;
  uint32_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineMediaExportCapabilities;

static inline EngineMediaExportCapabilities
engine_media_export_capabilities_defaults_v1(void) {
  EngineMediaExportCapabilities result = {0};
  result.struct_size = (uint32_t)sizeof(EngineMediaExportCapabilities);
  result.version = ENGINE_MEDIA_EXPORT_CAPABILITIES_VERSION_1;
  return result;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t container;
  uint32_t codec;
  uint32_t has_hardware_encoder;
  uint32_t has_software_encoder;
  uint32_t supports_audio;
  uint32_t reserved0;
  char hardware_encoder_id[ENGINE_MEDIA_EXPORT_ENCODER_ID_MAX];
  char hardware_encoder_name[ENGINE_MEDIA_EXPORT_ENCODER_NAME_MAX];
  char software_encoder_id[ENGINE_MEDIA_EXPORT_ENCODER_ID_MAX];
  char software_encoder_name[ENGINE_MEDIA_EXPORT_ENCODER_NAME_MAX];
  char audio_encoder_id[ENGINE_MEDIA_EXPORT_ENCODER_ID_MAX];
  char audio_encoder_name[ENGINE_MEDIA_EXPORT_ENCODER_NAME_MAX];
} EngineMediaExportCapability;

static inline EngineMediaExportCapability
engine_media_export_capability_defaults_v1(void) {
  EngineMediaExportCapability result = {0};
  result.struct_size = (uint32_t)sizeof(EngineMediaExportCapability);
  result.version = ENGINE_MEDIA_EXPORT_CAPABILITY_VERSION_1;
  return result;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t composition_id;
  uint32_t container;
  uint32_t codec;
  uint32_t encoder_mode;
  uint32_t rate_control;
  float bitrate_mbps;
  uint32_t include_audio;
  const char *output_path;
  uint64_t reserved0;
  uint64_t reserved1;
  uint64_t reserved2;
} EngineMediaExportRequest;

static inline EngineMediaExportRequest
engine_media_export_request_defaults_v1(void) {
  EngineMediaExportRequest request = {0};
  request.struct_size = (uint32_t)sizeof(EngineMediaExportRequest);
  request.version = ENGINE_MEDIA_EXPORT_REQUEST_VERSION_1;
  request.container = (uint32_t)ENGINE_MEDIA_EXPORT_CONTAINER_MP4;
  request.codec = (uint32_t)ENGINE_MEDIA_EXPORT_CODEC_H264;
  request.encoder_mode = (uint32_t)ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO;
  request.rate_control = (uint32_t)ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR;
  request.bitrate_mbps = 12.0f;
  request.include_audio = 1u;
  request.output_path = NULL;
  return request;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t state;
  uint32_t composition_id;
  int64_t total_frames;
  int64_t completed_frames;
  char output_path[ENGINE_MEDIA_EXPORT_PATH_MAX];
  char resolved_encoder_id[ENGINE_MEDIA_EXPORT_ENCODER_ID_MAX];
  char resolved_encoder_name[ENGINE_MEDIA_EXPORT_ENCODER_NAME_MAX];
  char error_text[ENGINE_MEDIA_EXPORT_ERROR_TEXT_MAX];
  uint64_t reserved0;
  uint64_t reserved1;
} EngineMediaExportProgress;

static inline EngineMediaExportProgress
engine_media_export_progress_defaults_v1(void) {
  EngineMediaExportProgress progress = {0};
  progress.struct_size = (uint32_t)sizeof(EngineMediaExportProgress);
  progress.version = ENGINE_MEDIA_EXPORT_PROGRESS_VERSION_1;
  progress.state = (uint32_t)ENGINE_MEDIA_EXPORT_STATE_IDLE;
  return progress;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  uint32_t cache_used;
  uint32_t reprobed;
  char reason[ENGINE_HARDWARE_CAPS_REPROBE_REASON_MAX];
  uint64_t reserved0;
  uint64_t reserved1;
} EngineHardwareCapsReprobeResult;

static inline EngineHardwareCapsReprobeResult
engine_hardware_caps_reprobe_result_defaults_v1(void) {
  EngineHardwareCapsReprobeResult result = {0};
  result.struct_size = (uint32_t)sizeof(EngineHardwareCapsReprobeResult);
  result.version = ENGINE_HARDWARE_CAPS_REPROBE_VERSION_1;
  return result;
}

typedef struct {
  uint32_t struct_size;
  uint32_t version;
  double value;
  uint32_t reserved0;
  uint32_t reserved1;
  uint64_t reserved2;
  uint64_t reserved3;
} EngineHardwareCapsProgress;

static inline EngineHardwareCapsProgress
engine_hardware_caps_progress_defaults_v1(void) {
  EngineHardwareCapsProgress progress = {0};
  progress.struct_size = (uint32_t)sizeof(EngineHardwareCapsProgress);
  progress.version = ENGINE_HARDWARE_CAPS_PROGRESS_VERSION_1;
  return progress;
}

typedef enum {
  ENGINE_STATUS_OK = 0,
  ENGINE_STATUS_INVALID_ARGUMENT = 1,
  ENGINE_STATUS_INVALID_HANDLE = 2,
  ENGINE_STATUS_ENGINE_FAILURE = 3,
  ENGINE_STATUS_UNSUPPORTED = 4,
} EngineStatus;

static inline EngineStatus
engine_validate_input_batch_v2(const uint8_t *payload, size_t payload_size,
                               EngineInputBatchViewV2 *out_view) {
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
      (size_t)header.event_count * (size_t)header.event_size;
  const size_t expected_size = sizeof(EngineInputBatchHeaderV2) + events_size;
  if (expected_size != payload_size) {
    return ENGINE_STATUS_INVALID_ARGUMENT;
  }

  const uint8_t *events_bytes = payload + sizeof(EngineInputBatchHeaderV2);
  for (size_t i = 0; i < header.event_count; ++i) {
    EnginePointerEvent event = {0};
    memcpy(&event, events_bytes + i * (size_t)header.event_size, sizeof(event));
    if (event.size != sizeof(EnginePointerEvent)) {
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event.version != ENGINE_POINTER_EVENT_VERSION_2) {
      return ENGINE_STATUS_UNSUPPORTED;
    }
    if (event.layout_padding0 != 0u) {
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event.phase > (uint16_t)ENGINE_POINTER_HOVER) {
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event.kind > (uint16_t)ENGINE_POINTER_KIND_STYLUS) {
      return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event.coordinate_space !=
            (uint16_t)ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS &&
        event.coordinate_space !=
            (uint16_t)ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS) {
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
  ENGINE_COMMAND_DEFAULTS_GET = 4,
  ENGINE_COMMAND_CREATE_BLANK_FRAME = 5,
  ENGINE_COMMAND_DUPLICATE_DRAWING = 6,
  ENGINE_COMMAND_CREATE_FRAME_REFERENCE = 7,
  ENGINE_COMMAND_INSERT_HOLD_FRAME = 8,
  ENGINE_COMMAND_CLEAR_EXPOSURE = 9,
  ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS = 10,
  ENGINE_COMMAND_SET_PAINT_LAYER_EXPOSURE_OPTIONS = 11,
  ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE = 12,
  ENGINE_COMMAND_RENAME_LAYER = 13,
  ENGINE_COMMAND_SET_LAYER_LABEL_SLOT = 14,
  ENGINE_COMMAND_SET_LAYER_VISIBLE = 15,
  ENGINE_COMMAND_SET_LAYER_FRAME_RANGE = 16,
  ENGINE_COMMAND_DELETE_LAYER = 17,
  ENGINE_COMMAND_MOVE_LAYER = 18,
  ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES = 19,
  ENGINE_COMMAND_SET_LAYER_PROPERTIES = 20,
  ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES = 21,
  ENGINE_COMMAND_GET_RASTER_PAYLOAD_LIBRARY = 22,
  ENGINE_COMMAND_DELETE_UNUSED_RASTER_PAYLOADS = 23,
  ENGINE_COMMAND_DELETE_LAYER_FOR_UNDO = 24,
  ENGINE_COMMAND_DELETE_COMPOSITION_FOR_UNDO = 25,
  ENGINE_COMMAND_RESTORE_UNDO_SNAPSHOT = 26,
  ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO = 27,
  ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO = 28,
  ENGINE_COMMAND_UNDO_FRAME_CREATION = 29,
  ENGINE_COMMAND_REDO_FRAME_CREATION = 30,
  ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO = 31,
  ENGINE_COMMAND_UNDO_BRUSH_STROKE = 32,
  ENGINE_COMMAND_REDO_BRUSH_STROKE = 33,
  ENGINE_COMMAND_RELEASE_BRUSH_STROKE_UNDO = 34,
  ENGINE_COMMAND_BRUSH_PRESET_SAVE = 35,
  ENGINE_COMMAND_BRUSH_PRESET_RENAME = 36,
  ENGINE_COMMAND_BRUSH_PRESET_DELETE = 37,
  ENGINE_COMMAND_BRUSH_ASSET_PREVIEW = 38,
  ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO = 39,
  ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO = 40,
  ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE_FOR_UNDO = 41,
  ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES_FOR_UNDO = 42,
  ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN = 43,
  ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION = 44,
  ENGINE_COMMAND_SET_PROPERTY_KEYFRAME = 45,
  ENGINE_COMMAND_DELETE_PROPERTY_KEYFRAMES = 46,
  ENGINE_COMMAND_MOVE_PROPERTY_KEYFRAMES = 47,
  ENGINE_COMMAND_SET_KEYFRAME_INTERPOLATION = 48,
  ENGINE_COMMAND_SET_KEYFRAME_TANGENTS = 49,
  ENGINE_COMMAND_RELOAD_SHADERS = 50,
  ENGINE_COMMAND_SET_LAYER_AUDIO_ENABLED = 51,
  ENGINE_COMMAND_SET_LAYER_BLEND_MODE = 52,
  ENGINE_COMMAND_CAPTURE_STRUCTURAL_UNDO_TOKEN = 53,
  ENGINE_COMMAND_SET_LAYER_SOLID_COLOR = 54,
} EngineCommandType;

typedef struct {
  int statusCode;         // 0 = success, nonzero = error code
  const uint8_t *payload; // Command payload bytes (ownership stays in engine)
  size_t payload_size;    // Size of payload in bytes
} EngineResponse;

void *engine_create(const EngineInitParams *params);
void engine_destroy(void *handle);

EngineStatus engine_resize(void *handle, int width, int height);
EngineStatus
engine_set_viewport_camera_context(void *handle,
                                   const EngineViewportCameraContext *context);
EngineStatus engine_pan_viewport_by(void *handle, float output_dx,
                                    float output_dy);
EngineStatus engine_zoom_viewport_at(void *handle, float anchor_output_x,
                                     float anchor_output_y, float zoom_factor);
EngineStatus engine_reset_viewport_camera(void *handle);
EngineStatus engine_set_viewport_actual_size(void *handle);
EngineStatus engine_set_viewport_sampling_mode(void *handle,
                                               EngineViewportSamplingMode mode);
EngineStatus engine_set_viewport_proxy_level(void *handle,
                                             EngineViewportProxyLevel level);
EngineStatus engine_set_present_transparency_background(void *handle, int mode,
                                                        float r, float g,
                                                        float b);
EngineStatus engine_set_transform_overlay_settings(
    void *handle, const EngineTransformOverlaySettings *settings);
EngineStatus
engine_get_viewport_camera_snapshot(void *handle,
                                    EngineViewportCameraSnapshot *out_snapshot);

EngineFrameInfo engine_render_frame(void *handle, int force_present, void *dst,
                                    int stride);
EngineStatus
engine_pump_presentation(void *handle,
                         const EnginePresentationPumpParams *params, void *dst,
                         int stride, EnginePresentationPumpResult *out_result);
EngineStatus engine_render_frame_to_current_surface(void *handle,
                                                    int force_present);
EngineStatus engine_get_active_composition_frame_interval_us(
    void *handle, uint64_t *out_frame_interval_us);
EngineStatus engine_initialize_audio_playback(void *handle);
EngineStatus engine_shutdown_audio_playback(void *handle);
EngineStatus engine_start_preview_audio_if_audible(void *handle,
                                                   int *out_started);
EngineStatus engine_play_audio_from(void *handle, double timeline_seconds);
EngineStatus engine_pause_audio(void *handle);
EngineStatus engine_stop_audio(void *handle);
EngineStatus engine_seek_audio(void *handle, double timeline_seconds);
EngineStatus
engine_query_audio_playback_status(void *handle,
                                   EngineAudioPlaybackStatus *out_status);
EngineStatus engine_render_raster_payload_thumbnail_rgba8(
    void *handle, const EngineRasterPayloadThumbnailRequest *request, void *dst,
    size_t dst_size, EngineRasterPayloadThumbnailResult *out_result);
EngineStatus engine_get_media_export_capabilities(
    void *handle, EngineMediaExportCapabilities *out_capabilities,
    EngineMediaExportCapability *out_entries, uint32_t entry_capacity);
EngineStatus
engine_hardware_caps_reprobe(void *handle,
                             EngineHardwareCapsReprobeResult *out_result);
EngineStatus
engine_poll_hardware_caps_progress(void *handle,
                                   EngineHardwareCapsProgress *out_progress);
EngineStatus
engine_hardware_caps_initialize(void *handle,
                                EngineHardwareCapsReprobeResult *out_result);
size_t engine_hardware_caps_json(void *handle, char *out_buffer,
                                 size_t out_buffer_size);
EngineStatus engine_start_media_export(void *handle,
                                       const EngineMediaExportRequest *request);
EngineStatus engine_poll_media_export(void *handle,
                                      EngineMediaExportProgress *out_progress);

EngineStatus engine_post_movement(void *handle,
                                  const EnginePointerEvent *event);
EngineStatus engine_decode_input_batch_v2(const uint8_t *payload,
                                          size_t payload_size,
                                          EngineInputBatchViewV2 *out_view);

EngineStatus
engine_create_project(void *handle,
                      const EngineCompositionSettingsParams *params);
EngineStatus
engine_get_project_snapshot(void *handle, EngineProjectSnapshot *out_snapshot,
                            EngineCompositionSummary *out_compositions,
                            uint32_t composition_capacity);
EngineStatus engine_save_project(void *handle, const char *path);
EngineStatus engine_load_project(void *handle, const char *path);
EngineStatus
engine_create_composition(void *handle,
                          const EngineCompositionSettingsParams *params,
                          uint32_t *out_composition_id);
EngineStatus engine_update_composition_settings(
    void *handle, const EngineCompositionSettingsParams *params);
EngineStatus engine_rename_composition(void *handle, uint32_t composition_id,
                                       const char *name);
EngineStatus engine_delete_composition(void *handle, uint32_t composition_id);
EngineStatus engine_set_default_composition(void *handle,
                                            uint32_t composition_id);
EngineStatus engine_create_raster_layer(void *handle,
                                        const EngineLayerCreateParams *params,
                                        uint32_t *out_layer_id);
EngineStatus
engine_create_composition_layer(void *handle,
                                const EngineLayerCreateParams *params,
                                uint32_t *out_layer_id);
EngineStatus engine_create_adjustment_layer(void *handle,
                                            const EngineLayerCreateParams *params,
                                            uint32_t *out_layer_id);
EngineStatus
engine_create_solid_layer(void *handle,
                          const EngineSolidLayerCreateParams *params,
                          uint32_t *out_layer_id);
EngineStatus engine_import_media_file(void *handle,
                                      const EngineMediaImportFileParams *params,
                                      EngineImportedMediaBatch *out_batch);
EngineStatus
engine_import_media_files(void *handle,
                          const EngineMediaImportFilesParams *params,
                          EngineImportedMediaBatch *out_batch);
EngineStatus
engine_import_media_folder(void *handle,
                           const EngineMediaImportFolderParams *params,
                           EngineImportedMediaBatch *out_batch);
EngineStatus
engine_remove_imported_media(void *handle,
                             const EngineImportedMediaRemoveParams *params);
EngineStatus engine_import_still_as_paint_layer(
    void *handle, const EnginePaintLayerImportFileParams *params,
    uint32_t *out_layer_id);
EngineStatus engine_import_sequence_folder_as_paint_layer(
    void *handle, const EnginePaintLayerImportFolderParams *params,
    uint32_t *out_layer_id);
EngineStatus
engine_get_project_imported_media(void *handle,
                                  EngineImportedMediaBatch *out_batch);
void engine_release_imported_media_batch(EngineImportedMediaBatch *batch);
EngineStatus
engine_get_project_missing_media(void *handle,
                                 EngineMissingMediaBatch *out_batch);
void engine_release_missing_media_batch(EngineMissingMediaBatch *batch);
EngineStatus
engine_create_media_layer(void *handle,
                          const EngineMediaLayerCreateParams *params,
                          uint32_t *out_layer_id);
EngineStatus
engine_create_audio_layer(void *handle,
                          const EngineAudioLayerCreateParams *params,
                          uint32_t *out_layer_id);
EngineStatus
engine_get_audio_layer_properties(void *handle, uint32_t composition_id,
                                  uint32_t layer_id,
                                  EngineAudioLayerProperties *out_properties);
EngineStatus
engine_set_audio_layer_properties(void *handle,
                                  const EngineAudioLayerProperties *properties);
EngineStatus
engine_get_transform_override(void *handle, uint32_t composition_id,
                              uint32_t layer_id, uint32_t target_kind,
                              uint64_t source_instance_id,
                              EngineTransformOverride *out_transform);
EngineStatus
engine_set_transform_override(void *handle,
                              const EngineTransformOverride *transform);
EngineStatus engine_reset_transform_override(void *handle,
                                             uint32_t composition_id,
                                             uint32_t layer_id,
                                             uint32_t target_kind,
                                             uint64_t source_instance_id);
EngineStatus
engine_pick_viewport_transform_target(void *handle, float x, float y,
                                      EngineViewportTransformPickResult *out_result);
EngineStatus engine_precompose_layers(void *handle, uint32_t composition_id,
                                      const uint32_t *layer_ids,
                                      uint32_t layer_count, const char *name,
                                      uint32_t label_slot,
                                      uint32_t *out_composition_id,
                                      uint32_t *out_layer_id);
EngineStatus engine_set_active_composition(void *handle,
                                           uint32_t composition_id);
EngineStatus engine_set_active_layer(void *handle, uint32_t composition_id,
                                     uint32_t layer_id);
EngineStatus engine_set_active_frame(void *handle, uint32_t composition_id,
                                     int64_t frame_index);
EngineStatus engine_get_composition_layers(void *handle,
                                           uint32_t composition_id,
                                           EngineCompositionLayerList *out_list,
                                           EngineLayerSummary *out_layers,
                                           uint32_t layer_capacity);
// Phase 8 ordered stack read. `out_list` / `out_slots` must point to
// structs initialized via engine_layer_mask_list_defaults_v1() /
// engine_layer_mask_slot_defaults_v1(). Returns
// ENGINE_STATUS_INVALID_ARGUMENT for struct_size/version mismatch or
// insufficient slot capacity.
EngineStatus engine_get_layer_mask_slots(void *handle, uint32_t composition_id,
                                         uint32_t layer_id,
                                         EngineLayerMaskList *out_list,
                                         EngineLayerMaskSlotSummary *out_slots,
                                         uint32_t slot_capacity);
EngineStatus engine_assign_layer_mask(void *handle, uint32_t composition_id,
                                      uint32_t target_layer_id,
                                      uint32_t source_layer_id,
                                      uint64_t preferred_slot_id);
EngineStatus engine_remove_layer_mask(void *handle, uint32_t composition_id,
                                      uint32_t target_layer_id,
                                      uint64_t slot_id);
EngineStatus engine_set_layer_mask_enabled(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id, uint32_t enabled);
EngineStatus engine_set_layer_mask_inverted(void *handle,
                                            uint32_t composition_id,
                                            uint32_t target_layer_id,
                                            uint64_t slot_id,
                                            uint32_t inverted);
EngineStatus engine_set_layer_mask_mode(void *handle, uint32_t composition_id,
                                        uint32_t target_layer_id,
                                        uint64_t slot_id, uint32_t mode);
EngineStatus engine_set_layer_mask_opacity(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id, float opacity);
EngineStatus engine_set_layer_mask_feather(void *handle,
                                           uint32_t composition_id,
                                           uint32_t target_layer_id,
                                           uint64_t slot_id,
                                           float feather_radius);
EngineStatus engine_reorder_layer_mask(void *handle, uint32_t composition_id,
                                       uint32_t target_layer_id,
                                       uint64_t slot_id,
                                       uint64_t before_slot_id);
EngineStatus engine_add_layer_effect(void *handle,
                                     const EngineAddLayerEffectParams *params,
                                     uint64_t *out_effect_instance_id);
EngineStatus engine_update_layer_effect(
    void *handle, const EngineUpdateLayerEffectParams *params);
EngineStatus engine_remove_layer_effect(void *handle, uint32_t composition_id,
                                        uint32_t layer_id,
                                        uint64_t effect_instance_id);
EngineStatus engine_reorder_layer_effect(void *handle, uint32_t composition_id,
                                         uint32_t layer_id,
                                         uint64_t effect_instance_id,
                                         uint32_t to_effect_index);
EngineStatus engine_set_layer_effect_enabled(void *handle,
                                             uint32_t composition_id,
                                             uint32_t layer_id,
                                             uint64_t effect_instance_id,
                                             uint32_t enabled);
size_t engine_get_layer_effect_stack(void *handle, uint32_t composition_id,
                                     uint32_t layer_id, char *out_json,
                                     size_t json_capacity);
size_t engine_get_effect_package_list(void *handle, char *out_json,
                                      size_t json_capacity);
size_t engine_get_effect_diagnostics(void *handle, char *out_json,
                                     size_t json_capacity);
EngineStatus engine_get_composition_timeline(
    void *handle, uint32_t composition_id,
    EngineCompositionTimeline *out_timeline,
    EngineRasterLayerTimeline *out_layers, uint32_t layer_capacity,
    EngineExposureSpanSummary *out_exposures, uint32_t exposure_capacity,
    EngineAnimatedPropertyGroup *out_property_groups,
    uint32_t property_group_capacity,
    EngineAnimatedPropertyChannel *out_property_channels,
    uint32_t property_channel_capacity,
    EngineAnimationKeyframeSummary *out_keyframes, uint32_t keyframe_capacity);

EngineResponse engine_post_command(void *handle, const EngineCommandType type,
                                   const uint8_t *payload, size_t payload_size);
void engine_release_command_response_payload(void);

const char *engine_last_error(void);
size_t engine_last_error_copy(char *out_buffer, size_t out_buffer_size);
void engine_log_message(int level, const char *message);

#ifdef __cplusplus
}
#endif
