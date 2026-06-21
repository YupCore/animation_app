#ifdef _WIN32

#include "test_image_write.h"
#include "gl_test_fixture.h"

#include "brush_engine/brush.h"
#include "common/linear_rgba_image.h"
#include "common/raster_pixel_conversion.h"
#include "engine/engine_instance.h"
#include "engine_api.h"
#include "io/media/media_importer.h"
#include "io/project/project_io.h"
#include "io/project/raster_payload_runtime_bridge.h"
#include "io/project/project_runtime_payload_io.h"
#include "rendering/renderer.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/visual_transform.h"

#include <gtest/gtest.h>
#include <serializer.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <glm.hpp>

namespace {

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::string engine_assets_path() {
    std::string path = (engine_core_root() / "assets").string();
    std::replace(path.begin(), path.end(), '\\', '/');
    if (!path.empty() && path.back() != '/') {
        path.push_back('/');
    }
    return path;
}

std::string unique_docs_path() {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("animationapp_engine_command_" + std::to_string(stamp));
    std::filesystem::create_directories(path);
    std::string result = path.string();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

std::filesystem::path payload_sessions_root(const std::string& docs_base) {
    return std::filesystem::path(docs_base) /
        "AnimationAPP" /
        "sessions";
}

std::size_t count_payload_store_files(const std::string& docs_base) {
    const std::filesystem::path sessions_root = payload_sessions_root(docs_base);
    if (!std::filesystem::exists(sessions_root)) {
        return 0u;
    }

    std::size_t count = 0u;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(sessions_root)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        if (entry.path().extension() == ".arpayload") {
            ++count;
        }
    }
    return count;
}

std::size_t count_proxy_payload_sidecar_files(const std::string& docs_base) {
    const std::filesystem::path sessions_root = payload_sessions_root(docs_base);
    if (!std::filesystem::exists(sessions_root)) {
        return 0u;
    }

    std::size_t count = 0u;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(sessions_root)) {
        if (!entry.is_regular_file()) {
            continue;
        }
        const std::string name = entry.path().filename().string();
        if (name.find(".proxy_") != std::string::npos &&
            entry.path().extension() == ".arpayload") {
            ++count;
        }
    }
    return count;
}

struct RuntimeResidencySnapshot {
    std::size_t payload_count = 0u;
    std::size_t tiled_runtime_count = 0u;
    std::size_t workspace_count = 0u;
    std::size_t cold_store_backed_count = 0u;
    std::size_t fully_hydrated_count = 0u;
    std::uint32_t total_loaded_tiles = 0u;
};

RuntimeResidencySnapshot snapshot_runtime_residency(
    const AnimationAPP::RasterLayerRuntimeTable& runtimes) {
    RuntimeResidencySnapshot snapshot;
    const AnimationAPP::RasterLayerRuntimeLookup lookup = runtimes.lookup();
    if (!lookup.runtime_states) {
        return snapshot;
    }
    snapshot.payload_count = lookup.runtime_states->size();
    for (const AnimationAPP::RasterLayerRuntimeState& state : *lookup.runtime_states) {
        if (state.tiled_runtime) {
            ++snapshot.tiled_runtime_count;
        }
        if (state.paint_workspace) {
            ++snapshot.workspace_count;
        }
        if (state.has_cold_store_backing) {
            ++snapshot.cold_store_backed_count;
        }
        if (state.payload_fully_hydrated) {
            ++snapshot.fully_hydrated_count;
        }
        snapshot.total_loaded_tiles += state.loaded_tile_count;
    }
    return snapshot;
}

AnimationAPP::ImageRgba8 make_payload_image(
    int width,
    int height,
    std::uint8_t seed) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) *
                     static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)) *
                4u;
            image.pixels[index + 0u] =
                static_cast<std::uint8_t>(seed + x + y * 3);
            image.pixels[index + 1u] =
                static_cast<std::uint8_t>(seed + 0x10u + x * 5 + y);
            image.pixels[index + 2u] =
                static_cast<std::uint8_t>(seed + 0x20u + x * 7 + y * 11);
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

struct RasterSourceContext {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::vector<std::pair<AnimationAPP::DrawingId, AnimationAPP::ImageRgba8>>
        payload_images;
};

bool read_raster_payload(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    AnimationAPP::DrawingId drawing_id,
    AnimationAPP::RasterPayloadManifest* out_manifest,
    std::vector<AnimationAPP::RasterPayloadTilePixels>* out_tiles) {
    auto* context = static_cast<RasterSourceContext*>(user_context);
    if (!context || !out_manifest || !out_tiles ||
        context->composition_id != composition_id ||
        context->layer_id != layer_id) {
        return false;
    }
    for (const auto& payload : context->payload_images) {
        if (payload.first == drawing_id) {
            return AnimationAPP::build_raster_payload_tiles_from_image(
                drawing_id,
                payload.second,
                out_manifest,
                out_tiles);
        }
    }
    return false;
}

bool import_runtime_linear_rgba16_for_test(
    AnimationAPP::RasterLayerRuntimeState& runtime,
    const std::uint16_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    AnimationAPP::LinearRgba16Image linear_image;
    linear_image.width = width;
    linear_image.height = height;
    linear_image.pixels.assign(
        pixels,
        pixels + static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u);

    AnimationAPP::ImageRgba8 image;
    if (!AnimationAPP::linear_rgba16_to_image_rgba8(linear_image, &image)) {
        return false;
    }

    AnimationAPP::RasterPayloadManifest manifest;
    std::vector<AnimationAPP::RasterPayloadTilePixels> tiles;
    if (!AnimationAPP::build_raster_payload_tiles_from_image(
            runtime.drawing_id,
            image,
            &manifest,
            &tiles)) {
        return false;
    }

    return AnimationAPP::import_raster_runtime_payload_tiles_rgba8(
        runtime,
        manifest,
        tiles,
        /*sync_workspace=*/true);
}

AnimationAPP::ImageRgba8 make_solid_image(
    int width,
    int height,
    std::uint8_t r,
    std::uint8_t g,
    std::uint8_t b) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0u] = r;
            image.pixels[index + 1u] = g;
            image.pixels[index + 2u] = b;
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

bool write_png_file(
    const std::filesystem::path& file,
    const AnimationAPP::ImageRgba8& image) {
    std::vector<std::uint8_t> bytes;
    if (!AnimationAPP::write_image_rgba8_for_test(&bytes, image, "png")) {
        return false;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        return false;
    }
    out.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    out.close();
    return out.good();
}

template <typename TValue>
bool encode_payload(
    const TValue& value,
    std::vector<std::uint8_t>* out_payload,
    std::string* error) {
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_payload->assign(buffer.begin(), buffer.end());
        if (error) {
            error->clear();
        }
        return true;
    } catch (const std::exception& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

template <typename TValue>
bool decode_payload(
    const std::uint8_t* payload,
    std::size_t payload_size,
    TValue* out_value,
    std::string* error) {
    try {
        const auto* bytes = reinterpret_cast<const unsigned char*>(payload);
        zpp::serializer::memory_view_input_archive archive(bytes, payload_size);
        archive(*out_value);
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
    }
}

bool load_saved_project_document(
    const std::string& path,
    AnimationAPP::ProjectDocument* out_document) {
    return AnimationAPP::load_project_runtime_payloads(path, out_document, nullptr);
}

bool read_unexpected_raster_layer(
    void*,
    std::uint32_t,
    std::uint32_t,
    AnimationAPP::DrawingId,
    AnimationAPP::RasterPayloadManifest*,
    std::vector<AnimationAPP::RasterPayloadTilePixels>*) {
    return false;
}

EnginePointerEvent output_pointer_event(
    EnginePointerEventType type,
    float output_x,
    float output_y,
    std::uint32_t buttons = 0u) {
    EnginePointerEvent event = engine_pointer_event_v2_defaults();
    event.phase = static_cast<std::uint16_t>(type);
    event.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    event.coordinate_space = static_cast<std::uint16_t>(
        ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    event.x = output_x;
    event.y = output_y;
    event.buttons = buttons;
    return event;
}

EngineFrameInfo render_frame_until_published(
    void* handle,
    std::vector<std::uint8_t>& pixels) {
    EngineFrameInfo frame = engine_render_frame(handle, 0u, pixels.data(), 0);
    if (frame.presentation_published != 0) {
        return frame;
    }

    EngineFrameInfo published = engine_render_frame(handle, 1u, pixels.data(), 0);
    if (published.presentation_published != 0) {
        return published;
    }

    EngineFrameInfo last = engine_render_frame(handle, 1u, pixels.data(), 0);
    if (last.presentation_published != 0) {
        return last;
    }
    if (published.rendered != 0) {
        return published;
    }
    return frame;
}

struct EngineDefaultsCommandPayloadV2ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 0u;
    AnimationAPP::EngineDefaults::CompositionDefaults new_project_composition;
    std::array<float, 4> new_composition_background_rgba;
    AnimationAPP::EngineDefaults::OnionSkinDefaults onion_skin;
    AnimationAPP::EngineDefaults::ExposureDefaults exposure;
    AnimationAPP::BrushSettings smudge_tool;
    AnimationAPP::BrushSettings blur_tool;
    AnimationAPP::BrushSettings liquify_tool;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.new_project_composition,
                self.new_composition_background_rgba,
                self.onion_skin,
                self.exposure,
                self.smudge_tool,
                self.blur_tool,
                self.liquify_tool);
    }
};

constexpr std::uint32_t kCommandPayloadVersion1ForTest = 1u;

struct FrameCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct FrameReferenceCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t frame_index = 0;
    std::uint64_t drawing_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version,
                self.composition_id,
                self.layer_id,
                self.frame_index,
                self.drawing_id);
    }
};

struct RasterPayloadCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint64_t drawing_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.drawing_id);
    }
};

struct BrushPresetSaveCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::string preset_name;
    AnimationAPP::BrushSettings settings;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.preset_name, self.settings);
    }
};

struct BrushPresetRenameCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::string old_name;
    std::string new_name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.old_name, self.new_name);
    }
};

struct BrushPresetNameCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::string preset_name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.preset_name);
    }
};

struct BrushAssetPreviewRequestPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t asset_kind = 0u;
    std::uint32_t output_size = 16u;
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

struct BrushAssetPreviewFramePayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::vector<std::uint8_t> rgba8;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.width, self.height, self.rgba8);
    }
};

struct BrushAssetPreviewResponsePayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 0u;
    std::string uri;
    std::string name;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t layer_count = 0u;
    std::uint32_t preview_frame_count = 0u;
    std::uint32_t selection_mode = 0u;
    std::vector<BrushAssetPreviewFramePayloadV1ForTest> frames;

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

struct LayerIdCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id);
    }
};

struct CompositionIdCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t composition_id = 0u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id);
    }
};

struct LayerNameCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::string name;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id, self.name);
    }
};

struct LayerLabelSlotCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct LayerVisibleCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t visible = 1u;

    template <typename Archive, typename Self>
    static void serialize(Archive& archive, Self& self) {
        archive(self.version, self.composition_id, self.layer_id, self.visible);
    }
};

struct LayerBlendModeCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct LayerFrameRangeCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct LayerPropertiesCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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
        archive(self.version,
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

struct PropertyAnimationAddressCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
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

struct PropertyAnimationAddressCommandPayloadV2ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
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

struct SetPropertyKeyframeCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::int64_t time_units = 0;
    float value = 0.0f;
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
            self.effect_parameter_id,
            self.time_units,
            self.value);
    }
};

struct PropertyKeyframeFramesCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::vector<std::int64_t> key_times;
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
            self.effect_parameter_id,
            self.key_times);
    }
};

struct MovePropertyKeyframesCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::vector<std::int64_t> key_times;
    std::int64_t time_delta_units = 0;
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
            self.effect_parameter_id,
            self.key_times,
            self.time_delta_units);
    }
};

struct SetKeyframeInterpolationCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = 2u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t domain = 0u;
    std::uint32_t slot_index = 0u;
    std::uint32_t component_index = 0u;
    std::vector<std::int64_t> key_times;
    std::uint32_t interpolation = 0u;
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
            self.effect_parameter_id,
            self.key_times,
            self.interpolation);
    }
};

struct LayerMoveCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct OnionSkinSettingsCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct PaintLayerExposureOptionsCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

struct ExposureFrameRangeCommandPayloadV1ForTest {
    friend zpp::serializer::access;

    std::uint32_t version = kCommandPayloadVersion1ForTest;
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

template <typename TPayload>
EngineResponse post_test_command(
    void* handle,
    EngineCommandType type,
    const TPayload& payload) {
    std::vector<std::uint8_t> encoded;
    std::string encode_error;
    if (!encode_payload(payload, &encoded, &encode_error)) {
        ADD_FAILURE() << encode_error;
        return EngineResponse{-1, nullptr, 0u};
    }
    return engine_post_command(
        handle,
        type,
        encoded.empty() ? nullptr : encoded.data(),
        encoded.size());
}

EngineStatus post_raw_status_command(
    void* handle,
    EngineCommandType type,
    const std::vector<std::uint8_t>& payload) {
    const EngineResponse response = engine_post_command(
        handle,
        type,
        payload.empty() ? nullptr : payload.data(),
        payload.size());
    return static_cast<EngineStatus>(response.statusCode);
}

template <typename TPayload>
std::vector<std::uint8_t> encode_test_payload(const TPayload& payload) {
    std::vector<std::uint8_t> encoded;
    std::string encode_error;
    if (!encode_payload(payload, &encoded, &encode_error)) {
        ADD_FAILURE() << encode_error;
    }
    return encoded;
}

template <typename TPayload>
EngineStatus post_test_status_command(
    void* handle,
    EngineCommandType type,
    const TPayload& payload) {
    const EngineResponse response = post_test_command(handle, type, payload);
    return static_cast<EngineStatus>(response.statusCode);
}

class EngineCommandFixture : public animationapp_test::GlTestFixture {
protected:
    void TearDown() override {
        if (m_handle) {
            engine_destroy(m_handle);
            m_handle = nullptr;
        }
        if (!m_docs_path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(m_docs_path, ec);
        }
        GlTestFixture::TearDown();
    }

    void create_engine() {
        m_assets_path = engine_assets_path();
        m_docs_path = unique_docs_path();
        EngineInitParams params{};
        params.viewport_width = 32;
        params.viewport_height = 32;
        params.assets_path = m_assets_path.c_str();
        params.docs_path = m_docs_path.c_str();
        params.log_callback = nullptr;
        m_handle = engine_create(&params);
        ASSERT_NE(m_handle, nullptr) << (engine_last_error() ? engine_last_error() : "");
    }

    void* m_handle = nullptr;
    std::string m_assets_path;
    std::string m_docs_path;
};

} // namespace

TEST_F(EngineCommandFixture, EngineDefaultsCommandReturnsVersionedSnapshot) {
    create_engine();

    EngineResponse response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_DEFAULTS_GET,
        nullptr,
        0u);

    ASSERT_EQ(response.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(response.payload, nullptr);
    ASSERT_GT(response.payload_size, 0u);

    EngineDefaultsCommandPayloadV2ForTest defaults;
    std::string decode_error;
    ASSERT_TRUE(
        decode_payload(
            response.payload,
            response.payload_size,
            &defaults,
            &decode_error))
        << decode_error;

    EXPECT_EQ(defaults.version, AnimationAPP::EngineDefaults::kContractVersion);
    EXPECT_EQ(defaults.new_project_composition.width,
              AnimationAPP::EngineDefaults::kCompositionWidth);
    EXPECT_EQ(defaults.new_project_composition.height,
              AnimationAPP::EngineDefaults::kCompositionHeight);
    EXPECT_EQ(defaults.new_project_composition.fps_numerator,
              AnimationAPP::EngineDefaults::kCompositionFpsNumerator);
    EXPECT_EQ(defaults.new_project_composition.fps_denominator,
              AnimationAPP::EngineDefaults::kCompositionFpsDenominator);
    EXPECT_EQ(defaults.new_project_composition.duration_frames,
              AnimationAPP::EngineDefaults::kCompositionDurationFrames);
    for (int index = 0; index < 4; ++index) {
        EXPECT_FLOAT_EQ(defaults.new_project_composition.background_rgba[index],
                        AnimationAPP::EngineDefaults::kProjectBackgroundRgba[index]);
        EXPECT_FLOAT_EQ(defaults.new_composition_background_rgba[index],
                        AnimationAPP::EngineDefaults::kNewCompositionBackgroundRgba[index]);
    }
    EXPECT_EQ(defaults.exposure.fixed_exposure_length,
              AnimationAPP::EngineDefaults::kFixedExposureLength);
    EXPECT_EQ(defaults.smudge_tool.type, AnimationAPP::BrushType::Smudge);
    EXPECT_FLOAT_EQ(defaults.smudge_tool.size.baseValue, 42.0f);
    EXPECT_EQ(defaults.blur_tool.type, AnimationAPP::BrushType::Blur);
    EXPECT_FLOAT_EQ(defaults.blur_tool.blur.strength.baseValue, 0.75f);
    EXPECT_EQ(defaults.liquify_tool.type, AnimationAPP::BrushType::Liquify);
    EXPECT_EQ(defaults.liquify_tool.liquify.mode, AnimationAPP::LiquifyMode::Push);
    EXPECT_FLOAT_EQ(defaults.liquify_tool.liquify.strength.baseValue, 0.75f);
    EXPECT_FLOAT_EQ(defaults.liquify_tool.liquify.radius.baseValue, 0.45f);
}

TEST_F(EngineCommandFixture, BrushStrokeUndoCommandsUseOpaquePayloads) {
    create_engine();

    EngineResponse consume_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO,
        nullptr,
        0u);
    ASSERT_EQ(consume_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(consume_response.payload_size, 0u);

    const std::vector<std::uint8_t> malformed{1u, 2u, 3u, 4u};
    EngineResponse undo_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_UNDO_BRUSH_STROKE,
        malformed.data(),
        malformed.size());
    EXPECT_NE(undo_response.statusCode, 0);

    EngineResponse redo_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_REDO_BRUSH_STROKE,
        malformed.data(),
        malformed.size());
    EXPECT_NE(redo_response.statusCode, 0);

    EngineResponse release_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_RELEASE_BRUSH_STROKE_UNDO,
        malformed.data(),
        malformed.size());
    EXPECT_NE(release_response.statusCode, 0);
}

TEST_F(EngineCommandFixture, BrushSettingsCommandsUseGlobalBrushState) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EngineResponse initial = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(initial.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(initial.payload, nullptr);
    ASSERT_GT(initial.payload_size, 0u);

    AnimationAPP::BrushSettings settings;
    std::string error;
    ASSERT_TRUE(decode_payload(
        initial.payload,
        initial.payload_size,
        &settings,
        &error)) << error;

    settings.name = "Command Brush";
    settings.size = AnimationAPP::ParameterSettings(
        23.0f,
        AnimationAPP::InputSource::Constant);
    settings.color = glm::vec4(0.25f, 0.5f, 0.75f, 1.0f);

    std::vector<std::uint8_t> payload;
    ASSERT_TRUE(encode_payload(settings, &payload, &error)) << error;
    EngineResponse set_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_SET,
        payload.data(),
        payload.size());
    ASSERT_EQ(set_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse after_set = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(after_set.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::BrushSettings decoded;
    ASSERT_TRUE(decode_payload(
        after_set.payload,
        after_set.payload_size,
        &decoded,
        &error)) << error;

    EXPECT_EQ(decoded.name, "Command Brush");
    EXPECT_FLOAT_EQ(decoded.size.baseValue, 23.0f);
    EXPECT_FLOAT_EQ(decoded.color.x, 0.25f);
    EXPECT_FLOAT_EQ(decoded.color.y, 0.5f);
    EXPECT_FLOAT_EQ(decoded.color.z, 0.75f);
    EXPECT_FLOAT_EQ(decoded.color.w, 1.0f);
}

TEST_F(EngineCommandFixture, BrushSettingsCommandsDoNotNeedActiveRasterLayer) {
    create_engine();

    EngineResponse get_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(get_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(get_response.payload, nullptr);
    ASSERT_GT(get_response.payload_size, 0u);

    AnimationAPP::BrushSettings settings;
    std::string error;
    ASSERT_TRUE(decode_payload(
        get_response.payload,
        get_response.payload_size,
        &settings,
        &error)) << error;
    settings.name = "No Active Runtime Brush";
    settings.size = AnimationAPP::ParameterSettings(
        31.0f,
        AnimationAPP::InputSource::Constant);
    std::vector<std::uint8_t> payload;
    ASSERT_TRUE(encode_payload(settings, &payload, &error)) << error;

    EngineResponse set_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_SET,
        payload.data(),
        payload.size());
    ASSERT_EQ(set_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse after_set = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(after_set.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::BrushSettings decoded;
    ASSERT_TRUE(decode_payload(
        after_set.payload,
        after_set.payload_size,
        &decoded,
        &error)) << error;
    EXPECT_EQ(decoded.name, "No Active Runtime Brush");
    EXPECT_FLOAT_EQ(decoded.size.baseValue, 31.0f);
}

TEST_F(EngineCommandFixture, BrushSettingsPersistAcrossDrawingSwitch) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EngineResponse initial = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(initial.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::BrushSettings settings;
    std::string error;
    ASSERT_TRUE(decode_payload(
        initial.payload,
        initial.payload_size,
        &settings,
        &error)) << error;
    settings.name = "Cross Drawing Brush";
    settings.size = AnimationAPP::ParameterSettings(
        27.0f,
        AnimationAPP::InputSource::Constant);
    settings.color = glm::vec4(1.0f, 0.0f, 0.25f, 1.0f);

    std::vector<std::uint8_t> payload;
    ASSERT_TRUE(encode_payload(settings, &payload, &error)) << error;
    EngineResponse set_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_SET,
        payload.data(),
        payload.size());
    ASSERT_EQ(set_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 2}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 2), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse after_switch = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(after_switch.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::BrushSettings decoded;
    ASSERT_TRUE(decode_payload(
        after_switch.payload,
        after_switch.payload_size,
        &decoded,
        &error)) << error;
    EXPECT_EQ(decoded.name, "Cross Drawing Brush");
    EXPECT_FLOAT_EQ(decoded.size.baseValue, 27.0f);
    EXPECT_FLOAT_EQ(decoded.color.x, 1.0f);
    EXPECT_FLOAT_EQ(decoded.color.y, 0.0f);
    EXPECT_FLOAT_EQ(decoded.color.z, 0.25f);
}

TEST_F(EngineCommandFixture, RenderFrameIdlesUntilProjectIsCreated) {
    create_engine();

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EngineFrameInfo initial =
        engine_render_frame(m_handle, 0u, pixels.data(), 0);
    EXPECT_EQ(initial.width, 32);
    EXPECT_EQ(initial.height, 32);
    EXPECT_EQ(initial.rendered, 0);

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineFrameInfo after_create =
        engine_render_frame(m_handle, 0u, pixels.data(), 0);
    EXPECT_EQ(after_create.width, 32);
    EXPECT_EQ(after_create.height, 32);
    EXPECT_EQ(after_create.rendered, 1);
}

TEST_F(EngineCommandFixture, RenderFrameSeparatesRenderTickFromDirtyState) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EngineFrameInfo first =
        engine_render_frame(m_handle, 0u, pixels.data(), 0);
    EXPECT_EQ(first.width, 32);
    EXPECT_EQ(first.height, 32);
    EXPECT_EQ(first.rendered, 1);

    EngineFrameInfo idle =
        engine_render_frame(m_handle, 0u, pixels.data(), 0);
    EXPECT_EQ(idle.rendered, 0);
    EXPECT_EQ(idle.presentation_published, 0);

    ASSERT_EQ(engine_set_active_composition(m_handle, 1u), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EngineFrameInfo after_explicit_open =
        engine_render_frame(m_handle, 0u, pixels.data(), 0);
    EXPECT_EQ(after_explicit_open.rendered, 0);
}

TEST_F(EngineCommandFixture, SetActiveFrameDoesNotDirtyUnchangedFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 0), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 1), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, NoOpLayerCommandsDoNotDirtyFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    constexpr std::uint32_t kCompositionId = 1u;
    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = kCompositionId;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(engine_create_raster_layer(m_handle, &layer_params, &layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_RENAME_LAYER,
            LayerNameCommandPayloadV1ForTest{
                1u,
                kCompositionId,
                layer_id,
                "Metadata Only"}),
        ENGINE_STATUS_OK);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_LABEL_SLOT,
            LayerLabelSlotCommandPayloadV1ForTest{
                1u,
                kCompositionId,
                layer_id,
                3u}),
        ENGINE_STATUS_OK);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{
                1u,
                kCompositionId,
                layer_id,
                1u}),
        ENGINE_STATUS_OK);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            LayerFrameRangeCommandPayloadV1ForTest{
                1u,
                kCompositionId,
                layer_id,
                0,
                24}),
        ENGINE_STATUS_OK);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_PROPERTIES,
            LayerPropertiesCommandPayloadV1ForTest{
                1u,
                kCompositionId,
                layer_id,
                0.0f,
                0.0f,
                1.0f,
                1.0f,
                0.0f,
                16.0f,
                16.0f,
                1.0f}),
        ENGINE_STATUS_OK);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(engine_set_active_layer(m_handle, kCompositionId, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, PresentationPumpDrainsPboReadbackWithoutRendering) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.allow_frame_drop = 0;

    EnginePresentationPumpResult first{};
    first.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    const EngineStatus first_status = engine_pump_presentation(
        m_handle,
        &pump,
        pixels.data(),
        0,
        &first);
    if (first_status != ENGINE_STATUS_OK) {
        GTEST_SKIP() << "async presentation readback unavailable: "
                     << (engine_last_error() ? engine_last_error() : "");
    }
    ASSERT_EQ(first.rendered, 1);
    ASSERT_EQ(first.readback_queued, 1);
    ASSERT_EQ(first.readback_published, 0);

    EnginePresentationPumpResult second{};
    second.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(
            m_handle,
            &pump,
            pixels.data(),
            0,
            &second),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(second.rendered, 0);
    EXPECT_EQ(second.readback_queued, 0);
    EXPECT_EQ(second.readback_published, 1);
    EXPECT_EQ(second.published_composition_id, first.queued_composition_id);
    EXPECT_EQ(second.published_frame_index, first.queued_frame_index);

    EnginePresentationPumpResult third{};
    third.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(
            m_handle,
            &pump,
            pixels.data(),
            0,
            &third),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(third.rendered, 0);
    EXPECT_EQ(third.readback_queued, 0);
    EXPECT_EQ(third.readback_published, 0);
}

TEST_F(EngineCommandFixture, PlaybackAdvanceOnEmptyCompositionDoesNotPublishPixels) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.fps_numerator = 60u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EnginePresentationPumpParams pump =
        engine_presentation_pump_params_defaults();
    pump.allow_frame_drop = 0;

    EnginePresentationPumpResult first{};
    first.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &first),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(first.rendered, 1);
    ASSERT_EQ(first.readback_queued, 1);

    bool drained_initial_readback = false;
    for (int attempt = 0; attempt < 3 && !drained_initial_readback; ++attempt) {
        EnginePresentationPumpResult drain{};
        drain.struct_size =
            static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
        ASSERT_EQ(
            engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &drain),
            ENGINE_STATUS_OK)
            << (engine_last_error() ? engine_last_error() : "");
        drained_initial_readback = drain.readback_published != 0;
    }
    ASSERT_TRUE(drained_initial_readback);

    pump.playback_active = 1;
    pump.playback_advance_frames = 1u;
    EnginePresentationPumpResult playback{};
    playback.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    ASSERT_EQ(
        engine_pump_presentation(m_handle, &pump, pixels.data(), 0, &playback),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(playback.playback_frame_advanced, 1);
    EXPECT_EQ(playback.queued_frame_index, 1);
    EXPECT_EQ(playback.rendered, 0);
    EXPECT_EQ(playback.readback_queued, 0);
    EXPECT_EQ(playback.readback_published, 0);
    EXPECT_EQ(playback.content_rendered, 0);
}

TEST_F(EngineCommandFixture, FrameDropPlaybackUsesResponsivePreviewTarget) {
    AnimationAPP::EngineInstance renderer;
    m_assets_path = engine_assets_path();
    m_docs_path = unique_docs_path();

    EngineInitParams params{};
    params.viewport_width = 64;
    params.viewport_height = 36;
    params.assets_path = m_assets_path.c_str();
    params.docs_path = m_docs_path.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 256u;
    settings.height = 144u;
    settings.fps_num = 30u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 36u;
    camera.composition_width = 256u;
    camera.composition_height = 144u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_TRUE(renderer.setViewportCameraContext(camera));
    renderer.setPreviewPlaybackActive(true);
    renderer.setPreviewFrameDropPolicy(true);

    ASSERT_EQ(
        renderer.renderFrame(true),
        AnimationAPP::RenderFrameResult::kPublished);
    const AnimationAPP::LastCompositionRenderInfo& info =
        renderer.renderer().lastRenderInfo();
    EXPECT_EQ(info.output_width, 64u);
    EXPECT_EQ(info.output_height, 36u);
}

TEST_F(EngineCommandFixture, NoDropPlaybackKeepsFullResolutionPreviewTarget) {
    AnimationAPP::EngineInstance renderer;
    m_assets_path = engine_assets_path();
    m_docs_path = unique_docs_path();

    EngineInitParams params{};
    params.viewport_width = 64;
    params.viewport_height = 36;
    params.assets_path = m_assets_path.c_str();
    params.docs_path = m_docs_path.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 256u;
    settings.height = 144u;
    settings.fps_num = 30u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 1.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 36u;
    camera.composition_width = 256u;
    camera.composition_height = 144u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_TRUE(renderer.setViewportCameraContext(camera));
    renderer.setPreviewPlaybackActive(true);
    renderer.setPreviewFrameDropPolicy(false);

    ASSERT_EQ(
        renderer.renderFrame(true),
        AnimationAPP::RenderFrameResult::kPublished);
    const AnimationAPP::LastCompositionRenderInfo& info =
        renderer.renderer().lastRenderInfo();
    EXPECT_EQ(info.output_width, 256u);
    EXPECT_EQ(info.output_height, 144u);
}

TEST_F(EngineCommandFixture, StaticRasterHoldFrameAdvanceDoesNotDirtyRenderer) {
    AnimationAPP::EngineInstance renderer;
    const std::string assets_base = engine_assets_path();
    const std::string docs_base = unique_docs_path();

    EngineInitParams params{};
    params.viewport_width = 32;
    params.viewport_height = 32;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 32u;
    settings.height = 32u;
    settings.fps_num = 60u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    std::uint32_t layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &layer_id));
    ASSERT_TRUE(renderer.createBlankFrame(
        1u,
        layer_id,
        AnimationAPP::FrameTime{0}));
    ASSERT_EQ(
        renderer.renderFrame(false),
        AnimationAPP::RenderFrameResult::kPublished);

    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{1}));
    EXPECT_EQ(
        renderer.renderFrame(false),
        AnimationAPP::RenderFrameResult::kUnchanged);
}

TEST_F(EngineCommandFixture, CreateProjectCreatesWritableSessionPayloadStoreRoot) {
    AnimationAPP::EngineInstance renderer;
    const std::string assets_base = engine_assets_path();
    m_docs_path = unique_docs_path();
    const std::string& docs_base = m_docs_path;

    EngineInitParams params{};
    params.viewport_width = 32;
    params.viewport_height = 32;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 64u;
    settings.height = 64u;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    EXPECT_TRUE(std::filesystem::exists(payload_sessions_root(docs_base)));
}

TEST_F(EngineCommandFixture, CreateBlankFrameWritesSessionPayloadFile) {
    AnimationAPP::EngineInstance renderer;
    const std::string assets_base = engine_assets_path();
    m_docs_path = unique_docs_path();
    const std::string& docs_base = m_docs_path;

    EngineInitParams params{};
    params.viewport_width = 32;
    params.viewport_height = 32;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 64u;
    settings.height = 64u;
    settings.fps_num = 24u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));
    EXPECT_EQ(count_payload_store_files(docs_base), 0u);

    std::uint32_t layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &layer_id));
    ASSERT_TRUE(renderer.createBlankFrame(
        1u,
        layer_id,
        AnimationAPP::FrameTime{0}));

    EXPECT_EQ(count_payload_store_files(docs_base), 1u);
    EXPECT_EQ(count_proxy_payload_sidecar_files(docs_base), 0u);
}

TEST_F(EngineCommandFixture, LoadProjectKeepsNonVisibleRasterPayloadsColdUntilDemanded) {
    create_engine();

    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document,
        source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(
        AnimationAPP::create_raster_layer(
            source_document,
            composition->id,
            AnimationAPP::ExposureCreationMode::HoldUntilNext),
        nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition,
        composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    AnimationAPP::RasterLayer* raster = AnimationAPP::raster_content(*layer);
    ASSERT_NE(raster, nullptr);
    raster->width = 16u;
    raster->height = 16u;
    raster->exposures.clear();
    raster->exposures.push_back({0, 1, 101u});
    raster->exposures.push_back({1, 1, 202u});
    composition->width = raster->width;
    composition->height = raster->height;
    composition->duration_frames = 2u;
    composition->active_frame = AnimationAPP::FrameTime{0};
    layer->frame_range.end_frame_exclusive = 2;
    source_document.raster_payloads.clear();
    source_document.raster_payloads.push_back({101u, raster->width, raster->height});
    source_document.raster_payloads.push_back({202u, raster->width, raster->height});

    RasterSourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {101u, make_payload_image(16, 16, 0x11u)});
    source_context.payload_images.push_back(
        {202u, make_payload_image(16, 16, 0x22u)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_tiles = read_raster_payload;

    const std::filesystem::path save_path =
        std::filesystem::path(m_docs_path) / "lazy_payload_load.aapp";
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        save_path.string().c_str()));

    ASSERT_EQ(engine_load_project(m_handle, save_path.string().c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::RasterLayerRuntimeState* first_runtime =
        session.rasterLayerRuntimes().findByDrawingId(101u);
    AnimationAPP::RasterLayerRuntimeState* second_runtime =
        session.rasterLayerRuntimes().findByDrawingId(202u);
    ASSERT_NE(first_runtime, nullptr);
    ASSERT_NE(second_runtime, nullptr);

    EXPECT_TRUE(first_runtime->has_cold_store_backing);
    EXPECT_TRUE(first_runtime->payload_fully_hydrated);
    ASSERT_NE(first_runtime->tiled_runtime, nullptr);
    EXPECT_GT(first_runtime->tiled_runtime->tileCount(), 0u);

    EXPECT_TRUE(second_runtime->has_cold_store_backing);
    EXPECT_FALSE(second_runtime->payload_fully_hydrated);
    EXPECT_EQ(second_runtime->tiled_runtime, nullptr);

    EngineRasterPayloadThumbnailRequest request =
        engine_raster_payload_thumbnail_request_defaults_v1();
    request.payload_id = 202u;
    request.output_size = 32u;
    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EngineRasterPayloadThumbnailResult result =
        engine_raster_payload_thumbnail_result_defaults_v1();
    ASSERT_EQ(
        engine_render_raster_payload_thumbnail_rgba8(
            m_handle,
            &request,
            pixels.data(),
            pixels.size(),
            &result),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EXPECT_TRUE(second_runtime->payload_fully_hydrated);
    ASSERT_NE(second_runtime->tiled_runtime, nullptr);
    EXPECT_GT(second_runtime->tiled_runtime->tileCount(), 0u);
}

TEST_F(EngineCommandFixture, ResidencySnapshotTracksHotWorkspaceNotPayloadCount) {
    create_engine();

    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document,
        source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(
        AnimationAPP::create_raster_layer(
            source_document,
            composition->id,
            AnimationAPP::ExposureCreationMode::HoldUntilNext),
        nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition,
        composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    AnimationAPP::RasterLayer* raster = AnimationAPP::raster_content(*layer);
    ASSERT_NE(raster, nullptr);
    raster->width = 16u;
    raster->height = 16u;
    raster->exposures.clear();
    raster->exposures.push_back({0, 1, 101u});
    raster->exposures.push_back({1, 1, 202u});
    raster->exposures.push_back({2, 1, 303u});
    composition->width = raster->width;
    composition->height = raster->height;
    composition->duration_frames = 3u;
    composition->active_frame = AnimationAPP::FrameTime{0};
    layer->frame_range.end_frame_exclusive = 3;
    source_document.raster_payloads.clear();
    source_document.raster_payloads.push_back({101u, raster->width, raster->height});
    source_document.raster_payloads.push_back({202u, raster->width, raster->height});
    source_document.raster_payloads.push_back({303u, raster->width, raster->height});

    RasterSourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {101u, make_payload_image(16, 16, 0x11u)});
    source_context.payload_images.push_back(
        {202u, make_payload_image(16, 16, 0x22u)});
    source_context.payload_images.push_back(
        {303u, make_payload_image(16, 16, 0x33u)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_tiles = read_raster_payload;

    const std::filesystem::path save_path =
        std::filesystem::path(m_docs_path) / "residency_snapshot_load.aapp";
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        save_path.string().c_str()));

    ASSERT_EQ(engine_load_project(m_handle, save_path.string().c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();

    const RuntimeResidencySnapshot after_load =
        snapshot_runtime_residency(session.rasterLayerRuntimes());
    EXPECT_EQ(after_load.payload_count, 3u);
    EXPECT_EQ(after_load.workspace_count, 0u);
    EXPECT_EQ(after_load.tiled_runtime_count, 1u);
    EXPECT_EQ(after_load.cold_store_backed_count, 3u);
    EXPECT_EQ(after_load.fully_hydrated_count, 1u);
    EXPECT_GT(after_load.total_loaded_tiles, 0u);

    ASSERT_NE(instance->renderer().getActivePaintLayerRuntime(), nullptr);
    const RuntimeResidencySnapshot with_first_workspace =
        snapshot_runtime_residency(session.rasterLayerRuntimes());
    EXPECT_EQ(with_first_workspace.payload_count, 3u);
    EXPECT_EQ(with_first_workspace.workspace_count, 1u);
    EXPECT_EQ(with_first_workspace.tiled_runtime_count, 1u);

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 1), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const RuntimeResidencySnapshot after_frame_switch =
        snapshot_runtime_residency(session.rasterLayerRuntimes());
    EXPECT_EQ(after_frame_switch.payload_count, 3u);
    EXPECT_EQ(after_frame_switch.workspace_count, 0u);
    EXPECT_EQ(after_frame_switch.tiled_runtime_count, 1u);
    EXPECT_EQ(after_frame_switch.fully_hydrated_count, 1u);

    ASSERT_NE(instance->renderer().getActivePaintLayerRuntime(), nullptr);
    const RuntimeResidencySnapshot with_second_workspace =
        snapshot_runtime_residency(session.rasterLayerRuntimes());
    EXPECT_EQ(with_second_workspace.payload_count, 3u);
    EXPECT_EQ(with_second_workspace.workspace_count, 1u);
    EXPECT_EQ(with_second_workspace.tiled_runtime_count, 2u);
    EXPECT_EQ(with_second_workspace.fully_hydrated_count, 2u);
}

TEST_F(EngineCommandFixture, AnimatedLayerFrameAdvanceStillDirtiesRenderer) {
    AnimationAPP::EngineInstance renderer;
    const std::string assets_base = engine_assets_path();
    const std::string docs_base = unique_docs_path();

    EngineInitParams params{};
    params.viewport_width = 32;
    params.viewport_height = 32;
    params.assets_path = assets_base.c_str();
    params.docs_path = docs_base.c_str();
    ASSERT_TRUE(renderer.initEngine(&params));

    AnimationAPP::CompositionCreateParams settings{};
    settings.width = 32u;
    settings.height = 32u;
    settings.fps_num = 60u;
    settings.fps_den = 1u;
    settings.duration_frames = 24u;
    settings.bg_rgba = {0.0f, 0.0f, 0.0f, 0.0f};
    ASSERT_TRUE(renderer.createProject(settings));

    std::uint32_t layer_id = 0u;
    ASSERT_TRUE(renderer.createRasterLayer(
        1u,
        AnimationAPP::ExposureCreationMode::HoldUntilNext,
        0u,
        &layer_id));
    ASSERT_TRUE(renderer.createBlankFrame(
        1u,
        layer_id,
        AnimationAPP::FrameTime{0}));
    ASSERT_EQ(
        renderer.renderFrame(false),
        AnimationAPP::RenderFrameResult::kPublished);

    AnimationAPP::ProjectDocument& document = renderer.projectSession().document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(composition, nullptr);
    AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, layer_id);
    ASSERT_NE(layer, nullptr);
    AnimationAPP::AnimationChannel opacity;
    opacity.domain = AnimationAPP::PropertyDomain::LayerOpacity;
    opacity.keyframes.push_back(AnimationAPP::AnimationKeyframe{
        AnimationAPP::FrameTime{0},
        1.0f});
    opacity.keyframes.push_back(AnimationAPP::AnimationKeyframe{
        AnimationAPP::FrameTime{1},
        0.5f});
    layer->animation.channels.push_back(opacity);

    ASSERT_TRUE(renderer.setActiveFrame(1u, AnimationAPP::FrameTime{1}));
    EXPECT_EQ(
        renderer.renderFrame(false),
        AnimationAPP::RenderFrameResult::kPublished);
}

TEST_F(EngineCommandFixture, RenderFrameRerendersAfterActiveCompositionMutation) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;

    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(detached_composition_id, 0u);

    ASSERT_EQ(
        engine_set_active_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = detached_composition_id;
    raster_layer_params.creation_mode =
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT);

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);
}

TEST_F(EngineCommandFixture, RenderFrameUsesActiveCompositionNotDefaultComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 1u;
    create_params.background_rgba[0] = 0.0f;
    create_params.background_rgba[1] = 1.0f;
    create_params.background_rgba[2] = 0.0f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 32u;
    composition_params.height = 32u;
    composition_params.duration_frames = 1u;

    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(detached_composition_id, 0u);

    EngineCompositionSettingsParams detached_settings =
        engine_composition_settings_params_defaults_v1();
    detached_settings.composition_id = detached_composition_id;
    detached_settings.width = 32u;
    detached_settings.height = 32u;
    detached_settings.duration_frames = 1u;
    detached_settings.background_rgba[0] = 1.0f;
    detached_settings.background_rgba[1] = 0.0f;
    detached_settings.background_rgba[2] = 0.0f;
    detached_settings.background_rgba[3] = 1.0f;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &detached_settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        engine_set_default_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.default_composition_id, detached_composition_id);
    EXPECT_EQ(snapshot.active_composition_id, 1u);

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    const std::size_t center_index = static_cast<std::size_t>((16 * 32 + 16) * 4);
    EXPECT_LT(pixels[center_index + 0u], 40u);
    EXPECT_GT(pixels[center_index + 1u], 200u);

    ASSERT_EQ(
        engine_set_active_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    std::fill(pixels.begin(), pixels.end(), 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    EXPECT_GT(pixels[center_index + 0u], 200u);
    EXPECT_LT(pixels[center_index + 1u], 40u);
}

TEST_F(EngineCommandFixture, ProjectCompositionAndLayerCommandsCrossAbi) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;

    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(detached_composition_id, 0u);
    EXPECT_NE(detached_composition_id, 1u);

    ASSERT_EQ(
        engine_set_default_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = detached_composition_id;
    raster_layer_params.creation_mode =
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SINGLE_FRAME);

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EngineLayerCreateParams composition_layer_params =
        engine_layer_create_params_defaults_v1();
    composition_layer_params.composition_id = 1u;
    composition_layer_params.source_composition_id = detached_composition_id;

    std::uint32_t composition_layer_id = 0u;
    ASSERT_EQ(
        engine_create_composition_layer(
            m_handle,
            &composition_layer_params,
            &composition_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(composition_layer_id, 0u);

    EngineLayerCreateParams cyclic_layer_params =
        engine_layer_create_params_defaults_v1();
    cyclic_layer_params.composition_id = detached_composition_id;
    cyclic_layer_params.source_composition_id = 1u;
    std::uint32_t rejected_layer_id = 99u;
    EXPECT_EQ(
        engine_create_composition_layer(
            m_handle,
            &cyclic_layer_params,
            &rejected_layer_id),
        ENGINE_STATUS_ENGINE_FAILURE);
    EXPECT_EQ(rejected_layer_id, 0u);

    ASSERT_EQ(
        engine_set_active_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_set_active_layer(
            m_handle,
            detached_composition_id,
            raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
}

TEST_F(EngineCommandFixture, LayerMaskSlotsSupportBridgeTwoPassRead) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    layer_params.creation_mode =
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SINGLE_FRAME);

    std::uint32_t target_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &target_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(target_layer_id, 0u);

    std::uint32_t source_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &source_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(source_layer_id, 0u);

    ASSERT_EQ(
        engine_assign_layer_mask(
            m_handle,
            1u,
            target_layer_id,
            source_layer_id,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerMaskList list = engine_layer_mask_list_defaults_v1();
    ASSERT_EQ(
        engine_get_layer_mask_slots(
            m_handle,
            1u,
            target_layer_id,
            &list,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.composition_id, 1u);
    EXPECT_EQ(list.target_layer_id, target_layer_id);
    ASSERT_EQ(list.slot_count, 1u);

    std::vector<EngineLayerMaskSlotSummary> slots(
        list.slot_count,
        engine_layer_mask_slot_defaults_v1());
    ASSERT_EQ(
        engine_get_layer_mask_slots(
            m_handle,
            1u,
            target_layer_id,
            &list,
            slots.data(),
            static_cast<std::uint32_t>(slots.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(slots.size(), 1u);
    EXPECT_EQ(slots[0].composition_id, 1u);
    EXPECT_EQ(slots[0].target_layer_id, target_layer_id);
    EXPECT_EQ(slots[0].source_layer_id, source_layer_id);
    EXPECT_EQ(slots[0].order, 0u);
    EXPECT_NE(slots[0].slot_id, 0u);
}

TEST_F(EngineCommandFixture, SetActiveFrameDoesNotCreateRasterDrawings) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    raster_layer_params.creation_mode =
        static_cast<std::uint32_t>(ENGINE_EXPOSURE_CREATION_SINGLE_FRAME);

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    const std::string before_path =
        m_docs_path + "/before_set_active_frame.animapp";
    ASSERT_EQ(engine_save_project(m_handle, before_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument before;
    ASSERT_TRUE(load_saved_project_document(before_path, &before));

    const AnimationAPP::Composition* before_composition =
        AnimationAPP::find_composition_by_id(before, 1u);
    ASSERT_NE(before_composition, nullptr);
    const AnimationAPP::RasterLayer* before_raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *before_composition,
            raster_layer_id);
    ASSERT_NE(before_raster, nullptr);
    ASSERT_TRUE(before_raster->exposures.empty());

    std::vector<AnimationAPP::DrawingId> before_drawings;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawing_ids(
        *before_raster,
        &before_drawings));
    EXPECT_TRUE(before_drawings.empty());

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 5), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string after_path =
        m_docs_path + "/after_set_active_frame.animapp";
    ASSERT_EQ(engine_save_project(m_handle, after_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument after;
    ASSERT_TRUE(load_saved_project_document(after_path, &after));

    const AnimationAPP::Composition* after_composition =
        AnimationAPP::find_composition_by_id(after, 1u);
    ASSERT_NE(after_composition, nullptr);
    EXPECT_EQ(after_composition->active_frame.frame_index, 5);

    const AnimationAPP::RasterLayer* after_raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *after_composition,
            raster_layer_id);
    ASSERT_NE(after_raster, nullptr);
    EXPECT_EQ(after_raster->exposures.size(), before_raster->exposures.size());

    std::vector<AnimationAPP::DrawingId> after_drawings;
    ASSERT_TRUE(AnimationAPP::collect_raster_drawing_ids(
        *after_raster,
        &after_drawings));
    EXPECT_EQ(after_drawings, before_drawings);
}

TEST_F(EngineCommandFixture, FrameExposureCommandsCrossAbiAndPersist) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 2}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DUPLICATE_DRAWING,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CLEAR_EXPOSURE,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 3}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_INSERT_HOLD_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 4}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path =
        m_docs_path + "/frame_exposure_commands.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));

    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(composition, nullptr);
    const AnimationAPP::RasterLayer* raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *composition,
            raster_layer_id);
    ASSERT_NE(raster, nullptr);
    EXPECT_TRUE(AnimationAPP::validate_raster_layer_schema(loaded));

    AnimationAPP::DrawingId frame_two = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        *raster,
        AnimationAPP::FrameTime{2},
        &frame_two));
    EXPECT_NE(frame_two, AnimationAPP::kInvalidDrawingId);

    AnimationAPP::DrawingId frame_three = 0u;
    ASSERT_TRUE(AnimationAPP::resolve_raster_drawing_for_frame(
        *raster,
        AnimationAPP::FrameTime{3},
        &frame_three));
    EXPECT_EQ(frame_three, AnimationAPP::kInvalidDrawingId);
}

TEST_F(EngineCommandFixture, UndoSnapshotCommandsRestoreLayerAndFrameState) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse frame_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_CREATE_BLANK_FRAME_FOR_UNDO,
        FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0});
    ASSERT_EQ(frame_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(frame_response.payload, nullptr);
    ASSERT_GT(frame_response.payload_size, 0u);
    const std::vector<std::uint8_t> frame_snapshot_pair(
        frame_response.payload,
        frame_response.payload + frame_response.payload_size);

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    EngineRasterLayerTimeline raster_timeline =
        engine_raster_layer_timeline_defaults_v1();
    EngineExposureSpanSummary exposure =
        engine_exposure_span_summary_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            &raster_timeline,
            1u,
            &exposure,
            1u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.exposure_count, 1u);

    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_UNDO_FRAME_CREATION,
            frame_snapshot_pair),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    timeline = engine_composition_timeline_defaults_v1();
    raster_timeline = engine_raster_layer_timeline_defaults_v1();
    exposure = engine_exposure_span_summary_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            &raster_timeline,
            1u,
            &exposure,
            1u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.exposure_count, 0u);

    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_REDO_FRAME_CREATION,
            frame_snapshot_pair),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    timeline = engine_composition_timeline_defaults_v1();
    raster_timeline = engine_raster_layer_timeline_defaults_v1();
    exposure = engine_exposure_span_summary_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            &raster_timeline,
            1u,
            &exposure,
            1u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.exposure_count, 1u);

    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN,
            frame_snapshot_pair),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_RELEASE_NATIVE_UNDO_TOKEN,
            frame_snapshot_pair),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_UNDO_FRAME_CREATION,
            frame_snapshot_pair),
        ENGINE_STATUS_ENGINE_FAILURE);

    EngineResponse delete_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_DELETE_LAYER_FOR_UNDO,
        LayerIdCommandPayloadV1ForTest{1u, 1u, raster_layer_id});
    ASSERT_EQ(delete_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(delete_response.payload, nullptr);
    ASSERT_GT(delete_response.payload_size, 0u);
    const std::vector<std::uint8_t> layer_snapshot(
        delete_response.payload,
        delete_response.payload + delete_response.payload_size);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.layer_count, 0u);

    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_RESTORE_UNDO_SNAPSHOT,
            layer_snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    list = engine_composition_layer_list_defaults_v1();
    std::array<EngineLayerSummary, 1> layers{
        engine_layer_summary_defaults_v1(),
    };
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, layers.data(), 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.layer_count, 1u);
    EXPECT_EQ(layers[0].layer_id, raster_layer_id);
}

TEST_F(EngineCommandFixture, OnionSkinSettingsCrossAbiAndPersist) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    OnionSkinSettingsCommandPayloadV1ForTest invalid;
    invalid.composition_id = 1u;
    invalid.color_mode = 99u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS,
            invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    OnionSkinSettingsCommandPayloadV1ForTest params;
    params.composition_id = 1u;
    params.enabled = 1u;
    params.previous_count = 2u;
    params.next_count = 3u;
    params.color_mode = ENGINE_ONION_SKIN_HALF_COLOR;
    params.opacity_levels_enabled = 1u;
    params.opacity_start = 0.25f;
    params.opacity_step = 0.05f;
    params.previous_tint_rgba = {0.8f, 0.1f, 0.2f, 0.9f};
    params.next_tint_rgba = {0.2f, 0.3f, 1.0f, 0.7f};
    params.sampling = ENGINE_ONION_SKIN_BY_TIMELINE_FRAME;

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_ONION_SKIN_SETTINGS,
            params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path = m_docs_path + "/onion_settings.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));

    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(composition, nullptr);
    EXPECT_TRUE(composition->onion_skin.enabled);
    EXPECT_EQ(composition->onion_skin.previous_count, 2u);
    EXPECT_EQ(composition->onion_skin.next_count, 3u);
    EXPECT_EQ(
        composition->onion_skin.color_mode,
        AnimationAPP::OnionSkinColorMode::HalfColor);
    EXPECT_TRUE(composition->onion_skin.opacity_levels_enabled);
    EXPECT_FLOAT_EQ(composition->onion_skin.opacity_start, 0.25f);
    EXPECT_FLOAT_EQ(composition->onion_skin.opacity_step, 0.05f);
    EXPECT_FLOAT_EQ(composition->onion_skin.previous_tint_rgba[0], 0.8f);
    EXPECT_FLOAT_EQ(composition->onion_skin.next_tint_rgba[2], 1.0f);
    EXPECT_EQ(
        composition->onion_skin.sampling,
        AnimationAPP::OnionSkinSampling::ByTimelineFrame);
}

TEST_F(EngineCommandFixture, RasterExposureFrameRangeCommandRejectsMalformedBridgePayloads) {
    create_engine();

    const ExposureFrameRangeCommandPayloadV1ForTest valid_payload{
        1u,
        1u,
        1u,
        0,
        0,
        1};
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            {}),
        ENGINE_STATUS_INVALID_ARGUMENT);

    std::vector<std::uint8_t> truncated = encode_test_payload(valid_payload);
    ASSERT_GT(truncated.size(), 1u);
    truncated.pop_back();
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            truncated),
        ENGINE_STATUS_INVALID_ARGUMENT);

    std::vector<std::uint8_t> trailing = encode_test_payload(valid_payload);
    trailing.push_back(0u);
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            trailing),
        ENGINE_STATUS_INVALID_ARGUMENT);

    ExposureFrameRangeCommandPayloadV1ForTest payload = valid_payload;
    payload.version = 3u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_UNSUPPORTED);

    payload = valid_payload;
    payload.composition_id = 0u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.layer_id = 0u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.original_start_frame = -1;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.start_frame = -1;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.end_frame_exclusive = payload.start_frame;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, RasterExposureFrameRangeCommandUpdatesTimeline) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            ExposureFrameRangeCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                0,
                2,
                7}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_RASTER_EXPOSURE_FRAME_RANGE,
            ExposureFrameRangeCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                -1,
                2,
                7}),
        ENGINE_STATUS_INVALID_ARGUMENT);

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    EngineRasterLayerTimeline raster_timelines[1] = {
        engine_raster_layer_timeline_defaults_v1(),
    };
    EngineExposureSpanSummary exposures[2] = {};
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            raster_timelines,
            1u,
            exposures,
            2u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(timeline.exposure_count, 1u);
    EXPECT_EQ(exposures[0].start, 2);
    EXPECT_EQ(exposures[0].length, 5);
}

TEST_F(EngineCommandFixture, PaintExposureOptionsCarryCreationSettingsToTimeline) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    PaintLayerExposureOptionsCommandPayloadV1ForTest options;
    options.composition_id = 1u;
    options.layer_id = raster_layer_id;
    options.creation_mode = ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE;
    options.fixed_exposure_length = 6u;
    options.pre_behavior = ENGINE_PRE_POST_HOLD;
    options.post_behavior = ENGINE_PRE_POST_LOOP;
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_PAINT_LAYER_EXPOSURE_OPTIONS,
            options),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    EngineRasterLayerTimeline layers[1] = {
        engine_raster_layer_timeline_defaults_v1(),
    };
    EngineExposureSpanSummary exposures[8] = {};
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            layers,
            1u,
            exposures,
            8u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(timeline.raster_layer_count, 1u);
    EXPECT_EQ(layers[0].layer_id, raster_layer_id);
    EXPECT_EQ(layers[0].creation_mode, ENGINE_EXPOSURE_CREATION_FIXED_EXPOSURE);
    EXPECT_EQ(layers[0].fixed_exposure_length, 6u);
    EXPECT_EQ(layers[0].pre_behavior, ENGINE_PRE_POST_HOLD);
    EXPECT_EQ(layers[0].post_behavior, ENGINE_PRE_POST_LOOP);
}

TEST_F(EngineCommandFixture, FirstPointerDownOnEmptyLayerDoesNotCreateDrawing) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 12u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;

    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 5), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 16.0f;
    pointer.y = 16.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path =
        m_docs_path + "/paint_on_empty_layer_does_not_create_drawing.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));

    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(composition, nullptr);
    const AnimationAPP::RasterLayer* raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *composition,
            raster_layer_id);
    ASSERT_NE(raster, nullptr);
    EXPECT_TRUE(raster->exposures.empty());
    EXPECT_TRUE(loaded.raster_payloads.empty());
}

TEST_F(EngineCommandFixture, CreateCompositionLayerRejectsMissingCompositionIds) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams detached_params =
        engine_composition_settings_params_defaults_v1();
    detached_params.width = 16u;
    detached_params.height = 16u;
    detached_params.duration_frames = 12u;
    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &detached_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams missing_parent =
        engine_layer_create_params_defaults_v1();
    missing_parent.composition_id = 999u;
    missing_parent.source_composition_id = detached_composition_id;
    std::uint32_t layer_id = 99u;
    EXPECT_EQ(
        engine_create_composition_layer(m_handle, &missing_parent, &layer_id),
        ENGINE_STATUS_ENGINE_FAILURE);
    EXPECT_EQ(layer_id, 0u);

    EngineLayerCreateParams missing_source =
        engine_layer_create_params_defaults_v1();
    missing_source.composition_id = 1u;
    missing_source.source_composition_id = 999u;
    layer_id = 99u;
    EXPECT_EQ(
        engine_create_composition_layer(m_handle, &missing_source, &layer_id),
        ENGINE_STATUS_ENGINE_FAILURE);
    EXPECT_EQ(layer_id, 0u);
}

TEST_F(EngineCommandFixture, RenameCompositionUpdatesSnapshot) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        engine_rename_composition(m_handle, 1u, "Root Composite"),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(snapshot.composition_count, 1u);

    std::vector<EngineCompositionSummary> compositions(snapshot.composition_count);
    for (EngineCompositionSummary& composition : compositions) {
        composition = engine_composition_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_project_snapshot(
            m_handle,
            &snapshot,
            compositions.data(),
            static_cast<std::uint32_t>(compositions.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(compositions.size(), 1u);
    EXPECT_EQ(std::string(compositions[0].name), "Root Composite");
}

TEST_F(EngineCommandFixture, ProjectSnapshotReturnsRootComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 24u;
    create_params.fps_numerator = 24u;
    create_params.duration_frames = 48u;
    create_params.background_rgba[0] = 0.1f;
    create_params.background_rgba[1] = 0.2f;
    create_params.background_rgba[2] = 0.3f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.default_composition_id, 1u);
    EXPECT_EQ(snapshot.active_composition_id, 1u);
    EXPECT_EQ(snapshot.composition_count, 1u);

    std::vector<EngineCompositionSummary> compositions(snapshot.composition_count);
    for (EngineCompositionSummary& composition : compositions) {
        composition = engine_composition_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_project_snapshot(
            m_handle,
            &snapshot,
            compositions.data(),
            static_cast<std::uint32_t>(compositions.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(compositions.size(), 1u);
    EXPECT_EQ(compositions[0].composition_id, 1u);
    EXPECT_EQ(std::string(compositions[0].name), "Composition 1");
    EXPECT_EQ(compositions[0].width, 32u);
    EXPECT_EQ(compositions[0].height, 24u);
    EXPECT_EQ(compositions[0].fps_numerator, 24u);
    EXPECT_EQ(compositions[0].duration_frames, 48u);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[0], 0.1f);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[1], 0.2f);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[2], 0.3f);
}

TEST_F(EngineCommandFixture, ProjectSnapshotListsDetachedCompositionAndDefault) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 9u;
    composition_params.duration_frames = 12u;
    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_set_default_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.default_composition_id, detached_composition_id);
    EXPECT_EQ(snapshot.active_composition_id, 1u);
    ASSERT_EQ(snapshot.composition_count, 2u);

    std::vector<EngineCompositionSummary> compositions(snapshot.composition_count);
    for (EngineCompositionSummary& composition : compositions) {
        composition = engine_composition_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_project_snapshot(
            m_handle,
            &snapshot,
            compositions.data(),
            static_cast<std::uint32_t>(compositions.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(compositions.size(), 2u);
    EXPECT_EQ(compositions[0].composition_id, 1u);
    EXPECT_EQ(compositions[1].composition_id, detached_composition_id);
    EXPECT_EQ(std::string(compositions[1].name), "Composition 2");
    EXPECT_EQ(compositions[1].width, 16u);
    EXPECT_EQ(compositions[1].height, 9u);
    EXPECT_EQ(compositions[1].duration_frames, 12u);
}

TEST_F(EngineCommandFixture, LoadProjectSnapshotPreservesSavedActiveComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;
    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_set_default_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path =
        m_docs_path + "/project_snapshot_open_default.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_load_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.default_composition_id, detached_composition_id);
    EXPECT_EQ(snapshot.active_composition_id, 1u);
    EXPECT_EQ(snapshot.composition_count, 2u);
}

TEST_F(EngineCommandFixture, EmptyCompositionAcceptsPointerAndActiveSelection) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;

    std::uint32_t empty_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &empty_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(empty_composition_id, 0u);

    ASSERT_EQ(
        engine_set_active_composition(m_handle, empty_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_set_active_layer(m_handle, empty_composition_id, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 8.0f;
    pointer.y = 8.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 9.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
}

TEST_F(EngineCommandFixture, HiddenActiveRasterLayerIgnoresPointerStroke) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    create_params.background_rgba[0] = 1.0f;
    create_params.background_rgba[1] = 1.0f;
    create_params.background_rgba[2] = 1.0f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    std::vector<std::uint8_t> visible_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, visible_pixels).rendered, 1);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    std::vector<std::uint8_t> hidden_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, hidden_pixels).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 8.0f;
    pointer.y = 16.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 24.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> after_pointer_pixels = hidden_pixels;
    EXPECT_EQ(engine_render_frame(m_handle, 0u, after_pointer_pixels.data(), 0).rendered, 0);
    EXPECT_TRUE(std::equal(
        hidden_pixels.begin(),
        hidden_pixels.end(),
        after_pointer_pixels.begin(),
        after_pointer_pixels.end()));

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 1u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    std::vector<std::uint8_t> after_unhide_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, after_unhide_pixels).rendered, 1);
    EXPECT_TRUE(std::equal(
        visible_pixels.begin(),
        visible_pixels.end(),
        after_unhide_pixels.begin(),
        after_unhide_pixels.end()));
}

TEST_F(EngineCommandFixture, HiddenActiveLayerDoesNotBlockOpeningComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;
    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = detached_composition_id;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{
                1u,
                detached_composition_id,
                raster_layer_id,
                0u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_set_active_composition(m_handle, 1u), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_set_active_composition(m_handle, detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot snapshot = engine_project_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &snapshot, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.active_composition_id, detached_composition_id);
}

TEST_F(EngineCommandFixture, CompositionLayerListAndMutationsUseNativeDocument) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.composition_id, 1u);
    EXPECT_EQ(list.layer_count, 0u);
    EXPECT_EQ(list.active_layer_id, 0u);

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 16u;
    composition_params.height = 16u;
    composition_params.duration_frames = 12u;
    std::uint32_t source_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &composition_params,
            &source_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(source_composition_id, 0u);

    EngineLayerCreateParams composition_layer_params =
        engine_layer_create_params_defaults_v1();
    composition_layer_params.composition_id = 1u;
    composition_layer_params.source_composition_id = source_composition_id;
    std::uint32_t composition_layer_id = 0u;
    ASSERT_EQ(
        engine_create_composition_layer(
            m_handle,
            &composition_layer_params,
            &composition_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(composition_layer_id, 0u);

    list = engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 2u);
    EXPECT_EQ(list.active_layer_id, raster_layer_id);

    std::vector<EngineLayerSummary> layers(list.layer_count);
    for (EngineLayerSummary& layer : layers) {
        layer = engine_layer_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers.data(),
            static_cast<std::uint32_t>(layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(layers.size(), 2u);
    EXPECT_EQ(layers[0].layer_id, raster_layer_id);
    EXPECT_EQ(layers[0].kind, static_cast<std::uint32_t>(ENGINE_LAYER_KIND_RASTER));
    EXPECT_EQ(layers[0].visible, 1u);
    EXPECT_STREQ(layers[0].name, "Paint 1");
    EXPECT_EQ(layers[0].label_slot, 0u);
    EXPECT_EQ(layers[1].layer_id, composition_layer_id);
    EXPECT_EQ(layers[1].kind, static_cast<std::uint32_t>(ENGINE_LAYER_KIND_COMPOSITION));
    EXPECT_EQ(layers[1].source_composition_id, source_composition_id);

    ASSERT_EQ(
        engine_set_active_layer(m_handle, 1u, composition_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    list = engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.active_layer_id, composition_layer_id);
    ASSERT_EQ(
        engine_set_active_layer(m_handle, 1u, raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_RENAME_LAYER,
            LayerNameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, "Ink"}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_LABEL_SLOT,
            LayerLabelSlotCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                13u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_LABEL_SLOT,
            LayerLabelSlotCommandPayloadV1ForTest{1u, 1u, 999999u, 1u}),
        ENGINE_STATUS_ENGINE_FAILURE);
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_LABEL_SLOT,
            LayerLabelSlotCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                17u}),
        ENGINE_STATUS_INVALID_ARGUMENT);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_MOVE_LAYER,
            LayerMoveCommandPayloadV1ForTest{
                1u,
                1u,
                composition_layer_id,
                raster_layer_id}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    list = engine_composition_layer_list_defaults_v1();
    for (EngineLayerSummary& layer : layers) {
        layer = engine_layer_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers.data(),
            static_cast<std::uint32_t>(layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(layers[0].layer_id, composition_layer_id);
    EXPECT_EQ(layers[0].order, 0u);
    EXPECT_EQ(layers[1].layer_id, raster_layer_id);
    EXPECT_EQ(layers[1].order, 1u);
    EXPECT_STREQ(layers[1].name, "Ink");
    EXPECT_EQ(layers[1].label_slot, 13u);
    EXPECT_EQ(layers[1].visible, 0u);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_LAYER,
            LayerIdCommandPayloadV1ForTest{1u, 1u, raster_layer_id}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    list = engine_composition_layer_list_defaults_v1();
    layers.assign(1u, engine_layer_summary_defaults_v1());
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, layers.data(), 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    EXPECT_EQ(list.active_layer_id, 0u);
    EXPECT_EQ(layers[0].layer_id, composition_layer_id);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_LAYER,
            LayerIdCommandPayloadV1ForTest{1u, 1u, composition_layer_id}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    list = engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(list.layer_count, 0u);
}

TEST_F(EngineCommandFixture, LoadedMediaLayerSummaryIncludesMediaMetadata) {
    create_engine();

    AnimationAPP::ProjectDocument document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* root =
        AnimationAPP::find_default_composition(document);
    ASSERT_NE(root, nullptr);

    AnimationAPP::Layer media_layer;
    media_layer.id = AnimationAPP::next_layer_id(*root);
    media_layer.name = "Shot 010";
    media_layer.kind = AnimationAPP::LayerKind::Media;
    media_layer.visible = true;
    media_layer.opacity = 0.75f;
    media_layer.frame_range.start_frame = 5;
    media_layer.frame_range.end_frame_exclusive = 85;
    media_layer.transform.anchor = {960.0f, 540.0f};
    media_layer.render_revision = 1u;
    media_layer.transform_revision = 1u;
    media_layer.content_revision = 1u;

    AnimationAPP::MediaLayerContent& media = media_layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::Video;
    media.primary_uri = "file:///D:/missing/shot010.mov";
    media.width = 1920u;
    media.height = 1080u;
    media.source_fps_num = 30000u;
    media.source_fps_den = 1001u;
    media.duration_frames = 240u;
    media.source_in_frame = 0;
    media.source_out_frame_exclusive = 240;
    media.source_in_seconds = 0.0;
    media.source_out_seconds = 8.0;
    media.playback_rate = 1.0f;
    media.timing_mode = AnimationAPP::MediaTimingMode::PreserveSourceTiming;
    media.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;

    root->layers.push_back(media_layer);
    root->active_layer_id = media_layer.id;

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_tiles = read_unexpected_raster_layer;

    const std::filesystem::path save_path =
        std::filesystem::path(m_docs_path) / "media_summary_roundtrip.aapp";
    ASSERT_TRUE(AnimationAPP::save_project(document, source, save_path.string().c_str()));

    ASSERT_EQ(engine_load_project(m_handle, save_path.string().c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionLayerList list = engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, root->id, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    ASSERT_EQ(list.active_layer_id, media_layer.id);

    std::array<EngineLayerSummary, 1> layers{
        engine_layer_summary_defaults_v1()};
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            root->id,
            &list,
            layers.data(),
            static_cast<std::uint32_t>(layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const EngineLayerSummary& summary = layers.front();
    EXPECT_EQ(summary.layer_id, media_layer.id);
    EXPECT_EQ(summary.kind, static_cast<std::uint32_t>(ENGINE_LAYER_KIND_MEDIA));
    EXPECT_EQ(summary.visible, 1u);
    EXPECT_EQ(summary.source_composition_id, 0u);
    EXPECT_EQ(
        summary.media_source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_VIDEO));
    EXPECT_EQ(summary.media_width, 1920u);
    EXPECT_EQ(summary.media_height, 1080u);
    EXPECT_EQ(summary.media_duration_frames, 240u);
    EXPECT_EQ(summary.media_fps_numerator, 30000u);
    EXPECT_EQ(summary.media_fps_denominator, 1001u);
    EXPECT_EQ(summary.media_resolved, 0u);
    EXPECT_EQ(summary.media_missing, 1u);
    EXPECT_EQ(summary.start_frame, 5);
    EXPECT_EQ(summary.end_frame_exclusive, 85);
    EXPECT_STREQ(summary.name, "Shot 010");
}

TEST_F(EngineCommandFixture, ImportUserProgressiveJpegsDoesNotHang) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 640u;
    create_params.height = 360u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    struct Case {
        const char* path;
        std::uint32_t width;
        std::uint32_t height;
    };
    const Case cases[] = {
        {"C:/Users/yup_c/Downloads/HKLwVUcaoAAEuSq.jpg", 600u, 800u},
        {"C:/Users/yup_c/Downloads/HKJ1Tr8bgAAyigH.jpg", 1080u, 992u},
    };

    for (const Case& c : cases) {
        EngineMediaImportFileParams import_params =
            engine_media_import_file_params_defaults_v1();
        import_params.composition_id = 1u;
        import_params.path = c.path;

        EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
        ASSERT_EQ(
            engine_import_media_file(m_handle, &import_params, &batch),
            ENGINE_STATUS_OK)
            << c.path << ": " << (engine_last_error() ? engine_last_error() : "");
        ASSERT_EQ(batch.item_count, 1u) << c.path;

        const EngineImportedMediaSummary& imported = batch.items[0];
        EXPECT_EQ(
            imported.source_type,
            static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE));
        EXPECT_EQ(imported.width, c.width);
        EXPECT_EQ(imported.height, c.height);
    }
}

TEST_F(EngineCommandFixture, ImportMediaFileAndCreateMediaLayerRoundTrip) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 640u;
    create_params.height = 360u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 120u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path import_png =
        std::filesystem::path(m_docs_path) / "phase11_media_import.png";
    ASSERT_TRUE(write_png_file(
        import_png,
        make_solid_image(16, 12, 200u, 100u, 50u)));

    const std::string import_path = import_png.string();
    EngineMediaImportFileParams import_params =
        engine_media_import_file_params_defaults_v1();
    import_params.composition_id = 1u;
    import_params.path = import_path.c_str();

    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_file(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    const EngineImportedMediaSummary& imported = batch.items[0];
    EXPECT_EQ(
        imported.source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_STATIC_IMAGE));
    EXPECT_EQ(
        imported.timing_mode,
        static_cast<std::uint32_t>(ENGINE_MEDIA_TIMING_MODE_USE_COMPOSITION_FPS));
    EXPECT_EQ(imported.width, 16u);
    EXPECT_EQ(imported.height, 12u);
    EXPECT_EQ(imported.duration_frames, 1u);
    EXPECT_EQ(imported.default_layer_duration_frames, 120u);
    ASSERT_NE(imported.primary_uri, nullptr);
    EXPECT_NE(std::string(imported.primary_uri).find("phase11_media_import.png"),
              std::string::npos);

    EngineMediaLayerCreateParams layer_params =
        engine_media_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    layer_params.label_slot = 5u;
    layer_params.start_frame = 3;
    layer_params.layer_duration_frames = 45u;
    layer_params.source_type = imported.source_type;
    layer_params.timing_mode = imported.timing_mode;
    layer_params.alpha_mode = imported.alpha_mode;
    layer_params.stream_index = imported.stream_index;
    layer_params.width = imported.width;
    layer_params.height = imported.height;
    layer_params.source_fps_numerator = imported.source_fps_numerator;
    layer_params.source_fps_denominator = imported.source_fps_denominator;
    layer_params.interpret_fps_numerator = imported.interpret_fps_numerator;
    layer_params.interpret_fps_denominator = imported.interpret_fps_denominator;
    layer_params.duration_frames = imported.duration_frames;
    layer_params.sequence_entry_count = imported.sequence_entry_count;
    layer_params.source_in_frame = imported.source_in_frame;
    layer_params.source_out_frame_exclusive =
        imported.source_out_frame_exclusive;
    layer_params.source_in_seconds = imported.source_in_seconds;
    layer_params.source_out_seconds = imported.source_out_seconds;
    layer_params.playback_rate = imported.playback_rate;
    layer_params.source_revision = imported.source_revision;
    layer_params.primary_uri = imported.primary_uri;
    layer_params.sequence_pattern = imported.sequence_pattern;
    layer_params.sequence_entries = imported.sequence_entries;
    const char* explicit_name = "Imported Still";
    layer_params.name = explicit_name;

    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_media_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);

    const std::filesystem::path save_path =
        std::filesystem::path(m_docs_path) / "phase11_media_layer_roundtrip.aapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.string().c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path.string(), &loaded));
    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(composition, nullptr);
    const AnimationAPP::Layer* layer =
        AnimationAPP::find_layer_by_id(*composition, layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_EQ(layer->kind, AnimationAPP::LayerKind::Media);
    EXPECT_EQ(layer->label_slot, 5u);
    EXPECT_EQ(layer->frame_range.start_frame, 3);
    EXPECT_EQ(layer->frame_range.end_frame_exclusive, 48);
    EXPECT_EQ(layer->name, "Imported Still");

    const AnimationAPP::MediaLayerContent* media =
        AnimationAPP::media_content(*layer);
    ASSERT_NE(media, nullptr);
    EXPECT_EQ(media->source_type, AnimationAPP::MediaSourceType::StaticImage);
    EXPECT_EQ(media->width, 16u);
    EXPECT_EQ(media->height, 12u);
    EXPECT_EQ(media->duration_frames, 1u);
    EXPECT_EQ(media->timing_mode, AnimationAPP::MediaTimingMode::UseCompositionFps);
    EXPECT_TRUE(media->sequence_entries.empty());
    EXPECT_NE(media->primary_uri.find("phase11_media_import.png"), std::string::npos);

    layer_params.start_frame = 60;
    layer_params.layer_duration_frames = 0u;
    layer_params.name = "Implicit Still";
    std::uint32_t implicit_layer_id = 0u;
    ASSERT_EQ(
        engine_create_media_layer(m_handle, &layer_params, &implicit_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(implicit_layer_id, 0u);
    EngineCompositionLayerList layer_list =
        engine_composition_layer_list_defaults_v1();
    std::array<EngineLayerSummary, 2> layer_summaries{};
    for (EngineLayerSummary& summary : layer_summaries) {
        summary = engine_layer_summary_defaults_v1();
    }
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &layer_list,
            layer_summaries.data(),
            static_cast<std::uint32_t>(layer_summaries.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(layer_list.layer_count, 2u);
    const EngineLayerSummary& implicit_summary = layer_summaries[1];
    EXPECT_EQ(implicit_summary.layer_id, implicit_layer_id);
    EXPECT_EQ(implicit_summary.start_frame, 60);
    EXPECT_EQ(implicit_summary.end_frame_exclusive, 120);

    engine_release_imported_media_batch(&batch);
}

TEST_F(EngineCommandFixture, ImportMediaFolderAndLayerEffectsRoundTrip) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 640u;
    create_params.height = 360u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 96u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::filesystem::path sequence_folder =
        std::filesystem::path(m_docs_path) / "phase11_sequence";
    std::filesystem::create_directories(sequence_folder);
    for (int index = 0; index < 3; ++index) {
        char filename[32] = {};
        std::snprintf(filename, sizeof(filename), "shot_%04d.png", index + 1);
        ASSERT_TRUE(write_png_file(
            sequence_folder / filename,
            make_solid_image(
                24,
                18,
                static_cast<std::uint8_t>(40 + index * 40),
                static_cast<std::uint8_t>(20 + index * 20),
                30u)));
    }

    const std::string folder_path = sequence_folder.string();
    EngineMediaImportFolderParams import_params =
        engine_media_import_folder_params_defaults_v1();
    import_params.composition_id = 1u;
    import_params.folder_path = folder_path.c_str();

    EngineImportedMediaBatch batch = engine_imported_media_batch_defaults_v1();
    ASSERT_EQ(
        engine_import_media_folder(m_handle, &import_params, &batch),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(batch.item_count, 1u);

    const EngineImportedMediaSummary& imported = batch.items[0];
    EXPECT_EQ(
        imported.source_type,
        static_cast<std::uint32_t>(ENGINE_MEDIA_SOURCE_TYPE_IMAGE_SEQUENCE));
    EXPECT_EQ(imported.width, 24u);
    EXPECT_EQ(imported.height, 18u);
    EXPECT_EQ(imported.duration_frames, 3u);
    EXPECT_EQ(imported.sequence_entry_count, 3u);
    ASSERT_NE(imported.sequence_entries, nullptr);
    EXPECT_NE(std::string(imported.sequence_entries[0]).find("shot_0001.png"),
              std::string::npos);

    EngineMediaLayerCreateParams layer_params =
        engine_media_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    layer_params.label_slot = 9u;
    layer_params.start_frame = 8;
    layer_params.layer_duration_frames = imported.default_layer_duration_frames;
    layer_params.source_type = imported.source_type;
    layer_params.timing_mode = imported.timing_mode;
    layer_params.alpha_mode = imported.alpha_mode;
    layer_params.stream_index = imported.stream_index;
    layer_params.width = imported.width;
    layer_params.height = imported.height;
    layer_params.source_fps_numerator = imported.source_fps_numerator;
    layer_params.source_fps_denominator = imported.source_fps_denominator;
    layer_params.interpret_fps_numerator = imported.interpret_fps_numerator;
    layer_params.interpret_fps_denominator = imported.interpret_fps_denominator;
    layer_params.duration_frames = imported.duration_frames;
    layer_params.sequence_entry_count = imported.sequence_entry_count;
    layer_params.source_in_frame = imported.source_in_frame;
    layer_params.source_out_frame_exclusive =
        imported.source_out_frame_exclusive;
    layer_params.source_in_seconds = imported.source_in_seconds;
    layer_params.source_out_seconds = imported.source_out_seconds;
    layer_params.playback_rate = imported.playback_rate;
    layer_params.source_revision = imported.source_revision;
    layer_params.primary_uri = imported.primary_uri;
    layer_params.sequence_pattern = imported.sequence_pattern;
    layer_params.sequence_entries = imported.sequence_entries;

    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_media_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);

    engine_release_imported_media_batch(&batch);
}

TEST_F(EngineCommandFixture, LayerFrameRangeCommandRejectsMalformedBridgePayloads) {
    create_engine();

    const LayerFrameRangeCommandPayloadV1ForTest valid_payload{
        1u,
        1u,
        1u,
        0,
        1};
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            {}),
        ENGINE_STATUS_INVALID_ARGUMENT);

    std::vector<std::uint8_t> truncated = encode_test_payload(valid_payload);
    ASSERT_GT(truncated.size(), 1u);
    truncated.pop_back();
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            truncated),
        ENGINE_STATUS_INVALID_ARGUMENT);

    std::vector<std::uint8_t> trailing = encode_test_payload(valid_payload);
    trailing.push_back(0u);
    EXPECT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            trailing),
        ENGINE_STATUS_INVALID_ARGUMENT);

    LayerFrameRangeCommandPayloadV1ForTest payload = valid_payload;
    payload.version = 3u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            payload),
        ENGINE_STATUS_UNSUPPORTED);

    payload = valid_payload;
    payload.composition_id = 0u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.layer_id = 0u;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.start_frame = -1;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);

    payload = valid_payload;
    payload.end_frame_exclusive = payload.start_frame;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            payload),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, LayerFrameRangeCommandUpdatesNativeTruth) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 10u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 4), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerFrameRangeParams range =
        engine_layer_frame_range_params_defaults_v1();
    range.composition_id = 1u;
    range.layer_id = raster_layer_id;
    range.start_frame = 4;
    range.end_frame_exclusive = 10;
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            LayerFrameRangeCommandPayloadV1ForTest{
                1u,
                range.composition_id,
                range.layer_id,
                range.start_frame,
                range.end_frame_exclusive}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    std::vector<EngineLayerSummary> layers(
        1u,
        engine_layer_summary_defaults_v1());
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, layers.data(), 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    EXPECT_EQ(layers[0].layer_id, raster_layer_id);
    EXPECT_EQ(layers[0].start_frame, 4);
    EXPECT_EQ(layers[0].end_frame_exclusive, 10);

    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 3}),
        ENGINE_STATUS_ENGINE_FAILURE);
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 10}),
        ENGINE_STATUS_ENGINE_FAILURE);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 4}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerFrameRangeParams invalid_range = range;
    invalid_range.end_frame_exclusive = 25;
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_FRAME_RANGE,
            LayerFrameRangeCommandPayloadV1ForTest{
                1u,
                invalid_range.composition_id,
                invalid_range.layer_id,
                invalid_range.start_frame,
            invalid_range.end_frame_exclusive}),
        ENGINE_STATUS_ENGINE_FAILURE);
}

TEST_F(EngineCommandFixture, AudioLayerMixItemsFollowAnimatedGainAndFrameRangeEdits) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 48u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 10), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::ProjectDocument& document = session.document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(composition, nullptr);

    auto make_imported_audio = [](std::uint64_t source_id,
                                  std::uint32_t stream_index,
                                  const char* name)
        -> AnimationAPP::ImportedMediaSource {
        AnimationAPP::ImportedMediaSource imported;
        imported.source_id = source_id;
        imported.content.source_type = AnimationAPP::MediaSourceType::Audio;
        imported.content.primary_uri =
            std::string("file:///D:/media/") + name;
        imported.content.stream_index = stream_index;
        imported.content.width = 0u;
        imported.content.height = 0u;
        imported.content.source_fps_num = 0u;
        imported.content.source_fps_den = 0u;
        imported.content.interpret_fps_num = 0u;
        imported.content.interpret_fps_den = 0u;
        imported.content.duration_frames = 48u;
        imported.content.source_in_frame = 0;
        imported.content.source_out_frame_exclusive = 48;
        imported.content.source_in_seconds = 0.0;
        imported.content.source_out_seconds = 2.0;
        imported.content.playback_rate = 1.0f;
        imported.content.timing_mode =
            AnimationAPP::MediaTimingMode::PreserveSourceTiming;
        imported.content.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
        imported.display_name = name;
        imported.default_layer_duration_frames = 48u;
        imported.has_video = false;
        imported.has_audio = true;
        imported.audio_sample_rate = 48000u;
        imported.audio_channel_count = 2u;
        imported.audio_duration_seconds = 2.0;
        imported.can_create_media_layer = false;
        imported.can_create_audio_layer = true;
        return imported;
    };

    document.imported_media.push_back(make_imported_audio(77u, 1u, "voice_a.wav"));
    document.imported_media.push_back(make_imported_audio(78u, 1u, "voice_b.wav"));

    AnimationAPP::AudioLayerContent primary_audio;
    primary_audio.imported_source_id = 77u;
    primary_audio.stream_index = 1u;
    primary_audio.source_start_sample = 1200;
    primary_audio.source_length_samples = 120000;
    primary_audio.gain = 1.0f;
    primary_audio.pan = 0.0f;

    AnimationAPP::Layer* primary_layer = AnimationAPP::create_audio_layer(
        document,
        composition->id,
        primary_audio,
        {5, 25},
        7u,
        "Voice A");
    ASSERT_NE(primary_layer, nullptr);
    const std::uint32_t primary_layer_id = primary_layer->id;

    AnimationAPP::AnimationChannel gain;
    gain.domain = AnimationAPP::PropertyDomain::LayerAudio;
    gain.slot_index = 0u;
    gain.component_index = 0u;
    gain.keyframes.push_back(
        {AnimationAPP::FrameTime{0},
         1.0f,
         AnimationAPP::AnimationInterpolationMode::Linear});
    gain.keyframes.push_back(
        {AnimationAPP::FrameTime{10},
         0.5f,
         AnimationAPP::AnimationInterpolationMode::Linear});
    primary_layer->animation.channels.push_back(gain);

    AnimationAPP::AudioLayerContent secondary_audio;
    secondary_audio.imported_source_id = 78u;
    secondary_audio.stream_index = 1u;
    secondary_audio.source_start_sample = 0;
    secondary_audio.source_length_samples = 64000;
    secondary_audio.gain = 0.25f;
    secondary_audio.pan = -0.5f;

    AnimationAPP::Layer* secondary_layer = AnimationAPP::create_audio_layer(
        document,
        composition->id,
        secondary_audio,
        {12, 20},
        7u,
        "Voice B");
    ASSERT_NE(secondary_layer, nullptr);
    const std::uint32_t secondary_layer_id = secondary_layer->id;

    std::vector<AnimationAPP::AudioLayerMixItem> items;
    ASSERT_TRUE(session.getAudioLayerMixItems(1u, &items));
    ASSERT_EQ(items.size(), 2u);

    EXPECT_EQ(items[0].layer_id, primary_layer_id);
    EXPECT_EQ(items[0].source_id, 77u);
    EXPECT_EQ(items[0].timeline_start_sample, 10000);
    EXPECT_EQ(items[0].timeline_end_sample, 50000);
    EXPECT_EQ(items[0].source_start_sample, 1200);
    EXPECT_EQ(items[0].composition_fps_num, 24u);
    EXPECT_EQ(items[0].composition_fps_den, 1u);
    EXPECT_FLOAT_EQ(items[0].gain, 1.0f);
    ASSERT_EQ(items[0].gain_channel.keyframes.size(), 2u);
    EXPECT_FLOAT_EQ(items[0].gain_channel.keyframes[0].value, 1.0f);
    EXPECT_FLOAT_EQ(items[0].gain_channel.keyframes[1].value, 0.5f);

    EXPECT_EQ(items[1].layer_id, secondary_layer_id);
    EXPECT_EQ(items[1].source_id, 78u);
    EXPECT_EQ(items[1].timeline_start_sample, 24000);
    EXPECT_EQ(items[1].timeline_end_sample, 40000);
    EXPECT_FLOAT_EQ(items[1].gain, 0.25f);
    EXPECT_FLOAT_EQ(items[1].pan, -0.5f);
    EXPECT_TRUE(items[1].gain_channel.keyframes.empty());
    EXPECT_TRUE(items[1].pan_channel.keyframes.empty());

    ASSERT_TRUE(session.setLayerFrameRange(
        instance->renderer(),
        1u,
        primary_layer_id,
        {8, 18}));
    ASSERT_TRUE(session.getAudioLayerMixItems(1u, &items));
    ASSERT_EQ(items.size(), 2u);
    EXPECT_EQ(items[0].timeline_start_sample, 16000);
    EXPECT_EQ(items[0].timeline_end_sample, 36000);
}

TEST_F(EngineCommandFixture, NestedPrecompAudioMapsToLayerInPointAndHonorsAudioGates) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 96u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::ProjectDocument& document = session.document();
    AnimationAPP::Composition* root =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(root, nullptr);

    AnimationAPP::Composition child = *root;
    child.id = 2u;
    child.name = "Child";
    child.fps_num = 12u;
    child.fps_den = 1u;
    child.duration_frames = 24u;
    child.active_frame = AnimationAPP::FrameTime{};
    child.active_layer_id = 0u;
    child.layers.clear();
    document.compositions.push_back(child);
    root = AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(root, nullptr);
    AnimationAPP::Composition* child_comp =
        AnimationAPP::find_composition_by_id(document, 2u);
    ASSERT_NE(child_comp, nullptr);

    AnimationAPP::ImportedMediaSource imported;
    imported.source_id = 101u;
    imported.content.source_type = AnimationAPP::MediaSourceType::Audio;
    imported.content.primary_uri = "file:///D:/media/precomp-tone.wav";
    imported.content.stream_index = 1u;
    imported.content.source_in_seconds = 0.0;
    imported.content.source_out_seconds = 2.0;
    imported.display_name = "precomp-tone.wav";
    imported.default_layer_duration_frames = 24u;
    imported.has_audio = true;
    imported.audio_stream_index = 1u;
    imported.audio_sample_rate = 48000u;
    imported.audio_channel_count = 2u;
    imported.audio_duration_seconds = 2.0;
    imported.can_create_audio_layer = true;
    document.imported_media.push_back(imported);

    AnimationAPP::AudioLayerContent audio;
    audio.imported_source_id = imported.source_id;
    audio.stream_index = imported.audio_stream_index;
    audio.source_start_sample = 0;
    audio.source_length_samples = 0;
    audio.gain = 1.0f;
    audio.pan = 0.0f;

    AnimationAPP::Layer* child_audio = AnimationAPP::create_audio_layer(
        document,
        child_comp->id,
        audio,
        {0, 12},
        3u,
        "Child Tone");
    ASSERT_NE(child_audio, nullptr);

    AnimationAPP::AnimationChannel gain;
    gain.domain = AnimationAPP::PropertyDomain::LayerAudio;
    gain.slot_index = 0u;
    gain.component_index = 0u;
    gain.keyframes.push_back(
        {AnimationAPP::FrameTime{0},
         1.0f,
         AnimationAPP::AnimationInterpolationMode::Linear});
    gain.keyframes.push_back(
        {AnimationAPP::FrameTime{12},
         0.5f,
         AnimationAPP::AnimationInterpolationMode::Linear});
    child_audio->animation.channels.push_back(gain);

    AnimationAPP::Layer* precomp_layer = AnimationAPP::create_composition_layer(
        document,
        root->id,
        child_comp->id,
        2u);
    ASSERT_NE(precomp_layer, nullptr);
    precomp_layer->frame_range.start_frame = 24;
    precomp_layer->frame_range.end_frame_exclusive = 48;

    std::vector<AnimationAPP::AudioLayerMixItem> items;
    ASSERT_TRUE(session.getAudioLayerMixItems(root->id, &items));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].layer_id, child_audio->id);
    EXPECT_EQ(items[0].composition_fps_num, 12u);
    EXPECT_EQ(items[0].composition_fps_den, 1u);
    EXPECT_EQ(items[0].composition_zero_sample, 48000);
    EXPECT_EQ(items[0].timeline_start_sample, 48000);
    EXPECT_EQ(items[0].timeline_end_sample, 96000);
    ASSERT_EQ(items[0].gain_channel.keyframes.size(), 2u);
    EXPECT_EQ(items[0].gain_channel.keyframes[0].frame.frame_index, 0);
    EXPECT_EQ(items[0].gain_channel.keyframes[1].frame.frame_index, 12);

    precomp_layer->visible = false;
    ASSERT_TRUE(session.getAudioLayerMixItems(root->id, &items));
    EXPECT_TRUE(items.empty());

    precomp_layer->visible = true;
    precomp_layer->audio_enabled = false;
    ASSERT_TRUE(session.getAudioLayerMixItems(root->id, &items));
    EXPECT_TRUE(items.empty());

    precomp_layer->audio_enabled = true;
    child_audio->audio_enabled = false;
    ASSERT_TRUE(session.getAudioLayerMixItems(root->id, &items));
    EXPECT_TRUE(items.empty());
}

TEST_F(EngineCommandFixture, DeletingImportedVideoLayerHalvesDoesNotDeleteSiblingLayer) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.fps_numerator = 24u;
    create_params.fps_denominator = 1u;
    create_params.duration_frames = 48u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::ProjectDocument& document = session.document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(composition, nullptr);

    AnimationAPP::ImportedMediaSource imported;
    imported.source_id = 91u;
    imported.content.source_type = AnimationAPP::MediaSourceType::Video;
    imported.content.primary_uri = "file:///D:/media/clip.mp4";
    imported.content.stream_index = 1u;
    imported.content.width = 1920u;
    imported.content.height = 1080u;
    imported.content.source_fps_num = 24u;
    imported.content.source_fps_den = 1u;
    imported.content.interpret_fps_num = 24u;
    imported.content.interpret_fps_den = 1u;
    imported.content.duration_frames = 48u;
    imported.content.source_in_frame = 0;
    imported.content.source_out_frame_exclusive = 48;
    imported.content.source_in_seconds = 0.0;
    imported.content.source_out_seconds = 2.0;
    imported.content.playback_rate = 1.0f;
    imported.content.timing_mode =
        AnimationAPP::MediaTimingMode::PreserveSourceTiming;
    imported.content.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
    imported.display_name = "clip.mp4";
    imported.default_layer_duration_frames = 48u;
    imported.has_video = true;
    imported.has_audio = true;
    imported.audio_stream_index = 2u;
    imported.audio_sample_rate = 44100u;
    imported.audio_channel_count = 2u;
    imported.audio_duration_seconds = 2.0;
    imported.can_create_media_layer = true;
    imported.can_create_audio_layer = true;
    document.imported_media.push_back(imported);

    std::uint32_t media_layer_id = 0u;
    ASSERT_TRUE(session.createMediaLayer(
        instance->renderer(),
        1u,
        imported,
        AnimationAPP::FrameIndex{0},
        48u,
        1u,
        "clip video",
        &media_layer_id));
    ASSERT_NE(media_layer_id, 0u);

    AnimationAPP::AudioLayerContent audio;
    audio.imported_source_id = imported.source_id;
    audio.stream_index = imported.audio_stream_index;
    audio.source_start_sample = 0;
    audio.source_length_samples = 0;
    audio.gain = 1.0f;
    audio.pan = 0.0f;

    std::uint32_t audio_layer_id = 0u;
    ASSERT_TRUE(session.createAudioLayer(
        instance->renderer(),
        1u,
        audio,
        true,
        AnimationAPP::FrameIndex{0},
        48u,
        2u,
        "clip audio",
        &audio_layer_id));
    ASSERT_NE(audio_layer_id, 0u);

    std::vector<AnimationAPP::AudioLayerMixItem> items;
    ASSERT_TRUE(session.getAudioLayerMixItems(1u, &items));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].layer_id, audio_layer_id);

    ASSERT_TRUE(instance->deleteLayer(1u, media_layer_id));
    ASSERT_EQ(composition->layers.size(), 1u);
    EXPECT_EQ(composition->layers[0].id, audio_layer_id);
    EXPECT_NE(AnimationAPP::audio_content(composition->layers[0]), nullptr);
    ASSERT_TRUE(session.getAudioLayerMixItems(1u, &items));
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].layer_id, audio_layer_id);

    ASSERT_TRUE(session.createMediaLayer(
        instance->renderer(),
        1u,
        imported,
        AnimationAPP::FrameIndex{0},
        48u,
        1u,
        "clip video",
        &media_layer_id));
    ASSERT_NE(media_layer_id, 0u);

    ASSERT_TRUE(instance->deleteLayer(1u, audio_layer_id));
    ASSERT_EQ(composition->layers.size(), 1u);
    EXPECT_EQ(composition->layers[0].id, media_layer_id);
    EXPECT_NE(AnimationAPP::media_content(composition->layers[0]), nullptr);
    ASSERT_TRUE(session.getAudioLayerMixItems(1u, &items));
    EXPECT_TRUE(items.empty());
}

TEST_F(EngineCommandFixture, ImportedMediaDefaultDurationUsesTargetCompositionFps) {
    create_engine();

    EngineCompositionSettingsParams root_params =
        engine_composition_settings_params_defaults_v1();
    root_params.width = 32u;
    root_params.height = 32u;
    root_params.fps_numerator = 24u;
    root_params.fps_denominator = 1u;
    root_params.duration_frames = 12000u;
    ASSERT_EQ(engine_create_project(m_handle, &root_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams target_params =
        engine_composition_settings_params_defaults_v1();
    target_params.width = 32u;
    target_params.height = 32u;
    target_params.fps_numerator = 30u;
    target_params.fps_denominator = 1u;
    target_params.duration_frames = 12000u;
    std::uint32_t target_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(
            m_handle,
            &target_params,
            &target_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::ProjectDocument& document = session.document();

    AnimationAPP::ImportedMediaSource imported;
    imported.source_id = 91u;
    imported.content.source_type = AnimationAPP::MediaSourceType::Video;
    imported.content.primary_uri = "file:///D:/media/clip.mp4";
    imported.content.stream_index = 1u;
    imported.content.width = 1920u;
    imported.content.height = 1080u;
    imported.content.source_fps_num = 30000u;
    imported.content.source_fps_den = 1001u;
    imported.content.interpret_fps_num = 0u;
    imported.content.interpret_fps_den = 0u;
    imported.content.duration_frames = 8347u;
    imported.content.source_in_frame = 0;
    imported.content.source_out_frame_exclusive = 8347;
    imported.content.source_in_seconds = 0.0;
    imported.content.source_out_seconds = 278.511567;
    imported.content.playback_rate = 1.0f;
    imported.content.timing_mode =
        AnimationAPP::MediaTimingMode::PreserveSourceTiming;
    imported.content.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;
    imported.display_name = "clip.mp4";
    imported.default_layer_duration_frames = 6685u;
    imported.has_video = true;
    imported.has_audio = true;
    imported.audio_stream_index = 2u;
    imported.audio_sample_rate = 44100u;
    imported.audio_channel_count = 2u;
    imported.audio_duration_seconds = 278.511567;
    imported.can_create_media_layer = true;
    imported.can_create_audio_layer = true;
    document.imported_media.push_back(imported);

    std::uint32_t media_layer_id = 0u;
    ASSERT_TRUE(session.createMediaLayer(
        instance->renderer(),
        target_composition_id,
        imported,
        AnimationAPP::FrameIndex{0},
        0u,
        1u,
        "clip video",
        &media_layer_id));

    AnimationAPP::AudioLayerContent audio;
    audio.imported_source_id = imported.source_id;
    audio.stream_index = imported.audio_stream_index;
    audio.source_start_sample = 0;
    audio.source_length_samples = 0;
    audio.gain = 1.0f;
    audio.pan = 0.0f;

    std::uint32_t audio_layer_id = 0u;
    ASSERT_TRUE(session.createAudioLayer(
        instance->renderer(),
        target_composition_id,
        audio,
        true,
        AnimationAPP::FrameIndex{0},
        0u,
        2u,
        "clip audio",
        &audio_layer_id));

    const AnimationAPP::Composition* target =
        AnimationAPP::find_composition_by_id(document, target_composition_id);
    ASSERT_NE(target, nullptr);
    const AnimationAPP::Layer* media_layer =
        AnimationAPP::find_layer_by_id(*target, media_layer_id);
    const AnimationAPP::Layer* audio_layer =
        AnimationAPP::find_layer_by_id(*target, audio_layer_id);
    ASSERT_NE(media_layer, nullptr);
    ASSERT_NE(audio_layer, nullptr);
    EXPECT_EQ(media_layer->frame_range.end_frame_exclusive, 8356);
    EXPECT_EQ(audio_layer->frame_range.end_frame_exclusive, 8356);
}

TEST_F(EngineCommandFixture, LayerPropertiesCommandUpdatesSummaryAndClampsOpacity) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 48u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 48u * 4u, 0u);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_PROPERTIES,
            LayerPropertiesCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                12.0f,
                -8.0f,
                1.2f,
                0.8f,
                30.0f,
                32.0f,
                24.0f,
                1.5f}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    std::vector<EngineLayerSummary> layers(
        1u,
        engine_layer_summary_defaults_v1());
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, layers.data(), 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    ASSERT_EQ(layers[0].layer_id, raster_layer_id);
    EXPECT_NEAR(layers[0].position_x, 12.0f, 0.0001f);
    EXPECT_NEAR(layers[0].position_y, -8.0f, 0.0001f);
    EXPECT_NEAR(layers[0].scale_x, 1.2f, 0.0001f);
    EXPECT_NEAR(layers[0].scale_y, 0.8f, 0.0001f);
    EXPECT_NEAR(layers[0].rotation_degrees, 30.0f, 0.0001f);
    EXPECT_NEAR(layers[0].anchor_x, 32.0f, 0.0001f);
    EXPECT_NEAR(layers[0].anchor_y, 24.0f, 0.0001f);
    EXPECT_NEAR(layers[0].opacity, 1.0f, 0.0001f);

    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_PROPERTIES,
            LayerPropertiesCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                0.0f,
                0.0f,
                1.0f,
                1.0f,
                0.0f,
                32.0f,
                24.0f,
                -0.25f}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, layers.data(), 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    EXPECT_NEAR(layers[0].opacity, 0.0f, 0.0001f);
}

TEST_F(EngineCommandFixture, DeleteRasterLayerRemovesTimelineAndNewLayerStartsClean) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t first_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &first_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, first_layer_id, 4}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_FRAME_REFERENCE,
            FrameReferenceCommandPayloadV1ForTest{
                1u,
                1u,
                first_layer_id,
                8,
                1u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CLEAR_EXPOSURE,
            FrameCommandPayloadV1ForTest{1u, 1u, first_layer_id, 12}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(timeline.raster_layer_count, 1u);
    ASSERT_GT(timeline.exposure_count, 1u);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_LAYER,
            LayerIdCommandPayloadV1ForTest{1u, 1u, first_layer_id}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    timeline = engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.raster_layer_count, 0u);
    EXPECT_EQ(timeline.exposure_count, 0u);

    std::uint32_t second_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &second_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(second_layer_id, 0u);

    EngineRasterLayerTimeline raster_timelines[1] = {
        engine_raster_layer_timeline_defaults_v1(),
    };
    EngineExposureSpanSummary exposures[8] = {};
    timeline = engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            raster_timelines,
            1u,
            exposures,
            8u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(timeline.raster_layer_count, 1u);
    ASSERT_EQ(timeline.exposure_count, 0u);
    EXPECT_EQ(raster_timelines[0].layer_id, second_layer_id);
}

TEST_F(EngineCommandFixture, DeleteRasterPayloadReferencesCommandRemovesAllRefs) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES,
            RasterPayloadCommandPayloadV1ForTest{1u, 1u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.raster_layer_count, 1u);
    EXPECT_EQ(timeline.exposure_count, 0u);
}

TEST_F(EngineCommandFixture, DeleteRasterPayloadReferencesWithoutRefsDoesNotDirtyFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 23}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CLEAR_EXPOSURE,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 23}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_RASTER_PAYLOAD_REFERENCES,
            RasterPayloadCommandPayloadV1ForTest{1u, 1u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, DeleteUnusedRasterPayloadsDoesNotDirtyFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 23}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CLEAR_EXPOSURE,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 23}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    ASSERT_EQ(
        post_raw_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_UNUSED_RASTER_PAYLOADS,
            {}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, PropertyAnimationCommandsUpdateTimelineSnapshot) {
    constexpr std::int64_t kUnitsPerFrame =
        static_cast<std::int64_t>(AnimationAPP::FrameTime::kSubframeResolution);

    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 48u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 6), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION,
            PropertyAnimationAddressCommandPayloadV1ForTest{
                1u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerTransform),
                0u,
                0u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_PROPERTY_KEYFRAME,
            SetPropertyKeyframeCommandPayloadV1ForTest{
                1u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerTransform),
                0u,
                0u,
                12 * kUnitsPerFrame,
                42.0f}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_KEYFRAME_INTERPOLATION,
            SetKeyframeInterpolationCommandPayloadV1ForTest{
                1u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerTransform),
                0u,
                0u,
                {12 * kUnitsPerFrame},
                static_cast<std::uint32_t>(
                    AnimationAPP::AnimationInterpolationMode::Hold)}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_MOVE_PROPERTY_KEYFRAMES,
            MovePropertyKeyframesCommandPayloadV1ForTest{
                1u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerTransform),
                0u,
                0u,
                {12 * kUnitsPerFrame},
                -2 * kUnitsPerFrame}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(timeline.animated_property_group_count, 1u);
    ASSERT_EQ(timeline.animated_property_channel_count, 1u);
    ASSERT_EQ(timeline.keyframe_count, 2u);

    std::vector<EngineAnimatedPropertyGroup> groups(
        timeline.animated_property_group_count,
        engine_animated_property_group_defaults_v1());
    std::vector<EngineAnimatedPropertyChannel> channels(
        timeline.animated_property_channel_count,
        engine_animated_property_channel_defaults_v1());
    std::vector<EngineAnimationKeyframeSummary> keyframes(
        timeline.keyframe_count,
        engine_animation_keyframe_summary_defaults_v1());
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            groups.data(),
            static_cast<std::uint32_t>(groups.size()),
            channels.data(),
            static_cast<std::uint32_t>(channels.size()),
            keyframes.data(),
            static_cast<std::uint32_t>(keyframes.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(groups.size(), 1u);
    EXPECT_EQ(groups[0].layer_id, layer_id);
    EXPECT_EQ(groups[0].channel_count, 1u);
    ASSERT_EQ(channels.size(), 1u);
    EXPECT_EQ(channels[0].component_index, 0u);
    EXPECT_EQ(channels[0].keyframe_count, 2u);
    ASSERT_EQ(keyframes.size(), 2u);
    EXPECT_EQ(keyframes[0].frame_index, 6);
    EXPECT_FLOAT_EQ(keyframes[0].value, 32.0f);
    EXPECT_EQ(keyframes[1].frame_index, 10);
    EXPECT_FLOAT_EQ(keyframes[1].value, 42.0f);
    EXPECT_EQ(
        keyframes[1].interpolation,
        static_cast<std::uint32_t>(
            AnimationAPP::AnimationInterpolationMode::Hold));

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_DELETE_PROPERTY_KEYFRAMES,
            PropertyKeyframeFramesCommandPayloadV1ForTest{
                1u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerTransform),
                0u,
                0u,
                {6 * kUnitsPerFrame, 10 * kUnitsPerFrame}}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    timeline = engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(timeline.animated_property_group_count, 0u);
    EXPECT_EQ(timeline.animated_property_channel_count, 0u);
    EXPECT_EQ(timeline.keyframe_count, 0u);
}

TEST_F(EngineCommandFixture, LayerEffectAnimationToggleUpdatesTimelineSnapshot) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 48u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_set_active_frame(m_handle, 1u, 4), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineAddLayerEffectParams add_effect_params =
        engine_add_layer_effect_params_defaults_v1();
    add_effect_params.composition_id = 1u;
    add_effect_params.layer_id = layer_id;
    add_effect_params.package_id = "app.effects.fast_blur";
    std::uint64_t effect_instance_id = 0u;
    ASSERT_EQ(
        engine_add_layer_effect(m_handle, &add_effect_params, &effect_instance_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(effect_instance_id, 0u);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_TOGGLE_PROPERTY_ANIMATION,
            PropertyAnimationAddressCommandPayloadV2ForTest{
                2u,
                1u,
                layer_id,
                static_cast<std::uint32_t>(
                    AnimationAPP::PropertyDomain::LayerEffect),
                0u,
                0u,
                effect_instance_id,
                "radiusX"}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionTimeline timeline =
        engine_composition_timeline_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u,
            nullptr,
            0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(timeline.animated_property_group_count, 1u);
    ASSERT_EQ(timeline.animated_property_channel_count, 1u);
    ASSERT_EQ(timeline.keyframe_count, 1u);

    std::vector<EngineAnimatedPropertyGroup> groups(
        timeline.animated_property_group_count,
        engine_animated_property_group_defaults_v1());
    std::vector<EngineAnimatedPropertyChannel> channels(
        timeline.animated_property_channel_count,
        engine_animated_property_channel_defaults_v1());
    std::vector<EngineAnimationKeyframeSummary> keyframes(
        timeline.keyframe_count,
        engine_animation_keyframe_summary_defaults_v1());
    ASSERT_EQ(
        engine_get_composition_timeline(
            m_handle,
            1u,
            &timeline,
            nullptr,
            0u,
            nullptr,
            0u,
            groups.data(),
            static_cast<std::uint32_t>(groups.size()),
            channels.data(),
            static_cast<std::uint32_t>(channels.size()),
            keyframes.data(),
            static_cast<std::uint32_t>(keyframes.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(groups.size(), 1u);
    EXPECT_EQ(
        groups[0].domain,
        static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerEffect));
    EXPECT_EQ(groups[0].layer_id, layer_id);
    EXPECT_EQ(groups[0].slot_index, 0u);
    EXPECT_EQ(groups[0].channel_count, 1u);
    EXPECT_EQ(groups[0].reserved0, effect_instance_id);

    ASSERT_EQ(channels.size(), 1u);
    EXPECT_EQ(
        channels[0].domain,
        static_cast<std::uint32_t>(AnimationAPP::PropertyDomain::LayerEffect));
    EXPECT_EQ(channels[0].component_index, 0u);
    EXPECT_EQ(channels[0].keyframe_count, 1u);
    EXPECT_EQ(
        static_cast<std::uint64_t>(channels[0].reserved0),
        effect_instance_id & 0xffffffffu);

    ASSERT_EQ(keyframes.size(), 1u);
    EXPECT_EQ(keyframes[0].frame_index, 4);
    EXPECT_FLOAT_EQ(keyframes[0].value, 4.0f);
}

TEST_F(EngineCommandFixture, RenderFrameSkipsReadbackWhenStrokeHasNoNewStamps) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.pressure = 1.0f;
    pointer.x = 8.0f;
    pointer.y = 16.0f;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 24.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    pointer.x = 24.5f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);
}

TEST_F(EngineCommandFixture, IdleBrushHoverRendersPreviewWithoutStartingStroke) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 32u;
    camera.viewport_height = 32u;
    camera.composition_width = 32u;
    camera.composition_height = 32u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> initial_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, initial_pixels).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.pressure = 1.0f;
    pointer.x = 16.0f;
    pointer.y = 16.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> hover_pixels(32u * 32u * 4u, 0u);
    const EngineFrameInfo hover_frame =
        render_frame_until_published(m_handle, hover_pixels);
    EXPECT_EQ(hover_frame.rendered, 1);
    EXPECT_EQ(hover_frame.content_rendered, 0);
    EXPECT_EQ(hover_frame.overlay_rendered, 1);
    EXPECT_EQ(hover_frame.presentation_published, 1);
    EXPECT_FALSE(std::equal(
        initial_pixels.begin(),
        initial_pixels.end(),
        hover_pixels.begin(),
        hover_pixels.end()));

    std::vector<std::uint8_t> unchanged_pixels(32u * 32u * 4u, 0u);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, unchanged_pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, BrushTipPreviewClearsWhenTransformOverlayEnabled) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 32u;
    camera.viewport_height = 32u;
    camera.composition_width = 32u;
    camera.composition_height = 32u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> initial_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, initial_pixels).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.pressure = 1.0f;
    pointer.x = 16.0f;
    pointer.y = 16.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> hover_pixels(32u * 32u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, hover_pixels).rendered, 1);
    ASSERT_FALSE(std::equal(
        initial_pixels.begin(),
        initial_pixels.end(),
        hover_pixels.begin(),
        hover_pixels.end()));

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = 999999u;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> transform_pixels(32u * 32u * 4u, 0u);
    const EngineFrameInfo transform_frame =
        render_frame_until_published(m_handle, transform_pixels);
    EXPECT_EQ(transform_frame.rendered, 1);
    EXPECT_TRUE(std::equal(
        initial_pixels.begin(),
        initial_pixels.end(),
        transform_pixels.begin(),
        transform_pixels.end()));
}

TEST_F(EngineCommandFixture, TransformOverlayHoverWithoutVisibleTargetDoesNotRenderFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 96u;
    camera.viewport_height = 64u;
    camera.composition_width = 32u;
    camera.composition_height = 32u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> initial_pixels(96u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, initial_pixels).rendered, 1);

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = 999999u;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> transform_pixels(96u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, transform_pixels).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.pressure = 1.0f;
    pointer.x = 4.0f;
    pointer.y = 32.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> unchanged_pixels(96u * 64u * 4u, 0u);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, unchanged_pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, TransformOverlayGizmoNearbyHoverRendersFrame) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 32u;
    camera.composition_height = 32u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> initial_pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, initial_pixels).rendered, 1);

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode =
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_TRANSLATE);
    settings.active_composition_id = 1u;
    settings.active_layer_id = raster_layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> transform_pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, transform_pixels).rendered, 1);

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.pressure = 1.0f;
    pointer.x = 48.0f;
    pointer.y = 32.0f;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> hover_pixels(64u * 64u * 4u, 0u);
    EXPECT_EQ(engine_render_frame(m_handle, 0u, hover_pixels.data(), 0).rendered, 1);
}

TEST_F(EngineCommandFixture, EngineOutputPointerDownOutsideVisibleCompositionDoesNotStartStroke) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 16u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);
    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, raster_layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_resize(m_handle, 100, 100), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 100u;
    camera.viewport_height = 100u;
    camera.composition_width = 32u;
    camera.composition_height = 16u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EnginePointerEvent pointer = engine_pointer_event_v2_defaults();
    pointer.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_MOUSE);
    pointer.coordinate_space =
        static_cast<std::uint16_t>(ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS);
    pointer.pressure = 1.0f;
    pointer.buttons = 1u;
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_DOWN);
    pointer.x = 50.0f;
    pointer.y = 10.0f; // outside visible composition letterbox
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
    pointer.x = 60.0f;
    pointer.y = 50.0f; // inside visible composition area
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer.phase = static_cast<std::uint16_t>(ENGINE_POINTER_UP);
    pointer.buttons = 0u;
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse undo_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_CONSUME_BRUSH_STROKE_UNDO,
        nullptr,
        0u);
    ASSERT_EQ(undo_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(undo_response.payload_size, 0u);
}

TEST_F(EngineCommandFixture, ResizeRejectsOversizedPresentationBuffer) {
    create_engine();

    const EngineStatus status = engine_resize(m_handle, 15360, 8640);
    EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
    EXPECT_NE(engine_last_error(), nullptr);
}

TEST_F(EngineCommandFixture, CompositionSettingsUpdateChangesRootComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 96u;
    create_params.height = 64u;
    create_params.fps_numerator = 24u;
    create_params.duration_frames = 48u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = 1u;
    update_params.width = 80u;
    update_params.height = 50u;
    update_params.fps_numerator = 30u;
    update_params.duration_frames = 20u;
    update_params.background_rgba[0] = 0.2f;
    update_params.background_rgba[1] = 0.3f;
    update_params.background_rgba[2] = 0.4f;
    update_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineProjectSnapshot project_snapshot = engine_project_snapshot_defaults_v1();
    EngineCompositionSummary compositions[1] = {
        engine_composition_summary_defaults_v1()};
    ASSERT_EQ(
        engine_get_project_snapshot(m_handle, &project_snapshot, compositions, 1u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(project_snapshot.composition_count, 1u);
    EXPECT_EQ(compositions[0].width, 80u);
    EXPECT_EQ(compositions[0].height, 50u);
    EXPECT_EQ(compositions[0].fps_numerator, 30u);
    EXPECT_EQ(compositions[0].fps_denominator, 1u);
    EXPECT_EQ(compositions[0].duration_frames, 20u);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[0], 0.2f);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[1], 0.3f);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[2], 0.4f);
    EXPECT_FLOAT_EQ(compositions[0].background_rgba[3], 1.0f);
}

TEST_F(EngineCommandFixture, CompositionSettingsUpdateChangesOnlyRequestedComposition) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 96u;
    create_params.height = 64u;
    create_params.duration_frames = 48u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 30u;
    composition_params.height = 20u;
    composition_params.duration_frames = 10u;
    std::uint32_t composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(m_handle, &composition_params, &composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = composition_id;
    update_params.width = 40u;
    update_params.height = 24u;
    update_params.fps_numerator = 24u;
    update_params.fps_denominator = 1u;
    update_params.duration_frames = 18u;
    update_params.background_rgba[0] = 0.2f;
    update_params.background_rgba[1] = 0.3f;
    update_params.background_rgba[2] = 0.4f;
    update_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path =
        m_docs_path + "/composition_settings_update.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));

    const AnimationAPP::Composition* root =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(root, nullptr);
    EXPECT_EQ(root->width, 96u);
    EXPECT_EQ(root->height, 64u);
    EXPECT_EQ(root->duration_frames, 48u);

    const AnimationAPP::Composition* updated =
        AnimationAPP::find_composition_by_id(loaded, composition_id);
    ASSERT_NE(updated, nullptr);
    EXPECT_EQ(updated->width, 40u);
    EXPECT_EQ(updated->height, 24u);
    EXPECT_EQ(updated->fps_num, 24u);
    EXPECT_EQ(updated->fps_den, 1u);
    EXPECT_EQ(updated->duration_frames, 18u);
    EXPECT_FLOAT_EQ(updated->bg_rgba[0], 0.2f);
    EXPECT_FLOAT_EQ(updated->bg_rgba[1], 0.3f);
    EXPECT_FLOAT_EQ(updated->bg_rgba[2], 0.4f);
    EXPECT_FLOAT_EQ(updated->bg_rgba[3], 1.0f);
}

TEST_F(EngineCommandFixture, CompositionSettingsRejectInvalidBeforeMutatingDocument) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    ASSERT_EQ(
        engine_create_project(m_handle, &create_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams composition_params =
        engine_composition_settings_params_defaults_v1();
    composition_params.width = 30u;
    composition_params.height = 20u;
    composition_params.duration_frames = 10u;
    std::uint32_t composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(m_handle, &composition_params, &composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = composition_id;
    update_params.width = 40u;
    update_params.height = 24u;
    update_params.duration_frames = 0u;
    EXPECT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_INVALID_ARGUMENT);

    const std::string save_path =
        m_docs_path + "/composition_settings_reject_invalid.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));
    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, composition_id);
    ASSERT_NE(composition, nullptr);
    EXPECT_EQ(composition->width, 30u);
    EXPECT_EQ(composition->height, 20u);
    EXPECT_EQ(composition->duration_frames, 10u);
}

TEST_F(EngineCommandFixture, CompositionSettingsAllowsSizeChangeWithRasterLayers) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    ASSERT_EQ(
        engine_create_project(m_handle, &create_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_params = engine_layer_create_params_defaults_v1();
    raster_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &raster_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = 1u;
    update_params.width = 1280u;
    update_params.height = 720u;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::string save_path =
        m_docs_path + "/composition_settings_resize_raster_layers.animapp";
    ASSERT_EQ(engine_save_project(m_handle, save_path.c_str()), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::ProjectDocument loaded;
    ASSERT_TRUE(load_saved_project_document(save_path, &loaded));

    const AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(loaded, 1u);
    ASSERT_NE(composition, nullptr);
    EXPECT_EQ(composition->width, 1280u);
    EXPECT_EQ(composition->height, 720u);

    const AnimationAPP::Layer* raster_layer =
        AnimationAPP::find_layer_by_id(*composition, layer_id);
    ASSERT_NE(raster_layer, nullptr);
    const AnimationAPP::RasterLayer* raster =
        AnimationAPP::raster_content(*raster_layer);
    ASSERT_NE(raster, nullptr);
    EXPECT_EQ(raster->width, 1920u);
    EXPECT_EQ(raster->height, 1080u);
}

TEST_F(EngineCommandFixture, ChildCompositionSettingsInvalidateParentRender) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 1u;
    create_params.background_rgba[0] = 0.0f;
    create_params.background_rgba[1] = 0.0f;
    create_params.background_rgba[2] = 0.0f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams child_params =
        engine_composition_settings_params_defaults_v1();
    child_params.width = 32u;
    child_params.height = 32u;
    child_params.duration_frames = 1u;
    std::uint32_t child_id = 0u;
    ASSERT_EQ(
        engine_create_composition(m_handle, &child_params, &child_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams child_settings =
        engine_composition_settings_params_defaults_v1();
    child_settings.composition_id = child_id;
    child_settings.width = 32u;
    child_settings.height = 32u;
    child_settings.duration_frames = 1u;
    child_settings.background_rgba[0] = 1.0f;
    child_settings.background_rgba[1] = 0.0f;
    child_settings.background_rgba[2] = 0.0f;
    child_settings.background_rgba[3] = 1.0f;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &child_settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params = engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    layer_params.source_composition_id = child_id;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_composition_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(32u * 32u * 4u, 0u);
    EngineFrameInfo frame = render_frame_until_published(m_handle, pixels);
    ASSERT_EQ(frame.rendered, 1);
    const std::size_t center_index = static_cast<std::size_t>((16 * 32 + 16) * 4);
    EXPECT_GT(pixels[center_index + 0u], 200u);
    EXPECT_LT(pixels[center_index + 1u], 40u);

    child_settings.background_rgba[0] = 0.0f;
    child_settings.background_rgba[1] = 1.0f;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &child_settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::fill(pixels.begin(), pixels.end(), 0u);
    frame = render_frame_until_published(m_handle, pixels);
    ASSERT_EQ(frame.rendered, 1);
    EXPECT_LT(pixels[center_index + 0u], 40u);
    EXPECT_GT(pixels[center_index + 1u], 200u);
}

TEST_F(EngineCommandFixture, CompositionSettingsFpsUpdatePreservesBrushSettings) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 32u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    EngineResponse initial = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(initial.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::BrushSettings settings;
    std::string error;
    ASSERT_TRUE(decode_payload(
        initial.payload,
        initial.payload_size,
        &settings,
        &error)) << error;
    settings.name = "Runtime Preserve Brush";

    std::vector<std::uint8_t> payload;
    ASSERT_TRUE(encode_payload(settings, &payload, &error)) << error;
    EngineResponse set_response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_SET,
        payload.data(),
        payload.size());
    ASSERT_EQ(set_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = 1u;
    update_params.width = 32u;
    update_params.height = 32u;
    update_params.duration_frames = 24u;
    update_params.fps_numerator = 24u;
    ASSERT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineResponse after_update = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_SETTINGS_GET,
        nullptr,
        0u);
    ASSERT_EQ(after_update.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    AnimationAPP::BrushSettings decoded;
    ASSERT_TRUE(decode_payload(
        after_update.payload,
        after_update.payload_size,
        &decoded,
        &error)) << error;
    EXPECT_EQ(decoded.name, "Runtime Preserve Brush");
}

TEST_F(EngineCommandFixture, CompositionSettingsUpdateRejectsInvalidDuration) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams update_params =
        engine_composition_settings_params_defaults_v1();
    update_params.composition_id = 1u;
    update_params.duration_frames = 0u;

    EXPECT_EQ(
        engine_update_composition_settings(m_handle, &update_params),
        ENGINE_STATUS_INVALID_ARGUMENT);
    ASSERT_NE(engine_last_error(), nullptr);
    EXPECT_NE(
        std::string(engine_last_error()).find("duration_frames"),
        std::string::npos);
}

TEST_F(EngineCommandFixture, BrushPresetListDoesNotNeedCommandPayload) {
    create_engine();

    EngineResponse response = engine_post_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_LIST,
        nullptr,
        0u);

    ASSERT_EQ(response.statusCode, 0) << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(response.payload, nullptr);
    ASSERT_GT(response.payload_size, 0u);
}

TEST_F(EngineCommandFixture, BrushPresetCrudCommandsSaveRenameAndDelete) {
    create_engine();

    AnimationAPP::BrushSettings settings = AnimationAPP::BrushSettings();
    settings.name = "Command Brush";
    settings.size.baseValue = 33.0f;

    BrushPresetSaveCommandPayloadV1ForTest save_payload;
    save_payload.preset_name = "Command Brush";
    save_payload.settings = settings;
    EngineResponse save_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_SAVE,
        save_payload);
    ASSERT_EQ(save_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    std::string error;
    EngineResponse load_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_LOAD,
        std::string("Command Brush"));
    ASSERT_EQ(load_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    AnimationAPP::BrushSettings loaded;
    ASSERT_TRUE(decode_payload(
        load_response.payload,
        load_response.payload_size,
        &loaded,
        &error)) << error;
    EXPECT_EQ(loaded.name, "Command Brush");
    EXPECT_NEAR(loaded.size.baseValue, 33.0f, 0.0001f);

    BrushPresetRenameCommandPayloadV1ForTest rename_payload;
    rename_payload.old_name = "Command Brush";
    rename_payload.new_name = "Renamed Command Brush";
    EngineResponse rename_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_RENAME,
        rename_payload);
    ASSERT_EQ(rename_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    BrushPresetNameCommandPayloadV1ForTest delete_payload;
    delete_payload.preset_name = "Renamed Command Brush";
    EngineResponse delete_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_DELETE,
        delete_payload);
    ASSERT_EQ(delete_response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");

    BrushPresetNameCommandPayloadV1ForTest bad_delete_payload;
    bad_delete_payload.preset_name = "../Bad";
    EngineResponse bad_delete_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_PRESET_DELETE,
        bad_delete_payload);
    EXPECT_EQ(
        static_cast<EngineStatus>(bad_delete_response.statusCode),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, BrushAssetPreviewCommandDecodesStaticImage) {
    create_engine();

    BrushAssetPreviewRequestPayloadV1ForTest request;
    request.uri = "assets://brush_resources/brush_noise.png";
    request.output_size = 16u;
    request.max_preview_frames = 24u;

    EngineResponse response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_ASSET_PREVIEW,
        request);
    ASSERT_EQ(response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(response.payload, nullptr);
    ASSERT_GT(response.payload_size, 0u);

    BrushAssetPreviewResponsePayloadV1ForTest preview;
    std::string error;
    ASSERT_TRUE(decode_payload(
        response.payload,
        response.payload_size,
        &preview,
        &error)) << error;
    EXPECT_EQ(preview.version, kCommandPayloadVersion1ForTest);
    EXPECT_EQ(preview.uri, request.uri);
    EXPECT_EQ(preview.layer_count, 1u);
    EXPECT_EQ(preview.preview_frame_count, 1u);
    ASSERT_EQ(preview.frames.size(), 1u);
    EXPECT_GT(preview.frames[0].width, 0u);
    EXPECT_GT(preview.frames[0].height, 0u);
    EXPECT_EQ(
        preview.frames[0].rgba8.size(),
        static_cast<std::size_t>(preview.frames[0].width) *
            static_cast<std::size_t>(preview.frames[0].height) *
            4u);
}

TEST_F(EngineCommandFixture, BrushAssetPreviewCommandDecodesAnimatedAsset) {
    create_engine();

    BrushAssetPreviewRequestPayloadV1ForTest request;
    request.uri = "assets://brush_resources/paint_splats.gih";
    request.output_size = 16u;
    request.max_preview_frames = 24u;

    EngineResponse response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_ASSET_PREVIEW,
        request);
    ASSERT_EQ(response.statusCode, 0)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(response.payload, nullptr);
    ASSERT_GT(response.payload_size, 0u);

    BrushAssetPreviewResponsePayloadV1ForTest preview;
    std::string error;
    ASSERT_TRUE(decode_payload(
        response.payload,
        response.payload_size,
        &preview,
        &error)) << error;
    EXPECT_EQ(preview.version, kCommandPayloadVersion1ForTest);
    EXPECT_EQ(preview.uri, request.uri);
    EXPECT_GT(preview.layer_count, 1u);
    EXPECT_GT(preview.preview_frame_count, 1u);
    EXPECT_LE(preview.preview_frame_count, 24u);
    ASSERT_EQ(preview.frames.size(), preview.preview_frame_count);
    EXPECT_GT(preview.frames[0].width, 0u);
    EXPECT_GT(preview.frames[0].height, 0u);
}

TEST_F(EngineCommandFixture, BrushAssetPreviewCommandRejectsInvalidUriAndKind) {
    create_engine();

    BrushAssetPreviewRequestPayloadV1ForTest missing_asset_request;
    missing_asset_request.uri = "assets://brush_resources/does_not_exist.gih";
    EngineResponse missing_asset_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_ASSET_PREVIEW,
        missing_asset_request);
    EXPECT_EQ(
        static_cast<EngineStatus>(missing_asset_response.statusCode),
        ENGINE_STATUS_INVALID_ARGUMENT);

    BrushAssetPreviewRequestPayloadV1ForTest invalid_kind_request;
    invalid_kind_request.uri = "assets://brush_resources/brush_noise.png";
    invalid_kind_request.asset_kind = 99u;
    EngineResponse invalid_kind_response = post_test_command(
        m_handle,
        ENGINE_COMMAND_BRUSH_ASSET_PREVIEW,
        invalid_kind_request);
    EXPECT_EQ(
        static_cast<EngineStatus>(invalid_kind_response.statusCode),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, ViewportCameraCommandsRoundTripSnapshot) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 1500, 1000), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext context =
        engine_viewport_camera_context_defaults_v1();
    context.viewport_width = 1200u;
    context.viewport_height = 800u;
    context.composition_width = 1920u;
    context.composition_height = 1080u;
    context.device_pixel_ratio = 1.25f;
    ASSERT_EQ(
        engine_set_viewport_camera_context(m_handle, &context),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_set_viewport_actual_size(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(engine_pan_viewport_by(m_handle, 40.0f, -22.5f), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraSnapshot snapshot =
        engine_viewport_camera_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.valid, 1u);
    EXPECT_EQ(snapshot.viewport_width, context.viewport_width);
    EXPECT_EQ(snapshot.viewport_height, context.viewport_height);
    EXPECT_EQ(snapshot.composition_width, context.composition_width);
    EXPECT_EQ(snapshot.composition_height, context.composition_height);
    EXPECT_EQ(snapshot.zoom_mode, ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
    EXPECT_FLOAT_EQ(snapshot.manual_scale, 1.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_x, 32.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_y, -18.0f);
    EXPECT_FLOAT_EQ(snapshot.device_pixel_ratio, context.device_pixel_ratio);
    EXPECT_GT(snapshot.fit_scale, 0.0f);
    EXPECT_GT(snapshot.display_scale, 0.0f);
    EXPECT_GT(snapshot.presentation_width, 0u);
    EXPECT_GT(snapshot.presentation_height, 0u);
}

TEST_F(EngineCommandFixture, ViewportCameraContextDirtiesPresentationOnly) {
    create_engine();

    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 32u;
    create_params.height = 16u;
    create_params.duration_frames = 24u;
    create_params.background_rgba[0] = 0.0f;
    create_params.background_rgba[1] = 1.0f;
    create_params.background_rgba[2] = 0.0f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);

    EngineViewportCameraContext state =
        engine_viewport_camera_context_defaults_v1();
    state.viewport_width = 64u;
    state.viewport_height = 64u;
    state.composition_width = 32u;
    state.composition_height = 16u;
    state.device_pixel_ratio = 1.0f;
    ASSERT_EQ(
        engine_set_viewport_camera_context(m_handle, &state),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::fill(pixels.begin(), pixels.end(), 255u);
    const EngineFrameInfo camera_frame =
        render_frame_until_published(m_handle, pixels);
    EXPECT_EQ(camera_frame.rendered, 1);
    EXPECT_EQ(camera_frame.content_rendered, 0);
    EXPECT_EQ(camera_frame.overlay_rendered, 1);
    EXPECT_EQ(camera_frame.presentation_published, 1);

    const auto pixel_index = [](int x, int y) -> std::size_t {
        return static_cast<std::size_t>((y * 64 + x) * 4);
    };
    const std::size_t top_center = pixel_index(32, 4);
    EXPECT_EQ(pixels[top_center + 3u], 0u);

    const std::size_t center = pixel_index(32, 32);
    EXPECT_LT(pixels[center + 0u], 40u);
    EXPECT_GT(pixels[center + 1u], 200u);
    EXPECT_EQ(pixels[center + 3u], 255u);

    EXPECT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 0);
}

TEST_F(EngineCommandFixture, TransformOverlayFirstFramePublishesFreshCompositionUnderlay) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    create_params.background_rgba[0] = 0.0f;
    create_params.background_rgba[1] = 1.0f;
    create_params.background_rgba[2] = 0.0f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams raster_layer_params =
        engine_layer_create_params_defaults_v1();
    raster_layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(
            m_handle,
            &raster_layer_params,
            &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_CREATE_BLANK_FRAME,
            FrameCommandPayloadV1ForTest{1u, 1u, layer_id, 0}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    const EngineFrameInfo frame = render_frame_until_published(m_handle, pixels);
    EXPECT_EQ(frame.rendered, 1);
    EXPECT_EQ(frame.content_rendered, 1);
    EXPECT_EQ(frame.overlay_rendered, 1);
    EXPECT_EQ(frame.presentation_published, 1);
}

TEST_F(EngineCommandFixture, ViewportCameraContextAndCommandsRouteThroughAbi) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 100, 100), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext context =
        engine_viewport_camera_context_defaults_v1();
    context.viewport_width = 100u;
    context.viewport_height = 100u;
    context.composition_width = 100u;
    context.composition_height = 100u;
    context.device_pixel_ratio = 1.0f;
    ASSERT_EQ(
        engine_set_viewport_camera_context(m_handle, &context),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(engine_pan_viewport_by(m_handle, 12.0f, -6.0f), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraSnapshot snapshot =
        engine_viewport_camera_snapshot_defaults_v1();
    ASSERT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.zoom_mode, ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
    EXPECT_FLOAT_EQ(snapshot.pan_x, 12.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_y, -6.0f);

    ASSERT_EQ(
        engine_zoom_viewport_at(m_handle, 50.0f, 50.0f, 1.5f),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.zoom_mode, ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
    EXPECT_GT(snapshot.manual_scale, 1.0f);

    ASSERT_EQ(engine_reset_viewport_camera(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.zoom_mode, ENGINE_VIEWPORT_ZOOM_MODE_FIT);
    EXPECT_FLOAT_EQ(snapshot.pan_x, 0.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_y, 0.0f);

    ASSERT_EQ(engine_set_viewport_actual_size(m_handle), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(snapshot.zoom_mode, ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
    EXPECT_FLOAT_EQ(snapshot.manual_scale, 1.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_x, 0.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_y, 0.0f);
}

TEST_F(EngineCommandFixture, ViewportCameraContextRejectsInvalidPayload) {
    create_engine();

    EngineViewportCameraContext invalid =
        engine_viewport_camera_context_defaults_v1();
    invalid.version = 99u;
    EXPECT_EQ(
        engine_set_viewport_camera_context(m_handle, &invalid),
        ENGINE_STATUS_UNSUPPORTED);

    invalid = engine_viewport_camera_context_defaults_v1();
    invalid.viewport_width = 0u;
    EXPECT_EQ(
        engine_set_viewport_camera_context(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, ViewportCameraSnapshotRejectsInvalidOutputShape) {
    create_engine();

    EXPECT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, nullptr),
        ENGINE_STATUS_INVALID_ARGUMENT);

    EngineViewportCameraSnapshot snapshot =
        engine_viewport_camera_snapshot_defaults_v1();
    snapshot.version = 99u;
    EXPECT_EQ(
        engine_get_viewport_camera_snapshot(m_handle, &snapshot),
        ENGINE_STATUS_UNSUPPORTED);
}

TEST_F(EngineCommandFixture, TransformOverlaySettingsAcceptTypedPayload) {
    create_engine();

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(
        ENGINE_TRANSFORM_OVERLAY_MODE_ROTATE);
    settings.active_composition_id = 1u;
    settings.active_layer_id = 1u;
    settings.pivot_compensation_enabled = 0u;

    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK);
}

TEST_F(EngineCommandFixture, TransformOverlaySettingsRejectInvalidPayload) {
    create_engine();

    EngineTransformOverlaySettings invalid =
        engine_transform_overlay_settings_defaults_v1();
    invalid.version = 99u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_UNSUPPORTED);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.enabled = 2u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.mode = 99u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.space = 99u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.pivot_compensation_enabled = 2u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.snap_enabled = 2u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);

    invalid = engine_transform_overlay_settings_defaults_v1();
    invalid.active_layer_id = 8u;
    invalid.active_composition_id = 0u;
    EXPECT_EQ(
        engine_set_transform_overlay_settings(m_handle, &invalid),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, TransformOverlayRectRendersWhenEnabled) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    create_params.background_rgba[0] = 0.35f;
    create_params.background_rgba[1] = 0.35f;
    create_params.background_rgba[2] = 0.35f;
    create_params.background_rgba[3] = 1.0f;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    camera.device_pixel_ratio = 1.0f;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> baseline_pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, baseline_pixels.data(), 0).rendered, 1);

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> overlay_pixels(64u * 64u * 4u, 0u);
    const EngineFrameInfo overlay_frame =
        render_frame_until_published(m_handle, overlay_pixels);
    EXPECT_EQ(overlay_frame.rendered, 1);
    EXPECT_FALSE(std::equal(
        baseline_pixels.begin(),
        baseline_pixels.end(),
        overlay_pixels.begin(),
        overlay_pixels.end()));
}

TEST_F(EngineCommandFixture, TransformOverlayRectMoveDragUpdatesLayerTransform) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();
    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        20.0f,
        20.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 28.0f, 20.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 28.0f, 20.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_NEAR(after.position_x, before.position_x + 8.0f, 0.25f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.25f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectScaleCanLeaveCompositionBounds) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        63.0f,
        63.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 84.0f, 84.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 84.0f, 84.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_GT(after.scale_x, before.scale_x + 0.20f);
    EXPECT_GT(after.scale_y, before.scale_y + 0.20f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectSnapReleasesPastThreshold) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    settings.snap_enabled = 1u;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        63.0f,
        63.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 70.0f, 70.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 70.0f, 70.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> snapped_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            snapped_layers.data(),
            static_cast<std::uint32_t>(snapped_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_NEAR(snapped_layers.front().scale_x, 1.0f, 0.05f);
    EXPECT_NEAR(snapped_layers.front().scale_y, 1.0f, 0.05f);

    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);
    pointer = output_pointer_event(ENGINE_POINTER_DOWN, 63.0f, 63.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 90.0f, 90.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 90.0f, 90.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> released_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            released_layers.data(),
            static_cast<std::uint32_t>(released_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_GT(released_layers.front().scale_x, 1.25f);
    EXPECT_GT(released_layers.front().scale_y, 1.25f);
}

TEST_F(EngineCommandFixture, TransformOverlayContentBoundsFallbackUsesSourceBounds) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        20.0f,
        20.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 28.0f, 20.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 28.0f, 20.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_NEAR(after.position_x, before.position_x + 8.0f, 0.25f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.25f);
}

TEST_F(EngineCommandFixture, TransformOverlayContentBoundsFollowImportedRuntimeOrigin) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session =
        instance->projectSession();
    AnimationAPP::FrameTime frame;
    frame.frame_index = 0;
    AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
        session.document(),
        1u,
        layer_id,
        frame,
        &drawing_id));
    ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
    ASSERT_TRUE(session.rasterLayerRuntimes().ensureActive(
        session.document(),
        &session.brushToolState()));
    AnimationAPP::RasterLayerRuntimeState* runtime =
        session.rasterLayerRuntimes().activeState(session.document());
    ASSERT_NE(runtime, nullptr);

    std::vector<std::uint16_t> source_linear(64u * 64u * 4u, 0x0000u);
    for (int y = 4; y < 13; ++y) {
        for (int x = 16; x < 49; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
            source_linear[index + 3u] = 0x3C00u;
        }
    }
    ASSERT_TRUE(import_runtime_linear_rgba16_for_test(
        *runtime,
        source_linear.data(),
        64,
        64,
        true));

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    const auto is_overlay_blue = [&](int x, int y) {
        const std::size_t index =
            (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
        return pixels[index] < 130u &&
               pixels[index + 1u] > 120u &&
               pixels[index + 2u] > 180u;
    };
    const auto count_blue_in_band = [&](int min_y, int max_y) {
        int count = 0;
        for (int y = min_y; y < max_y; ++y) {
            for (int x = 0; x < 64; ++x) {
                if (is_overlay_blue(x, y)) {
                    ++count;
                }
            }
        }
        return count;
    };

    const int top_overlay_pixels = count_blue_in_band(0, 28);
    const int bottom_overlay_pixels = count_blue_in_band(36, 64);
    EXPECT_GT(top_overlay_pixels, 80);
    EXPECT_GT(bottom_overlay_pixels, 80);
}

TEST_F(EngineCommandFixture, ViewportTransformPickSkipsHiddenLockedAndOutOfFrameLayers) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t bottom_layer_id = 0u;
    std::uint32_t out_of_frame_layer_id = 0u;
    std::uint32_t skipped_layer_id = 0u;
    std::uint32_t hidden_layer_id = 0u;
    ASSERT_EQ(engine_create_raster_layer(m_handle, &layer_params, &bottom_layer_id), ENGINE_STATUS_OK);
    ASSERT_EQ(engine_create_raster_layer(m_handle, &layer_params, &out_of_frame_layer_id), ENGINE_STATUS_OK);
    ASSERT_EQ(engine_create_raster_layer(m_handle, &layer_params, &skipped_layer_id), ENGINE_STATUS_OK);
    ASSERT_EQ(engine_create_raster_layer(m_handle, &layer_params, &hidden_layer_id), ENGINE_STATUS_OK);

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::ProjectDocument& document = instance->projectSession().document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(composition, nullptr);
    AnimationAPP::Layer* out_of_frame_layer =
        AnimationAPP::find_layer_by_id(*composition, out_of_frame_layer_id);
    AnimationAPP::Layer* skipped_layer =
        AnimationAPP::find_layer_by_id(*composition, skipped_layer_id);
    AnimationAPP::Layer* hidden_layer =
        AnimationAPP::find_layer_by_id(*composition, hidden_layer_id);
    ASSERT_NE(out_of_frame_layer, nullptr);
    ASSERT_NE(skipped_layer, nullptr);
    ASSERT_NE(hidden_layer, nullptr);
    out_of_frame_layer->frame_range.start_frame = 10;
    out_of_frame_layer->frame_range.end_frame_exclusive = 20;
    skipped_layer->frame_range.start_frame = 10;
    skipped_layer->frame_range.end_frame_exclusive = 20;
    hidden_layer->visible = false;

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportTransformPickResult pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            32.0f,
            32.0f,
            &pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(pick.hit, 1u);
    EXPECT_EQ(pick.composition_id, 1u);
    EXPECT_EQ(pick.layer_id, bottom_layer_id);
    EXPECT_EQ(
        pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME));
}

TEST_F(EngineCommandFixture, ViewportTransformPickPrefersRasterArtworkBeforeFrame) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::FrameTime frame;
    frame.frame_index = 0;
    AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
        session.document(),
        1u,
        layer_id,
        frame,
        &drawing_id));
    ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
    ASSERT_TRUE(session.rasterLayerRuntimes().ensureActive(
        session.document(),
        &session.brushToolState()));
    AnimationAPP::RasterLayerRuntimeState* runtime =
        session.rasterLayerRuntimes().activeState(session.document());
    ASSERT_NE(runtime, nullptr);

    std::vector<std::uint16_t> source_linear(64u * 64u * 4u, 0x0000u);
    for (int y = 16; y < 48; ++y) {
        for (int x = 16; x < 48; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
            source_linear[index + 3u] = 0x3C00u;
        }
    }
    ASSERT_TRUE(import_runtime_linear_rgba16_for_test(
        *runtime,
        source_linear.data(),
        64,
        64,
        true));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportTransformPickResult artwork_pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            24.0f,
            24.0f,
            &artwork_pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(artwork_pick.hit, 1u);
    EXPECT_EQ(artwork_pick.layer_id, layer_id);
    EXPECT_EQ(
        artwork_pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK));
    EXPECT_EQ(
        artwork_pick.target_kind,
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE));
    EXPECT_EQ(artwork_pick.drawing_id, drawing_id);

    EngineViewportTransformPickResult frame_pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            4.0f,
            4.0f,
            &frame_pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(frame_pick.hit, 1u);
    EXPECT_EQ(frame_pick.layer_id, layer_id);
    EXPECT_EQ(
        frame_pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME));
    EXPECT_EQ(
        frame_pick.target_kind,
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER));
    EXPECT_EQ(frame_pick.source_instance_id, 0u);
}

TEST_F(EngineCommandFixture, ViewportTransformPickKeepsArtworkTargetOnArtworkRegion) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::FrameTime frame;
    frame.frame_index = 0;
    AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
        session.document(),
        1u,
        layer_id,
        frame,
        &drawing_id));
    ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
    ASSERT_TRUE(session.rasterLayerRuntimes().ensureActive(
        session.document(),
        &session.brushToolState()));
    AnimationAPP::RasterLayerRuntimeState* runtime =
        session.rasterLayerRuntimes().activeState(session.document());
    ASSERT_NE(runtime, nullptr);

    std::vector<std::uint16_t> source_linear(64u * 64u * 4u, 0x0000u);
    for (int y = 16; y < 48; ++y) {
        for (int x = 16; x < 48; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
            source_linear[index + 3u] = 0x3C00u;
        }
    }
    ASSERT_TRUE(import_runtime_linear_rgba16_for_test(
        *runtime,
        source_linear.data(),
        64,
        64,
        true));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.target_kind =
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportTransformPickResult pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            12.0f,
            12.0f,
            &pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(pick.hit, 1u);
    EXPECT_EQ(pick.layer_id, layer_id);
    EXPECT_EQ(
        pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK));
    EXPECT_EQ(
        pick.target_kind,
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE));
    EXPECT_EQ(pick.drawing_id, drawing_id);

    EngineViewportTransformPickResult body_pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            24.0f,
            24.0f,
            &body_pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(body_pick.hit, 1u);
    EXPECT_EQ(body_pick.layer_id, layer_id);
    EXPECT_EQ(
        body_pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK));
    EXPECT_EQ(
        body_pick.target_kind,
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE));
    EXPECT_EQ(body_pick.drawing_id, drawing_id);
}

TEST_F(EngineCommandFixture, TransformOverlayRectMoveDragUpdatesArtworkTransform) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::FrameTime frame;
    frame.frame_index = 0;
    AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
        session.document(),
        1u,
        layer_id,
        frame,
        &drawing_id));
    ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
    ASSERT_TRUE(session.rasterLayerRuntimes().ensureActive(
        session.document(),
        &session.brushToolState()));
    AnimationAPP::RasterLayerRuntimeState* runtime =
        session.rasterLayerRuntimes().activeState(session.document());
    ASSERT_NE(runtime, nullptr);

    std::vector<std::uint16_t> source_linear(64u * 64u * 4u, 0x0000u);
    for (int y = 16; y < 48; ++y) {
        for (int x = 16; x < 48; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
            source_linear[index + 3u] = 0x3C00u;
        }
    }
    ASSERT_TRUE(import_runtime_linear_rgba16_for_test(
        *runtime,
        source_linear.data(),
        64,
        64,
        true));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.target_kind =
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(render_frame_until_published(m_handle, pixels).rendered, 1);

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        24.0f,
        24.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 32.0f, 24.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 32.0f, 24.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverride transform =
        engine_transform_override_defaults_v1();
    const std::uint64_t source_instance_id =
        AnimationAPP::visual_transform_source_instance_id_from_drawing(drawing_id);
    ASSERT_EQ(
        engine_get_transform_override(
            m_handle,
            1u,
            layer_id,
            static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE),
            source_instance_id,
            &transform),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_NEAR(transform.position[0], 8.0f, 0.25f);
    EXPECT_NEAR(transform.position[1], 0.0f, 0.25f);
}

TEST_F(EngineCommandFixture, ViewportTransformPickPrefersArtworkRegionOverFrameRegion) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::RendererProjectSession& session = instance->projectSession();
    AnimationAPP::FrameTime frame;
    frame.frame_index = 0;
    AnimationAPP::DrawingId drawing_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::ensure_raster_drawing_for_edit(
        session.document(),
        1u,
        layer_id,
        frame,
        &drawing_id));
    ASSERT_NE(drawing_id, AnimationAPP::kInvalidDrawingId);
    ASSERT_TRUE(session.rasterLayerRuntimes().ensureActive(
        session.document(),
        &session.brushToolState()));
    AnimationAPP::RasterLayerRuntimeState* runtime =
        session.rasterLayerRuntimes().activeState(session.document());
    ASSERT_NE(runtime, nullptr);

    std::vector<std::uint16_t> source_linear(64u * 64u * 4u, 0x0000u);
    for (int y = 16; y < 48; ++y) {
        for (int x = 16; x < 48; ++x) {
            const std::size_t index =
                (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
            source_linear[index + 3u] = 0x3C00u;
        }
    }
    ASSERT_TRUE(import_runtime_linear_rgba16_for_test(
        *runtime,
        source_linear.data(),
        64,
        64,
        true));

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.target_kind =
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_LAYER);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportTransformPickResult pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            24.0f,
            24.0f,
            &pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(pick.hit, 1u);
    EXPECT_EQ(pick.layer_id, layer_id);
    EXPECT_EQ(
        pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_ARTWORK));
    EXPECT_EQ(
        pick.target_kind,
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_TARGET_SOURCE_INSTANCE));
    EXPECT_EQ(pick.drawing_id, drawing_id);
}

TEST_F(EngineCommandFixture, ViewportTransformPickReturnsFrameForCompositionLayers) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams root_params =
        engine_composition_settings_params_defaults_v1();
    root_params.width = 64u;
    root_params.height = 64u;
    root_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &root_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams child_params =
        engine_composition_settings_params_defaults_v1();
    child_params.composition_id = 0u;
    child_params.width = 32u;
    child_params.height = 32u;
    child_params.duration_frames = 24u;
    std::uint32_t child_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(m_handle, &child_params, &child_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    layer_params.source_composition_id = child_composition_id;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_composition_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportTransformPickResult pick =
        engine_viewport_transform_pick_result_defaults_v1();
    ASSERT_EQ(
        engine_pick_viewport_transform_target(
            m_handle,
            32.0f,
            32.0f,
            &pick),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    EXPECT_EQ(pick.hit, 1u);
    EXPECT_EQ(pick.layer_id, layer_id);
    EXPECT_EQ(
        pick.layer_kind,
        static_cast<std::uint32_t>(ENGINE_LAYER_KIND_COMPOSITION));
    EXPECT_EQ(
        pick.scope,
        static_cast<std::uint32_t>(ENGINE_VIEWPORT_TRANSFORM_PICK_SCOPE_FRAME));
}

TEST_F(EngineCommandFixture, TransformOverlayRectDragIgnoresHiddenLayer) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_VISIBLE,
            LayerVisibleCommandPayloadV1ForTest{1u, 1u, layer_id, 0u}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> before_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            before_layers.data(),
            static_cast<std::uint32_t>(before_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = before_layers.front();

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        20.0f,
        20.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 28.0f, 20.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 28.0f, 20.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> after_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            after_layers.data(),
            static_cast<std::uint32_t>(after_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = after_layers.front();
    EXPECT_NEAR(after.position_x, before.position_x, 0.001f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.001f);
    EXPECT_NEAR(after.anchor_x, before.anchor_x, 0.001f);
    EXPECT_NEAR(after.anchor_y, before.anchor_y, 0.001f);
    EXPECT_NEAR(after.scale_x, before.scale_x, 0.001f);
    EXPECT_NEAR(after.scale_y, before.scale_y, 0.001f);
    EXPECT_NEAR(after.rotation_degrees, before.rotation_degrees, 0.001f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectDragIgnoresInactiveComposition) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams detached_params =
        engine_composition_settings_params_defaults_v1();
    detached_params.width = 64u;
    detached_params.height = 64u;
    detached_params.duration_frames = 24u;
    std::uint32_t detached_composition_id = 0u;
    ASSERT_EQ(
        engine_create_composition(m_handle, &detached_params, &detached_composition_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(detached_composition_id, 0u);

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = detached_composition_id;
    settings.active_layer_id = 0u;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> before_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            before_layers.data(),
            static_cast<std::uint32_t>(before_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = before_layers.front();

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        20.0f,
        20.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 28.0f, 20.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 28.0f, 20.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> after_layers(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            after_layers.data(),
            static_cast<std::uint32_t>(after_layers.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = after_layers.front();
    EXPECT_NEAR(after.position_x, before.position_x, 0.001f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.001f);
    EXPECT_NEAR(after.anchor_x, before.anchor_x, 0.001f);
    EXPECT_NEAR(after.anchor_y, before.anchor_y, 0.001f);
    EXPECT_NEAR(after.scale_x, before.scale_x, 0.001f);
    EXPECT_NEAR(after.scale_y, before.scale_y, 0.001f);
    EXPECT_NEAR(after.rotation_degrees, before.rotation_degrees, 0.001f);
}

TEST_F(
    EngineCommandFixture,
    SetLayerBlendModeCommandUpdatesSummaryAndRejectsAudioLayer) {
    create_engine();

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t raster_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &raster_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(raster_layer_id, 0u);

    auto* instance = static_cast<AnimationAPP::EngineInstance*>(m_handle);
    AnimationAPP::ProjectDocument& document = instance->projectSession().document();
    AnimationAPP::Composition* composition =
        AnimationAPP::find_composition_by_id(document, 1u);
    ASSERT_NE(composition, nullptr);

    AnimationAPP::AudioLayerContent audio;
    audio.imported_source_id = 9u;
    audio.source_length_samples = 48000;
    AnimationAPP::Layer* audio_layer = AnimationAPP::create_audio_layer(
        document,
        composition->id,
        audio,
        AnimationAPP::FrameRange{0, 24},
        0u,
        "Voice");
    ASSERT_NE(audio_layer, nullptr);

    auto load_layers = [&]() {
        EngineCompositionLayerList list =
            engine_composition_layer_list_defaults_v1();
        EXPECT_EQ(
            engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
            ENGINE_STATUS_OK)
            << (engine_last_error() ? engine_last_error() : "");
        std::vector<EngineLayerSummary> layers(list.layer_count);
        for (EngineLayerSummary& layer : layers) {
            layer = engine_layer_summary_defaults_v1();
        }
        EXPECT_EQ(
            engine_get_composition_layers(
                m_handle,
                1u,
                &list,
                layers.data(),
                static_cast<std::uint32_t>(layers.size())),
            ENGINE_STATUS_OK)
            << (engine_last_error() ? engine_last_error() : "");
        return layers;
    };
    auto find_summary =
        [](const std::vector<EngineLayerSummary>& layers,
           std::uint32_t layer_id) -> const EngineLayerSummary* {
        const auto it = std::find_if(
            layers.begin(),
            layers.end(),
            [layer_id](const EngineLayerSummary& layer) {
                return layer.layer_id == layer_id;
            });
        return it == layers.end() ? nullptr : &(*it);
    };

    const std::vector<EngineLayerSummary> before_layers = load_layers();
    const EngineLayerSummary* before_raster =
        find_summary(before_layers, raster_layer_id);
    const EngineLayerSummary* before_audio =
        find_summary(before_layers, audio_layer->id);
    ASSERT_NE(before_raster, nullptr);
    ASSERT_NE(before_audio, nullptr);
    EXPECT_EQ(
        before_raster->blend_mode,
        static_cast<std::uint32_t>(ENGINE_BLEND_MODE_NORMAL));
    EXPECT_EQ(
        before_audio->blend_mode,
        static_cast<std::uint32_t>(ENGINE_BLEND_MODE_NORMAL));

    ASSERT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_BLEND_MODE,
            LayerBlendModeCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                static_cast<std::uint32_t>(ENGINE_BLEND_MODE_SCREEN)}),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    const std::vector<EngineLayerSummary> after_layers = load_layers();
    const EngineLayerSummary* after_raster =
        find_summary(after_layers, raster_layer_id);
    ASSERT_NE(after_raster, nullptr);
    EXPECT_EQ(
        after_raster->blend_mode,
        static_cast<std::uint32_t>(ENGINE_BLEND_MODE_SCREEN));

    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_BLEND_MODE,
            LayerBlendModeCommandPayloadV1ForTest{
                1u,
                1u,
                audio_layer->id,
                static_cast<std::uint32_t>(ENGINE_BLEND_MODE_MULTIPLY)}),
        ENGINE_STATUS_INVALID_ARGUMENT);
    EXPECT_EQ(
        post_test_status_command(
            m_handle,
            ENGINE_COMMAND_SET_LAYER_BLEND_MODE,
            LayerBlendModeCommandPayloadV1ForTest{
                1u,
                1u,
                raster_layer_id,
                999u}),
        ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST_F(EngineCommandFixture, TransformOverlayRectPivotDragCompensatesPosition) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();
    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        32.0f,
        32.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 42.0f, 32.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 42.0f, 32.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_NEAR(after.anchor_x, before.anchor_x + 10.0f, 0.5f);
    EXPECT_NEAR(after.anchor_y, before.anchor_y, 0.5f);
    EXPECT_NEAR(after.position_x, before.position_x - 10.0f, 0.5f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.5f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectPivotDragCanSkipCompensation) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    settings.pivot_compensation_enabled = 0u;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        32.0f,
        32.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 42.0f, 32.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_UP, 42.0f, 32.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_NEAR(after.anchor_x, before.anchor_x + 10.0f, 0.5f);
    EXPECT_NEAR(after.anchor_y, before.anchor_y, 0.5f);
    EXPECT_NEAR(after.position_x, before.position_x, 0.5f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.5f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectCancelRestoresStartingTransform) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(layer_id, 0u);
    ASSERT_EQ(engine_set_active_layer(m_handle, 1u, layer_id), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 1u);
    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before = layers_before.front();
    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        32.0f,
        32.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 40.0f, 32.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_CANCEL, 40.0f, 32.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after = layers_after.front();
    EXPECT_NEAR(after.position_x, before.position_x, 0.25f);
    EXPECT_NEAR(after.position_y, before.position_y, 0.25f);
    EXPECT_NEAR(after.anchor_x, before.anchor_x, 0.25f);
    EXPECT_NEAR(after.anchor_y, before.anchor_y, 0.25f);
}

TEST_F(EngineCommandFixture, TransformOverlayRectRetargetCancelsActiveDrag) {
    create_engine();
    ASSERT_EQ(engine_resize(m_handle, 64, 64), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineCompositionSettingsParams create_params =
        engine_composition_settings_params_defaults_v1();
    create_params.width = 64u;
    create_params.height = 64u;
    create_params.duration_frames = 24u;
    ASSERT_EQ(engine_create_project(m_handle, &create_params), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineLayerCreateParams layer_params =
        engine_layer_create_params_defaults_v1();
    layer_params.composition_id = 1u;
    std::uint32_t primary_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &primary_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(primary_layer_id, 0u);

    std::uint32_t secondary_layer_id = 0u;
    ASSERT_EQ(
        engine_create_raster_layer(m_handle, &layer_params, &secondary_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_NE(secondary_layer_id, 0u);
    ASSERT_NE(primary_layer_id, secondary_layer_id);

    ASSERT_EQ(
        engine_set_active_layer(m_handle, 1u, primary_layer_id),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineViewportCameraContext camera =
        engine_viewport_camera_context_defaults_v1();
    camera.viewport_width = 64u;
    camera.viewport_height = 64u;
    camera.composition_width = 64u;
    camera.composition_height = 64u;
    ASSERT_EQ(engine_set_viewport_camera_context(m_handle, &camera), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    EngineTransformOverlaySettings settings =
        engine_transform_overlay_settings_defaults_v1();
    settings.enabled = 1u;
    settings.mode = static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    settings.active_composition_id = 1u;
    settings.active_layer_id = primary_layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<std::uint8_t> pixels(64u * 64u * 4u, 0u);
    ASSERT_EQ(engine_render_frame(m_handle, 0u, pixels.data(), 0).rendered, 1);

    EngineCompositionLayerList list =
        engine_composition_layer_list_defaults_v1();
    ASSERT_EQ(
        engine_get_composition_layers(m_handle, 1u, &list, nullptr, 0u),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    ASSERT_EQ(list.layer_count, 2u);

    const auto find_layer_by_id = [](
                                  const std::vector<EngineLayerSummary>& layers,
                                  std::uint32_t layer_id) -> EngineLayerSummary {
        const auto it = std::find_if(
            layers.begin(),
            layers.end(),
            [layer_id](const EngineLayerSummary& layer) {
                return layer.layer_id == layer_id;
            });
        EXPECT_TRUE(it != layers.end());
        return it != layers.end() ? *it : EngineLayerSummary{};
    };

    std::vector<EngineLayerSummary> layers_before(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_before.data(),
            static_cast<std::uint32_t>(layers_before.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary before_primary =
        find_layer_by_id(layers_before, primary_layer_id);

    EnginePointerEvent pointer = output_pointer_event(
        ENGINE_POINTER_DOWN,
        32.0f,
        32.0f,
        1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    pointer = output_pointer_event(ENGINE_POINTER_MOVE, 40.0f, 32.0f, 1u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_during_drag(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_during_drag.data(),
            static_cast<std::uint32_t>(layers_during_drag.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary during_primary =
        find_layer_by_id(layers_during_drag, primary_layer_id);
    EXPECT_GT(
        std::abs(during_primary.position_x - before_primary.position_x),
        0.5f);

    settings.active_layer_id = secondary_layer_id;
    ASSERT_EQ(
        engine_set_transform_overlay_settings(m_handle, &settings),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    pointer = output_pointer_event(ENGINE_POINTER_UP, 40.0f, 32.0f, 0u);
    ASSERT_EQ(engine_post_movement(m_handle, &pointer), ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");

    std::vector<EngineLayerSummary> layers_after(list.layer_count);
    ASSERT_EQ(
        engine_get_composition_layers(
            m_handle,
            1u,
            &list,
            layers_after.data(),
            static_cast<std::uint32_t>(layers_after.size())),
        ENGINE_STATUS_OK)
        << (engine_last_error() ? engine_last_error() : "");
    const EngineLayerSummary after_primary =
        find_layer_by_id(layers_after, primary_layer_id);
    EXPECT_NEAR(after_primary.position_x, before_primary.position_x, 0.25f);
    EXPECT_NEAR(after_primary.position_y, before_primary.position_y, 0.25f);
    EXPECT_NEAR(after_primary.anchor_x, before_primary.anchor_x, 0.25f);
    EXPECT_NEAR(after_primary.anchor_y, before_primary.anchor_y, 0.25f);
}

#endif // _WIN32
