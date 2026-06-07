#pragma once

#include "engine_api.h"
#include "project/layer.h"
#include "project/project_document.h"

#include <cstdint>
#include <cstddef>
#include <string>

namespace AnimationAPP {

struct EngineApiErrorSink {
    void (*set)(const std::string& message) = nullptr;
    void (*clear)() = nullptr;
};

void set_engine_api_error(EngineApiErrorSink sink, const std::string& message);
void clear_engine_api_error(EngineApiErrorSink sink);

bool is_presentation_size_allowed(int width, int height);
bool has_non_whitespace_text(const char* text);

EngineStatus validate_pointer_event(
    const EnginePointerEvent* event,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus decode_input_batch_v2(
    const std::uint8_t* payload,
    std::size_t payload_size,
    EngineInputBatchViewV2* out_view,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_composition_settings_params(
    const EngineCompositionSettingsParams* params,
    CompositionCreateParams* out_params,
    const char* context,
    EngineApiErrorSink error_sink,
    bool require_composition_id = true);

EngineStatus validate_layer_create_params(
    const EngineLayerCreateParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_import_file_params(
    const EngineMediaImportFileParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_import_folder_params(
    const EngineMediaImportFolderParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_paint_layer_import_file_params(
    const EnginePaintLayerImportFileParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_paint_layer_import_folder_params(
    const EnginePaintLayerImportFolderParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_layer_create_params(
    const EngineMediaLayerCreateParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_layer_effect_params(
    const EngineLayerEffectParams* params,
    const char* context,
    EngineApiErrorSink error_sink,
    bool require_effect_index);

EngineStatus validate_paint_layer_exposure_options_params(
    const EnginePaintLayerExposureOptionsParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_layer_frame_range_params(
    const EngineLayerFrameRangeParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_exposure_frame_range_params(
    const EngineExposureFrameRangeParams* params,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_viewport_camera_context(
    const EngineViewportCameraContext* context,
    const char* callsite,
    EngineApiErrorSink error_sink);

EngineStatus validate_transform_overlay_settings(
    const EngineTransformOverlaySettings* settings,
    const char* callsite,
    EngineApiErrorSink error_sink);

EngineStatus validate_transform_override(
    const EngineTransformOverride* transform,
    const char* callsite,
    EngineApiErrorSink error_sink);
EngineStatus validate_source_transform(
    const EngineSourceTransform* transform,
    const char* callsite,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_export_request(
    const EngineMediaExportRequest* request,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_export_capabilities_output(
    const EngineMediaExportCapabilities* out_capabilities,
    const EngineMediaExportCapability* out_entries,
    std::uint32_t entry_capacity,
    const char* context,
    EngineApiErrorSink error_sink);

EngineStatus validate_media_export_progress_output(
    const EngineMediaExportProgress* out_progress,
    const char* context,
    EngineApiErrorSink error_sink);

ExposureCreationMode to_exposure_creation_mode(std::uint32_t mode);
PrePostBehavior to_pre_post_behavior(std::uint32_t mode);

LayerTransform layer_transform_from_engine_override(
    const EngineTransformOverride& transform);
SourceTransform source_transform_from_engine_override(
    const EngineTransformOverride& transform);
SourceTransform source_transform_from_engine_source_transform(
    const EngineSourceTransform& transform);
void write_engine_transform_override(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t target_kind,
    std::uint64_t source_instance_id,
    const LayerTransform& native_transform,
    EngineTransformOverride* out_transform);
void write_engine_source_transform_override(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t target_kind,
    std::uint64_t source_instance_id,
    const SourceTransform& native_transform,
    EngineTransformOverride* out_transform);
void write_engine_source_transform(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint64_t source_instance_id,
    const SourceTransform& native_transform,
    EngineSourceTransform* out_transform);

} // namespace AnimationAPP
