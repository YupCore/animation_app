#include "engine/engine_api_validation.h"

#include <cmath>
#include <cctype>
#include <cstring>
#include <limits>

namespace AnimationAPP {
namespace {

static_assert(sizeof(EngineInputBatchHeaderV2) == 12, "Input batch header size drifted");
static_assert(sizeof(EnginePointerEvent) == 72, "Pointer event wire size drifted");
static_assert(sizeof(EngineCompositionSettingsParams) == 72, "Composition settings params wire size drifted");
static_assert(sizeof(EngineLayerCreateParams) == 40, "Layer create params wire size drifted");
static_assert(sizeof(EngineMediaImportFileParams) == 40, "Media import file params wire size drifted");
static_assert(sizeof(EngineMediaImportFolderParams) == 40, "Media import folder params wire size drifted");
static_assert(sizeof(EnginePaintLayerImportFileParams) == 56, "Paint layer import file params wire size drifted");
static_assert(sizeof(EnginePaintLayerImportFolderParams) == 56, "Paint layer import folder params wire size drifted");
static_assert(sizeof(EngineImportedMediaSummary) == 144, "Imported media summary wire size drifted");
static_assert(sizeof(EngineImportedMediaBatch) == 32, "Imported media batch wire size drifted");
static_assert(sizeof(EngineMediaLayerCreateParams) == 160, "Media layer create params wire size drifted");
static_assert(sizeof(EngineLayerEffectParams) == 56, "Layer effect params wire size drifted");
static_assert(sizeof(EngineCompositionLayerList) == 40, "Composition layer list wire size drifted");
static_assert(sizeof(EngineLayerSummary) == 256, "Layer summary wire size drifted");
static_assert(sizeof(EngineLayerEffectList) == 40, "Layer effect list wire size drifted");
static_assert(sizeof(EngineLayerEffectSummary) == 56, "Layer effect summary wire size drifted");
static_assert(sizeof(EngineCompositionTimeline) == 120, "Composition timeline wire size drifted");
static_assert(sizeof(EngineRasterLayerTimeline) == 56, "Raster layer timeline wire size drifted");
static_assert(sizeof(EngineAnimatedPropertyGroup) == 40, "Animated property group wire size drifted");
static_assert(sizeof(EngineAnimatedPropertyChannel) == 40, "Animated property channel wire size drifted");
static_assert(sizeof(EngineAnimationKeyframeSummary) == 72, "Animation keyframe summary wire size drifted");
static_assert(sizeof(EngineExposureSpanSummary) == 48, "Exposure span summary wire size drifted");
static_assert(sizeof(EnginePaintLayerExposureOptionsParams) == 48, "Paint layer exposure options wire size drifted");
static_assert(sizeof(EngineLayerFrameRangeParams) == 40, "Layer frame range params wire size drifted");
static_assert(sizeof(EngineExposureFrameRangeParams) == 48, "Exposure frame range params wire size drifted");
static_assert(sizeof(EngineViewportCameraContext) == 48, "Viewport camera context wire size drifted");
static_assert(sizeof(EngineViewportCameraSnapshot) == 96, "Viewport camera snapshot wire size drifted");
static_assert(sizeof(EngineTransformOverlaySettings) == 56, "Transform overlay settings wire size drifted");
static_assert(sizeof(EngineTransformOverride) == 72, "Transform override wire size drifted");
static_assert(sizeof(EngineMediaExportCapabilities) == 32, "Media export capabilities wire size drifted");
static_assert(sizeof(EngineMediaExportCapability) == 224, "Media export capability wire size drifted");
static_assert(sizeof(EngineMediaExportRequest) == 64, "Media export request wire size drifted");
static_assert(sizeof(EngineMediaExportProgress) == 1424, "Media export progress wire size drifted");

constexpr std::uint64_t kMaxPresentationPixels = 67ull * 1024ull * 1024ull;

std::string prefix_or_default(const char* context, const char* fallback)
{
    return context ? std::string(context) : std::string(fallback);
}

bool is_valid_media_export_container(std::uint32_t container)
{
    return container == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4) ||
           container == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM);
}

bool is_valid_media_export_codec(std::uint32_t codec)
{
    return codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264) ||
           codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1) ||
           codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8) ||
           codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9);
}

bool is_valid_media_export_pair(std::uint32_t container, std::uint32_t codec)
{
    if (container == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_MP4)) {
        return codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_H264) ||
               codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1);
    }
    if (container == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CONTAINER_WEBM)) {
        return codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP8) ||
               codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_VP9) ||
               codec == static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_CODEC_AV1);
    }
    return false;
}

} // namespace

void set_engine_api_error(EngineApiErrorSink sink, const std::string& message)
{
    if (sink.set) {
        sink.set(message);
    }
}

void clear_engine_api_error(EngineApiErrorSink sink)
{
    if (sink.clear) {
        sink.clear();
    }
}

bool is_presentation_size_allowed(int width, int height)
{
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto pixels =
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    return pixels <= kMaxPresentationPixels;
}

bool has_non_whitespace_text(const char* text)
{
    if (!text) {
        return false;
    }
    for (const unsigned char* cursor =
             reinterpret_cast<const unsigned char*>(text);
         *cursor != '\0';
         ++cursor) {
        if (!std::isspace(*cursor)) {
            return true;
        }
    }
    return false;
}

EngineStatus validate_pointer_event(
    const EnginePointerEvent* event,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix = prefix_or_default(context, "pointer_event");
    if (!event) {
        set_engine_api_error(error_sink, prefix + ": null event");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->size != sizeof(EnginePointerEvent)) {
        set_engine_api_error(error_sink, prefix + ": invalid pointer event size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->version != ENGINE_POINTER_EVENT_VERSION_2) {
        set_engine_api_error(error_sink, prefix + ": unsupported pointer event version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (event->layout_padding0 != 0u) {
        set_engine_api_error(error_sink, prefix + ": layout_padding0 must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->phase > static_cast<uint16_t>(ENGINE_POINTER_HOVER)) {
        set_engine_api_error(error_sink, prefix + ": invalid pointer phase");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->kind > static_cast<uint16_t>(ENGINE_POINTER_KIND_STYLUS)) {
        set_engine_api_error(error_sink, prefix + ": invalid pointer kind");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->coordinate_space >
        static_cast<uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS)) {
        set_engine_api_error(error_sink, prefix + ": invalid pointer coordinate space");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus decode_input_batch_v2(
    const std::uint8_t* payload,
    std::size_t payload_size,
    EngineInputBatchViewV2* out_view,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_decode_input_batch_v2");

    if (!out_view) {
        set_engine_api_error(error_sink, prefix + ": null output view");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    out_view->header = EngineInputBatchHeaderV2{};
    out_view->events_bytes = nullptr;

    if (!payload || payload_size < sizeof(EngineInputBatchHeaderV2)) {
        set_engine_api_error(error_sink, prefix + ": payload missing batch header");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    EngineInputBatchHeaderV2 header{};
    std::memcpy(&header, payload, sizeof(header));

    if (header.magic != ENGINE_INPUT_BATCH_MAGIC_V2) {
        set_engine_api_error(error_sink, prefix + ": invalid batch magic");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (header.version != ENGINE_INPUT_BATCH_VERSION_2) {
        set_engine_api_error(error_sink, prefix + ": unsupported batch version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (header.event_size != sizeof(EnginePointerEvent)) {
        set_engine_api_error(error_sink, prefix + ": unexpected event_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    constexpr std::size_t kHeaderSize = sizeof(EngineInputBatchHeaderV2);
    if (header.event_count >
        (std::numeric_limits<std::size_t>::max() - kHeaderSize) /
            static_cast<std::size_t>(header.event_size)) {
        set_engine_api_error(error_sink, prefix + ": event_count overflow");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const std::size_t events_size =
        static_cast<std::size_t>(header.event_count) *
        static_cast<std::size_t>(header.event_size);
    const std::size_t expected_size = kHeaderSize + events_size;
    if (expected_size != payload_size) {
        set_engine_api_error(error_sink, prefix + ": payload size does not match batch header");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const auto* events_bytes = payload + kHeaderSize;
    for (std::size_t index = 0; index < header.event_count; ++index) {
        EnginePointerEvent event{};
        std::memcpy(
            &event,
            events_bytes + index * static_cast<std::size_t>(header.event_size),
            sizeof(event));
        const EngineStatus status =
            validate_pointer_event(&event, "engine_decode_input_batch_v2", error_sink);
        if (status != ENGINE_STATUS_OK) {
            return status;
        }
    }

    out_view->header = header;
    out_view->events_bytes = events_bytes;
    return ENGINE_STATUS_OK;
}

EngineStatus validate_composition_settings_params(
    const EngineCompositionSettingsParams* params,
    CompositionCreateParams* out_params,
    const char* context,
    EngineApiErrorSink error_sink,
    bool require_composition_id)
{
    const std::string prefix =
        prefix_or_default(context, "engine_update_composition_settings");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineCompositionSettingsParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (require_composition_id && params->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->width == 0u || params->height == 0u) {
        set_engine_api_error(error_sink, prefix + ": width and height must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->fps_numerator == 0u || params->fps_denominator == 0u) {
        set_engine_api_error(error_sink, prefix + ": fps numerator/denominator must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->duration_frames == 0u) {
        set_engine_api_error(error_sink, prefix + ": duration_frames must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    for (int i = 0; i < 4; ++i) {
        if (!std::isfinite(params->background_rgba[i])) {
            set_engine_api_error(error_sink, prefix + ": background color components must be finite");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (params->reserved1 != 0u || params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_params) {
        set_engine_api_error(error_sink, prefix + ": output params are missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    out_params->width = params->width;
    out_params->height = params->height;
    out_params->fps_num = params->fps_numerator;
    out_params->fps_den = params->fps_denominator;
    out_params->duration_frames = params->duration_frames;
    out_params->bg_rgba = {
        params->background_rgba[0],
        params->background_rgba[1],
        params->background_rgba[2],
        params->background_rgba[3],
    };
    return ENGINE_STATUS_OK;
}

EngineStatus validate_layer_create_params(
    const EngineLayerCreateParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix = prefix_or_default(context, "engine_create_layer");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineLayerCreateParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_LAYER_CREATE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->creation_mode >
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported creation_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->label_slot > 16u) {
        set_engine_api_error(error_sink, prefix + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved1 != 0u || params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_import_file_params(
    const EngineMediaImportFileParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_import_media_file");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineMediaImportFileParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_MEDIA_IMPORT_FILE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        // Allowed: caller can defer to active/default composition.
    }
    if (!has_non_whitespace_text(params->path)) {
        set_engine_api_error(error_sink, prefix + ": path must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u ||
        params->reserved1 != 0u ||
        params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_import_folder_params(
    const EngineMediaImportFolderParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_import_media_folder");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineMediaImportFolderParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_MEDIA_IMPORT_FOLDER_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!has_non_whitespace_text(params->folder_path)) {
        set_engine_api_error(error_sink, prefix + ": folder_path must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u ||
        params->reserved1 != 0u ||
        params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_paint_layer_import_file_params(
    const EnginePaintLayerImportFileParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_import_still_as_paint_layer");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EnginePaintLayerImportFileParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_PAINT_LAYER_IMPORT_FILE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->label_slot > 16u) {
        set_engine_api_error(error_sink, prefix + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->start_frame < 0 || !has_non_whitespace_text(params->path)) {
        set_engine_api_error(error_sink, prefix + ": start_frame/path invalid");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u ||
        params->reserved1 != 0u ||
        params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_paint_layer_import_folder_params(
    const EnginePaintLayerImportFolderParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_import_sequence_folder_as_paint_layer");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EnginePaintLayerImportFolderParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_PAINT_LAYER_IMPORT_FOLDER_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->label_slot > 16u) {
        set_engine_api_error(error_sink, prefix + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->start_frame < 0 ||
        !has_non_whitespace_text(params->folder_path)) {
        set_engine_api_error(error_sink, prefix + ": start_frame/folder_path invalid");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u ||
        params->reserved1 != 0u ||
        params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_layer_create_params(
    const EngineMediaLayerCreateParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_create_media_layer");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineMediaLayerCreateParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_MEDIA_LAYER_CREATE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->label_slot > 16u) {
        set_engine_api_error(error_sink, prefix + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->start_frame < 0) {
        set_engine_api_error(error_sink, prefix + ": start_frame must be >= 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->layer_duration_frames == 0u) {
        set_engine_api_error(error_sink, prefix + ": layer_duration_frames must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!has_non_whitespace_text(params->primary_uri)) {
        set_engine_api_error(error_sink, prefix + ": primary_uri must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->width == 0u || params->height == 0u || params->duration_frames == 0u) {
        set_engine_api_error(error_sink, prefix + ": media dimensions and duration must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->source_out_frame_exclusive <= params->source_in_frame) {
        set_engine_api_error(error_sink, prefix + ": invalid source frame range");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(params->source_in_seconds) ||
        !std::isfinite(params->source_out_seconds) ||
        params->source_out_seconds < params->source_in_seconds ||
        !std::isfinite(params->playback_rate) ||
        params->playback_rate <= 0.0f) {
        set_engine_api_error(error_sink, prefix + ": invalid media timing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->source_type > static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_VIDEO) ||
        params->timing_mode > static_cast<std::uint32_t>(ENGINE_MEDIA_TIMING_MODE_STRETCH_TO_LAYER_RANGE) ||
        params->alpha_mode > static_cast<std::uint32_t>(ENGINE_MEDIA_ALPHA_MODE_PREMULTIPLIED)) {
        set_engine_api_error(error_sink, prefix + ": unsupported media enum value");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->timing_mode ==
            static_cast<std::uint32_t>(ENGINE_MEDIA_TIMING_MODE_PRESERVE_SOURCE_TIMING) &&
        (params->source_fps_numerator == 0u || params->source_fps_denominator == 0u)) {
        set_engine_api_error(error_sink, prefix + ": preserve-source timing requires source fps");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->timing_mode ==
            static_cast<std::uint32_t>(ENGINE_MEDIA_TIMING_MODE_INTERPRET_AS_FPS) &&
        (params->interpret_fps_numerator == 0u ||
         params->interpret_fps_denominator == 0u)) {
        set_engine_api_error(error_sink, prefix + ": interpret-as-fps requires interpret fps");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_layer_effect_params(
    const EngineLayerEffectParams* params,
    const char* context,
    EngineApiErrorSink error_sink,
    bool require_effect_index)
{
    const std::string prefix =
        prefix_or_default(context, "engine_layer_effect");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineLayerEffectParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_LAYER_EFFECT_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (require_effect_index && params->effect_index == (std::numeric_limits<std::uint32_t>::max)()) {
        set_engine_api_error(error_sink, prefix + ": effect_index is invalid");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->effect_type > static_cast<std::uint32_t>(ENGINE_EFFECT_TYPE_FAST_BLUR)) {
        set_engine_api_error(error_sink, prefix + ": unsupported effect_type");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->enabled > 1u) {
        set_engine_api_error(error_sink, prefix + ": enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(params->param0) ||
        !std::isfinite(params->param1) ||
        !std::isfinite(params->param2) ||
        !std::isfinite(params->param3)) {
        set_engine_api_error(error_sink, prefix + ": effect params must be finite");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u || params->reserved1 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_paint_layer_exposure_options_params(
    const EnginePaintLayerExposureOptionsParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_set_paint_layer_exposure_options");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EnginePaintLayerExposureOptionsParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->creation_mode >
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported creation_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->fixed_exposure_length == 0u) {
        set_engine_api_error(error_sink, prefix + ": fixed_exposure_length must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->pre_behavior >
        static_cast<std::uint32_t>(ENGINE_PRE_POST_PING_PONG)) {
        set_engine_api_error(error_sink, prefix + ": unsupported pre_behavior");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->post_behavior >
        static_cast<std::uint32_t>(ENGINE_PRE_POST_PING_PONG)) {
        set_engine_api_error(error_sink, prefix + ": unsupported post_behavior");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved1 != 0u || params->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_layer_frame_range_params(
    const EngineLayerFrameRangeParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_set_layer_frame_range");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineLayerFrameRangeParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->start_frame < 0 ||
        params->end_frame_exclusive <= params->start_frame) {
        set_engine_api_error(error_sink, prefix + ": invalid frame range");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_exposure_frame_range_params(
    const EngineExposureFrameRangeParams* params,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_set_raster_exposure_frame_range");
    if (!params) {
        set_engine_api_error(error_sink, prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineExposureFrameRangeParams)) {
        set_engine_api_error(error_sink, prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->original_start_frame < 0 ||
        params->start_frame < 0 ||
        params->end_frame_exclusive <= params->start_frame) {
        set_engine_api_error(error_sink, prefix + ": invalid exposure frame range");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_viewport_camera_context(
    const EngineViewportCameraContext* context,
    const char* callsite,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(callsite, "engine_set_viewport_camera_context");
    if (!context) {
        set_engine_api_error(error_sink, prefix + ": null context");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (context->struct_size < sizeof(EngineViewportCameraContext)) {
        set_engine_api_error(error_sink, prefix + ": unsupported context struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (context->version != ENGINE_VIEWPORT_CAMERA_CONTEXT_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported context version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (context->viewport_width == 0u ||
        context->viewport_height == 0u ||
        context->composition_width == 0u ||
        context->composition_height == 0u) {
        set_engine_api_error(error_sink, prefix + ": dimensions must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(context->device_pixel_ratio) ||
        context->device_pixel_ratio <= 0.0f) {
        set_engine_api_error(error_sink, prefix + ": device_pixel_ratio must be finite and > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (context->reserved0 != 0u ||
        context->reserved1 != 0u ||
        context->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_transform_overlay_settings(
    const EngineTransformOverlaySettings* settings,
    const char* callsite,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(callsite, "engine_set_transform_overlay_settings");
    if (!settings) {
        set_engine_api_error(error_sink, prefix + ": null settings");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->struct_size < sizeof(EngineTransformOverlaySettings)) {
        set_engine_api_error(error_sink, prefix + ": unsupported settings struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->version != ENGINE_TRANSFORM_OVERLAY_SETTINGS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported settings version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (settings->enabled > 1u) {
        set_engine_api_error(error_sink, prefix + ": enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->mode > static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_SCALE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform overlay mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->target_kind >
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported target kind");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->space >
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_SPACE_WORLD)) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform space");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->pivot_compensation_enabled > 1u) {
        set_engine_api_error(
            error_sink,
            prefix + ": pivot_compensation_enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->snap_enabled > 1u) {
        set_engine_api_error(error_sink, prefix + ": snap_enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->maintain_aspect_ratio_enabled > 1u) {
        set_engine_api_error(
            error_sink,
            prefix + ": maintain_aspect_ratio_enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(settings->translate_snap) ||
        settings->translate_snap < 0.0f) {
        set_engine_api_error(
            error_sink,
            prefix + ": translate_snap must be finite and >= 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(settings->rotate_snap_degrees) ||
        settings->rotate_snap_degrees < 0.0f) {
        set_engine_api_error(
            error_sink,
            prefix + ": rotate_snap_degrees must be finite and >= 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(settings->scale_snap) ||
        settings->scale_snap < 0.0f) {
        set_engine_api_error(
            error_sink,
            prefix + ": scale_snap must be finite and >= 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (settings->active_composition_id == 0u && settings->active_layer_id != 0u) {
        set_engine_api_error(
            error_sink,
            prefix + ": active_layer_id requires active_composition_id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_transform_override(
    const EngineTransformOverride* transform,
    const char* callsite,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(callsite, "engine_set_transform_override");
    if (!transform) {
        set_engine_api_error(error_sink, prefix + ": null transform");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->struct_size < sizeof(EngineTransformOverride)) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->version != ENGINE_TRANSFORM_OVERRIDE_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (transform->composition_id == 0u || transform->layer_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition/layer ids must be set");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->target_kind >
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported target kind");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->target_kind ==
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE) &&
        transform->source_instance_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": source_instance_id must be set");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    for (int index = 0; index < 2; ++index) {
        if (!std::isfinite(transform->anchor[index]) ||
            !std::isfinite(transform->position[index]) ||
            !std::isfinite(transform->scale[index])) {
            set_engine_api_error(error_sink, prefix + ": transform components must be finite");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (!std::isfinite(transform->rotation_radians) ||
        transform->reserved0 != 0u ||
        transform->reserved1 != 0u) {
        set_engine_api_error(error_sink, prefix + ": invalid rotation or reserved fields");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_source_transform(
    const EngineSourceTransform* transform,
    const char* callsite,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(callsite, "engine_set_source_transform");
    if (!transform) {
        set_engine_api_error(error_sink, prefix + ": null transform");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->struct_size < sizeof(EngineSourceTransform)) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (transform->version != ENGINE_SOURCE_TRANSFORM_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported transform version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (transform->composition_id == 0u ||
        transform->layer_id == 0u ||
        transform->source_instance_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": ids must be set");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    for (int index = 0; index < 2; ++index) {
        if (!std::isfinite(transform->position[index]) ||
            !std::isfinite(transform->scale[index])) {
            set_engine_api_error(error_sink, prefix + ": transform components must be finite");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (!std::isfinite(transform->rotation_radians) ||
        transform->reserved0 != 0u ||
        transform->reserved1 != 0u ||
        transform->reserved2 != 0u ||
        transform->reserved3 != 0u) {
        set_engine_api_error(error_sink, prefix + ": invalid rotation or reserved fields");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_export_request(
    const EngineMediaExportRequest* request,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_start_media_export");
    if (!request) {
        set_engine_api_error(error_sink, prefix + ": null request");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->struct_size < sizeof(EngineMediaExportRequest)) {
        set_engine_api_error(error_sink, prefix + ": unsupported request struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->version != ENGINE_MEDIA_EXPORT_REQUEST_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported request version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (request->composition_id == 0u) {
        set_engine_api_error(error_sink, prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!is_valid_media_export_container(request->container)) {
        set_engine_api_error(error_sink, prefix + ": unsupported container");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!is_valid_media_export_codec(request->codec) ||
        !is_valid_media_export_pair(request->container, request->codec)) {
        set_engine_api_error(error_sink, prefix + ": unsupported container/codec pair");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->encoder_mode !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_AUTO) &&
        request->encoder_mode !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_HARDWARE) &&
        request->encoder_mode !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_ENCODER_MODE_SOFTWARE)) {
        set_engine_api_error(error_sink, prefix + ": unsupported encoder_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->rate_control !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CBR) &&
        request->rate_control !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_VBR) &&
        request->rate_control !=
            static_cast<std::uint32_t>(ENGINE_MEDIA_EXPORT_RATE_CONTROL_CQ)) {
        set_engine_api_error(error_sink, prefix + ": unsupported rate_control");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(request->bitrate_mbps) || request->bitrate_mbps <= 0.0f) {
        set_engine_api_error(error_sink, prefix + ": bitrate_mbps must be finite and > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!has_non_whitespace_text(request->output_path)) {
        set_engine_api_error(error_sink, prefix + ": output_path must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->reserved0 != 0u ||
        request->reserved1 != 0u ||
        request->reserved2 != 0u) {
        set_engine_api_error(error_sink, prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_export_capabilities_output(
    const EngineMediaExportCapabilities* out_capabilities,
    const EngineMediaExportCapability* out_entries,
    std::uint32_t entry_capacity,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_get_media_export_capabilities");
    if (!out_capabilities) {
        set_engine_api_error(error_sink, prefix + ": null output capabilities");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_capabilities->struct_size < sizeof(EngineMediaExportCapabilities)) {
        set_engine_api_error(error_sink, prefix + ": unsupported output struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_capabilities->version != ENGINE_MEDIA_EXPORT_CAPABILITIES_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported output version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_entries && entry_capacity != 0u) {
        set_engine_api_error(error_sink, prefix + ": capability buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus validate_media_export_progress_output(
    const EngineMediaExportProgress* out_progress,
    const char* context,
    EngineApiErrorSink error_sink)
{
    const std::string prefix =
        prefix_or_default(context, "engine_poll_media_export");
    if (!out_progress) {
        set_engine_api_error(error_sink, prefix + ": null output progress");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_progress->struct_size < sizeof(EngineMediaExportProgress)) {
        set_engine_api_error(error_sink, prefix + ": unsupported output struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_progress->version != ENGINE_MEDIA_EXPORT_PROGRESS_VERSION_1) {
        set_engine_api_error(error_sink, prefix + ": unsupported output version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    return ENGINE_STATUS_OK;
}

ExposureCreationMode to_exposure_creation_mode(std::uint32_t mode)
{
    switch (mode) {
        case ENGINE_EXPOSURE_CREATION_SINGLE_FRAME:
            return ExposureCreationMode::SingleFrame;
        case ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE:
            return ExposureCreationMode::FixedExposure;
        case ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE:
            return ExposureCreationMode::ShiftReplace;
        case ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT:
        default:
            return ExposureCreationMode::HoldUntilNext;
    }
}

PrePostBehavior to_pre_post_behavior(std::uint32_t mode)
{
    switch (mode) {
        case ENGINE_PRE_POST_HOLD:
            return PrePostBehavior::Hold;
        case ENGINE_PRE_POST_LOOP:
            return PrePostBehavior::Loop;
        case ENGINE_PRE_POST_PING_PONG:
            return PrePostBehavior::PingPong;
        case ENGINE_PRE_POST_NONE:
        default:
            return PrePostBehavior::None;
    }
}

LayerTransform layer_transform_from_engine_override(
    const EngineTransformOverride& transform)
{
    LayerTransform native_transform;
    native_transform.anchor = {transform.anchor[0], transform.anchor[1]};
    native_transform.position = {transform.position[0], transform.position[1]};
    native_transform.scale = {transform.scale[0], transform.scale[1]};
    native_transform.rotation_radians = transform.rotation_radians;
    return native_transform;
}

SourceTransform source_transform_from_engine_override(
    const EngineTransformOverride& transform)
{
    SourceTransform native_transform;
    native_transform.position = {transform.position[0], transform.position[1]};
    native_transform.scale = {transform.scale[0], transform.scale[1]};
    native_transform.rotation_radians = transform.rotation_radians;
    return native_transform;
}

SourceTransform source_transform_from_engine_source_transform(
    const EngineSourceTransform& transform)
{
    SourceTransform native_transform;
    native_transform.position = {transform.position[0], transform.position[1]};
    native_transform.scale = {transform.scale[0], transform.scale[1]};
    native_transform.rotation_radians = transform.rotation_radians;
    return native_transform;
}

void write_engine_transform_override(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t target_kind,
    std::uint64_t source_instance_id,
    const LayerTransform& native_transform,
    EngineTransformOverride* out_transform)
{
    if (!out_transform) {
        return;
    }
    *out_transform = engine_transform_override_defaults_v1();
    out_transform->composition_id = composition_id;
    out_transform->layer_id = layer_id;
    out_transform->target_kind = target_kind;
    out_transform->source_instance_id = source_instance_id;
    out_transform->anchor[0] = native_transform.anchor[0];
    out_transform->anchor[1] = native_transform.anchor[1];
    out_transform->position[0] = native_transform.position[0];
    out_transform->position[1] = native_transform.position[1];
    out_transform->scale[0] = native_transform.scale[0];
    out_transform->scale[1] = native_transform.scale[1];
    out_transform->rotation_radians = native_transform.rotation_radians;
}

void write_engine_source_transform_override(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t target_kind,
    std::uint64_t source_instance_id,
    const SourceTransform& native_transform,
    EngineTransformOverride* out_transform)
{
    if (!out_transform) {
        return;
    }
    *out_transform = engine_transform_override_defaults_v1();
    out_transform->composition_id = composition_id;
    out_transform->layer_id = layer_id;
    out_transform->target_kind = target_kind;
    out_transform->source_instance_id = source_instance_id;
    out_transform->anchor[0] = 0.0f;
    out_transform->anchor[1] = 0.0f;
    out_transform->position[0] = native_transform.position[0];
    out_transform->position[1] = native_transform.position[1];
    out_transform->scale[0] = native_transform.scale[0];
    out_transform->scale[1] = native_transform.scale[1];
    out_transform->rotation_radians = native_transform.rotation_radians;
}

void write_engine_source_transform(
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint64_t source_instance_id,
    const SourceTransform& native_transform,
    EngineSourceTransform* out_transform)
{
    if (!out_transform) {
        return;
    }
    *out_transform = engine_source_transform_defaults_v1();
    out_transform->composition_id = composition_id;
    out_transform->layer_id = layer_id;
    out_transform->source_instance_id = source_instance_id;
    out_transform->position[0] = native_transform.position[0];
    out_transform->position[1] = native_transform.position[1];
    out_transform->scale[0] = native_transform.scale[0];
    out_transform->scale[1] = native_transform.scale[1];
    out_transform->rotation_radians = native_transform.rotation_radians;
}

} // namespace AnimationAPP
