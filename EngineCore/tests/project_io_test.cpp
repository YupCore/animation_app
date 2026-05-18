#include "io/project_io.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

struct SourceContext {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::vector<std::pair<std::uint32_t, AnimationAPP::ImageRgba8>> payload_images;
    int calls = 0;
};

struct SinkContext {
    std::vector<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t, AnimationAPP::ImageRgba8>> payloads;
};

bool read_single_layer(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t payload_id,
    AnimationAPP::ImageRgba8* out_image) {
    auto* context = static_cast<SourceContext*>(user_context);
    if (!context || !out_image) {
        return false;
    }
    if (context->composition_id != composition_id ||
        context->layer_id != layer_id) {
        return false;
    }
    for (const auto& payload_image : context->payload_images) {
        if (payload_image.first == payload_id) {
            *out_image = payload_image.second;
            ++context->calls;
            return true;
        }
    }
    return false;
}

const AnimationAPP::ImageRgba8* find_payload_image(
    const SinkContext& sink,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t payload_id) {
    for (const auto& payload : sink.payloads) {
        if (std::get<0>(payload) != composition_id ||
            std::get<1>(payload) != layer_id ||
            std::get<2>(payload) != payload_id) {
            continue;
        }
        return &std::get<3>(payload);
    }
    return nullptr;
}

bool write_collect_layer(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t payload_id,
    const AnimationAPP::ImageRgba8& image) {
    auto* context = static_cast<SinkContext*>(user_context);
    if (!context) {
        return false;
    }
    context->payloads.push_back({composition_id, layer_id, payload_id, image});
    return true;
}

bool read_unexpected_layer(
    void*,
    std::uint32_t,
    std::uint32_t,
    std::uint32_t,
    AnimationAPP::ImageRgba8*) {
    return false;
}

std::filesystem::path unique_test_path(const char* stem) {
    const auto temp_dir = std::filesystem::temp_directory_path();
    const auto unique = std::to_string(
        static_cast<unsigned long long>(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    return temp_dir / (std::string(stem) + "_" + unique + ".aapp");
}

std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input.is_open()) {
        return {};
    }
    const std::streamsize size = input.tellg();
    if (size <= 0) {
        return {};
    }
    input.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!input.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return bytes;
}

bool write_file_bytes(
    const std::filesystem::path& path,
    const std::vector<std::uint8_t>& bytes) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        return false;
    }
    output.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(output);
}

AnimationAPP::ImageRgba8 make_test_image(int width, int height) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.resize(static_cast<std::size_t>(width * height * 4));

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0] = static_cast<std::uint8_t>(x * 12);
            image.pixels[index + 1] = static_cast<std::uint8_t>(y * 18);
            image.pixels[index + 2] = static_cast<std::uint8_t>((x + y) * 7);
            image.pixels[index + 3] = 255u;
        }
    }
    return image;
}

} // namespace

TEST(ProjectIoTest, SaveLoadRoundTripPreservesProjectAndRasterPayload) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());
    AnimationAPP::RasterLayer& raster = composition->raster_layers[layer->raster_layer_index];
    raster.width = 8u;
    raster.height = 6u;
    composition->width = raster.width;
    composition->height = raster.height;
    source_document.settings.width = raster.width;
    source_document.settings.height = raster.height;
    source_document.settings.fps_num = 24u;
    source_document.settings.fps_den = 1u;
    source_document.settings.duration_frames = 96u;
    source_document.settings.bg_rgba = {0.2f, 0.3f, 0.4f, 1.0f};

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    const std::uint32_t payload_id = raster.exposures.front().payload_id;
    source_context.payload_images.push_back({payload_id, make_test_image(8, 6)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_rgba8 = read_single_layer;

    const std::filesystem::path file_path = unique_test_path("project_roundtrip");
    ASSERT_TRUE(
        AnimationAPP::save_project(source_document, source, file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 1);

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    ASSERT_TRUE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    ASSERT_EQ(loaded_document.settings.width, source_document.settings.width);
    ASSERT_EQ(loaded_document.settings.height, source_document.settings.height);
    ASSERT_EQ(loaded_document.settings.fps_num, source_document.settings.fps_num);
    ASSERT_EQ(loaded_document.settings.fps_den, source_document.settings.fps_den);
    ASSERT_EQ(
        loaded_document.settings.duration_frames,
        source_document.settings.duration_frames);
    ASSERT_EQ(loaded_document.active_composition_id, source_document.active_composition_id);
    const AnimationAPP::Composition* loaded_composition =
        AnimationAPP::find_composition_by_id(
            loaded_document,
            loaded_document.active_composition_id);
    ASSERT_NE(loaded_composition, nullptr);
    ASSERT_EQ(loaded_composition->active_layer_id, composition->active_layer_id);

    ASSERT_EQ(sink_context.payloads.size(), 1u);
    const auto& restored = sink_context.payloads[0];
    EXPECT_EQ(std::get<0>(restored), source_context.composition_id);
    EXPECT_EQ(std::get<1>(restored), source_context.layer_id);
    EXPECT_EQ(std::get<2>(restored), payload_id);
    EXPECT_EQ(
        std::get<3>(restored).width,
        source_context.payload_images[0].second.width);
    EXPECT_EQ(
        std::get<3>(restored).height,
        source_context.payload_images[0].second.height);
    EXPECT_EQ(
        std::get<3>(restored).pixels,
        source_context.payload_images[0].second.pixels);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadRoundTripPreservesEmptyRootComposition) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    const AnimationAPP::Composition* source_root =
        AnimationAPP::find_default_composition(source_document);
    ASSERT_NE(source_root, nullptr);
    ASSERT_TRUE(source_root->layers.empty());
    ASSERT_TRUE(source_root->raster_layers.empty());
    ASSERT_EQ(source_root->active_layer_id, 0u);

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_rgba8 = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_empty_root_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    ASSERT_TRUE(sink_context.payloads.empty());
    ASSERT_EQ(loaded_document.default_composition_id, 1u);
    ASSERT_EQ(loaded_document.active_composition_id, 1u);
    const AnimationAPP::Composition* loaded_root =
        AnimationAPP::find_default_composition(loaded_document);
    ASSERT_NE(loaded_root, nullptr);
    EXPECT_TRUE(loaded_root->layers.empty());
    EXPECT_TRUE(loaded_root->raster_layers.empty());
    EXPECT_EQ(loaded_root->active_layer_id, 0u);
    EXPECT_EQ(loaded_root->fps_num, source_root->fps_num);
    EXPECT_EQ(loaded_root->fps_den, source_root->fps_den);
    EXPECT_EQ(loaded_root->bg_rgba, source_root->bg_rgba);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadRoundTripPreservesAllExposedPayloads) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());

    AnimationAPP::RasterLayer canonical = composition->raster_layers[layer->raster_layer_index];
    canonical.width = 8u;
    canonical.height = 6u;
    canonical.exposures.clear();
    canonical.exposures.push_back({0, 0u});
    canonical.exposures.push_back({1, 1u});
    canonical.exposures.push_back({2, 1u});
    composition->raster_layers[layer->raster_layer_index] = canonical;

    composition->width = 8u;
    composition->height = 6u;
    composition->duration_frames = 3u;
    layer->frame_range.start_frame = 0;
    layer->frame_range.end_frame_exclusive = 3;
    source_document.settings.width = 8u;
    source_document.settings.height = 6u;
    source_document.settings.duration_frames = 3u;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    const AnimationAPP::ImageRgba8 payload0 = make_test_image(8, 6);
    AnimationAPP::ImageRgba8 payload1 = payload0;
    for (std::size_t i = 0; i + 3u < payload1.pixels.size(); i += 4u) {
        payload1.pixels[i + 0u] = static_cast<std::uint8_t>(255u - payload1.pixels[i + 0u]);
        payload1.pixels[i + 1u] = static_cast<std::uint8_t>(255u - payload1.pixels[i + 1u]);
    }
    source_context.payload_images.push_back({0u, payload0});
    source_context.payload_images.push_back({1u, payload1});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_rgba8 = read_single_layer;

    const std::filesystem::path file_path = unique_test_path("project_multi_payload_roundtrip");
    ASSERT_TRUE(
        AnimationAPP::save_project(source_document, source, file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 2);

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    ASSERT_TRUE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    ASSERT_EQ(sink_context.payloads.size(), 2u);
    const AnimationAPP::ImageRgba8* restored_payload0 = find_payload_image(
        sink_context, composition->id, layer->id, 0u);
    const AnimationAPP::ImageRgba8* restored_payload1 = find_payload_image(
        sink_context, composition->id, layer->id, 1u);
    ASSERT_NE(restored_payload0, nullptr);
    ASSERT_NE(restored_payload1, nullptr);
    EXPECT_EQ(restored_payload0->pixels, payload0.pixels);
    EXPECT_EQ(restored_payload1->pixels, payload1.pixels);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveRejectsOrphanRasterLayerMetadata) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);

    AnimationAPP::RasterLayer orphan;
    orphan.layer_id = 999u;
    orphan.width = composition->width;
    orphan.height = composition->height;
    orphan.exposures.push_back({0, 3u});
    composition->raster_layers.push_back(orphan);

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back({0u, make_test_image(1920, 1080)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_rgba8 = read_single_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_orphan_raster_metadata");
    EXPECT_FALSE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, LoadRejectsInvalidHeaderOrVersion) {
    const std::filesystem::path file_path = unique_test_path("project_header_invalid");
    std::vector<std::uint8_t> invalid_bytes = {
        0x00, 0x00, 0x00, 0x00, // bad magic
        0x01, 0x00, 0x00, 0x00, // version
        0x00, 0x00, 0x00, 0x00, // document bytes
        0x00, 0x00, 0x00, 0x00, // raster chunk count
    };
    ASSERT_TRUE(write_file_bytes(file_path, invalid_bytes));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    EXPECT_FALSE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, LoadRejectsMalformedChunkBounds) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_LT(layer->raster_layer_index, composition->raster_layers.size());
    AnimationAPP::RasterLayer& raster = composition->raster_layers[layer->raster_layer_index];
    raster.width = 4u;
    raster.height = 4u;
    composition->width = raster.width;
    composition->height = raster.height;
    source_document.settings.width = raster.width;
    source_document.settings.height = raster.height;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {raster.exposures.front().payload_id, make_test_image(4, 4)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_rgba8 = read_single_layer;

    const std::filesystem::path file_path = unique_test_path("project_chunk_bounds");
    ASSERT_TRUE(
        AnimationAPP::save_project(source_document, source, file_path.string().c_str()));

    std::vector<std::uint8_t> bytes = read_file_bytes(file_path);
    ASSERT_GT(bytes.size(), 0u);
    bytes.pop_back(); // truncate payload body
    ASSERT_TRUE(write_file_bytes(file_path, bytes));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    EXPECT_FALSE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadPreservesDefaultDetachedCompositionAndCompositionLayer) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* root = AnimationAPP::find_default_composition(
        source_document);
    ASSERT_NE(root, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  root->id,
                  AnimationAPP::RasterExposureMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* raster_layer = AnimationAPP::find_layer_by_id(
        *root, root->active_layer_id);
    ASSERT_NE(raster_layer, nullptr);

    AnimationAPP::CompositionCreateParams params;
    params.width = 320u;
    params.height = 180u;
    params.duration_frames = 48u;
    AnimationAPP::Composition* detached =
        AnimationAPP::create_composition(source_document, params);
    ASSERT_NE(detached, nullptr);
    const std::uint32_t detached_id = detached->id;
    root = AnimationAPP::find_default_composition(source_document);
    ASSERT_NE(root, nullptr);
    ASSERT_NE(AnimationAPP::create_composition_layer(
                  source_document,
                  root->id,
                  detached_id),
              nullptr);
    ASSERT_TRUE(AnimationAPP::set_default_composition(
        source_document,
        detached_id));
    root = AnimationAPP::find_composition_by_id(source_document, 1u);
    ASSERT_NE(root, nullptr);
    raster_layer = AnimationAPP::find_layer_by_id(
        *root,
        root->active_layer_id);
    ASSERT_NE(raster_layer, nullptr);

    SourceContext source_context;
    source_context.composition_id = root->id;
    source_context.layer_id = raster_layer->id;
    source_context.payload_images.push_back({0u, make_test_image(1920, 1080)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_rgba8 = read_single_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_detached_comp_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_rgba8 = write_collect_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    EXPECT_EQ(loaded_document.default_composition_id, detached_id);
    ASSERT_EQ(loaded_document.compositions.size(), 2u);
    const AnimationAPP::Composition* loaded_root =
        AnimationAPP::find_composition_by_id(loaded_document, root->id);
    ASSERT_NE(loaded_root, nullptr);
    bool found_composition_layer = false;
    for (const AnimationAPP::Layer& layer : loaded_root->layers) {
        if (layer.kind == AnimationAPP::LayerKind::Composition &&
            layer.source_composition_id == detached_id) {
            found_composition_layer = true;
            break;
        }
    }
    EXPECT_TRUE(found_composition_layer);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}
