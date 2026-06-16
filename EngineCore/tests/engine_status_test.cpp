#include "engine_api.h"

#include <gtest/gtest.h>

TEST(EngineStatusTest, NamesExposeStableBridgeCodes) {
    EXPECT_EQ(ENGINE_STATUS_OK, 0);
    EXPECT_EQ(ENGINE_STATUS_INVALID_ARGUMENT, 1);
    EXPECT_EQ(ENGINE_STATUS_INVALID_HANDLE, 2);
    EXPECT_EQ(ENGINE_STATUS_ENGINE_FAILURE, 3);
    EXPECT_EQ(ENGINE_STATUS_UNSUPPORTED, 4);
}

TEST(EngineStatusTest, CommandAndPointerEnumsStayStableForBridge) {
    EXPECT_EQ(ENGINE_COMMAND_BRUSH_SETTINGS_GET, 0);
    EXPECT_EQ(ENGINE_COMMAND_BRUSH_SETTINGS_SET, 1);
    EXPECT_EQ(ENGINE_COMMAND_BRUSH_PRESET_LIST, 2);
    EXPECT_EQ(ENGINE_COMMAND_BRUSH_PRESET_LOAD, 3);
    EXPECT_EQ(ENGINE_COMMAND_DEFAULTS_GET, 4);
    EXPECT_EQ(ENGINE_COMMAND_CREATE_BLANK_FRAME, 5);
    EXPECT_EQ(ENGINE_COMMAND_DUPLICATE_DRAWING, 6);
    EXPECT_EQ(ENGINE_COMMAND_CREATE_FRAME_REFERENCE, 7);
    EXPECT_EQ(ENGINE_COMMAND_INSERT_HOLD_FRAME, 8);
    EXPECT_EQ(ENGINE_COMMAND_CLEAR_EXPOSURE, 9);
    EXPECT_EQ(ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS, 10);
    EXPECT_EQ(ENGINE_COMMAND_SET_PAINT_LAYER_EXPOSURE_OPTIONS, 11);
    EXPECT_EQ(ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE, 12);
    EXPECT_EQ(ENGINE_COMMAND_RENAME_LAYER, 13);
    EXPECT_EQ(ENGINE_COMMAND_SET_LAYER_LABEL_SLOT, 14);
    EXPECT_EQ(ENGINE_COMMAND_SET_LAYER_VISIBLE, 15);
    EXPECT_EQ(ENGINE_COMMAND_SET_LAYER_FRAME_RANGE, 16);
    EXPECT_EQ(ENGINE_COMMAND_DELETE_LAYER, 17);
    EXPECT_EQ(ENGINE_COMMAND_MOVE_LAYER, 18);
    EXPECT_EQ(ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES, 19);
    EXPECT_EQ(ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES, 21);
    EXPECT_EQ(ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO, 31);
    EXPECT_EQ(ENGINE_COMMAND_UNDO_BRUSH_STROKE, 32);
    EXPECT_EQ(ENGINE_COMMAND_REDO_BRUSH_STROKE, 33);

    EXPECT_EQ(ENGINE_POINTER_DOWN, 0);
    EXPECT_EQ(ENGINE_POINTER_MOVE, 1);
    EXPECT_EQ(ENGINE_POINTER_UP, 2);
    EXPECT_EQ(ENGINE_POINTER_CANCEL, 3);
    EXPECT_EQ(ENGINE_POINTER_HOVER, 4);
    EXPECT_EQ(ENGINE_POINTER_KIND_TOUCH, 0);
    EXPECT_EQ(ENGINE_POINTER_KIND_MOUSE, 1);
    EXPECT_EQ(ENGINE_POINTER_KIND_STYLUS, 2);
    EXPECT_EQ(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS, 0);
    EXPECT_EQ(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS, 1);
    EXPECT_EQ(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS, 2);
}

TEST(EngineStatusTest, PointerEventAbiDefaultsMatchVersionedStruct) {
    const EnginePointerEvent event = engine_pointer_event_v2_defaults();
    EXPECT_EQ(event.size, sizeof(EnginePointerEvent));
    EXPECT_EQ(event.version, ENGINE_POINTER_EVENT_VERSION_2);
    EXPECT_EQ(event.layout_padding0, 0u);
    EXPECT_EQ(event.input_flags, 0u);
    EXPECT_EQ(
        event.coordinate_space,
        static_cast<uint16_t>(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS));
    EXPECT_FLOAT_EQ(event.pressure, 1.0f);
}

TEST(EngineStatusTest, ProjectCreateAbiConstantsStayStableForBridge) {
    EXPECT_EQ(ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_LAYER_CREATE_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_MEDIA_IMPORT_FOLDER_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_IMPORTED_MEDIA_SUMMARY_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_IMPORTED_MEDIA_BATCH_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_MEDIA_LAYER_CREATE_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_AUDIO_LAYER_CREATE_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_ADD_LAYER_EFFECT_PARAMS_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_UPDATE_LAYER_EFFECT_PARAMS_VERSION_1, 1u);

    const EngineCompositionSettingsParams params =
        engine_composition_settings_params_defaults_v1();
    EXPECT_EQ(params.struct_size, sizeof(EngineCompositionSettingsParams));
    EXPECT_EQ(params.version, ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1);
}

TEST(EngineStatusTest, ExposureCreationModeConstantsStayStableForBridge) {
    EXPECT_EQ(ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT, 0);
    EXPECT_EQ(ENGINE_EXPOSURE_CREATION_SINGLE_FRAME, 1);
    EXPECT_EQ(ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE, 2);
    EXPECT_EQ(ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE, 3);
    EXPECT_EQ(ENGINE_MEDIA_ALPHA_MODE_OPAQUE, 0);
    EXPECT_EQ(ENGINE_MEDIA_ALPHA_MODE_STRAIGHT, 1);
    EXPECT_EQ(ENGINE_MEDIA_ALPHA_MODE_PREMULTIPLIED, 2);
    EXPECT_EQ(ENGINE_MEDIA_TIMING_MODE_PRESERVE_SOURCE_TIMING, 0);
    EXPECT_EQ(ENGINE_MEDIA_TIMING_MODE_USE_COMPOSITION_FPS, 1);
    EXPECT_EQ(ENGINE_MEDIA_TIMING_MODE_INTERPRET_AS_FPS, 2);
    EXPECT_EQ(ENGINE_MEDIA_TIMING_MODE_STRETCH_TO_LAYER_RANGE, 3);
}

TEST(EngineStatusTest, LayerSnapshotAbiConstantsStayStableForBridge) {
    EXPECT_EQ(ENGINE_COMPOSITION_LAYER_LIST_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_LAYER_SUMMARY_VERSION_1, 1u);
    EXPECT_EQ(ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1, 1u);
  EXPECT_EQ(ENGINE_LAYER_KIND_RASTER, 0);
  EXPECT_EQ(ENGINE_LAYER_KIND_MEDIA, 1);
  EXPECT_EQ(ENGINE_LAYER_KIND_COMPOSITION, 2);
  EXPECT_EQ(ENGINE_LAYER_KIND_AUDIO, 3);
  EXPECT_EQ(ENGINE_LAYER_KIND_ADJUSTMENT, 4);

    const EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    EXPECT_EQ(list.struct_size, sizeof(EngineCompositionLayerList));
    EXPECT_EQ(list.version, ENGINE_COMPOSITION_LAYER_LIST_VERSION_1);
    EXPECT_EQ(list.layer_count, 0u);
    EXPECT_EQ(list.active_layer_id, 0u);

    const EngineLayerSummary summary = engine_layer_summary_defaults_v1();
    EXPECT_EQ(summary.struct_size, sizeof(EngineLayerSummary));
    EXPECT_EQ(summary.version, ENGINE_LAYER_SUMMARY_VERSION_1);
    EXPECT_EQ(summary.visible, 1u);
    EXPECT_EQ(summary.locked, 0u);
    EXPECT_EQ(summary.fx_count, 0u);
    EXPECT_EQ(summary.media_source_type, ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE);
    EXPECT_EQ(summary.media_width, 0u);
    EXPECT_EQ(summary.media_height, 0u);
    EXPECT_EQ(summary.media_duration_frames, 0u);
    EXPECT_EQ(summary.media_fps_numerator, 0u);
    EXPECT_EQ(summary.media_fps_denominator, 0u);
    EXPECT_EQ(summary.media_resolved, 0u);
    EXPECT_EQ(summary.media_missing, 0u);
    EXPECT_EQ(summary.start_frame, 0);
    EXPECT_EQ(summary.end_frame_exclusive, 1);

    const EngineLayerFrameRangeParams range =
        engine_layer_frame_range_params_defaults_v1();
    EXPECT_EQ(range.struct_size, sizeof(EngineLayerFrameRangeParams));
    EXPECT_EQ(range.version, ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1);
    EXPECT_EQ(range.start_frame, 0);
    EXPECT_EQ(range.end_frame_exclusive, 1);

    const EngineExposureFrameRangeParams exposure_range =
        engine_exposure_frame_range_params_defaults_v1();
    EXPECT_EQ(
        exposure_range.struct_size,
        sizeof(EngineExposureFrameRangeParams));
    EXPECT_EQ(
        exposure_range.version,
        ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1);
    EXPECT_EQ(exposure_range.original_start_frame, 0);
    EXPECT_EQ(exposure_range.start_frame, 0);
    EXPECT_EQ(exposure_range.end_frame_exclusive, 1);
}
