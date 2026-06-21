#include "engine/engine_command_handler.h"

#include "assets/asset_resolver.h"
#include "brush_engine/brush_preset_store.h"
#include "io/media/animated_brush_tip_loader.h"
#include "io/media/media_importer.h"
#include "engine/engine_instance.h"
#include "common/log.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <serializer.h>

namespace AnimationAPP {
namespace {

thread_local std::vector<std::uint8_t> g_command_response_scratch;
thread_local EngineApiErrorSink g_error_sink;
constexpr std::uint32_t kCommandPayloadVersion1 = 1u;
constexpr std::uint32_t kCommandPayloadVersion2 = 2u;
constexpr std::uint32_t kMaxRasterCelEditSpans = 64u;

void SetLastError(const std::string& message)
{
    ENGINE_LOG_ERROR("EngineCommandHandler::SetLastError - %s", message.c_str());
    set_engine_api_error(g_error_sink, message);
}

bool IsDocumentMutatingCommand(EngineCommandType type)
{
    switch (type) {
        case ENGINE_COMMAND_CREATE_BLANK_FRAME:
        case ENGINE_COMMAND_DUPLICATE_DRAWING:
        case ENGINE_COMMAND_CREATE_FRAME_REFERENCE:
        case ENGINE_COMMAND_INSERT_HOLD_FRAME:
        case ENGINE_COMMAND_CLEAR_EXPOSURE:
        case ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS:
        case ENGINE_COMMAND_SET_PAINT_LAYER_EXPOSURE_OPTIONS:
        case ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE:
        case ENGINE_COMMAND_RENAME_LAYER:
        case ENGINE_COMMAND_SET_LAYER_LABEL_SLOT:
        case ENGINE_COMMAND_SET_LAYER_VISIBLE:
        case ENGINE_COMMAND_SET_LAYER_AUDIO_ENABLED:
        case ENGINE_COMMAND_SET_LAYER_BLEND_MODE:
        case ENGINE_COMMAND_SET_LAYER_SOLID_COLOR:
        case ENGINE_COMMAND_SET_LAYER_FRAME_RANGE:
        case ENGINE_COMMAND_DELETE_LAYER:
        case ENGINE_COMMAND_MOVE_LAYER:
        case ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES:
        case ENGINE_COMMAND_SET_LAYER_PROPERTIES:
        case ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES:
        case ENGINE_COMMAND_DELETE_UNUSED_RASTER_PAYLOADS:
        case ENGINE_COMMAND_DELETE_LAYER_FOR_UNDO:
        case ENGINE_COMMAND_DELETE_COMPOSITION_FOR_UNDO:
        case ENGINE_COMMAND_RESTORE_UNDO_SNAPSHOT:
        case ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO:
        case ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO:
        case ENGINE_COMMAND_UNDO_FRAME_CREATION:
        case ENGINE_COMMAND_REDO_FRAME_CREATION:
        case ENGINE_COMMAND_UNDO_BRUSH_STROKE:
        case ENGINE_COMMAND_REDO_BRUSH_STROKE:
        case ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO:
        case ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO:
        case ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE_FOR_UNDO:
        case ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES_FOR_UNDO:
        case ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION:
        case ENGINE_COMMAND_SET_PROPERTY_KEYFRAME:
        case ENGINE_COMMAND_DELETE_PROPERTY_KEYFRAMES:
        case ENGINE_COMMAND_MOVE_PROPERTY_KEYFRAMES:
        case ENGINE_COMMAND_SET_KEYFRAME_INTERPOLATION:
        case ENGINE_COMMAND_SET_KEYFRAME_TANGENTS:
            return true;
        case ENGINE_COMMAND_BRUSH_SETTINGS_GET:
        case ENGINE_COMMAND_BRUSH_SETTINGS_SET:
        case ENGINE_COMMAND_BRUSH_PRESET_LIST:
        case ENGINE_COMMAND_BRUSH_PRESET_LOAD:
        case ENGINE_COMMAND_DEFAULTS_GET:
        case ENGINE_COMMAND_GET_RASTER_PAYLOAD_LIBRARY:
        case ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO:
        case ENGINE_COMMAND_RELEASE_BRUSH_STROKE_UNDO:
        case ENGINE_COMMAND_BRUSH_PRESET_SAVE:
        case ENGINE_COMMAND_BRUSH_PRESET_RENAME:
        case ENGINE_COMMAND_BRUSH_PRESET_DELETE:
        case ENGINE_COMMAND_BRUSH_ASSET_PREVIEW:
        case ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN:
        case ENGINE_COMMAND_RELOAD_SHADERS:
            return false;
        default:
            return true;
    }
}

struct EngineDefaultsCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = AnimationAPP::EngineDefaults::kContractVersion;
    AnimationAPP::EngineDefaults::CompositionDefaults new_project_composition;
    std::array<float, 4> new_composition_background_rgba;
    AnimationAPP::EngineDefaults::OnionSkinDefaults onion_skin;
    AnimationAPP::EngineDefaults::ExposureDefaults exposure;
    AnimationAPP::BrushSettings smudge_tool;
    AnimationAPP::BrushSettings blur_tool;
    AnimationAPP::BrushSettings liquify_tool;
    AnimationAPP::BrushSettings fill_tool;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.new_project_composition,
                self.new_composition_background_rgba,
                self.onion_skin,
                self.exposure,
                self.smudge_tool,
                self.blur_tool,
                self.liquify_tool,
                self.fill_tool);
    }
};

struct BrushPresetSaveCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::string preset_name;
    AnimationAPP::BrushSettings settings;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.preset_name, self.settings);
    }
};

struct BrushPresetRenameCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::string old_name;
    std::string new_name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.old_name, self.new_name);
    }
};

struct BrushPresetNameCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::string preset_name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.preset_name);
    }
};

struct BrushAssetPreviewRequestPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t asset_kind = 0u;
    std::uint32_t output_size = 64u;
    std::uint32_t max_preview_frames = 24u;
    std::string uri;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.asset_kind,
            self.output_size,
            self.max_preview_frames,
            self.uri);
    }
};

struct BrushAssetPreviewFramePayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::vector<std::uint8_t> rgba8;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.width, self.height, self.rgba8);
    }
};

struct BrushAssetPreviewResponsePayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::string uri;
    std::string name;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t layer_count = 0u;
    std::uint32_t preview_frame_count = 0u;
    std::uint32_t selection_mode = 0u;
    std::vector<BrushAssetPreviewFramePayloadV1> frames;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.uri,
            self.name,
            self.width,
            self.height,
            self.layer_count,
            self.preview_frame_count,
            self.selection_mode,
            self.frames);
    }
};

enum class BrushAssetKind : std::uint32_t {
    Tip = 0u,
    Mask = 1u,
};

struct FrameCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t frame_index = 0;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.frame_index);
    }
};

struct LayerIdCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id);
    }
};

struct CompositionIdCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id);
    }
};

struct LayerNameCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::string name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id, self.name);
    }
};

struct LayerLabelSlotCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t label_slot = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.label_slot);
    }
};

struct LayerVisibleCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t visible = 1u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id, self.visible);
    }
};

struct LayerAudioEnabledCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t audio_enabled = 1u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.audio_enabled);
    }
};

struct LayerFrameRangeCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t start_frame = 0;
    std::int64_t end_frame_exclusive = 1;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.start_frame,
                self.end_frame_exclusive);
    }
};

struct LayerPropertiesCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    float position_x = 0.0f;
    float position_y = 0.0f;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    float rotation_degrees = 0.0f;
    float anchor_x = 0.0f;
    float anchor_y = 0.0f;
    float opacity = 1.0f;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.position_x,
            self.position_y,
            self.scale_x,
            self.scale_y,
            self.rotation_degrees,
            self.anchor_x,
            self.anchor_y,
            self.opacity);
    }
};

struct LayerBlendModeCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t blend_mode = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.blend_mode);
    }
};

struct LayerSolidColorCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::array<float, 4> solid_rgba{{0.0f, 0.0f, 0.0f, 0.0f}};

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.solid_rgba);
    }
};

struct PropertyAnimationAddressCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id);
    }
};

struct SetPropertyKeyframeCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;
    std::int64_t time_units = 0;
    float value = 0.0f;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id,
            self.time_units,
            self.value);
    }
};

struct PropertyKeyframeFramesCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;
    std::vector<std::int64_t> key_times;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id,
            self.key_times);
    }
};

struct MovePropertyKeyframesCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;
    std::vector<std::int64_t> key_times;
    std::int64_t time_delta_units = 0;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id,
            self.key_times,
            self.time_delta_units);
    }
};

struct SetKeyframeInterpolationCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;
    std::vector<std::int64_t> key_times;
    std::uint32_t interpolation = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id,
            self.key_times,
            self.interpolation);
    }
};

struct SetKeyframeTangentsCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion2;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::uint64_t effect_instance_id = 0u;
    std::string effect_parameter_id;
    std::vector<std::int64_t> key_times;
    std::uint32_t in_tangent_mode = 0u;
    std::uint32_t out_tangent_mode = 0u;
    float in_tangent_slope = 0.0f;
    float out_tangent_slope = 0.0f;
    float in_tangent_frame_delta = 0.0f;
    float out_tangent_frame_delta = 0.0f;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(
            self.version,
            self.composition_id,
            self.layer_id,
            self.domain,
            self.slot_index,
            self.component_index,
            self.effect_instance_id,
            self.effect_parameter_id,
            self.key_times,
            self.in_tangent_mode,
            self.out_tangent_mode,
            self.in_tangent_slope,
            self.out_tangent_slope,
            self.in_tangent_frame_delta,
            self.out_tangent_frame_delta);
    }
};

struct LayerMoveCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t before_layer_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.before_layer_id);
    }
};

struct OnionSkinSettingsCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t enabled = 0u;
    std::uint32_t previous_count = 0u;
    std::uint32_t next_count = 0u;
    std::uint32_t color_mode = 0u;
    std::uint32_t opacity_levels_enabled = 0u;
    float opacity_start = 0.0f;
    float opacity_step = 0.0f;
    std::array<float, 4> previous_tint_rgba{};
    std::array<float, 4> next_tint_rgba{};
    std::uint32_t sampling = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.enabled,
                self.previous_count,
                self.next_count,
                self.color_mode,
                self.opacity_levels_enabled,
                self.opacity_start,
                self.opacity_step,
                self.previous_tint_rgba,
                self.next_tint_rgba,
                self.sampling);
    }
};

struct PaintLayerExposureOptionsCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t creation_mode = 0u;
    std::uint32_t fixed_exposure_length = 1u;
    std::uint32_t pre_behavior = 0u;
    std::uint32_t post_behavior = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.creation_mode,
                self.fixed_exposure_length,
                self.pre_behavior,
                self.post_behavior);
    }
};

struct ExposureFrameRangeCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t original_start_frame = 0;
    std::int64_t start_frame = 0;
    std::int64_t end_frame_exclusive = 1;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.original_start_frame,
                self.start_frame,
                self.end_frame_exclusive);
    }
};

struct FrameReferenceCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t frame_index = 0;
    std::uint64_t drawing_id = AnimationAPP::kInvalidDrawingId;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.frame_index,
                self.drawing_id);
    }
};

struct RasterPayloadCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint64_t drawing_id = AnimationAPP::kInvalidDrawingId;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.drawing_id);
    }
};

struct RasterCelEditSpanPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t source_layer_id = 0u;
    std::int64_t source_start_frame = 0;
    std::int64_t source_length = 1;
    std::uint64_t drawing_id = AnimationAPP::kInvalidDrawingId;
    std::uint32_t target_layer_id = 0u;
    std::int64_t target_start_frame = 0;
    std::int64_t target_length = 1;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.source_layer_id,
                self.source_start_frame,
                self.source_length,
                self.drawing_id,
                self.target_layer_id,
                self.target_start_frame,
                self.target_length);
    }
};

struct RasterCelBatchEditCommandPayloadV1 {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1;
    std::uint32_t operation = 0u;
    std::uint32_t composition_id = 0u;
    std::uint32_t span_count = 0u;
    std::array<RasterCelEditSpanPayloadV1, kMaxRasterCelEditSpans> spans{};

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.operation,
                self.composition_id,
                self.span_count,
                self.spans);
    }
};

EngineDefaultsCommandPayloadV1 MakeEngineDefaultsCommandPayloadV1() {
    EngineDefaultsCommandPayloadV1 payload;
    const auto& defaults = AnimationAPP::EngineDefaults::kDefaultsV2;
    payload.version = defaults.version;
    payload.new_project_composition = defaults.new_project_composition;
    payload.new_composition_background_rgba =
        defaults.new_composition_background_rgba;
    payload.onion_skin = defaults.onion_skin;
    payload.exposure = defaults.exposure;
    payload.smudge_tool = AnimationAPP::make_smudge_tool_brush_settings();
    payload.blur_tool = AnimationAPP::make_blur_tool_brush_settings();
    payload.liquify_tool = AnimationAPP::make_liquify_tool_brush_settings();
    payload.fill_tool = AnimationAPP::make_fill_tool_brush_settings();
    return payload;
}

template <typename TValue>
bool EncodePayload(const TValue& value,
                   std::vector<std::uint8_t>& out_payload,
                   std::string* error) {
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_payload.assign(buffer.begin(), buffer.end());
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    } catch (...) {
        if (error) {
            *error = "unknown encode failure";
        }
        return false;
    }
}

void AppendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&value);
    bytes.insert(bytes.end(), raw, raw + sizeof(value));
}

void AppendU64(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    const auto* raw = reinterpret_cast<const std::uint8_t*>(&value);
    bytes.insert(bytes.end(), raw, raw + sizeof(value));
}

template <typename TValue>
bool DecodePayload(const std::uint8_t* payload,
                   std::size_t payload_size,
                   TValue& out_value,
                   std::string* error) {
    if (payload_size > 0 && payload == nullptr) {
        if (error) {
            *error = "non-empty payload has null pointer";
        }
        return false;
    }

    try {
        const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
        zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
        archive(out_value);
        if (archive.offset() != payload_size) {
            if (error) {
                *error = "payload has trailing bytes";
            }
            return false;
        }
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    } catch (...) {
        if (error) {
            *error = "unknown decode failure";
        }
        return false;
    }
}

template <typename TPayload>
EngineStatus DecodeCommandPayload(
    const std::uint8_t* payload,
    std::size_t payload_size,
    TPayload& out_value,
    const char* context) {
    const std::string prefix = context ? std::string(context) : "engine_post_command";
    if (!payload || payload_size == 0) {
        SetLastError(prefix + ": payload is empty");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    std::string error;
    if (!DecodePayload(payload, payload_size, out_value, &error)) {
        SetLastError(
            prefix +
            (error.empty() ? ": failed to decode payload"
                           : std::string(": failed to decode payload: ") + error));
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_value.version != kCommandPayloadVersion1 &&
        out_value.version != kCommandPayloadVersion2) {
        SetLastError(prefix + ": unsupported payload version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ValidateFrameCommandPayload(
    const FrameCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u ||
        payload.layer_id == 0u ||
        payload.frame_index < 0) {
        SetLastError(std::string(context) + ": invalid composition id, layer id, or frame index");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyFrameCommand(
    AnimationAPP::EngineInstance* engine,
    const FrameCommandPayloadV1& payload,
    const EngineCommandType type,
    const char* context) {
    const EngineStatus validation = ValidateFrameCommandPayload(payload, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }

    const AnimationAPP::FrameTime frame{payload.frame_index};
    bool ok = false;
    ENGINE_LOG(
        "EngineCommandHandler::ApplyFrameCommand - begin type=%d composition=%u layer=%u frame=%lld",
        static_cast<int>(type),
        payload.composition_id,
        payload.layer_id,
        static_cast<long long>(payload.frame_index));
    switch (type) {
        case ENGINE_COMMAND_CREATE_BLANK_FRAME:
            ok = engine->createBlankFrame(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_DUPLICATE_DRAWING:
            ok = engine->duplicateDrawing(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_INSERT_HOLD_FRAME:
            ok = engine->insertHoldFrame(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_CLEAR_EXPOSURE:
            ok = engine->clearExposure(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        default:
            SetLastError(std::string(context) + ": unsupported frame command");
            return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!ok) {
        SetLastError(std::string(context) + ": renderer failed to apply frame command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    ENGINE_LOG(
        "EngineCommandHandler::ApplyFrameCommand - success type=%d composition=%u layer=%u frame=%lld",
        static_cast<int>(type),
        payload.composition_id,
        payload.layer_id,
        static_cast<long long>(payload.frame_index));
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyFrameReferenceCommand(
    AnimationAPP::EngineInstance* engine,
    const FrameReferenceCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u ||
        payload.layer_id == 0u ||
        payload.frame_index < 0 ||
        payload.drawing_id == AnimationAPP::kInvalidDrawingId) {
        SetLastError(std::string(context) + ": invalid composition id, layer id, frame index, or payload id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->createFrameReference(
            payload.composition_id,
            payload.layer_id,
            AnimationAPP::FrameTime{payload.frame_index},
            payload.drawing_id)) {
        SetLastError(std::string(context) + ": renderer failed to create frame reference");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyOnionSkinSettingsCommand(
    AnimationAPP::EngineInstance* engine,
    const OnionSkinSettingsCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u ||
        payload.enabled > 1u ||
        payload.sampling > static_cast<std::uint32_t>(ENGINE_ONION_SKIN_BY_DISTINCT_DRAWING) ||
        payload.color_mode > static_cast<std::uint32_t>(ENGINE_ONION_SKIN_MONOCHROME) ||
        payload.opacity_levels_enabled > 1u) {
        SetLastError(std::string(context) + ": invalid composition id, enabled, sampling, color mode, or opacity flag");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    AnimationAPP::OnionSkinSettings settings;
    settings.enabled = payload.enabled != 0u;
    settings.previous_count = payload.previous_count;
    settings.next_count = payload.next_count;
    settings.opacity_levels_enabled = payload.opacity_levels_enabled != 0u;
    settings.opacity_start = payload.opacity_start;
    settings.opacity_step = payload.opacity_step;
    settings.previous_tint_rgba = payload.previous_tint_rgba;
    settings.next_tint_rgba = payload.next_tint_rgba;
    settings.sampling =
        payload.sampling == static_cast<std::uint32_t>(ENGINE_ONION_SKIN_BY_TIMELINE_FRAME)
            ? AnimationAPP::OnionSkinSampling::ByTimelineFrame
            : AnimationAPP::OnionSkinSampling::ByDistinctDrawing;
    settings.color_mode =
        payload.color_mode == static_cast<std::uint32_t>(ENGINE_ONION_SKIN_COLOR)
            ? AnimationAPP::OnionSkinColorMode::Color
            : payload.color_mode == static_cast<std::uint32_t>(ENGINE_ONION_SKIN_HALF_COLOR)
                ? AnimationAPP::OnionSkinColorMode::HalfColor
                : AnimationAPP::OnionSkinColorMode::Monochrome;

    if (!engine->setOnionSkinSettings(payload.composition_id, settings)) {
        SetLastError(std::string(context) + ": renderer failed to set onion skin settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyPaintLayerExposureOptionsCommand(
    AnimationAPP::EngineInstance* engine,
    const PaintLayerExposureOptionsCommandPayloadV1& payload,
    const char* context) {
    EnginePaintLayerExposureOptionsParams params =
        engine_paint_layer_exposure_options_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.creation_mode = payload.creation_mode;
    params.fixed_exposure_length = payload.fixed_exposure_length;
    params.pre_behavior = payload.pre_behavior;
    params.post_behavior = payload.post_behavior;
    const EngineStatus validation =
        validate_paint_layer_exposure_options_params(&params, context, g_error_sink);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->setPaintLayerExposureOptions(
            params.composition_id,
            params.layer_id,
            to_exposure_creation_mode(params.creation_mode),
            params.fixed_exposure_length,
            to_pre_post_behavior(params.pre_behavior),
            to_pre_post_behavior(params.post_behavior))) {
        SetLastError(std::string(context) + ": renderer failed to set exposure options");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterExposureFrameRangeCommand(
    AnimationAPP::EngineInstance* engine,
    const ExposureFrameRangeCommandPayloadV1& payload,
    const char* context) {
    EngineExposureFrameRangeParams params =
        engine_exposure_frame_range_params_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.original_start_frame = payload.original_start_frame;
    params.start_frame = payload.start_frame;
    params.end_frame_exclusive = payload.end_frame_exclusive;
    const EngineStatus validation =
        validate_exposure_frame_range_params(&params, context, g_error_sink);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!engine->setRasterExposureFrameRange(
            params.composition_id,
            params.layer_id,
            params.original_start_frame,
            frame_range)) {
        SetLastError(std::string(context) + ": renderer rejected exposure frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

bool DecodePropertyDomain(
    std::uint32_t value,
    AnimationAPP::PropertyDomain* out_domain)
{
    if (!out_domain) {
        return false;
    }
    switch (value) {
        case static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerTransform):
            *out_domain = AnimationAPP::PropertyDomain::LayerTransform;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerOpacity):
            *out_domain = AnimationAPP::PropertyDomain::LayerOpacity;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerAudio):
            *out_domain = AnimationAPP::PropertyDomain::LayerAudio;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerMask):
            *out_domain = AnimationAPP::PropertyDomain::LayerMask;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerEffect):
            *out_domain = AnimationAPP::PropertyDomain::LayerEffect;
            return true;
        default:
            return false;
    }
}

bool DecodeInterpolationMode(
    std::uint32_t value,
    AnimationAPP::AnimationInterpolationMode* out_interpolation)
{
    if (!out_interpolation) {
        return false;
    }
    switch (value) {
        case static_cast<std::uint32_t>(AnimationAPP::AnimationInterpolationMode::Hold):
            *out_interpolation = AnimationAPP::AnimationInterpolationMode::Hold;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationInterpolationMode::Linear):
            *out_interpolation = AnimationAPP::AnimationInterpolationMode::Linear;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationInterpolationMode::AutoBezier):
            *out_interpolation = AnimationAPP::AnimationInterpolationMode::AutoBezier;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationInterpolationMode::ContinuousBezier):
            *out_interpolation = AnimationAPP::AnimationInterpolationMode::ContinuousBezier;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationInterpolationMode::ManualBezier):
            *out_interpolation = AnimationAPP::AnimationInterpolationMode::ManualBezier;
            return true;
        default:
            return false;
    }
}

bool DecodeTangentMode(
    std::uint32_t value,
    AnimationAPP::AnimationTangentMode* out_tangent_mode)
{
    if (!out_tangent_mode) {
        return false;
    }
    switch (value) {
        case static_cast<std::uint32_t>(AnimationAPP::AnimationTangentMode::Auto):
            *out_tangent_mode = AnimationAPP::AnimationTangentMode::Auto;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationTangentMode::Continuous):
            *out_tangent_mode = AnimationAPP::AnimationTangentMode::Continuous;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationTangentMode::Manual):
            *out_tangent_mode = AnimationAPP::AnimationTangentMode::Manual;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationTangentMode::Vector):
            *out_tangent_mode = AnimationAPP::AnimationTangentMode::Vector;
            return true;
        case static_cast<std::uint32_t>(AnimationAPP::AnimationTangentMode::AutoClamped):
            *out_tangent_mode = AnimationAPP::AnimationTangentMode::AutoClamped;
            return true;
        default:
            return false;
    }
}

template <typename TPayload>
EngineStatus ValidatePropertyAddressPayload(
    const TPayload& payload,
    const char* context,
    AnimationAPP::PropertyDomain* out_domain)
{
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    AnimationAPP::PropertyDomain domain;
    if (!DecodePropertyDomain(payload.domain, &domain)) {
        SetLastError(std::string(context) + ": unsupported property domain");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (domain == AnimationAPP::PropertyDomain::LayerEffect) {
        if (payload.effect_instance_id == 0u ||
            payload.effect_parameter_id.empty()) {
            SetLastError(std::string(context) + ": effect property address missing owner");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if (out_domain) {
            *out_domain = domain;
        }
        return ENGINE_STATUS_OK;
    }
    if (!AnimationAPP::is_supported_layer_animation_property_address(
            domain,
            payload.slot_index,
            payload.component_index)) {
        SetLastError(std::string(context) + ": unsupported property address");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_domain) {
        *out_domain = domain;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus DecodeFrameVector(
    const std::vector<std::int64_t>& encoded_frames,
    const char* context,
    std::vector<AnimationAPP::FrameTime>* out_frames)
{
    if (!out_frames || encoded_frames.empty()) {
        SetLastError(std::string(context) + ": keyframe selection is empty");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    out_frames->clear();
    out_frames->reserve(encoded_frames.size());
    for (std::int64_t frame : encoded_frames) {
        if (frame < 0) {
            SetLastError(std::string(context) + ": keyframe time must be >= 0");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        out_frames->push_back(AnimationAPP::FrameTime::from_frame_units(frame));
    }
    return ENGINE_STATUS_OK;
}

struct RasterCelBatchEditResolvedPayload {
    RasterCelEditOperation operation = RasterCelEditOperation::Move;
    std::array<RasterCelEditSpan, kMaxRasterCelEditSpans> spans{};
};

EngineStatus ResolveRasterCelBatchEditPayload(
    const RasterCelBatchEditCommandPayloadV1& payload,
    const char* context,
    RasterCelBatchEditResolvedPayload* out_resolved) {
    if (!out_resolved) {
        SetLastError(std::string(context) + ": null resolved payload");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (payload.composition_id == 0u ||
        payload.span_count == 0u ||
        payload.span_count > kMaxRasterCelEditSpans) {
        SetLastError(std::string(context) + ": invalid composition id or span count");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    switch (payload.operation) {
        case 0u:
            out_resolved->operation = RasterCelEditOperation::Move;
            break;
        case 1u:
            out_resolved->operation = RasterCelEditOperation::PasteReference;
            break;
        case 2u:
            out_resolved->operation = RasterCelEditOperation::Delete;
            break;
        default:
            SetLastError(std::string(context) + ": unsupported cel edit operation");
            return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    for (std::uint32_t index = 0u; index < payload.span_count; ++index) {
        const RasterCelEditSpanPayloadV1& input = payload.spans[index];
        if (input.source_layer_id == 0u ||
            input.source_start_frame < 0 ||
            input.source_length <= 0 ||
            input.target_start_frame < 0 ||
            input.target_length <= 0) {
            SetLastError(std::string(context) + ": invalid cel edit span");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        if ((out_resolved->operation == RasterCelEditOperation::Move ||
             out_resolved->operation == RasterCelEditOperation::PasteReference) &&
            input.target_layer_id == 0u) {
            SetLastError(std::string(context) + ": target layer id is required");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        out_resolved->spans[index] = RasterCelEditSpan{
            input.source_layer_id,
            input.source_start_frame,
            input.source_length,
            input.drawing_id,
            input.target_layer_id,
            input.target_start_frame,
            input.target_length,
        };
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterCelBatchEditCommand(
    AnimationAPP::EngineInstance* engine,
    const RasterCelBatchEditCommandPayloadV1& payload,
    const char* context) {
    RasterCelBatchEditResolvedPayload resolved;
    const EngineStatus resolve_status =
        ResolveRasterCelBatchEditPayload(payload, context, &resolved);
    if (resolve_status != ENGINE_STATUS_OK) {
        return resolve_status;
    }

    if (!engine->batchEditRasterExposures(
            payload.composition_id,
            resolved.operation,
            resolved.spans.data(),
            payload.span_count)) {
        SetLastError(std::string(context) + ": renderer rejected cel edit");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRenameLayerCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerNameCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!has_non_whitespace_text(payload.name.c_str())) {
        SetLastError(std::string(context) + ": name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->renameLayer(
            payload.composition_id,
            payload.layer_id,
            payload.name.c_str())) {
        SetLastError(std::string(context) + ": renderer failed to rename layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerLabelSlotCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerLabelSlotCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (payload.label_slot > 16u) {
        SetLastError(std::string(context) + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->setLayerLabelSlot(
            payload.composition_id,
            payload.layer_id,
            payload.label_slot)) {
        SetLastError(std::string(context) + ": renderer failed to set label slot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerVisibleCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerVisibleCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (payload.visible > 1u) {
        SetLastError(std::string(context) + ": visible must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->setLayerVisible(
            payload.composition_id,
            payload.layer_id,
            payload.visible != 0u)) {
        SetLastError(std::string(context) + ": renderer failed to set visibility");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerAudioEnabledCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerAudioEnabledCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (payload.audio_enabled > 1u) {
        SetLastError(std::string(context) + ": audio_enabled must be 0 or 1");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->setLayerAudioEnabled(
            payload.composition_id,
            payload.layer_id,
            payload.audio_enabled != 0u)) {
        SetLastError(std::string(context) + ": renderer failed to set audio enabled");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerFrameRangeCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerFrameRangeCommandPayloadV1& payload,
    const char* context) {
    EngineLayerFrameRangeParams params = engine_layer_frame_range_params_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.start_frame = payload.start_frame;
    params.end_frame_exclusive = payload.end_frame_exclusive;
    const EngineStatus validation =
        validate_layer_frame_range_params(&params, context, g_error_sink);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!engine->setLayerFrameRange(
            params.composition_id,
            params.layer_id,
            frame_range)) {
        SetLastError(std::string(context) + ": renderer rejected layer frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerPropertiesCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerPropertiesCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(payload.position_x) ||
        !std::isfinite(payload.position_y) ||
        !std::isfinite(payload.scale_x) ||
        !std::isfinite(payload.scale_y) ||
        !std::isfinite(payload.rotation_degrees) ||
        !std::isfinite(payload.anchor_x) ||
        !std::isfinite(payload.anchor_y) ||
        !std::isfinite(payload.opacity)) {
        SetLastError(std::string(context) + ": properties must be finite values");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    constexpr float kDegreesToRadians = 0.017453292519943295f;
    AnimationAPP::LayerTransform transform;
    transform.position = {payload.position_x, payload.position_y};
    transform.scale = {payload.scale_x, payload.scale_y};
    transform.rotation_radians = payload.rotation_degrees * kDegreesToRadians;
    transform.anchor = {payload.anchor_x, payload.anchor_y};
    const float clamped_opacity = std::clamp(payload.opacity, 0.0f, 1.0f);
    if (!engine->setLayerProperties(
            payload.composition_id,
            payload.layer_id,
            transform,
            clamped_opacity)) {
        SetLastError(std::string(context) + ": renderer rejected layer properties");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerBlendModeCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerBlendModeCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const AnimationAPP::BlendMode blend_mode =
        static_cast<AnimationAPP::BlendMode>(payload.blend_mode);
    if (!AnimationAPP::is_supported_blend_mode(blend_mode)) {
        SetLastError(std::string(context) + ": invalid blend mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(
            engine->projectSession().document(),
            payload.composition_id);
    if (composition) {
        const AnimationAPP::Layer* layer =
            AnimationAPP::find_layer_by_id(*composition, payload.layer_id);
        if (layer && !AnimationAPP::layer_kind_supports_blend_mode(layer->kind)) {
            SetLastError(std::string(context) +
                         ": layer kind does not support blend mode");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (!engine->setLayerBlendMode(
            payload.composition_id,
            payload.layer_id,
            blend_mode)) {
        SetLastError(std::string(context) + ": renderer rejected layer blend mode");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerSolidColorCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerSolidColorCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    for (float c : payload.solid_rgba) {
        if (!std::isfinite(c) || c < 0.0f || c > 1.0f) {
            SetLastError(std::string(context) +
                         ": solid_rgba components must be finite and in [0, 1]");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (!engine->setLayerSolidColor(
            payload.composition_id,
            payload.layer_id,
            payload.solid_rgba)) {
        SetLastError(std::string(context) +
                     ": renderer rejected layer solid color");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyTogglePropertyAnimationCommand(
    AnimationAPP::EngineInstance* engine,
    const PropertyAnimationAddressCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->togglePropertyAnimation(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected property animation toggle");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplySetPropertyKeyframeCommand(
    AnimationAPP::EngineInstance* engine,
    const SetPropertyKeyframeCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (payload.time_units < 0 || !std::isfinite(payload.value)) {
        SetLastError(std::string(context) + ": keyframe time/value invalid");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->setPropertyKeyframe(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            AnimationAPP::FrameTime::from_frame_units(payload.time_units),
            payload.value,
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected property keyframe");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeletePropertyKeyframesCommand(
    AnimationAPP::EngineInstance* engine,
    const PropertyKeyframeFramesCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    std::vector<AnimationAPP::FrameTime> frames;
    validation = DecodeFrameVector(payload.key_times, context, &frames);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->deletePropertyKeyframes(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            frames.data(),
            frames.size(),
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected keyframe delete");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyMovePropertyKeyframesCommand(
    AnimationAPP::EngineInstance* engine,
    const MovePropertyKeyframesCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (payload.time_delta_units == 0) {
        SetLastError(std::string(context) + ": time delta must be non-zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    std::vector<AnimationAPP::FrameTime> frames;
    validation = DecodeFrameVector(payload.key_times, context, &frames);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->movePropertyKeyframes(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            frames.data(),
            frames.size(),
            AnimationAPP::FrameTime::from_frame_units(payload.time_delta_units),
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected keyframe move");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplySetKeyframeInterpolationCommand(
    AnimationAPP::EngineInstance* engine,
    const SetKeyframeInterpolationCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::AnimationInterpolationMode interpolation;
    if (!DecodeInterpolationMode(payload.interpolation, &interpolation)) {
        SetLastError(std::string(context) + ": unsupported keyframe interpolation");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    std::vector<AnimationAPP::FrameTime> frames;
    validation = DecodeFrameVector(payload.key_times, context, &frames);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->setPropertyKeyframeInterpolation(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            frames.data(),
            frames.size(),
            interpolation,
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected keyframe interpolation");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplySetKeyframeTangentsCommand(
    AnimationAPP::EngineInstance* engine,
    const SetKeyframeTangentsCommandPayloadV1& payload,
    const char* context) {
    AnimationAPP::PropertyDomain domain;
    EngineStatus validation =
        ValidatePropertyAddressPayload(payload, context, &domain);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::AnimationTangentMode in_tangent_mode;
    AnimationAPP::AnimationTangentMode out_tangent_mode;
    if (!DecodeTangentMode(payload.in_tangent_mode, &in_tangent_mode) ||
        !DecodeTangentMode(payload.out_tangent_mode, &out_tangent_mode) ||
        !std::isfinite(payload.in_tangent_slope) ||
        !std::isfinite(payload.out_tangent_slope) ||
        !std::isfinite(payload.in_tangent_frame_delta) ||
        !std::isfinite(payload.out_tangent_frame_delta)) {
        SetLastError(std::string(context) + ": invalid keyframe tangents");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    std::vector<AnimationAPP::FrameTime> frames;
    validation = DecodeFrameVector(payload.key_times, context, &frames);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!engine->setPropertyKeyframeTangents(
            payload.composition_id,
            payload.layer_id,
            domain,
            payload.slot_index,
            payload.component_index,
            frames.data(),
            frames.size(),
            in_tangent_mode,
            out_tangent_mode,
            payload.in_tangent_slope,
            payload.out_tangent_slope,
            payload.in_tangent_frame_delta,
            payload.out_tangent_frame_delta,
            payload.effect_instance_id,
            payload.effect_parameter_id)) {
        SetLastError(std::string(context) + ": renderer rejected keyframe tangents");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteLayerCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerIdCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->deleteLayer(payload.composition_id, payload.layer_id)) {
        SetLastError(std::string(context) + ": renderer failed to delete layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteLayerForUndoCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerIdCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_snapshot) {
    if (payload.composition_id == 0u || payload.layer_id == 0u || !out_snapshot) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->deleteLayerForUndo(
            payload.composition_id,
            payload.layer_id,
            out_snapshot)) {
        SetLastError(std::string(context) + ": renderer failed to delete layer for undo");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteCompositionForUndoCommand(
    AnimationAPP::EngineInstance* engine,
    const CompositionIdCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_snapshot) {
    if (payload.composition_id == 0u || !out_snapshot) {
        SetLastError(std::string(context) + ": invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->deleteCompositionForUndo(payload.composition_id, out_snapshot)) {
        SetLastError(std::string(context) + ": renderer failed to delete composition for undo");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyFrameCommandForUndo(
    AnimationAPP::EngineInstance* engine,
    const FrameCommandPayloadV1& payload,
    const EngineCommandType type,
    const char* context,
    std::vector<std::uint8_t>* out_snapshot_pair) {
    const EngineStatus validation = ValidateFrameCommandPayload(payload, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!out_snapshot_pair) {
        SetLastError(std::string(context) + ": null snapshot output");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const AnimationAPP::FrameTime frame{payload.frame_index};
    bool ok = false;
    ENGINE_LOG(
        "EngineCommandHandler::ApplyFrameCommandForUndo - begin type=%d composition=%u layer=%u frame=%lld",
        static_cast<int>(type),
        payload.composition_id,
        payload.layer_id,
        static_cast<long long>(payload.frame_index));
    switch (type) {
        case ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO:
            ok = engine->createBlankFrameForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO:
            ok = engine->insertHoldFrameForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO:
            ok = engine->clearExposureForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO:
            ok = engine->duplicateDrawingForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        default:
            SetLastError(std::string(context) + ": unsupported undo frame command");
            return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!ok) {
        SetLastError(std::string(context) + ": renderer failed to apply undo frame command");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    ENGINE_LOG(
        "EngineCommandHandler::ApplyFrameCommandForUndo - success type=%d composition=%u layer=%u frame=%lld tokenBytes=%zu",
        static_cast<int>(type),
        payload.composition_id,
        payload.layer_id,
        static_cast<long long>(payload.frame_index),
        out_snapshot_pair->size());
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterExposureFrameRangeForUndoCommand(
    AnimationAPP::EngineInstance* engine,
    const ExposureFrameRangeCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_token) {
    if (!out_token) {
        SetLastError(std::string(context) + ": null undo token output");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    EngineExposureFrameRangeParams params =
        engine_exposure_frame_range_params_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.original_start_frame = payload.original_start_frame;
    params.start_frame = payload.start_frame;
    params.end_frame_exclusive = payload.end_frame_exclusive;
    const EngineStatus validation =
        validate_exposure_frame_range_params(&params, context, g_error_sink);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!engine->setRasterExposureFrameRangeForUndo(
            params.composition_id,
            params.layer_id,
            params.original_start_frame,
            frame_range,
            out_token)) {
        SetLastError(std::string(context) + ": renderer rejected exposure frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterCelBatchEditForUndoCommand(
    AnimationAPP::EngineInstance* engine,
    const RasterCelBatchEditCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_token) {
    if (!out_token) {
        SetLastError(std::string(context) + ": null undo token output");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    RasterCelBatchEditResolvedPayload resolved;
    const EngineStatus resolve_status =
        ResolveRasterCelBatchEditPayload(payload, context, &resolved);
    if (resolve_status != ENGINE_STATUS_OK) {
        return resolve_status;
    }

    if (!engine->batchEditRasterExposuresForUndo(
            payload.composition_id,
            resolved.operation,
            resolved.spans.data(),
            payload.span_count,
            out_token)) {
        SetLastError(std::string(context) + ": renderer rejected cel edit");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyMoveLayerCommand(
    AnimationAPP::EngineInstance* engine,
    const LayerMoveCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!engine->moveLayer(
            payload.composition_id,
            payload.layer_id,
            payload.before_layer_id)) {
        SetLastError(std::string(context) + ": renderer failed to move layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    clear_engine_api_error(g_error_sink);
    return ENGINE_STATUS_OK;
}

std::string FileStemFromPath(const std::string& path) {
    try {
        return std::filesystem::path(path).stem().generic_string();
    } catch (...) {
        return "Brush Asset";
    }
}

void ConvertPixelToRgba(
    const std::uint8_t* src,
    int bytes_per_pixel,
    std::uint8_t* dst) {
    if (bytes_per_pixel == 1) {
        dst[0] = src[0];
        dst[1] = src[0];
        dst[2] = src[0];
        dst[3] = src[0];
        return;
    }
    if (bytes_per_pixel == 3) {
        dst[0] = src[0];
        dst[1] = src[1];
        dst[2] = src[2];
        dst[3] = 255u;
        return;
    }
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
}

std::vector<std::uint8_t> DownscaleRgbaNearest(
    const std::uint8_t* source,
    int source_width,
    int source_height,
    int output_size,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (!source ||
        source_width <= 0 ||
        source_height <= 0 ||
        output_size <= 0 ||
        !out_width ||
        !out_height) {
        return {};
    }
    const int longest = std::max(source_width, source_height);
    const float scale = longest > output_size
        ? static_cast<float>(output_size) / static_cast<float>(longest)
        : 1.0f;
    const int target_width = std::max(1, static_cast<int>(std::round(source_width * scale)));
    const int target_height = std::max(1, static_cast<int>(std::round(source_height * scale)));
    std::vector<std::uint8_t> result(
        static_cast<std::size_t>(target_width) *
        static_cast<std::size_t>(target_height) *
        4u);
    for (int y = 0; y < target_height; ++y) {
        const int source_y = std::min(
            source_height - 1,
            static_cast<int>((static_cast<long long>(y) * source_height) / target_height));
        for (int x = 0; x < target_width; ++x) {
            const int source_x = std::min(
                source_width - 1,
                static_cast<int>((static_cast<long long>(x) * source_width) / target_width));
            const std::size_t dst_index =
                (static_cast<std::size_t>(y) * target_width + x) * 4u;
            const std::size_t src_index =
                (static_cast<std::size_t>(source_y) * source_width + source_x) * 4u;
            result[dst_index + 0u] = source[src_index + 0u];
            result[dst_index + 1u] = source[src_index + 1u];
            result[dst_index + 2u] = source[src_index + 2u];
            result[dst_index + 3u] = source[src_index + 3u];
        }
    }
    *out_width = static_cast<std::uint32_t>(target_width);
    *out_height = static_cast<std::uint32_t>(target_height);
    return result;
}

BrushAssetPreviewFramePayloadV1 MakePreviewFrame(
    const std::uint8_t* source_pixels,
    int width,
    int height,
    int bytes_per_pixel,
    int output_size) {
    BrushAssetPreviewFramePayloadV1 frame;
    if (!source_pixels || width <= 0 || height <= 0 || bytes_per_pixel <= 0) {
        return frame;
    }
    std::vector<std::uint8_t> rgba(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        4u);
    for (int index = 0; index < width * height; ++index) {
        ConvertPixelToRgba(
            source_pixels + static_cast<std::size_t>(index) * bytes_per_pixel,
            bytes_per_pixel,
            rgba.data() + static_cast<std::size_t>(index) * 4u);
    }
    frame.rgba8 = DownscaleRgbaNearest(
        rgba.data(),
        width,
        height,
        output_size,
        &frame.width,
        &frame.height);
    return frame;
}

bool BuildStaticAssetPreview(
    const BrushAssetPreviewRequestPayloadV1& request,
    const std::string& path,
    BrushAssetPreviewResponsePayloadV1* out_response) {
    ImageRgba8 decoded;
    if (!read_image_rgba8(path.c_str(), &decoded) || decoded.width <= 0 ||
        decoded.height <= 0) {
        return false;
    }
    out_response->name = FileStemFromPath(path);
    out_response->width = static_cast<std::uint32_t>(decoded.width);
    out_response->height = static_cast<std::uint32_t>(decoded.height);
    out_response->layer_count = 1u;
    out_response->preview_frame_count = 1u;
    out_response->selection_mode = static_cast<std::uint32_t>(
        AnimationAPP::LayerSelectionMode::Random);
    out_response->frames.push_back(MakePreviewFrame(
        decoded.pixels.data(),
        decoded.width,
        decoded.height,
        4,
        static_cast<int>(request.output_size)));
    return !out_response->frames.empty() &&
           !out_response->frames.front().rgba8.empty();
}

bool BuildAnimatedAssetPreview(
    const BrushAssetPreviewRequestPayloadV1& request,
    const std::string& path,
    BrushAssetPreviewResponsePayloadV1* out_response) {
    const auto decoded = AnimationAPP::AnimatedBrushTipLoader::decode(path);
    if (!decoded.has_value() || decoded->empty()) {
        return false;
    }
    const int layer_count = decoded->cellCount;
    const int width = decoded->cellWidth;
    const int height = decoded->cellHeight;
    const int bytes_per_pixel = decoded->bytesPerPixel;
    if (layer_count <= 0 || width <= 0 || height <= 0 || bytes_per_pixel <= 0) {
        return false;
    }
    const std::size_t layer_stride =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) *
        static_cast<std::size_t>(bytes_per_pixel);
    if (layer_stride == 0u ||
        decoded->layerPixels.size() < layer_stride * static_cast<std::size_t>(layer_count)) {
        return false;
    }

    const int requested_frames = static_cast<int>(
        std::min<std::uint32_t>(
            std::max<std::uint32_t>(request.max_preview_frames, 1u),
            24u));
    const int frame_count = std::min(layer_count, requested_frames);
    out_response->name = decoded->name.empty() ? FileStemFromPath(path) : decoded->name;
    out_response->width = static_cast<std::uint32_t>(width);
    out_response->height = static_cast<std::uint32_t>(height);
    out_response->layer_count = static_cast<std::uint32_t>(layer_count);
    out_response->preview_frame_count = static_cast<std::uint32_t>(frame_count);
    out_response->selection_mode = static_cast<std::uint32_t>(decoded->selectionMode);

    for (int frame_index = 0; frame_index < frame_count; ++frame_index) {
        const int layer_index = frame_count == 1
            ? 0
            : static_cast<int>(
                  (static_cast<long long>(frame_index) * (layer_count - 1)) /
                  (frame_count - 1));
        const std::uint8_t* layer_pixels =
            decoded->layerPixels.data() +
            static_cast<std::size_t>(layer_index) * layer_stride;
        out_response->frames.push_back(MakePreviewFrame(
            layer_pixels,
            width,
            height,
            bytes_per_pixel,
            static_cast<int>(request.output_size)));
    }
    return !out_response->frames.empty() &&
           !out_response->frames.front().rgba8.empty();
}

bool ParseBrushAssetKind(
    std::uint32_t raw_value,
    BrushAssetKind* out_kind) {
    if (!out_kind) {
        return false;
    }
    switch (raw_value) {
        case static_cast<std::uint32_t>(BrushAssetKind::Tip):
            *out_kind = BrushAssetKind::Tip;
            return true;
        case static_cast<std::uint32_t>(BrushAssetKind::Mask):
            *out_kind = BrushAssetKind::Mask;
            return true;
        default:
            return false;
    }
}

bool IsSupportedPreviewExtension(
    BrushAssetKind kind,
    const std::string& extension) {
    switch (kind) {
        case BrushAssetKind::Tip:
        case BrushAssetKind::Mask:
            return extension == ".png" ||
                   extension == ".jpg" ||
                   extension == ".jpeg" ||
                   extension == ".bmp" ||
                   extension == ".tga" ||
                   extension == ".gih" ||
                   extension == ".gbr";
    }
    return false;
}

bool BuildBrushAssetPreview(
    const BrushAssetPreviewRequestPayloadV1& request,
    BrushAssetPreviewResponsePayloadV1* out_response) {
    if (!out_response ||
        request.uri.empty() ||
        request.output_size == 0u ||
        request.output_size > 512u ||
        request.max_preview_frames == 0u) {
        return false;
    }
    const std::string path = AnimationAPP::AssetResolver::instance().resolve(
        AnimationAPP::AssetURI::parse(request.uri));
    if (path.empty()) {
        return false;
    }
    BrushAssetKind asset_kind;
    if (!ParseBrushAssetKind(request.asset_kind, &asset_kind)) {
        return false;
    }
    std::string extension = std::filesystem::path(path).extension().generic_string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (!IsSupportedPreviewExtension(asset_kind, extension)) {
        return false;
    }

    out_response->uri = request.uri;
    if (extension == ".gih" || extension == ".gbr") {
        return BuildAnimatedAssetPreview(request, path, out_response);
    }
    return BuildStaticAssetPreview(request, path, out_response);
}

EngineResponse DispatchEngineCommand(AnimationAPP::EngineInstance* engine, const EngineCommandType type, const std::uint8_t* payload, const size_t payload_size) {
    EngineResponse response{};
    response.statusCode = -1;

    auto set_payload = [&](const auto& value,
                           const char* context_message) -> bool {
        std::string error;
        if (!EncodePayload(value, g_command_response_scratch, &error)) {
            response.statusCode = 2;
            SetLastError(
                std::string(context_message) +
                (error.empty() ? "" : std::string(": ") + error));
            return false;
        }
        response.payload = g_command_response_scratch.empty()
            ? nullptr
            : g_command_response_scratch.data();
        response.payload_size = g_command_response_scratch.size();
        return true;
    };
    auto set_raw_payload = [&](std::vector<std::uint8_t>&& value) {
        g_command_response_scratch = std::move(value);
        response.payload = g_command_response_scratch.empty()
            ? nullptr
            : g_command_response_scratch.data();
        response.payload_size = g_command_response_scratch.size();
    };

    switch (type) {
        case ENGINE_COMMAND_BRUSH_SETTINGS_GET: {
            const AnimationAPP::BrushSettings* settings = engine->getBrushSettings();
            if (!settings) {
                response.statusCode = -2;
                SetLastError("engine_post_command: brush settings are unavailable");
                return response;
            }
            if (!set_payload(*settings, "engine_post_command: failed to encode brush settings")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_SETTINGS_SET: {
            if (!payload || payload_size == 0) {
                response.statusCode = 1;
                SetLastError("engine_post_command: brush settings payload is empty");
                return response;
            }

            AnimationAPP::BrushSettings settings;
            std::string error;
            if (!DecodePayload(payload, payload_size, settings, &error)) {
                response.statusCode = 2;
                SetLastError(
                    std::string("engine_post_command: failed to decode brush settings payload") +
                    (error.empty() ? "" : std::string(": ") + error));
                return response;
            }

            response.statusCode = engine->applyBrushSettings(settings);
            if (response.statusCode != 0) {
                SetLastError("engine_post_command: failed to apply brush settings");
            }
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_LIST: {
            std::vector<std::string> preset_names =
                AnimationAPP::list_brush_presets_in_preferences();
            if (!set_payload(preset_names, "engine_post_command: failed to encode brush preset list")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_LOAD: {
            if (!payload || payload_size == 0) {
                response.statusCode = 1;
                SetLastError("engine_post_command: brush preset payload is empty");
                return response;
            }

            std::string preset_name;
            std::string error;
            if (!DecodePayload(payload, payload_size, preset_name, &error)) {
                response.statusCode = 2;
                SetLastError(
                    std::string("engine_post_command: failed to decode brush preset name payload") +
                    (error.empty() ? "" : std::string(": ") + error));
                return response;
            }
            if (preset_name.empty()) {
                response.statusCode = 2;
                SetLastError("engine_post_command: brush preset name is empty");
                return response;
            }
            if (!engine->loadBrushPreset(preset_name)) {
                response.statusCode = 3;
                SetLastError("engine_post_command: failed to load brush preset");
                return response;
            }

            const AnimationAPP::BrushSettings* settings = engine->getBrushSettings();
            if (!settings) {
                response.statusCode = -2;
                SetLastError("engine_post_command: brush settings are unavailable after preset load");
                return response;
            }
            if (!set_payload(*settings, "engine_post_command: failed to encode loaded brush settings")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_SAVE: {
            BrushPresetSaveCommandPayloadV1 save_payload;
            const char* context = "engine_post_command: save brush preset";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                save_payload,
                context);
            if (status != ENGINE_STATUS_OK) {
                response.statusCode = static_cast<int>(status);
                return response;
            }
            if (!AnimationAPP::save_brush_preset_to_preferences_overwrite(
                    save_payload.preset_name,
                    save_payload.settings)) {
                response.statusCode = static_cast<int>(ENGINE_STATUS_INVALID_ARGUMENT);
                SetLastError(std::string(context) + ": failed to save preset");
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_RENAME: {
            BrushPresetRenameCommandPayloadV1 rename_payload;
            const char* context = "engine_post_command: rename brush preset";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                rename_payload,
                context);
            if (status != ENGINE_STATUS_OK) {
                response.statusCode = static_cast<int>(status);
                return response;
            }
            if (!AnimationAPP::rename_brush_preset_in_preferences(
                    rename_payload.old_name,
                    rename_payload.new_name)) {
                response.statusCode = static_cast<int>(ENGINE_STATUS_INVALID_ARGUMENT);
                SetLastError(std::string(context) + ": failed to rename preset");
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_PRESET_DELETE: {
            BrushPresetNameCommandPayloadV1 delete_payload;
            const char* context = "engine_post_command: delete brush preset";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                delete_payload,
                context);
            if (status != ENGINE_STATUS_OK) {
                response.statusCode = static_cast<int>(status);
                return response;
            }
            if (!AnimationAPP::delete_brush_preset_from_preferences(
                    delete_payload.preset_name)) {
                response.statusCode = static_cast<int>(ENGINE_STATUS_INVALID_ARGUMENT);
                SetLastError(std::string(context) + ": failed to delete preset");
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_BRUSH_ASSET_PREVIEW: {
            BrushAssetPreviewRequestPayloadV1 preview_request;
            const char* context = "engine_post_command: brush asset preview";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                preview_request,
                context);
            if (status != ENGINE_STATUS_OK) {
                response.statusCode = static_cast<int>(status);
                return response;
            }
            BrushAssetPreviewResponsePayloadV1 preview_response;
            if (!BuildBrushAssetPreview(preview_request, &preview_response)) {
                response.statusCode = static_cast<int>(ENGINE_STATUS_INVALID_ARGUMENT);
                SetLastError(std::string(context) + ": failed to decode asset");
                return response;
            }
            if (!set_payload(
                    preview_response,
                    "engine_post_command: failed to encode brush asset preview")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_DEFAULTS_GET: {
            const EngineDefaultsCommandPayloadV1 defaults =
                MakeEngineDefaultsCommandPayloadV1();
            if (!set_payload(defaults,
                             "engine_post_command: failed to encode engine defaults")) {
                return response;
            }
            response.statusCode = 0;
            return response;
        }
        case ENGINE_COMMAND_CREATE_BLANK_FRAME:
        case ENGINE_COMMAND_DUPLICATE_DRAWING:
        case ENGINE_COMMAND_INSERT_HOLD_FRAME:
        case ENGINE_COMMAND_CLEAR_EXPOSURE: {
            FrameCommandPayloadV1 frame_payload;
            const char* context = "engine_post_command: frame command";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, frame_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyFrameCommand(engine, frame_payload, type, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_CREATE_FRAME_REFERENCE:
        {
            FrameReferenceCommandPayloadV1 reference_payload;
            const char* context = "engine_post_command: create frame reference";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                reference_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyFrameReferenceCommand(
                    engine,
                    reference_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS: {
            OnionSkinSettingsCommandPayloadV1 settings_payload;
            const char* context = "engine_post_command: set onion skin settings";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                settings_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyOnionSkinSettingsCommand(
                    engine,
                    settings_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_PAINT_LAYER_EXPOSURE_OPTIONS: {
            PaintLayerExposureOptionsCommandPayloadV1 options_payload;
            const char* context = "engine_post_command: set paint layer exposure options";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                options_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyPaintLayerExposureOptionsCommand(
                    engine,
                    options_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE: {
            ExposureFrameRangeCommandPayloadV1 range_payload;
            const char* context = "engine_post_command: set raster exposure frame range";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, range_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyRasterExposureFrameRangeCommand(
                    engine,
                    range_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES: {
            RasterCelBatchEditCommandPayloadV1 edit_payload;
            const char* context = "engine_post_command: batch edit raster exposures";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, edit_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyRasterCelBatchEditCommand(
                    engine,
                    edit_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES: {
            RasterPayloadCommandPayloadV1 payload_value;
            const char* context = "engine_post_command: delete raster payload references";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                payload_value,
                context);
            if (status == ENGINE_STATUS_OK &&
                payload_value.drawing_id == AnimationAPP::kInvalidDrawingId) {
                SetLastError(std::string(context) + ": invalid payload id");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            }
            if (status == ENGINE_STATUS_OK &&
                !engine->deleteRasterPayloadReferences(payload_value.drawing_id)) {
                SetLastError(std::string(context) + ": renderer failed to delete references");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_GET_RASTER_PAYLOAD_LIBRARY: {
            const char* context = "engine_post_command: get raster payload library";
            std::vector<AnimationAPP::RasterPayloadDescriptor> payloads;
            EngineStatus status = ENGINE_STATUS_OK;
            if (!engine->getRasterPayloadLibrary(&payloads)) {
                SetLastError(std::string(context) + ": renderer failed to collect payloads");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            } else {
                g_command_response_scratch.clear();
                AppendU32(g_command_response_scratch, kCommandPayloadVersion1);
                AppendU32(
                    g_command_response_scratch,
                    static_cast<std::uint32_t>(payloads.size()));
                for (const AnimationAPP::RasterPayloadDescriptor& payload : payloads) {
                    AppendU64(g_command_response_scratch, payload.drawing_id);
                    AppendU32(g_command_response_scratch, payload.width);
                    AppendU32(g_command_response_scratch, payload.height);
                }
                response.payload = g_command_response_scratch.empty()
                    ? nullptr
                    : g_command_response_scratch.data();
                response.payload_size = g_command_response_scratch.size();
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_UNUSED_RASTER_PAYLOADS: {
            const char* context = "engine_post_command: delete unused raster payloads";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!engine->deleteUnusedRasterPayloads()) {
                SetLastError(std::string(context) + ": renderer failed to delete unused payloads");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_RENAME_LAYER: {
            LayerNameCommandPayloadV1 name_payload;
            const char* context = "engine_post_command: rename layer";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, name_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyRenameLayerCommand(engine, name_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_LABEL_SLOT: {
            LayerLabelSlotCommandPayloadV1 label_payload;
            const char* context = "engine_post_command: set layer label slot";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, label_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerLabelSlotCommand(engine, label_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_VISIBLE: {
            LayerVisibleCommandPayloadV1 visible_payload;
            const char* context = "engine_post_command: set layer visible";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                visible_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerVisibleCommand(engine, visible_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_AUDIO_ENABLED: {
            LayerAudioEnabledCommandPayloadV1 audio_enabled_payload;
            const char* context = "engine_post_command: set layer audio enabled";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                audio_enabled_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerAudioEnabledCommand(
                    engine,
                    audio_enabled_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_BLEND_MODE: {
            LayerBlendModeCommandPayloadV1 blend_mode_payload;
            const char* context = "engine_post_command: set layer blend mode";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                blend_mode_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerBlendModeCommand(
                    engine,
                    blend_mode_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_SOLID_COLOR: {
            LayerSolidColorCommandPayloadV1 solid_color_payload;
            const char* context = "engine_post_command: set layer solid color";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                solid_color_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerSolidColorCommand(
                    engine,
                    solid_color_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_FRAME_RANGE: {
            LayerFrameRangeCommandPayloadV1 range_payload;
            const char* context = "engine_post_command: set layer frame range";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, range_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerFrameRangeCommand(engine, range_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_LAYER_PROPERTIES: {
            LayerPropertiesCommandPayloadV1 properties_payload;
            const char* context = "engine_post_command: set layer properties";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                properties_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyLayerPropertiesCommand(
                    engine,
                    properties_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION: {
            PropertyAnimationAddressCommandPayloadV1 toggle_payload;
            const char* context = "engine_post_command: toggle property animation";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                toggle_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyTogglePropertyAnimationCommand(
                    engine,
                    toggle_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_PROPERTY_KEYFRAME: {
            SetPropertyKeyframeCommandPayloadV1 keyframe_payload;
            const char* context = "engine_post_command: set property keyframe";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                keyframe_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplySetPropertyKeyframeCommand(
                    engine,
                    keyframe_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_PROPERTY_KEYFRAMES: {
            PropertyKeyframeFramesCommandPayloadV1 delete_payload;
            const char* context = "engine_post_command: delete property keyframes";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                delete_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyDeletePropertyKeyframesCommand(
                    engine,
                    delete_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_MOVE_PROPERTY_KEYFRAMES: {
            MovePropertyKeyframesCommandPayloadV1 move_payload;
            const char* context = "engine_post_command: move property keyframes";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                move_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyMovePropertyKeyframesCommand(
                    engine,
                    move_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_KEYFRAME_INTERPOLATION: {
            SetKeyframeInterpolationCommandPayloadV1 interpolation_payload;
            const char* context = "engine_post_command: set keyframe interpolation";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                interpolation_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplySetKeyframeInterpolationCommand(
                    engine,
                    interpolation_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_KEYFRAME_TANGENTS: {
            SetKeyframeTangentsCommandPayloadV1 tangent_payload;
            const char* context = "engine_post_command: set keyframe tangents";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                tangent_payload,
                context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplySetKeyframeTangentsCommand(
                    engine,
                    tangent_payload,
                    context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_LAYER: {
            LayerIdCommandPayloadV1 layer_payload;
            const char* context = "engine_post_command: delete layer";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, layer_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyDeleteLayerCommand(engine, layer_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_LAYER_FOR_UNDO: {
            LayerIdCommandPayloadV1 layer_payload;
            const char* context = "engine_post_command: delete layer for undo";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, layer_payload, context);
            std::vector<std::uint8_t> snapshot;
            if (status == ENGINE_STATUS_OK) {
                status = ApplyDeleteLayerForUndoCommand(
                    engine,
                    layer_payload,
                    context,
                    &snapshot);
            }
            if (status == ENGINE_STATUS_OK) {
                set_raw_payload(std::move(snapshot));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_DELETE_COMPOSITION_FOR_UNDO: {
            CompositionIdCommandPayloadV1 composition_payload;
            const char* context = "engine_post_command: delete composition for undo";
            EngineStatus status = DecodeCommandPayload(
                payload,
                payload_size,
                composition_payload,
                context);
            std::vector<std::uint8_t> snapshot;
            if (status == ENGINE_STATUS_OK) {
                status = ApplyDeleteCompositionForUndoCommand(
                    engine,
                    composition_payload,
                    context,
                    &snapshot);
            }
            if (status == ENGINE_STATUS_OK) {
                set_raw_payload(std::move(snapshot));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_RESTORE_UNDO_SNAPSHOT: {
            const char* context = "engine_post_command: restore undo snapshot";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!payload || payload_size == 0u) {
                SetLastError(std::string(context) + ": payload is empty");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else {
                std::vector<std::uint8_t> snapshot(payload, payload + payload_size);
                if (!engine->applyNativeUndoToken(snapshot, true)) {
                    SetLastError(std::string(context) + ": renderer failed to restore snapshot");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    clear_engine_api_error(g_error_sink);
                }
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO:
        case ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO:
        case ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO:
        case ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO: {
            FrameCommandPayloadV1 frame_payload;
            const char* context = "engine_post_command: undoable frame command";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, frame_payload, context);
            std::vector<std::uint8_t> snapshot_pair;
            if (status == ENGINE_STATUS_OK) {
                status = ApplyFrameCommandForUndo(
                    engine,
                    frame_payload,
                    type,
                    context,
                    &snapshot_pair);
            }
            if (status == ENGINE_STATUS_OK) {
                set_raw_payload(std::move(snapshot_pair));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE_FOR_UNDO: {
            ExposureFrameRangeCommandPayloadV1 range_payload;
            const char* context =
                "engine_post_command: set raster exposure frame range for undo";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, range_payload, context);
            std::vector<std::uint8_t> token;
            if (status == ENGINE_STATUS_OK) {
                status = ApplyRasterExposureFrameRangeForUndoCommand(
                    engine,
                    range_payload,
                    context,
                    &token);
            }
            if (status == ENGINE_STATUS_OK) {
                set_raw_payload(std::move(token));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_BATCH_EDIT_RASTER_EXPOSURES_FOR_UNDO: {
            RasterCelBatchEditCommandPayloadV1 edit_payload;
            const char* context = "engine_post_command: batch edit raster exposures for undo";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, edit_payload, context);
            std::vector<std::uint8_t> token;
            if (status == ENGINE_STATUS_OK) {
                status = ApplyRasterCelBatchEditForUndoCommand(
                    engine,
                    edit_payload,
                    context,
                    &token);
            }
            if (status == ENGINE_STATUS_OK) {
                set_raw_payload(std::move(token));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_UNDO_FRAME_CREATION:
        case ENGINE_COMMAND_REDO_FRAME_CREATION: {
            const char* context = type == ENGINE_COMMAND_UNDO_FRAME_CREATION
                ? "engine_post_command: undo frame creation"
                : "engine_post_command: redo frame creation";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!payload || payload_size == 0u) {
                SetLastError(std::string(context) + ": payload is empty");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else {
                const std::vector<std::uint8_t> snapshot_pair(
                    payload,
                    payload + payload_size);
                const bool restored = type == ENGINE_COMMAND_UNDO_FRAME_CREATION
                    ? engine->applyNativeUndoToken(snapshot_pair, true)
                    : engine->applyNativeUndoToken(snapshot_pair, false);
                if (!restored) {
                    SetLastError(std::string(context) + ": renderer failed to restore frame snapshot");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    clear_engine_api_error(g_error_sink);
                }
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN: {
            const char* context = "engine_post_command: release native undo token";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!payload || payload_size == 0u) {
                SetLastError(std::string(context) + ": payload is empty");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else {
                const std::vector<std::uint8_t> token(payload, payload + payload_size);
                if (!engine->releaseNativeUndoToken(token)) {
                    SetLastError(std::string(context) + ": renderer failed to release token");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    clear_engine_api_error(g_error_sink);
                }
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_CAPTURE_STRUCTURAL_UNDO_TOKEN: {
            const char* context = "engine_post_command: capture structural undo token";
            std::vector<std::uint8_t> token;
            EngineStatus status = ENGINE_STATUS_OK;
            if (payload && payload_size != 0u) {
                SetLastError(std::string(context) + ": expected empty payload");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else if (!engine->captureStructuralUndoToken(&token)) {
                SetLastError(std::string(context) + ": renderer failed to capture token");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            } else {
                clear_engine_api_error(g_error_sink);
                set_raw_payload(std::move(token));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO: {
            const char* context = "engine_post_command: consume brush stroke undo";
            std::vector<std::uint8_t> snapshot;
            EngineStatus status = ENGINE_STATUS_OK;
            if (payload && payload_size != 0u) {
                SetLastError(std::string(context) + ": expected empty payload");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else if (!engine->consumeBrushStrokeUndoSnapshot(&snapshot)) {
                SetLastError(std::string(context) + ": renderer failed to consume stroke snapshot");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            } else {
                clear_engine_api_error(g_error_sink);
                set_raw_payload(std::move(snapshot));
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_UNDO_BRUSH_STROKE:
        case ENGINE_COMMAND_REDO_BRUSH_STROKE: {
            const char* context = type == ENGINE_COMMAND_UNDO_BRUSH_STROKE
                ? "engine_post_command: undo brush stroke"
                : "engine_post_command: redo brush stroke";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!payload || payload_size == 0u) {
                SetLastError(std::string(context) + ": payload is empty");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else {
                const std::vector<std::uint8_t> snapshot(payload, payload + payload_size);
                const bool restored = type == ENGINE_COMMAND_UNDO_BRUSH_STROKE
                    ? engine->undoBrushStroke(snapshot)
                    : engine->redoBrushStroke(snapshot);
                if (!restored) {
                    SetLastError(std::string(context) + ": renderer failed to restore brush stroke");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    clear_engine_api_error(g_error_sink);
                }
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_RELEASE_BRUSH_STROKE_UNDO: {
            const char* context = "engine_post_command: release brush stroke undo";
            EngineStatus status = ENGINE_STATUS_OK;
            if (!payload || payload_size == 0u) {
                SetLastError(std::string(context) + ": payload is empty");
                status = ENGINE_STATUS_INVALID_ARGUMENT;
            } else {
                const std::vector<std::uint8_t> snapshot(payload, payload + payload_size);
                if (!engine->releaseBrushStrokeUndoSnapshot(snapshot)) {
                    SetLastError(std::string(context) + ": renderer failed to release brush stroke");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    clear_engine_api_error(g_error_sink);
                }
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_MOVE_LAYER: {
            LayerMoveCommandPayloadV1 move_payload;
            const char* context = "engine_post_command: move layer";
            EngineStatus status =
                DecodeCommandPayload(payload, payload_size, move_payload, context);
            if (status == ENGINE_STATUS_OK) {
                status = ApplyMoveLayerCommand(engine, move_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        case ENGINE_COMMAND_RELOAD_SHADERS: {
            bool ok = engine->renderer().reloadAllShaders();
            response.statusCode = ok ? 0 : -1;
            if (!ok) {
                SetLastError("engine_post_command: shader reload failed");
            }
            return response;
        }
        default:
            response.statusCode = -1;
            SetLastError("engine_post_command: unknown command type");
            return response;
    }
}


} // namespace

EngineCommandHandler::EngineCommandHandler(EngineApiErrorSink error_sink)
    : m_error_sink(error_sink)
{
}

EngineResponse EngineCommandHandler::handle(
    EngineInstance& engine,
    EngineCommandType type,
    const std::uint8_t* payload,
    std::size_t payload_size)
{
    g_error_sink = m_error_sink;
    if (engine.isMediaExportActive() && IsDocumentMutatingCommand(type)) {
        SetLastError("engine_post_command: media export is active");
        EngineResponse response{};
        response.statusCode = 1;
        response.payload = nullptr;
        response.payload_size = 0u;
        return response;
    }
    return DispatchEngineCommand(&engine, type, payload, payload_size);
}

void EngineCommandHandler::release_response_payload()
{
    std::vector<std::uint8_t>().swap(g_command_response_scratch);
}

} // namespace AnimationAPP
