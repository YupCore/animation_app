#include "engine_api.h"
#include "assets/asset_resolver.h"
#include "brush_engine/brush_preset_store.h"
#include "io/animated_brush_tip_loader.h"
#include "platform/log.h"
#include "utils/utilities.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <string>
#include <cstdint>
#include <chrono>
#include <cstring>
#include <limits>
#include <mutex>
#include <vector>

#include <serializer.h>

namespace {

static_assert(sizeof(EngineInputBatchHeaderV2) == 12, "Input batch header size drifted");
static_assert(sizeof(EnginePointerEvent) == 72, "Pointer event wire size drifted");
static_assert(sizeof(EngineCompositionSettingsParams) == 72, "Composition settings params wire size drifted");
static_assert(sizeof(EngineLayerCreateParams) == 40, "Layer create params wire size drifted");
static_assert(sizeof(EngineCompositionLayerList) == 40, "Composition layer list wire size drifted");
static_assert(sizeof(EngineLayerSummary) == 224, "Layer summary wire size drifted");
static_assert(sizeof(EngineCompositionTimeline) == 120, "Composition timeline wire size drifted");
static_assert(sizeof(EngineRasterLayerTimeline) == 56, "Raster layer timeline wire size drifted");
static_assert(sizeof(EngineExposureSpanSummary) == 48, "Exposure span summary wire size drifted");
static_assert(sizeof(EnginePaintLayerExposureOptionsParams) == 48, "Paint layer exposure options wire size drifted");
static_assert(sizeof(EngineLayerFrameRangeParams) == 40, "Layer frame range params wire size drifted");
static_assert(sizeof(EngineExposureFrameRangeParams) == 48, "Exposure frame range params wire size drifted");
static_assert(sizeof(EngineViewportCameraState) == 64, "Viewport camera state wire size drifted");
static_assert(sizeof(EngineViewportCameraSnapshot) == 96, "Viewport camera snapshot wire size drifted");

std::mutex g_last_error_mutex;
std::string g_last_error;
thread_local std::vector<std::uint8_t> g_command_response_scratch;
constexpr std::uint64_t kMaxPresentationPixels = 67ull * 1024ull * 1024ull;
constexpr std::uint32_t kCommandPayloadVersion1 = 1u;
constexpr std::uint32_t kMaxRasterCelEditSpans = 64u;

void alpha_over_rgba8(
    std::uint8_t* canvas_bytes,
    const std::uint8_t* overlay_bytes,
    int width,
    int height,
    int stride_bytes) {
    if (!canvas_bytes || !overlay_bytes || width <= 0 || height <= 0) {
        return;
    }
    const int row_bytes = stride_bytes > 0 ? stride_bytes : width * 4;
    if (row_bytes < width * 4) {
        return;
    }
    for (int y = 0; y < height; ++y) {
        std::uint8_t* canvas_row =
            canvas_bytes + static_cast<std::size_t>(y) * row_bytes;
        const std::uint8_t* overlay_row =
            overlay_bytes + static_cast<std::size_t>(y) * row_bytes;
        for (int x = 0; x < width; ++x) {
            const int i = x * 4;
            const std::uint8_t src_a_u8 = overlay_row[i + 3];
            if (src_a_u8 == 0u) {
                continue;
            }
            const std::uint32_t src_a = static_cast<std::uint32_t>(src_a_u8);
            const std::uint32_t inv_src_a = 255u - src_a;
            const std::uint32_t dst_a =
                static_cast<std::uint32_t>(canvas_row[i + 3]);

            for (int c = 0; c < 3; ++c) {
                const std::uint32_t src =
                    static_cast<std::uint32_t>(overlay_row[i + c]);
                const std::uint32_t dst =
                    static_cast<std::uint32_t>(canvas_row[i + c]);
                const std::uint32_t out =
                    src + ((dst * inv_src_a + 127u) / 255u);
                canvas_row[i + c] = static_cast<std::uint8_t>(
                    (std::min)(out, 255u));
            }
            const std::uint32_t out_a =
                src_a + ((dst_a * inv_src_a + 127u) / 255u);
            canvas_row[i + 3] = static_cast<std::uint8_t>(
                (std::min)(out_a, 255u));
        }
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

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.new_project_composition,
                self.new_composition_background_rgba,
                self.onion_skin,
                self.exposure,
                self.smudge_tool,
                self.blur_tool);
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
    const auto& defaults = AnimationAPP::EngineDefaults::kDefaultsV1;
    payload.version = defaults.version;
    payload.new_project_composition = defaults.new_project_composition;
    payload.new_composition_background_rgba =
        defaults.new_composition_background_rgba;
    payload.onion_skin = defaults.onion_skin;
    payload.exposure = defaults.exposure;
    payload.smudge_tool = AnimationAPP::make_smudge_tool_brush_settings();
    payload.blur_tool = AnimationAPP::make_blur_tool_brush_settings();
    return payload;
}

bool IsPresentationSizeAllowed(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto pixels =
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    return pixels <= kMaxPresentationPixels;
}

bool HasNonWhitespaceText(const char* text) {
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

void SetLastError(const std::string& message) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error = message;
}

void ClearLastError() {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    g_last_error.clear();
}

EngineStatus ValidatePointerEvent(
    const EnginePointerEvent* event,
    const char* context) {
    const std::string prefix = context ? std::string(context) : "pointer_event";
    if (!event) {
        SetLastError(prefix + ": null event");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->size != sizeof(EnginePointerEvent)) {
        SetLastError(prefix + ": invalid pointer event size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->version != ENGINE_POINTER_EVENT_VERSION_2) {
        SetLastError(prefix + ": unsupported pointer event version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (event->layout_padding0 != 0u) {
        SetLastError(prefix + ": layout_padding0 must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->phase > static_cast<uint16_t>(ENGINE_POINTER_CANCEL)) {
        SetLastError(prefix + ": invalid pointer phase");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->kind > static_cast<uint16_t>(ENGINE_POINTER_KIND_STYLUS)) {
        SetLastError(prefix + ": invalid pointer kind");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (event->coordinate_space >
        static_cast<uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS)) {
        SetLastError(prefix + ": invalid pointer coordinate space");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus DecodeInputBatchV2(
    const std::uint8_t* payload,
    std::size_t payload_size,
    EngineInputBatchViewV2* out_view,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_decode_input_batch_v2";

    if (!out_view) {
        SetLastError(prefix + ": null output view");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    out_view->header = EngineInputBatchHeaderV2{};
    out_view->events_bytes = nullptr;

    if (!payload || payload_size < sizeof(EngineInputBatchHeaderV2)) {
        SetLastError(prefix + ": payload missing batch header");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    EngineInputBatchHeaderV2 header{};
    std::memcpy(&header, payload, sizeof(header));

    if (header.magic != ENGINE_INPUT_BATCH_MAGIC_V2) {
        SetLastError(prefix + ": invalid batch magic");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (header.version != ENGINE_INPUT_BATCH_VERSION_2) {
        SetLastError(prefix + ": unsupported batch version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (header.event_size != sizeof(EnginePointerEvent)) {
        SetLastError(prefix + ": unexpected event_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    constexpr std::size_t kHeaderSize = sizeof(EngineInputBatchHeaderV2);
    if (header.event_count >
        (std::numeric_limits<std::size_t>::max() - kHeaderSize) /
            static_cast<std::size_t>(header.event_size)) {
        SetLastError(prefix + ": event_count overflow");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    const std::size_t events_size =
        static_cast<std::size_t>(header.event_count) *
        static_cast<std::size_t>(header.event_size);
    const std::size_t expected_size = kHeaderSize + events_size;
    if (expected_size != payload_size) {
        SetLastError(prefix + ": payload size does not match batch header");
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
            ValidatePointerEvent(&event, "engine_decode_input_batch_v2");
        if (status != ENGINE_STATUS_OK) {
            return status;
        }
    }

    out_view->header = header;
    out_view->events_bytes = events_bytes;
    return ENGINE_STATUS_OK;
}

EngineStatus ValidateCompositionSettingsParams(
    const EngineCompositionSettingsParams* params,
    AnimationAPP::CompositionCreateParams* out_params,
    const char* context,
    bool require_composition_id = true) {
    const std::string prefix =
        context ? std::string(context) : "engine_update_composition_settings";
    if (!params) {
        SetLastError(prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineCompositionSettingsParams)) {
        SetLastError(prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1) {
        SetLastError(prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (require_composition_id && params->composition_id == 0u) {
        SetLastError(prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->width == 0u || params->height == 0u) {
        SetLastError(prefix + ": width and height must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->fps_numerator == 0u || params->fps_denominator == 0u) {
        SetLastError(prefix + ": fps numerator/denominator must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->duration_frames == 0u) {
        SetLastError(prefix + ": duration_frames must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    for (int i = 0; i < 4; ++i) {
        if (!std::isfinite(params->background_rgba[i])) {
            SetLastError(prefix + ": background color components must be finite");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
    }
    if (params->reserved1 != 0u || params->reserved2 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_params) {
        SetLastError(prefix + ": output params are missing");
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

EngineStatus ValidateLayerCreateParams(
    const EngineLayerCreateParams* params,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_create_layer";
    if (!params) {
        SetLastError(prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineLayerCreateParams)) {
        SetLastError(prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_LAYER_CREATE_PARAMS_VERSION_1) {
        SetLastError(prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u) {
        SetLastError(prefix + ": composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->creation_mode >
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE)) {
        SetLastError(prefix + ": unsupported creation_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->label_slot > 16u) {
        SetLastError(prefix + ": label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved1 != 0u || params->reserved2 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ValidatePaintLayerExposureOptionsParams(
    const EnginePaintLayerExposureOptionsParams* params,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_set_paint_layer_exposure_options";
    if (!params) {
        SetLastError(prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EnginePaintLayerExposureOptionsParams)) {
        SetLastError(prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_PAINT_LAYER_EXPOSURE_OPTIONS_VERSION_1) {
        SetLastError(prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        SetLastError(prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->creation_mode >
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE)) {
        SetLastError(prefix + ": unsupported creation_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->fixed_exposure_length == 0u) {
        SetLastError(prefix + ": fixed_exposure_length must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->pre_behavior >
        static_cast<std::uint32_t>(ENGINE_PRE_POST_PING_PONG)) {
        SetLastError(prefix + ": unsupported pre_behavior");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->post_behavior >
        static_cast<std::uint32_t>(ENGINE_PRE_POST_PING_PONG)) {
        SetLastError(prefix + ": unsupported post_behavior");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved1 != 0u ||
        params->reserved2 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ValidateLayerFrameRangeParams(
    const EngineLayerFrameRangeParams* params,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_set_layer_frame_range";
    if (!params) {
        SetLastError(prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineLayerFrameRangeParams)) {
        SetLastError(prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_LAYER_FRAME_RANGE_PARAMS_VERSION_1) {
        SetLastError(prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        SetLastError(prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->start_frame < 0 ||
        params->end_frame_exclusive <= params->start_frame) {
        SetLastError(prefix + ": invalid frame range");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ValidateExposureFrameRangeParams(
    const EngineExposureFrameRangeParams* params,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_set_raster_exposure_frame_range";
    if (!params) {
        SetLastError(prefix + ": null params");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->struct_size < sizeof(EngineExposureFrameRangeParams)) {
        SetLastError(prefix + ": unsupported params struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->version != ENGINE_EXPOSURE_FRAME_RANGE_PARAMS_VERSION_1) {
        SetLastError(prefix + ": unsupported params version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (params->composition_id == 0u || params->layer_id == 0u) {
        SetLastError(prefix + ": composition_id and layer_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->original_start_frame < 0 ||
        params->start_frame < 0 ||
        params->end_frame_exclusive <= params->start_frame) {
        SetLastError(prefix + ": invalid exposure frame range");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (params->reserved0 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

EngineStatus ValidateViewportCameraState(
    const EngineViewportCameraState* state,
    const char* context) {
    const std::string prefix =
        context ? std::string(context) : "engine_set_viewport_camera_state";
    if (!state) {
        SetLastError(prefix + ": null state");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (state->struct_size < sizeof(EngineViewportCameraState)) {
        SetLastError(prefix + ": unsupported state struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (state->version != ENGINE_VIEWPORT_CAMERA_STATE_VERSION_1) {
        SetLastError(prefix + ": unsupported state version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (state->viewport_width == 0u ||
        state->viewport_height == 0u ||
        state->composition_width == 0u ||
        state->composition_height == 0u) {
        SetLastError(prefix + ": dimensions must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (state->zoom_mode > static_cast<std::uint32_t>(ENGINE_VIEWPORT_ZOOM_MODE_MANUAL)) {
        SetLastError(prefix + ": unsupported zoom_mode");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!std::isfinite(state->manual_scale) ||
        state->manual_scale <= 0.0f ||
        !std::isfinite(state->pan_x) ||
        !std::isfinite(state->pan_y) ||
        !std::isfinite(state->device_pixel_ratio) ||
        state->device_pixel_ratio <= 0.0f) {
        SetLastError(prefix + ": camera values must be finite and positive");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (state->reserved0 != 0u ||
        state->reserved1 != 0u ||
        state->reserved2 != 0u) {
        SetLastError(prefix + ": reserved fields must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    return ENGINE_STATUS_OK;
}

AnimationAPP::ExposureCreationMode ToExposureCreationMode(std::uint32_t mode) {
    switch (mode) {
        case ENGINE_EXPOSURE_CREATION_SINGLE_FRAME:
            return AnimationAPP::ExposureCreationMode::SingleFrame;
        case ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE:
            return AnimationAPP::ExposureCreationMode::FixedExposure;
        case ENGINE_EXPOSURE_CREATION_SHIFT_REPLACE:
            return AnimationAPP::ExposureCreationMode::ShiftReplace;
        case ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT:
        default:
            return AnimationAPP::ExposureCreationMode::HoldUntilNext;
    }
}

AnimationAPP::PrePostBehavior ToPrePostBehavior(std::uint32_t mode) {
    switch (mode) {
        case ENGINE_PRE_POST_HOLD:
            return AnimationAPP::PrePostBehavior::Hold;
        case ENGINE_PRE_POST_LOOP:
            return AnimationAPP::PrePostBehavior::Loop;
        case ENGINE_PRE_POST_PING_PONG:
            return AnimationAPP::PrePostBehavior::PingPong;
        case ENGINE_PRE_POST_NONE:
        default:
            return AnimationAPP::PrePostBehavior::None;
    }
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
    if (out_value.version != kCommandPayloadVersion1) {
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
    AnimationAPP::Renderer* renderer,
    const FrameCommandPayloadV1& payload,
    const EngineCommandType type,
    const char* context) {
    const EngineStatus validation = ValidateFrameCommandPayload(payload, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }

    const AnimationAPP::FrameTime frame{payload.frame_index};
    bool ok = false;
    switch (type) {
        case ENGINE_COMMAND_CREATE_BLANK_FRAME:
            ok = renderer->createBlankFrame(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_DUPLICATE_DRAWING:
            ok = renderer->duplicateDrawing(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_INSERT_HOLD_FRAME:
            ok = renderer->insertHoldFrame(
                payload.composition_id,
                payload.layer_id,
                frame);
            break;
        case ENGINE_COMMAND_CLEAR_EXPOSURE:
            ok = renderer->clearExposure(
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
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyFrameReferenceCommand(
    AnimationAPP::Renderer* renderer,
    const FrameReferenceCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u ||
        payload.layer_id == 0u ||
        payload.frame_index < 0 ||
        payload.drawing_id == AnimationAPP::kInvalidDrawingId) {
        SetLastError(std::string(context) + ": invalid composition id, layer id, frame index, or payload id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->createFrameReference(
            payload.composition_id,
            payload.layer_id,
            AnimationAPP::FrameTime{payload.frame_index},
            payload.drawing_id)) {
        SetLastError(std::string(context) + ": renderer failed to create frame reference");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyOnionSkinSettingsCommand(
    AnimationAPP::Renderer* renderer,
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

    if (!renderer->setOnionSkinSettings(payload.composition_id, settings)) {
        SetLastError(std::string(context) + ": renderer failed to set onion skin settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyPaintLayerExposureOptionsCommand(
    AnimationAPP::Renderer* renderer,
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
        ValidatePaintLayerExposureOptionsParams(&params, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    if (!renderer->setPaintLayerExposureOptions(
            params.composition_id,
            params.layer_id,
            ToExposureCreationMode(params.creation_mode),
            params.fixed_exposure_length,
            ToPrePostBehavior(params.pre_behavior),
            ToPrePostBehavior(params.post_behavior))) {
        SetLastError(std::string(context) + ": renderer failed to set exposure options");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterExposureFrameRangeCommand(
    AnimationAPP::Renderer* renderer,
    const ExposureFrameRangeCommandPayloadV1& payload,
    const char* context) {
    EngineExposureFrameRangeParams params =
        engine_exposure_frame_range_params_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.original_start_frame = payload.original_start_frame;
    params.start_frame = payload.start_frame;
    params.end_frame_exclusive = payload.end_frame_exclusive;
    const EngineStatus validation = ValidateExposureFrameRangeParams(&params, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!renderer->setRasterExposureFrameRange(
            params.composition_id,
            params.layer_id,
            params.original_start_frame,
            frame_range)) {
        SetLastError(std::string(context) + ": renderer rejected exposure frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterCelBatchEditCommand(
    AnimationAPP::Renderer* renderer,
    const RasterCelBatchEditCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u ||
        payload.span_count == 0u ||
        payload.span_count > kMaxRasterCelEditSpans) {
        SetLastError(std::string(context) + ": invalid composition id or span count");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    AnimationAPP::RasterCelEditOperation operation;
    switch (payload.operation) {
        case 0u:
            operation = AnimationAPP::RasterCelEditOperation::Move;
            break;
        case 1u:
            operation = AnimationAPP::RasterCelEditOperation::PasteReference;
            break;
        case 2u:
            operation = AnimationAPP::RasterCelEditOperation::Delete;
            break;
        default:
            SetLastError(std::string(context) + ": unsupported cel edit operation");
            return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    std::array<AnimationAPP::RasterCelEditSpan, kMaxRasterCelEditSpans> spans{};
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
        if ((operation == AnimationAPP::RasterCelEditOperation::Move ||
             operation == AnimationAPP::RasterCelEditOperation::PasteReference) &&
            input.target_layer_id == 0u) {
            SetLastError(std::string(context) + ": target layer id is required");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        spans[index] = AnimationAPP::RasterCelEditSpan{
            input.source_layer_id,
            input.source_start_frame,
            input.source_length,
            input.drawing_id,
            input.target_layer_id,
            input.target_start_frame,
            input.target_length,
        };
    }

    if (!renderer->batchEditRasterExposures(
            payload.composition_id,
            operation,
            spans.data(),
            payload.span_count)) {
        SetLastError(std::string(context) + ": renderer rejected cel edit");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRenameLayerCommand(
    AnimationAPP::Renderer* renderer,
    const LayerNameCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!HasNonWhitespaceText(payload.name.c_str())) {
        SetLastError(std::string(context) + ": name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->renameLayer(
            payload.composition_id,
            payload.layer_id,
            payload.name.c_str())) {
        SetLastError(std::string(context) + ": renderer failed to rename layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerLabelSlotCommand(
    AnimationAPP::Renderer* renderer,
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
    if (!renderer->setLayerLabelSlot(
            payload.composition_id,
            payload.layer_id,
            payload.label_slot)) {
        SetLastError(std::string(context) + ": renderer failed to set label slot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerVisibleCommand(
    AnimationAPP::Renderer* renderer,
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
    if (!renderer->setLayerVisible(
            payload.composition_id,
            payload.layer_id,
            payload.visible != 0u)) {
        SetLastError(std::string(context) + ": renderer failed to set visibility");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerFrameRangeCommand(
    AnimationAPP::Renderer* renderer,
    const LayerFrameRangeCommandPayloadV1& payload,
    const char* context) {
    EngineLayerFrameRangeParams params = engine_layer_frame_range_params_defaults_v1();
    params.composition_id = payload.composition_id;
    params.layer_id = payload.layer_id;
    params.start_frame = payload.start_frame;
    params.end_frame_exclusive = payload.end_frame_exclusive;
    const EngineStatus validation = ValidateLayerFrameRangeParams(&params, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!renderer->setLayerFrameRange(
            params.composition_id,
            params.layer_id,
            frame_range)) {
        SetLastError(std::string(context) + ": renderer rejected layer frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyLayerPropertiesCommand(
    AnimationAPP::Renderer* renderer,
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
    if (!renderer->setLayerProperties(
            payload.composition_id,
            payload.layer_id,
            transform,
            clamped_opacity)) {
        SetLastError(std::string(context) + ": renderer rejected layer properties");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteLayerCommand(
    AnimationAPP::Renderer* renderer,
    const LayerIdCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->deleteLayer(payload.composition_id, payload.layer_id)) {
        SetLastError(std::string(context) + ": renderer failed to delete layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteLayerForUndoCommand(
    AnimationAPP::Renderer* renderer,
    const LayerIdCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_snapshot) {
    if (payload.composition_id == 0u || payload.layer_id == 0u || !out_snapshot) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->deleteLayerForUndo(
            payload.composition_id,
            payload.layer_id,
            out_snapshot)) {
        SetLastError(std::string(context) + ": renderer failed to delete layer for undo");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyDeleteCompositionForUndoCommand(
    AnimationAPP::Renderer* renderer,
    const CompositionIdCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_snapshot) {
    if (payload.composition_id == 0u || !out_snapshot) {
        SetLastError(std::string(context) + ": invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->deleteCompositionForUndo(payload.composition_id, out_snapshot)) {
        SetLastError(std::string(context) + ": renderer failed to delete composition for undo");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyFrameCommandForUndo(
    AnimationAPP::Renderer* renderer,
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
    switch (type) {
        case ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO:
            ok = renderer->createBlankFrameForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_INSERT_HOLD_FRAME_FOR_UNDO:
            ok = renderer->insertHoldFrameForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_CLEAR_EXPOSURE_FOR_UNDO:
            ok = renderer->clearExposureForUndo(
                payload.composition_id,
                payload.layer_id,
                frame,
                out_snapshot_pair);
            break;
        case ENGINE_COMMAND_DUPLICATE_DRAWING_FOR_UNDO:
            ok = renderer->duplicateDrawingForUndo(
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
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterExposureFrameRangeForUndoCommand(
    AnimationAPP::Renderer* renderer,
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
    const EngineStatus validation = ValidateExposureFrameRangeParams(&params, context);
    if (validation != ENGINE_STATUS_OK) {
        return validation;
    }
    AnimationAPP::FrameRange frame_range;
    frame_range.start_frame = params.start_frame;
    frame_range.end_frame_exclusive = params.end_frame_exclusive;
    if (!renderer->setRasterExposureFrameRangeForUndo(
            params.composition_id,
            params.layer_id,
            params.original_start_frame,
            frame_range,
            out_token)) {
        SetLastError(std::string(context) + ": renderer rejected exposure frame range");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyRasterCelBatchEditForUndoCommand(
    AnimationAPP::Renderer* renderer,
    const RasterCelBatchEditCommandPayloadV1& payload,
    const char* context,
    std::vector<std::uint8_t>* out_token) {
    if (!out_token) {
        SetLastError(std::string(context) + ": null undo token output");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (payload.composition_id == 0u ||
        payload.span_count == 0u ||
        payload.span_count > kMaxRasterCelEditSpans) {
        SetLastError(std::string(context) + ": invalid composition id or span count");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    AnimationAPP::RasterCelEditOperation operation;
    switch (payload.operation) {
        case 0u:
            operation = AnimationAPP::RasterCelEditOperation::Move;
            break;
        case 1u:
            operation = AnimationAPP::RasterCelEditOperation::PasteReference;
            break;
        case 2u:
            operation = AnimationAPP::RasterCelEditOperation::Delete;
            break;
        default:
            SetLastError(std::string(context) + ": unsupported cel edit operation");
            return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    std::array<AnimationAPP::RasterCelEditSpan, kMaxRasterCelEditSpans> spans{};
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
        if ((operation == AnimationAPP::RasterCelEditOperation::Move ||
             operation == AnimationAPP::RasterCelEditOperation::PasteReference) &&
            input.target_layer_id == 0u) {
            SetLastError(std::string(context) + ": target layer id is required");
            return ENGINE_STATUS_INVALID_ARGUMENT;
        }
        spans[index] = AnimationAPP::RasterCelEditSpan{
            input.source_layer_id,
            input.source_start_frame,
            input.source_length,
            input.drawing_id,
            input.target_layer_id,
            input.target_start_frame,
            input.target_length,
        };
    }

    if (!renderer->batchEditRasterExposuresForUndo(
            payload.composition_id,
            operation,
            spans.data(),
            payload.span_count,
            out_token)) {
        SetLastError(std::string(context) + ": renderer rejected cel edit");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus ApplyMoveLayerCommand(
    AnimationAPP::Renderer* renderer,
    const LayerMoveCommandPayloadV1& payload,
    const char* context) {
    if (payload.composition_id == 0u || payload.layer_id == 0u) {
        SetLastError(std::string(context) + ": invalid composition or layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->moveLayer(
            payload.composition_id,
            payload.layer_id,
            payload.before_layer_id)) {
        SetLastError(std::string(context) + ": renderer failed to move layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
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
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(false);
    std::uint8_t* pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if (!pixels) {
        return false;
    }
    out_response->name = FileStemFromPath(path);
    out_response->width = static_cast<std::uint32_t>(width);
    out_response->height = static_cast<std::uint32_t>(height);
    out_response->layer_count = 1u;
    out_response->preview_frame_count = 1u;
    out_response->selection_mode = static_cast<std::uint32_t>(
        AnimationAPP::LayerSelectionMode::Random);
    out_response->frames.push_back(MakePreviewFrame(
        pixels,
        width,
        height,
        4,
        static_cast<int>(request.output_size)));
    stbi_image_free(pixels);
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
                   extension == ".abtt";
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
    const std::string path = AnimationAPP::AssetResolver::instance().resolve(request.uri);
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
    if (extension == ".gih" || extension == ".abtt") {
        return BuildAnimatedAssetPreview(request, path, out_response);
    }
    return BuildStaticAssetPreview(request, path, out_response);
}

EngineResponse HandleEngineCommand(AnimationAPP::Renderer* renderer, const EngineCommandType type, const std::uint8_t* payload, const size_t payload_size) {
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
            const AnimationAPP::BrushSettings* settings = renderer->getBrushSettings();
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

            response.statusCode = renderer->applyBrushSettings(settings);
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
            if (!renderer->loadBrushPreset(preset_name)) {
                response.statusCode = 3;
                SetLastError("engine_post_command: failed to load brush preset");
                return response;
            }

            const AnimationAPP::BrushSettings* settings = renderer->getBrushSettings();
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
                status = ApplyFrameCommand(renderer, frame_payload, type, context);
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
                    renderer,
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
                    renderer,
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
                    renderer,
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
                    renderer,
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
                    renderer,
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
                !renderer->deleteRasterPayloadReferences(payload_value.drawing_id)) {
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
            if (!renderer->getRasterPayloadLibrary(&payloads)) {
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
            if (!renderer->deleteUnusedRasterPayloads()) {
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
                status = ApplyRenameLayerCommand(renderer, name_payload, context);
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
                status = ApplyLayerLabelSlotCommand(renderer, label_payload, context);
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
                status = ApplyLayerVisibleCommand(renderer, visible_payload, context);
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
                status = ApplyLayerFrameRangeCommand(renderer, range_payload, context);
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
                    renderer,
                    properties_payload,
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
                status = ApplyDeleteLayerCommand(renderer, layer_payload, context);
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
                    renderer,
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
                    renderer,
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
                if (!renderer->restoreUndoSnapshot(snapshot)) {
                    SetLastError(std::string(context) + ": renderer failed to restore snapshot");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    ClearLastError();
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
                    renderer,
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
                    renderer,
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
                    renderer,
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
                    ? renderer->restoreUndoSnapshotPairBefore(snapshot_pair)
                    : renderer->restoreUndoSnapshotPairAfter(snapshot_pair);
                if (!restored) {
                    SetLastError(std::string(context) + ": renderer failed to restore frame snapshot");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    ClearLastError();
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
                if (!renderer->releaseNativeUndoToken(token)) {
                    SetLastError(std::string(context) + ": renderer failed to release token");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    ClearLastError();
                }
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
            } else if (!renderer->consumeBrushStrokeUndoSnapshot(&snapshot)) {
                SetLastError(std::string(context) + ": renderer failed to consume stroke snapshot");
                status = ENGINE_STATUS_ENGINE_FAILURE;
            } else {
                ClearLastError();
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
                    ? renderer->undoBrushStroke(snapshot)
                    : renderer->redoBrushStroke(snapshot);
                if (!restored) {
                    SetLastError(std::string(context) + ": renderer failed to restore brush stroke");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    ClearLastError();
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
                if (!renderer->releaseBrushStrokeUndoSnapshot(snapshot)) {
                    SetLastError(std::string(context) + ": renderer failed to release brush stroke");
                    status = ENGINE_STATUS_ENGINE_FAILURE;
                } else {
                    ClearLastError();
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
                status = ApplyMoveLayerCommand(renderer, move_payload, context);
            }
            response.statusCode = static_cast<int>(status);
            return response;
        }
        default:
            response.statusCode = -1;
            SetLastError("engine_post_command: unknown command type");
            return response;
    }
}

} // namespace

extern "C" {

void* engine_create(const EngineInitParams* params) {
    if (!params) {
        SetLastError("engine_create: null init params");
        return nullptr;
    }
    if (!IsPresentationSizeAllowed(params->viewport_width, params->viewport_height)) {
        SetLastError("engine_create: presentation size exceeds 67M pixel budget");
        return nullptr;
    }

    if (params->log_callback)
        AnimationAPP::setLogCallback(params->log_callback);

    AnimationAPP::Utilities::setBasePaths(
        params->assets_path ? params->assets_path : "assets/",
        params->docs_path   ? params->docs_path   : "");

    AnimationAPP::Renderer* renderer = new AnimationAPP::Renderer();

    if (!renderer->initEngine(params)) {
        delete renderer;
        SetLastError("engine_create: renderer initialization failed");
        return nullptr;
    }
    ClearLastError();

    ENGINE_LOG("engine_create: OK (%dx%d)", params->viewport_width, params->viewport_height);
    return renderer;
}

void engine_destroy(void* handle) {
    if (!handle) return;
    static_cast<AnimationAPP::Renderer*>(handle)->shutdown();
    delete static_cast<AnimationAPP::Renderer*>(handle);
}

EngineStatus engine_resize(void* handle, int width, int height) {
    return engine_resize_split(
        handle,
        width,
        height,
        width,
        height,
        0.0f,
        0.0f,
        1.0f,
        1.0f);
}

EngineStatus engine_resize_split(
    void* handle,
    int canvas_width,
    int canvas_height,
    int overlay_width,
    int overlay_height,
    float overlay_canvas_origin_x,
    float overlay_canvas_origin_y,
    float overlay_scale_x,
    float overlay_scale_y) {
    if (!handle) {
        SetLastError("engine_resize_split: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (canvas_width <= 0 || canvas_height <= 0 ||
        overlay_width <= 0 || overlay_height <= 0) {
        SetLastError("engine_resize_split: dimensions must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!IsPresentationSizeAllowed(canvas_width, canvas_height) ||
        !IsPresentationSizeAllowed(overlay_width, overlay_height)) {
        SetLastError(
            "engine_resize_split: presentation size exceeds 67M pixel budget");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_resize_split: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    renderer->setViewportLayers(
        0,
        0,
        canvas_width,
        canvas_height,
        overlay_width,
        overlay_height,
        overlay_canvas_origin_x,
        overlay_canvas_origin_y,
        overlay_scale_x,
        overlay_scale_y);
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_viewport_camera_state(
    void* handle,
    const EngineViewportCameraState* state) {
    if (!handle) {
        SetLastError("engine_set_viewport_camera_state: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus validation_status = ValidateViewportCameraState(
        state, "engine_set_viewport_camera_state");
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_set_viewport_camera_state: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!renderer->setViewportCameraState(*state)) {
        SetLastError("engine_set_viewport_camera_state: renderer rejected camera state");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_viewport_camera_snapshot(
    void* handle,
    EngineViewportCameraSnapshot* out_snapshot) {
    if (!handle) {
        SetLastError("engine_get_viewport_camera_snapshot: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_snapshot) {
        SetLastError("engine_get_viewport_camera_snapshot: null output snapshot");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->struct_size < sizeof(EngineViewportCameraSnapshot)) {
        SetLastError("engine_get_viewport_camera_snapshot: unsupported snapshot struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->version != ENGINE_VIEWPORT_CAMERA_SNAPSHOT_VERSION_1) {
        SetLastError("engine_get_viewport_camera_snapshot: unsupported snapshot version");
        return ENGINE_STATUS_UNSUPPORTED;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_get_viewport_camera_snapshot: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!renderer->getViewportCameraSnapshot(out_snapshot)) {
        SetLastError("engine_get_viewport_camera_snapshot: renderer failed to produce snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_read_pixels(void* handle, void* dst, int stride) {
    if (!handle) return;
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer || !dst) return;
    renderer->readPixels(dst, stride);
}

EngineFrameInfo engine_render_frame(void* handle, uint64_t frame_id, void* dst, int stride) {
    EngineFrameInfo info{};
    if (!handle || !dst) return info;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return info;

    info.width = renderer->getViewportWidth();
    info.height = renderer->getViewportHeight();
    info.composition_id = renderer->activeCompositionId();
    info.frame_index = renderer->activeFrameIndex();

    if (!renderer->hasActiveProject()) {
        return info;
    }

    const bool shouldRender = (frame_id == 0) || renderer->needsContinuousRendering();
    if (shouldRender && AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame render frame_id=%llu output=%dx%d",
            static_cast<unsigned long long>(frame_id),
            info.width,
            info.height);
    }

    if (!shouldRender) return info;

    const auto render_start = std::chrono::steady_clock::now();
    const AnimationAPP::RenderFrameResult render_result =
        renderer->renderFrame(frame_id == 0);
    const auto render_end = std::chrono::steady_clock::now();
    if (render_result == AnimationAPP::RenderFrameResult::kUnchanged) {
        return info;
    }
    if (render_result == AnimationAPP::RenderFrameResult::kFailed) {
        SetLastError("engine_render_frame: renderer failed to render frame");
        return info;
    }
    const bool canvas_rendered =
        render_result == AnimationAPP::RenderFrameResult::kRendered;
    const bool overlay_rendered =
        render_result == AnimationAPP::RenderFrameResult::kRendered ||
        render_result == AnimationAPP::RenderFrameResult::kOverlayRendered;
    const auto readback_start = std::chrono::steady_clock::now();
    if (canvas_rendered || overlay_rendered) {
        renderer->readPixels(dst, stride);
    }
    if (overlay_rendered) {
        const int width = info.width;
        const int height = info.height;
        const int row_bytes = (stride > 0) ? stride : width * 4;
        if (width > 0 && height > 0 && row_bytes >= width * 4) {
            const int overlay_width = renderer->getOverlayWidth();
            const int overlay_height = renderer->getOverlayHeight();
            if (overlay_width == width && overlay_height == height) {
                std::vector<std::uint8_t> overlay_pixels(
                    static_cast<std::size_t>(row_bytes) * static_cast<std::size_t>(height),
                    0u);
                renderer->readOverlayPixels(overlay_pixels.data(), row_bytes);
                alpha_over_rgba8(
                    static_cast<std::uint8_t*>(dst),
                    overlay_pixels.data(),
                    width,
                    height,
                    row_bytes);
            }
        }
    }
    const auto readback_end = std::chrono::steady_clock::now();
    info.render_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            render_end - render_start)
            .count());
    info.readback_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            readback_end - readback_start)
            .count());
    info.composition_id = renderer->activeCompositionId();
    info.frame_index = renderer->activeFrameIndex();

    info.rendered = 1;
    info.canvas_rendered = canvas_rendered ? 1 : 0;
    info.overlay_rendered = overlay_rendered ? 1 : 0;
    if (AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame rendered frame_id=%llu readback_us=%llu",
            static_cast<unsigned long long>(frame_id),
            static_cast<unsigned long long>(info.readback_time_us));
        AnimationAPP::render_debug_log_gl_errors("engine_render_frame");
    }

    return info;
}

EngineFrameInfo engine_render_frame_split(
    void* handle,
    uint64_t frame_id,
    void* canvas_dst,
    int canvas_stride,
    void* overlay_dst,
    int overlay_stride) {
    EngineFrameInfo info{};
    if (!handle || !canvas_dst || !overlay_dst) return info;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return info;

    info.width = renderer->getViewportWidth();
    info.height = renderer->getViewportHeight();
    info.composition_id = renderer->activeCompositionId();
    info.frame_index = renderer->activeFrameIndex();

    if (!renderer->hasActiveProject()) {
        return info;
    }

    const bool shouldRender = (frame_id == 0) || renderer->needsContinuousRendering();
    if (!shouldRender) return info;

    const auto render_start = std::chrono::steady_clock::now();
    const AnimationAPP::RenderFrameResult render_result =
        renderer->renderFrame(frame_id == 0);
    const auto render_end = std::chrono::steady_clock::now();
    if (render_result == AnimationAPP::RenderFrameResult::kUnchanged) {
        return info;
    }
    if (render_result == AnimationAPP::RenderFrameResult::kFailed) {
        SetLastError("engine_render_frame_split: renderer failed to render frame");
        return info;
    }

    const bool canvas_rendered =
        render_result == AnimationAPP::RenderFrameResult::kRendered;
    const bool overlay_rendered =
        render_result == AnimationAPP::RenderFrameResult::kRendered ||
        render_result == AnimationAPP::RenderFrameResult::kOverlayRendered;

    const auto readback_start = std::chrono::steady_clock::now();
    if (canvas_rendered) {
        renderer->readPixels(canvas_dst, canvas_stride);
    }
    if (overlay_rendered) {
        renderer->readOverlayPixels(overlay_dst, overlay_stride);
    }
    const auto readback_end = std::chrono::steady_clock::now();
    info.render_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            render_end - render_start)
            .count());
    info.readback_time_us = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(
            readback_end - readback_start)
            .count());
    info.composition_id = renderer->activeCompositionId();
    info.frame_index = renderer->activeFrameIndex();
    info.rendered = 1;
    info.canvas_rendered = canvas_rendered ? 1 : 0;
    info.overlay_rendered = overlay_rendered ? 1 : 0;

    if (AnimationAPP::render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] engine_render_frame_split rendered frame_id=%llu readback_us=%llu canvas=%dx%d overlay=%dx%d",
            static_cast<unsigned long long>(frame_id),
            static_cast<unsigned long long>(info.readback_time_us),
            info.width,
            info.height,
            renderer->getOverlayWidth(),
            renderer->getOverlayHeight());
        AnimationAPP::render_debug_log_gl_errors("engine_render_frame_split");
    }

    return info;
}

EngineStatus engine_render_thumbnail_rgba8(
    void* handle,
    const EngineThumbnailRequest* request,
    void* dst,
    size_t dst_size,
    EngineThumbnailResult* out_result) {
    if (!handle) {
        SetLastError("engine_render_thumbnail_rgba8: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!request || !dst || !out_result) {
        SetLastError("engine_render_thumbnail_rgba8: null argument");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (request->struct_size != sizeof(EngineThumbnailRequest) ||
        request->version != ENGINE_THUMBNAIL_REQUEST_VERSION_1) {
        SetLastError("engine_render_thumbnail_rgba8: unsupported request version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (request->source_kind > ENGINE_THUMBNAIL_SOURCE_COMPOSITION ||
        request->crop_mode > ENGINE_THUMBNAIL_CROP_FULL_FRAME ||
        request->output_size == 0u ||
        request->output_size > 1024u) {
        SetLastError("engine_render_thumbnail_rgba8: invalid request");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const size_t required_size =
        static_cast<size_t>(request->output_size) *
        static_cast<size_t>(request->output_size) * 4u;
    if (dst_size < required_size) {
        SetLastError("engine_render_thumbnail_rgba8: output buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_render_thumbnail_rgba8: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!renderer->renderThumbnailRgba8(
            *request,
            static_cast<std::uint8_t*>(dst),
            dst_size,
            out_result)) {
        SetLastError("engine_render_thumbnail_rgba8: renderer failed to build thumbnail");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_post_movement(void* handle, const EnginePointerEvent* event) {
    if (!handle) {
        SetLastError("engine_post_movement: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    const EngineStatus pointer_status =
        ValidatePointerEvent(event, "engine_post_movement");
    if (pointer_status != ENGINE_STATUS_OK) {
        return pointer_status;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_post_movement: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    if (!renderer->handlePointer(*event)) {
        SetLastError("engine_post_movement: failed to route pointer event to active raster layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_decode_input_batch_v2(
    const uint8_t* payload,
    size_t payload_size,
    EngineInputBatchViewV2* out_view) {
    const EngineStatus status = DecodeInputBatchV2(
        payload, payload_size, out_view, "engine_decode_input_batch_v2");
    if (status == ENGINE_STATUS_OK) {
        ClearLastError();
    }
    return status;
}

void engine_post_key(void* handle, const EngineKeyEvent* event) {
    if (!handle || !event) return;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) return;

    //renderer->handleKey(*event); //TODO
}

EngineStatus engine_save(void* handle, const char* path) {
    return engine_save_project(handle, path);
}

EngineStatus engine_load(void* handle, const char* path) {
    return engine_load_project(handle, path);
}

EngineStatus engine_create_project(void* handle, const EngineCompositionSettingsParams* params) {
    if (!handle) {
        SetLastError("engine_create_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_create_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    AnimationAPP::CompositionCreateParams settings;
    const EngineStatus validation_status = ValidateCompositionSettingsParams(
        params,
        &settings,
        "engine_create_project",
        false);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    if (!renderer->createProject(settings)) {
        SetLastError("engine_create_project: renderer failed to create project");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_project_snapshot(
    void* handle,
    EngineProjectSnapshot* out_snapshot,
    EngineCompositionSummary* out_compositions,
    uint32_t composition_capacity) {
    if (!handle) {
        SetLastError("engine_get_project_snapshot: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_snapshot) {
        SetLastError("engine_get_project_snapshot: null output snapshot");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->struct_size < sizeof(EngineProjectSnapshot)) {
        SetLastError("engine_get_project_snapshot: unsupported snapshot struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_snapshot->version != ENGINE_PROJECT_SNAPSHOT_VERSION_1) {
        SetLastError("engine_get_project_snapshot: unsupported snapshot version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_compositions && composition_capacity != 0u) {
        SetLastError("engine_get_project_snapshot: composition buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    EngineProjectSnapshot count_snapshot =
        engine_project_snapshot_defaults_v1();
    if (!renderer->getProjectSnapshot(&count_snapshot, nullptr, 0u)) {
        SetLastError("engine_get_project_snapshot: renderer failed to query project snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_compositions &&
        composition_capacity < count_snapshot.composition_count) {
        *out_snapshot = count_snapshot;
        SetLastError("engine_get_project_snapshot: composition buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->getProjectSnapshot(
            out_snapshot,
            out_compositions,
            composition_capacity)) {
        SetLastError("engine_get_project_snapshot: renderer failed to write project snapshot");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_save_project(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_save_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_save_project: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_save_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!renderer->saveProjectToFile(path)) {
        SetLastError(std::string("engine_save_project: failed to save project to '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_load_project(void* handle, const char* path) {
    if (!handle) {
        SetLastError("engine_load_project: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_load_project: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_load_project: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!renderer->loadProjectFromFile(path)) {
        SetLastError(std::string("engine_load_project: failed to load project from '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_import_image(void* handle, const char* path, uint32_t flags) {
    if (!handle) {
        SetLastError("engine_import_image: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!path || !*path) {
        SetLastError("engine_import_image: empty path");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    constexpr uint32_t kSupportedFlags = ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS;
    if ((flags & ~kSupportedFlags) != 0u) {
        SetLastError("engine_import_image: unsupported flags");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_import_image: invalid renderer handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    const bool fit_to_layer_bounds =
        (flags & ENGINE_IMPORT_IMAGE_FLAG_FIT_TO_LAYER_BOUNDS) != 0u;
    if (!renderer->importImageToActiveRasterLayer(path, fit_to_layer_bounds)) {
        SetLastError(
            std::string("engine_import_image: failed to import image '") + path + "'");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_composition(
    void* handle,
    const EngineCompositionSettingsParams* params,
    uint32_t* out_composition_id) {
    if (!handle) {
        SetLastError("engine_create_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_composition_id) {
        SetLastError("engine_create_composition: null output composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_composition_id = 0u;

    AnimationAPP::CompositionCreateParams native_params;
    const EngineStatus validation_status = ValidateCompositionSettingsParams(
        params,
        &native_params,
        "engine_create_composition",
        false);
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->createComposition(native_params, out_composition_id)) {
        SetLastError("engine_create_composition: renderer failed to create composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_update_composition_settings(
    void* handle,
    const EngineCompositionSettingsParams* params) {
    if (!handle) {
        SetLastError("engine_update_composition_settings: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }

    AnimationAPP::CompositionCreateParams native_params;
    const EngineStatus validation_status = ValidateCompositionSettingsParams(
        params,
        &native_params,
        "engine_update_composition_settings");
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->updateCompositionSettings(
            params->composition_id,
            native_params)) {
        SetLastError("engine_update_composition_settings: renderer failed to update composition settings");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_rename_composition(
    void* handle,
    uint32_t composition_id,
    const char* name) {
    if (!handle) {
        SetLastError("engine_rename_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_rename_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!HasNonWhitespaceText(name)) {
        SetLastError("engine_rename_composition: name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->renameComposition(composition_id, name)) {
        SetLastError("engine_rename_composition: renderer failed to rename composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_delete_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_delete_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_delete_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->deleteComposition(composition_id)) {
        SetLastError("engine_delete_composition: renderer failed to delete composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_default_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_set_default_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_default_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->setDefaultComposition(composition_id)) {
        SetLastError("engine_set_default_composition: renderer failed to set default composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_raster_layer(
    void* handle,
    const EngineLayerCreateParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_create_raster_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_create_raster_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status = ValidateLayerCreateParams(
        params,
        "engine_create_raster_layer");
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }
    if (params->source_composition_id != 0u) {
        SetLastError("engine_create_raster_layer: source_composition_id must be zero");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->createRasterLayer(
            params->composition_id,
            ToExposureCreationMode(params->creation_mode),
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_raster_layer: renderer failed to create raster layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_create_composition_layer(
    void* handle,
    const EngineLayerCreateParams* params,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_create_composition_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (!out_layer_id) {
        SetLastError("engine_create_composition_layer: null output layer id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_layer_id = 0u;

    const EngineStatus validation_status = ValidateLayerCreateParams(
        params,
        "engine_create_composition_layer");
    if (validation_status != ENGINE_STATUS_OK) {
        return validation_status;
    }
    if (params->source_composition_id == 0u) {
        SetLastError("engine_create_composition_layer: source_composition_id must be > 0");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->createCompositionLayer(
            params->composition_id,
            params->source_composition_id,
            params->label_slot,
            out_layer_id)) {
        SetLastError("engine_create_composition_layer: renderer failed to create composition layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_precompose_layers(
    void* handle,
    uint32_t composition_id,
    const uint32_t* layer_ids,
    uint32_t layer_count,
    const char* name,
    uint32_t label_slot,
    uint32_t* out_composition_id,
    uint32_t* out_layer_id) {
    if (!handle) {
        SetLastError("engine_precompose_layers: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || !layer_ids || layer_count < 2u) {
        SetLastError("engine_precompose_layers: invalid composition or layer ids");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!HasNonWhitespaceText(name)) {
        SetLastError("engine_precompose_layers: name must contain non-whitespace text");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (label_slot > 16u) {
        SetLastError("engine_precompose_layers: label_slot must be between 0 and 16");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    const std::string composition_name(name);
    if (!out_composition_id || !out_layer_id) {
        SetLastError("engine_precompose_layers: null output id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    *out_composition_id = 0u;
    *out_layer_id = 0u;

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->precomposeLayers(
            composition_id,
            layer_ids,
            layer_count,
            composition_name,
            label_slot,
            out_composition_id,
            out_layer_id)) {
        SetLastError("engine_precompose_layers: renderer failed to precompose layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_composition(
    void* handle,
    uint32_t composition_id) {
    if (!handle) {
        SetLastError("engine_set_active_composition: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_active_composition: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->setActiveComposition(composition_id)) {
        SetLastError("engine_set_active_composition: renderer failed to set active composition");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_layer(
    void* handle,
    uint32_t composition_id,
    uint32_t layer_id) {
    if (!handle) {
        SetLastError("engine_set_active_layer: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_set_active_layer: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->setActiveLayer(composition_id, layer_id)) {
        SetLastError("engine_set_active_layer: renderer failed to set active layer");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    renderer->requestFrame();
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_set_active_frame(
    void* handle,
    uint32_t composition_id,
    int64_t frame_index) {
    if (!handle) {
        SetLastError("engine_set_active_frame: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u || frame_index < 0) {
        SetLastError("engine_set_active_frame: invalid composition id or frame index");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer->setActiveFrame(
            composition_id,
            AnimationAPP::FrameTime{frame_index})) {
        SetLastError("engine_set_active_frame: renderer failed to set active frame");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_composition_layers(
    void* handle,
    uint32_t composition_id,
    EngineCompositionLayerList* out_list,
    EngineLayerSummary* out_layers,
    uint32_t layer_capacity) {
    if (!handle) {
        SetLastError("engine_get_composition_layers: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_get_composition_layers: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_list) {
        SetLastError("engine_get_composition_layers: null output list");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->struct_size < sizeof(EngineCompositionLayerList)) {
        SetLastError("engine_get_composition_layers: unsupported list struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_list->version != ENGINE_COMPOSITION_LAYER_LIST_VERSION_1) {
        SetLastError("engine_get_composition_layers: unsupported list version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_layers && layer_capacity != 0u) {
        SetLastError("engine_get_composition_layers: layer buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    EngineCompositionLayerList count_list =
        engine_composition_layer_list_defaults_v1();
    if (!renderer->getCompositionLayers(
            composition_id,
            &count_list,
            nullptr,
            0u)) {
        SetLastError("engine_get_composition_layers: renderer failed to query layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_layers && layer_capacity < count_list.layer_count) {
        *out_list = count_list;
        SetLastError("engine_get_composition_layers: layer buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->getCompositionLayers(
            composition_id,
            out_list,
            out_layers,
            layer_capacity)) {
        SetLastError("engine_get_composition_layers: renderer failed to write layers");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

EngineStatus engine_get_composition_timeline(
    void* handle,
    uint32_t composition_id,
    EngineCompositionTimeline* out_timeline,
    EngineRasterLayerTimeline* out_layers,
    uint32_t layer_capacity,
    EngineExposureSpanSummary* out_exposures,
    uint32_t exposure_capacity) {
    if (!handle) {
        SetLastError("engine_get_composition_timeline: null engine handle");
        return ENGINE_STATUS_INVALID_HANDLE;
    }
    if (composition_id == 0u) {
        SetLastError("engine_get_composition_timeline: invalid composition id");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_timeline) {
        SetLastError("engine_get_composition_timeline: null output timeline");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_timeline->struct_size < sizeof(EngineCompositionTimeline)) {
        SetLastError("engine_get_composition_timeline: unsupported timeline struct_size");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_timeline->version != ENGINE_COMPOSITION_TIMELINE_VERSION_1) {
        SetLastError("engine_get_composition_timeline: unsupported timeline version");
        return ENGINE_STATUS_UNSUPPORTED;
    }
    if (!out_layers && layer_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: layer buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!out_exposures && exposure_capacity != 0u) {
        SetLastError("engine_get_composition_timeline: exposure buffer missing");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    EngineCompositionTimeline count_timeline =
        engine_composition_timeline_defaults_v1();
    if (!renderer->getCompositionTimeline(
            composition_id,
            &count_timeline,
            nullptr,
            0u,
            nullptr,
            0u)) {
        SetLastError("engine_get_composition_timeline: renderer failed to query timeline");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    if (out_layers && layer_capacity < count_timeline.raster_layer_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: layer buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (out_exposures && exposure_capacity < count_timeline.exposure_count) {
        *out_timeline = count_timeline;
        SetLastError("engine_get_composition_timeline: exposure buffer too small");
        return ENGINE_STATUS_INVALID_ARGUMENT;
    }
    if (!renderer->getCompositionTimeline(
            composition_id,
            out_timeline,
            out_layers,
            layer_capacity,
            out_exposures,
            exposure_capacity)) {
        SetLastError("engine_get_composition_timeline: renderer failed to write timeline");
        return ENGINE_STATUS_ENGINE_FAILURE;
    }
    ClearLastError();
    return ENGINE_STATUS_OK;
}

void engine_set_log_callback(void (*callback)(int level, const char* msg)) {
    AnimationAPP::setLogCallback(callback);
}

void engine_log_message(int level, const char* message) {
    if (!message) {
        return;
    }
    AnimationAPP::engineLog(level, "%s", message);
}

EngineResponse engine_post_command(void* handle, const EngineCommandType type, const std::uint8_t* payload, size_t payload_size) {

    EngineResponse response{};
    response.statusCode = 1;
    
    if (!handle) {
        SetLastError("engine_post_command: null engine handle");
        return response;
    }
    if (payload_size > 0 && !payload) {
        SetLastError("engine_post_command: non-empty payload has null pointer");
        return response;
    }

    auto* renderer = static_cast<AnimationAPP::Renderer*>(handle);
    if (!renderer) {
        SetLastError("engine_post_command: invalid renderer handle");
        return response;
    }

    response = HandleEngineCommand(renderer, type, payload, payload_size);
    if (response.statusCode == 0) {
        ClearLastError();
    }
    return response;
}

void engine_release_command_response_payload(void) {
    std::vector<std::uint8_t>().swap(g_command_response_scratch);
}

const char* engine_last_error(void) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    return g_last_error.empty() ? nullptr : g_last_error.c_str();
}

size_t engine_last_error_copy(char* out_buffer, size_t out_buffer_size) {
    std::lock_guard<std::mutex> lock(g_last_error_mutex);
    const size_t needed = g_last_error.size();
    if (!out_buffer || out_buffer_size == 0) {
        return needed;
    }

    const size_t copy_len = (needed < out_buffer_size - 1) ? needed : (out_buffer_size - 1);
    std::memcpy(out_buffer, g_last_error.data(), copy_len);
    out_buffer[copy_len] = '\0';
    return needed;
}

} // extern "C"
