#include "io/project/project_io.h"
#include "io/media/media_importer.h"

#include "common/linear_rgba_image.h"
#include "rendering/color_space.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <gtc/packing.hpp>
#include <serializer.h>

namespace {

std::size_t CountRasterLayers(const AnimationAPP::Composition& composition) {
    return static_cast<std::size_t>(std::count_if(
        composition.layers.begin(),
        composition.layers.end(),
        [](const AnimationAPP::Layer& layer) {
            return AnimationAPP::raster_content(layer) != nullptr;
        }));
}

bool image_layout_is_valid(const AnimationAPP::ImageRgba8& image) {
    if (image.width <= 0 || image.height <= 0) {
        return false;
    }
    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    if (width > (std::numeric_limits<std::size_t>::max() / 4u)) {
        return false;
    }
    const std::size_t row_bytes = width * 4u;
    if (height > (std::numeric_limits<std::size_t>::max() / row_bytes)) {
        return false;
    }
    return image.pixels.size() == row_bytes * height;
}

std::vector<std::uint16_t> srgb_rgba8_to_linear_rgba16_gl_words(
    const std::uint8_t* pixels,
    int width,
    int height,
    bool pixels_top_to_bottom) {
    if (!pixels || width <= 0 || height <= 0) {
        return {};
    }
    std::vector<std::uint16_t> output(
        static_cast<std::size_t>(width) *
            static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = pixels_top_to_bottom ? y : height - 1 - y;
        const int dst_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
            const std::size_t dst = static_cast<std::size_t>((dst_y * width + x) * 4);
            const float r =
                AnimationAPP::color_space::srgb_to_linear_channel(
                    static_cast<float>(pixels[src + 0u]) / 255.0f);
            const float g =
                AnimationAPP::color_space::srgb_to_linear_channel(
                    static_cast<float>(pixels[src + 1u]) / 255.0f);
            const float b =
                AnimationAPP::color_space::srgb_to_linear_channel(
                    static_cast<float>(pixels[src + 2u]) / 255.0f);
            const float a = static_cast<float>(pixels[src + 3u]) / 255.0f;
            output[dst + 0u] = glm::packHalf1x16(r);
            output[dst + 1u] = glm::packHalf1x16(g);
            output[dst + 2u] = glm::packHalf1x16(b);
            output[dst + 3u] = glm::packHalf1x16(a);
        }
    }
    return output;
}

bool linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
    const std::vector<std::uint16_t>& pixels,
    int width,
    int height,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels || width <= 0 || height <= 0 ||
        pixels.size() !=
            static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height) * 4u) {
        return false;
    }
    out_pixels->assign(pixels.size(), 0u);
    for (int y = 0; y < height; ++y) {
        const int src_y = height - 1 - y;
        for (int x = 0; x < width; ++x) {
            const std::size_t src = static_cast<std::size_t>((src_y * width + x) * 4);
            const std::size_t dst = static_cast<std::size_t>((y * width + x) * 4);
            (*out_pixels)[dst + 0u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        AnimationAPP::color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 0u])),
                        0.0f,
                        1.0f) *
                    255.0f));
            (*out_pixels)[dst + 1u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        AnimationAPP::color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 1u])),
                        0.0f,
                        1.0f) *
                    255.0f));
            (*out_pixels)[dst + 2u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(
                        AnimationAPP::color_space::linear_to_srgb_channel(
                            glm::unpackHalf1x16(pixels[src + 2u])),
                        0.0f,
                        1.0f) *
                    255.0f));
            (*out_pixels)[dst + 3u] =
                static_cast<std::uint8_t>(std::lround(
                    std::clamp(glm::unpackHalf1x16(pixels[src + 3u]), 0.0f, 1.0f) *
                    255.0f));
        }
    }
    return true;
}

bool image_rgba8_to_linear_rgba16_for_test(
    const AnimationAPP::ImageRgba8& image,
    AnimationAPP::LinearRgba16Image* out_image,
    bool pixels_top_to_bottom) {
    if (!out_image || !image_layout_is_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    out_image->pixels = srgb_rgba8_to_linear_rgba16_gl_words(
        image.pixels.data(),
        image.width,
        image.height,
        pixels_top_to_bottom);
    return AnimationAPP::linear_rgba16_image_layout_valid(*out_image);
}

bool linear_rgba16_to_image_rgba8_for_test(
    const AnimationAPP::LinearRgba16Image& image,
    AnimationAPP::ImageRgba8* out_image) {
    if (!out_image || !AnimationAPP::linear_rgba16_image_layout_valid(image)) {
        return false;
    }
    out_image->width = image.width;
    out_image->height = image.height;
    return linear_rgba16_gl_words_to_srgb_rgba8_top_to_bottom(
        image.pixels,
        image.width,
        image.height,
        &out_image->pixels);
}

struct SourceContext {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::vector<std::pair<AnimationAPP::DrawingId, AnimationAPP::ImageRgba8>> payload_images;
    int calls = 0;
};

struct SinkContext {
    std::vector<std::tuple<std::uint32_t, std::uint32_t, AnimationAPP::DrawingId, AnimationAPP::ImageRgba8>> payloads;
};

struct RawSourceContext {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::vector<std::pair<AnimationAPP::DrawingId, AnimationAPP::LinearRgba16Image>> payload_images;
    int calls = 0;
};

struct RawSinkContext {
    std::vector<std::tuple<
        std::uint32_t,
        std::uint32_t,
        AnimationAPP::DrawingId,
        AnimationAPP::LinearRgba16Image>> payloads;
};

bool read_single_layer(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    AnimationAPP::DrawingId payload_id,
    AnimationAPP::LinearRgba16Image* out_image) {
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
            if (!image_rgba8_to_linear_rgba16_for_test(
                    payload_image.second,
                    out_image,
                    true)) {
                return false;
            }
            ++context->calls;
            return true;
        }
    }
    return false;
}

bool read_single_linear_layer(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    AnimationAPP::DrawingId payload_id,
    AnimationAPP::LinearRgba16Image* out_image) {
    auto* context = static_cast<RawSourceContext*>(user_context);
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
    AnimationAPP::DrawingId payload_id) {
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

const AnimationAPP::LinearRgba16Image* find_linear_payload_image(
    const RawSinkContext& sink,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    AnimationAPP::DrawingId payload_id) {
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
    AnimationAPP::DrawingId payload_id,
    const AnimationAPP::LinearRgba16Image& image) {
    auto* context = static_cast<SinkContext*>(user_context);
    if (!context) {
        return false;
    }
    AnimationAPP::ImageRgba8 decoded;
    if (!linear_rgba16_to_image_rgba8_for_test(image, &decoded)) {
        return false;
    }
    context->payloads.push_back(
        {composition_id, layer_id, payload_id, std::move(decoded)});
    return true;
}

bool write_collect_linear_layer(
    void* user_context,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    AnimationAPP::DrawingId payload_id,
    const AnimationAPP::LinearRgba16Image& image) {
    auto* context = static_cast<RawSinkContext*>(user_context);
    if (!context) {
        return false;
    }
    context->payloads.push_back(
        {composition_id, layer_id, payload_id, image});
    return true;
}

bool read_unexpected_layer(
    void*,
    std::uint32_t,
    std::uint32_t,
    AnimationAPP::DrawingId,
    AnimationAPP::LinearRgba16Image*) {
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

bool read_u32_le(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t* out_value) {
    if (!out_value || offset > bytes.size() || bytes.size() - offset < 4u) {
        return false;
    }
    *out_value =
        static_cast<std::uint32_t>(bytes[offset + 0u]) |
        (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
        (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
        (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
    return true;
}

void write_u32_le(
    std::vector<std::uint8_t>* out_bytes,
    std::uint32_t value) {
    out_bytes->push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
}

bool decode_project_document_chunk(
    const std::vector<std::uint8_t>& bytes,
    AnimationAPP::ProjectDocument* out_document,
    std::uint32_t* out_magic,
    std::uint32_t* out_version,
    std::uint32_t* out_document_size,
    std::uint32_t* out_raster_count) {
    if (!out_document || !out_magic || !out_version ||
        !out_document_size || !out_raster_count || bytes.size() < 16u) {
        return false;
    }
    if (!read_u32_le(bytes, 0u, out_magic) ||
        !read_u32_le(bytes, 4u, out_version) ||
        !read_u32_le(bytes, 8u, out_document_size) ||
        !read_u32_le(bytes, 12u, out_raster_count)) {
        return false;
    }
    if (bytes.size() < 16u + static_cast<std::size_t>(*out_document_size)) {
        return false;
    }

    try {
        const auto* archive_bytes =
            reinterpret_cast<const unsigned char*>(bytes.data() + 16u);
        zpp::serializer::memory_view_input_archive archive(
            archive_bytes,
            static_cast<std::size_t>(*out_document_size));
        archive(*out_document);
        return archive.offset() == *out_document_size;
    } catch (...) {
        return false;
    }
}

bool rewrite_project_document_chunk(
    const std::vector<std::uint8_t>& original_bytes,
    std::uint32_t magic,
    std::uint32_t version,
    std::uint32_t original_document_size,
    std::uint32_t raster_count,
    const AnimationAPP::ProjectDocument& document,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes ||
        original_bytes.size() <
            16u + static_cast<std::size_t>(original_document_size)) {
        return false;
    }

    std::vector<unsigned char> archive_bytes;
    try {
        zpp::serializer::memory_output_archive archive(archive_bytes);
        archive(document);
    } catch (...) {
        return false;
    }
    if (archive_bytes.empty() ||
        archive_bytes.size() >
            static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }

    out_bytes->clear();
    out_bytes->reserve(
        16u +
        archive_bytes.size() +
        (original_bytes.size() -
         (16u + static_cast<std::size_t>(original_document_size))));
    write_u32_le(out_bytes, magic);
    write_u32_le(out_bytes, version);
    write_u32_le(
        out_bytes,
        static_cast<std::uint32_t>(archive_bytes.size()));
    write_u32_le(out_bytes, raster_count);
    out_bytes->insert(
        out_bytes->end(),
        archive_bytes.begin(),
        archive_bytes.end());
    out_bytes->insert(
        out_bytes->end(),
        original_bytes.begin() + 16u + static_cast<std::size_t>(original_document_size),
        original_bytes.end());
    return true;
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

AnimationAPP::LinearRgba16Image make_test_linear_image(int width, int height) {
    AnimationAPP::LinearRgba16Image image;
    image.width = width;
    image.height = height;
    image.pixels.resize(static_cast<std::size_t>(width * height * 4));

    static constexpr std::uint16_t kChannels[] = {
        0x0000u,
        0x2E66u,
        0x3400u,
        0x3800u,
        0x3A00u,
        0x3C00u,
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>((y * width + x) * 4);
            image.pixels[index + 0u] =
                kChannels[(x + y) % std::size(kChannels)];
            image.pixels[index + 1u] =
                kChannels[(x * 2 + y + 1) % std::size(kChannels)];
            image.pixels[index + 2u] =
                kChannels[(x + y * 3 + 2) % std::size(kChannels)];
            image.pixels[index + 3u] = 0x3C00u;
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
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);
    AnimationAPP::RasterLayer& raster = layer->content.raster;
    raster.width = 8u;
    raster.height = 6u;
    composition->width = raster.width;
    composition->height = raster.height;
    composition->fps_num = 24u;
    composition->fps_den = 1u;
    composition->duration_frames = 96u;
    composition->bg_rgba = {0.2f, 0.3f, 0.4f, 1.0f};
    layer->label_slot = 15u;
    layer->blend_mode = AnimationAPP::BlendMode::Overlay;
    layer->frame_range.end_frame_exclusive = 96;
    AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::create_blank_frame(
        source_document,
        composition->id,
        layer->id,
        composition->active_frame,
        &payload_id));
    ASSERT_FALSE(raster.exposures.empty());
    raster.exposures.front().length = 96;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back({payload_id, make_test_image(8, 6)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_layer;

    const std::filesystem::path file_path = unique_test_path("project_roundtrip");
    ASSERT_TRUE(
        AnimationAPP::save_project(source_document, source, file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 1);

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    ASSERT_TRUE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    ASSERT_EQ(loaded_document.active_composition_id, source_document.active_composition_id);
    const AnimationAPP::Composition* loaded_composition =
        AnimationAPP::find_composition_by_id(
            loaded_document,
            loaded_document.active_composition_id);
    ASSERT_NE(loaded_composition, nullptr);
    ASSERT_EQ(loaded_composition->width, composition->width);
    ASSERT_EQ(loaded_composition->height, composition->height);
    ASSERT_EQ(loaded_composition->fps_num, composition->fps_num);
    ASSERT_EQ(loaded_composition->fps_den, composition->fps_den);
    ASSERT_EQ(loaded_composition->duration_frames, composition->duration_frames);
    ASSERT_EQ(loaded_composition->bg_rgba, composition->bg_rgba);
    ASSERT_EQ(loaded_composition->active_layer_id, composition->active_layer_id);
    ASSERT_EQ(loaded_composition->layers.size(), 1u);
    EXPECT_EQ(loaded_composition->layers[0].label_slot, 15u);
    EXPECT_EQ(
        loaded_composition->layers[0].blend_mode,
        AnimationAPP::BlendMode::Overlay);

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
    ASSERT_EQ(CountRasterLayers(*source_root), 0u);
    ASSERT_EQ(source_root->active_layer_id, 0u);

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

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
    sink.write_layer_linear_rgba16f = write_collect_layer;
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
    EXPECT_EQ(CountRasterLayers(*loaded_root), 0u);
    EXPECT_EQ(loaded_root->active_layer_id, 0u);
    EXPECT_EQ(loaded_root->fps_num, source_root->fps_num);
    EXPECT_EQ(loaded_root->fps_den, source_root->fps_den);
    EXPECT_EQ(loaded_root->bg_rgba, source_root->bg_rgba);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadRoundTripPreservesHeldReusedAndBlankExposureDrawings) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

    AnimationAPP::RasterLayer canonical = layer->content.raster;
    canonical.width = 8u;
    canonical.height = 6u;
    canonical.creation_mode = AnimationAPP::ExposureCreationMode::ShiftReplace;
    canonical.fixed_exposure_length = 3u;
    canonical.post_behavior = AnimationAPP::PrePostBehavior::Loop;
    canonical.exposures.clear();
    canonical.exposures.push_back({0, 2, 0u});
    canonical.exposures.push_back({2, 2, 1u});
    canonical.exposures.push_back({4, 2, 1u});
    canonical.exposures.push_back({6, 2, AnimationAPP::kInvalidDrawingId});
    layer->content.raster = canonical;

    composition->width = 8u;
    composition->height = 6u;
    composition->duration_frames = 8u;
    composition->active_frame.frame_index = 4;
    composition->onion_skin.enabled = true;
    composition->onion_skin.previous_count = 2u;
    composition->onion_skin.next_count = 1u;
    composition->onion_skin.sampling =
        AnimationAPP::OnionSkinSampling::ByDistinctDrawing;
    layer->frame_range.start_frame = 0;
    layer->frame_range.end_frame_exclusive = 8;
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
    source.read_layer_linear_rgba16f = read_single_layer;

    const std::filesystem::path file_path = unique_test_path("project_multi_payload_roundtrip");
    ASSERT_TRUE(
        AnimationAPP::save_project(source_document, source, file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 2);

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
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

    const AnimationAPP::Composition* loaded_composition =
        AnimationAPP::find_composition_by_id(loaded_document, composition->id);
    ASSERT_NE(loaded_composition, nullptr);
    EXPECT_EQ(loaded_composition->active_frame.frame_index, 4);
    EXPECT_TRUE(loaded_composition->onion_skin.enabled);
    EXPECT_EQ(loaded_composition->onion_skin.previous_count, 2u);
    EXPECT_EQ(loaded_composition->onion_skin.next_count, 1u);
    EXPECT_EQ(
        loaded_composition->onion_skin.sampling,
        AnimationAPP::OnionSkinSampling::ByDistinctDrawing);

    const AnimationAPP::RasterLayer* loaded_raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *loaded_composition,
            layer->id);
    ASSERT_NE(loaded_raster, nullptr);
    EXPECT_EQ(
        loaded_raster->creation_mode,
        AnimationAPP::ExposureCreationMode::ShiftReplace);
    EXPECT_EQ(loaded_raster->fixed_exposure_length, 3u);
    EXPECT_EQ(loaded_raster->post_behavior, AnimationAPP::PrePostBehavior::Loop);
    ASSERT_EQ(loaded_raster->exposures.size(), 4u);
    EXPECT_EQ(loaded_raster->exposures[0].start, 0);
    EXPECT_EQ(loaded_raster->exposures[0].length, 2);
    EXPECT_EQ(loaded_raster->exposures[0].drawing_id, 0u);
    EXPECT_EQ(loaded_raster->exposures[1].start, 2);
    EXPECT_EQ(loaded_raster->exposures[1].length, 2);
    EXPECT_EQ(loaded_raster->exposures[1].drawing_id, 1u);
    EXPECT_EQ(loaded_raster->exposures[2].start, 4);
    EXPECT_EQ(loaded_raster->exposures[2].length, 2);
    EXPECT_EQ(loaded_raster->exposures[2].drawing_id, 1u);
    EXPECT_EQ(loaded_raster->exposures[3].start, 6);
    EXPECT_EQ(loaded_raster->exposures[3].length, 2);
    EXPECT_EQ(
        loaded_raster->exposures[3].drawing_id,
        AnimationAPP::kInvalidDrawingId);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadRoundTripPreservesExactLinearRgba16PayloadAndChunkWords) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

    composition->width = 3u;
    composition->height = 2u;
    layer->content.raster.width = composition->width;
    layer->content.raster.height = composition->height;
    AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::create_blank_frame(
        source_document,
        composition->id,
        layer->id,
        composition->active_frame,
        &payload_id));

    RawSourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    const AnimationAPP::LinearRgba16Image source_image =
        make_test_linear_image(3, 2);
    source_context.payload_images.push_back({payload_id, source_image});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_linear_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_linear_rgba16_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 1);

    const std::vector<std::uint8_t> file_bytes = read_file_bytes(file_path);
    ASSERT_GE(file_bytes.size(), 16u);
    AnimationAPP::ProjectDocument decoded_document;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t document_size = 0u;
    std::uint32_t raster_count = 0u;
    ASSERT_TRUE(decode_project_document_chunk(
        file_bytes,
        &decoded_document,
        &magic,
        &version,
        &document_size,
        &raster_count));
    ASSERT_EQ(raster_count, 1u);

    std::size_t cursor = 16u + static_cast<std::size_t>(document_size);
    std::uint32_t chunk_composition_id = 0u;
    std::uint32_t chunk_layer_id = 0u;
    std::uint32_t chunk_width = 0u;
    std::uint32_t chunk_height = 0u;
    std::uint32_t chunk_pixel_words = 0u;
    AnimationAPP::DrawingId chunk_drawing_id = 0u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &chunk_composition_id));
    cursor += 4u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &chunk_layer_id));
    cursor += 4u;
    std::uint32_t drawing_lo = 0u;
    std::uint32_t drawing_hi = 0u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &drawing_lo));
    cursor += 4u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &drawing_hi));
    cursor += 4u;
    chunk_drawing_id =
        static_cast<AnimationAPP::DrawingId>(drawing_lo) |
        (static_cast<AnimationAPP::DrawingId>(drawing_hi) << 32u);
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &chunk_width));
    cursor += 4u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &chunk_height));
    cursor += 4u;
    ASSERT_TRUE(read_u32_le(file_bytes, cursor, &chunk_pixel_words));
    cursor += 4u;

    EXPECT_EQ(chunk_composition_id, composition->id);
    EXPECT_EQ(chunk_layer_id, layer->id);
    EXPECT_EQ(chunk_drawing_id, payload_id);
    EXPECT_EQ(chunk_width, static_cast<std::uint32_t>(source_image.width));
    EXPECT_EQ(chunk_height, static_cast<std::uint32_t>(source_image.height));
    EXPECT_EQ(chunk_pixel_words, source_image.pixels.size());

    const std::size_t payload_bytes =
        source_image.pixels.size() * sizeof(std::uint16_t);
    ASSERT_GE(file_bytes.size() - cursor, payload_bytes);
    std::vector<std::uint8_t> expected_bytes(payload_bytes);
    std::memcpy(
        expected_bytes.data(),
        source_image.pixels.data(),
        payload_bytes);
    const std::vector<std::uint8_t> actual_bytes(
        file_bytes.begin() + static_cast<std::ptrdiff_t>(cursor),
        file_bytes.begin() + static_cast<std::ptrdiff_t>(cursor + payload_bytes));
    EXPECT_EQ(actual_bytes, expected_bytes);

    AnimationAPP::ProjectDocument loaded_document;
    RawSinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_linear_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    ASSERT_EQ(sink_context.payloads.size(), 1u);
    const AnimationAPP::LinearRgba16Image* restored =
        find_linear_payload_image(
            sink_context,
            composition->id,
            layer->id,
            payload_id);
    ASSERT_NE(restored, nullptr);
    EXPECT_EQ(restored->width, source_image.width);
    EXPECT_EQ(restored->height, source_image.height);
    EXPECT_EQ(restored->pixels, source_image.pixels);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveRejectsLinearRgba16PayloadWithMismatchedDimensions) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

    composition->width = 2u;
    composition->height = 2u;
    layer->content.raster.width = 2u;
    layer->content.raster.height = 2u;
    AnimationAPP::DrawingId payload_id = AnimationAPP::kInvalidDrawingId;
    ASSERT_TRUE(AnimationAPP::create_blank_frame(
        source_document,
        composition->id,
        layer->id,
        composition->active_frame,
        &payload_id));

    RawSourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {payload_id, make_test_linear_image(3, 2)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_linear_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_linear_rgba16_mismatch");
    EXPECT_FALSE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));
    EXPECT_EQ(source_context.calls, 1);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveRejectsInvalidRasterLayerContent) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);

    layer->content.raster.width = 0u;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back({0u, make_test_image(1920, 1080)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_layer;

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
    sink.write_layer_linear_rgba16f = write_collect_layer;
    EXPECT_FALSE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveWritesCurrentProjectVersionAndLoadRejectsPreviousVersion) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_audio_version");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    std::vector<std::uint8_t> bytes = read_file_bytes(file_path);
    ASSERT_GE(bytes.size(), 16u);
    std::uint32_t version = 0u;
    ASSERT_TRUE(read_u32_le(bytes, 4u, &version));
    EXPECT_EQ(version, 17u);

    bytes[4] = 15u;
    bytes[5] = 0u;
    bytes[6] = 0u;
    bytes[7] = 0u;
    ASSERT_TRUE(write_file_bytes(file_path, bytes));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    EXPECT_FALSE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadPreservesEffectInstanceIdsAndAllocatorState) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);

    AnimationAPP::Effect first_effect;
    first_effect.instance_id = 41u;
    first_effect.effect_id = "app.effects.color_multiply";
    first_effect.version = "1.0.0";
    first_effect.enabled = true;
    first_effect.parameters = {
        {"multiplyR", 0.75f},
        {"multiplyG", 0.5f},
        {"multiplyB", 0.25f},
        {"multiplyA", 1.0f},
    };
    AnimationAPP::Effect second_effect;
    second_effect.instance_id = 84u;
    second_effect.effect_id = "app.effects.fast_blur";
    second_effect.version = "1.0.0";
    second_effect.enabled = false;
    second_effect.parameters = {
        {"radiusX", 3.0f},
        {"radiusY", 2.0f},
    };
    layer->effect_stack.add(first_effect);
    layer->effect_stack.add(second_effect);
    source_document.next_effect_instance_id = 100u;

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_effect_ids_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    const AnimationAPP::Composition* loaded_composition =
        AnimationAPP::find_composition_by_id(loaded_document, composition->id);
    ASSERT_NE(loaded_composition, nullptr);
    const AnimationAPP::Layer* loaded_layer = AnimationAPP::find_layer_by_id(
        *loaded_composition, layer->id);
    ASSERT_NE(loaded_layer, nullptr);
    ASSERT_EQ(loaded_layer->effect_stack.effects.size(), 2u);
    EXPECT_EQ(loaded_layer->effect_stack.effects[0].instance_id, 41u);
    EXPECT_EQ(loaded_layer->effect_stack.effects[1].instance_id, 84u);
    EXPECT_EQ(loaded_document.next_effect_instance_id, 100u);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadPreservesAudioLayersAndImportedAudioSources) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_default_composition(
        source_document);
    ASSERT_NE(composition, nullptr);

    AnimationAPP::ImportedMediaSource imported;
    imported.source_id = 77u;
    imported.content.source_type = AnimationAPP::MediaSourceType::Audio;
    imported.content.primary_uri = "file:///D:/media/voice.wav";
    imported.content.stream_index = 1u;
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
    imported.display_name = "voice.wav";
    imported.default_layer_duration_frames = 48u;
    imported.has_video = false;
    imported.has_audio = true;
    imported.audio_stream_index = imported.content.stream_index;
    imported.audio_sample_rate = 48000u;
    imported.audio_channel_count = 2u;
    imported.audio_duration_seconds = 2.0;
    imported.can_create_media_layer = false;
    imported.can_create_audio_layer = true;
    source_document.imported_media.push_back(imported);

    AnimationAPP::AudioLayerContent audio;
    audio.imported_source_id = imported.source_id;
    audio.stream_index = imported.content.stream_index;
    audio.source_start_sample = 1200;
    audio.source_length_samples = 9600;
    audio.gain = 0.9f;
    audio.pan = 0.25f;
    audio.solo = true;

    AnimationAPP::Layer* layer = AnimationAPP::create_audio_layer(
        source_document,
        composition->id,
        audio,
        {10, 58},
        7u,
        "VO");
    ASSERT_NE(layer, nullptr);
    layer->audio_enabled = true;

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_audio_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    ASSERT_EQ(loaded_document.imported_media.size(), 1u);
    EXPECT_EQ(loaded_document.imported_media[0].source_id, 77u);
    EXPECT_TRUE(loaded_document.imported_media[0].can_create_audio_layer);
    EXPECT_EQ(loaded_document.imported_media[0].audio_sample_rate, 48000u);

    AnimationAPP::Composition* loaded_composition =
        AnimationAPP::find_default_composition(loaded_document);
    ASSERT_NE(loaded_composition, nullptr);
    ASSERT_EQ(loaded_composition->layers.size(), 1u);
    const AnimationAPP::Layer& loaded_layer = loaded_composition->layers.front();
    EXPECT_EQ(loaded_layer.kind, AnimationAPP::LayerKind::Audio);
    const AnimationAPP::AudioLayerContent* loaded_audio =
        AnimationAPP::audio_content(loaded_layer);
    ASSERT_NE(loaded_audio, nullptr);
    EXPECT_EQ(loaded_audio->imported_source_id, 77u);
    EXPECT_EQ(loaded_audio->stream_index, 1u);
    EXPECT_EQ(loaded_audio->source_start_sample, 1200);
    EXPECT_EQ(loaded_audio->source_length_samples, 9600);
    EXPECT_FLOAT_EQ(loaded_audio->gain, 0.9f);
    EXPECT_FLOAT_EQ(loaded_audio->pan, 0.25f);
    EXPECT_TRUE(loaded_layer.audio_enabled);
    EXPECT_TRUE(loaded_audio->solo);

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
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);
    AnimationAPP::RasterLayer& raster = layer->content.raster;
    raster.width = 4u;
    raster.height = 4u;
    raster.exposures.clear();
    raster.exposures.push_back({0, 6, 0u});
    composition->width = raster.width;
    composition->height = raster.height;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {raster.exposures.front().drawing_id, make_test_image(4, 4)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_layer;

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
    sink.write_layer_linear_rgba16f = write_collect_layer;
    EXPECT_FALSE(
        AnimationAPP::load_project(&loaded_document, sink, file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, LoadRejectsCorruptOverlappingExposureSpans) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* composition = AnimationAPP::find_composition_by_id(
        source_document, source_document.active_composition_id);
    ASSERT_NE(composition, nullptr);
    ASSERT_NE(AnimationAPP::create_raster_layer(
                  source_document,
                  composition->id,
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
              nullptr);
    AnimationAPP::Layer* layer = AnimationAPP::find_layer_by_id(
        *composition, composition->active_layer_id);
    ASSERT_NE(layer, nullptr);
    ASSERT_NE(AnimationAPP::raster_content(*layer), nullptr);
    AnimationAPP::RasterLayer& raster =
        layer->content.raster;
    raster.width = 4u;
    raster.height = 4u;
    raster.exposures.clear();
    raster.exposures.push_back({0, 6, 0u});
    composition->width = raster.width;
    composition->height = raster.height;
    composition->duration_frames = 6u;
    layer->frame_range.end_frame_exclusive = 6;

    SourceContext source_context;
    source_context.composition_id = composition->id;
    source_context.layer_id = layer->id;
    source_context.payload_images.push_back(
        {raster.exposures.front().drawing_id, make_test_image(4, 4)});

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = &source_context;
    source.read_layer_linear_rgba16f = read_single_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_corrupt_overlap");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    const std::vector<std::uint8_t> bytes = read_file_bytes(file_path);
    ASSERT_GE(bytes.size(), 16u);

    AnimationAPP::ProjectDocument corrupt_document;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t document_size = 0u;
    std::uint32_t raster_count = 0u;
    ASSERT_TRUE(decode_project_document_chunk(
        bytes,
        &corrupt_document,
        &magic,
        &version,
        &document_size,
        &raster_count));

    AnimationAPP::Composition* corrupt_composition =
        AnimationAPP::find_composition_by_id(
            corrupt_document,
            composition->id);
    ASSERT_NE(corrupt_composition, nullptr);
    AnimationAPP::RasterLayer* corrupt_raster =
        AnimationAPP::find_raster_layer_by_layer_id(
            *corrupt_composition,
            layer->id);
    ASSERT_NE(corrupt_raster, nullptr);
    corrupt_raster->exposures.clear();
    corrupt_raster->exposures.push_back({0, 4, 0u});
    corrupt_raster->exposures.push_back({3, 2, 0u});

    std::vector<std::uint8_t> corrupt_bytes;
    ASSERT_TRUE(rewrite_project_document_chunk(
        bytes,
        magic,
        version,
        document_size,
        raster_count,
        corrupt_document,
        &corrupt_bytes));
    ASSERT_TRUE(write_file_bytes(file_path, corrupt_bytes));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    EXPECT_FALSE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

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
                  AnimationAPP::ExposureCreationMode::HoldUntilNext),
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
    source.read_layer_linear_rgba16f = read_single_layer;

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
    sink.write_layer_linear_rgba16f = write_collect_layer;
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
        const AnimationAPP::CompositionLayerContent* content =
            AnimationAPP::composition_content(layer);
        if (content && content->source_composition_id == detached_id) {
            found_composition_layer = true;
            break;
        }
    }
    EXPECT_TRUE(found_composition_layer);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, SaveLoadRoundTripsMediaLayerMetadata) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* root =
        AnimationAPP::find_default_composition(source_document);
    ASSERT_NE(root, nullptr);

    AnimationAPP::Layer media_layer;
    media_layer.id = AnimationAPP::next_layer_id(*root);
    media_layer.name = "Media Clip";
    media_layer.kind = AnimationAPP::LayerKind::Media;
    media_layer.visible = true;
    media_layer.opacity = 1.0f;
    media_layer.frame_range.start_frame = 0;
    media_layer.frame_range.end_frame_exclusive = 96;
    media_layer.transform.anchor = {960.0f, 540.0f};
    media_layer.render_revision = 1u;
    media_layer.transform_revision = 1u;
    media_layer.content_revision = 1u;

    AnimationAPP::MediaLayerContent& media = media_layer.content.media;
    media.source_type = AnimationAPP::MediaSourceType::ImageSequence;
    media.primary_uri = "file:///D:/sequences/shotA_0001.png";
    media.sequence_pattern = "shotA_%04d.png";
    media.sequence_entries = {
        "file:///D:/sequences/shotA_0001.png",
        "file:///D:/sequences/shotA_0002.png",
        "file:///D:/sequences/shotA_0003.png",
    };
    media.width = 2048u;
    media.height = 1152u;
    media.interpret_fps_num = 24u;
    media.interpret_fps_den = 1u;
    media.duration_frames = 72u;
    media.source_in_frame = 0;
    media.source_out_frame_exclusive = 72;
    media.source_in_seconds = 0.0;
    media.source_out_seconds = 3.0;
    media.playback_rate = 1.0f;
    media.timing_mode = AnimationAPP::MediaTimingMode::UseCompositionFps;
    media.source_revision = 77u;
    media.alpha_mode = AnimationAPP::MediaAlphaMode::Straight;

    root->layers.push_back(media_layer);
    root->active_layer_id = media_layer.id;

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_media_roundtrip");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    ASSERT_TRUE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));
    EXPECT_TRUE(sink_context.payloads.empty());

    const AnimationAPP::Composition* loaded_root =
        AnimationAPP::find_default_composition(loaded_document);
    ASSERT_NE(loaded_root, nullptr);
    ASSERT_EQ(loaded_root->layers.size(), 1u);
    const AnimationAPP::Layer& loaded_layer = loaded_root->layers.front();
    EXPECT_EQ(loaded_layer.kind, AnimationAPP::LayerKind::Media);
    EXPECT_EQ(loaded_layer.name, "Media Clip");
    EXPECT_EQ(loaded_layer.frame_range.end_frame_exclusive, 96);

    const AnimationAPP::MediaLayerContent* loaded_media =
        AnimationAPP::media_content(loaded_layer);
    ASSERT_NE(loaded_media, nullptr);
    EXPECT_EQ(
        loaded_media->source_type,
        AnimationAPP::MediaSourceType::ImageSequence);
    EXPECT_EQ(
        loaded_media->primary_uri,
        "file:///D:/sequences/shotA_0001.png");
    EXPECT_EQ(loaded_media->sequence_pattern, "shotA_%04d.png");
    ASSERT_EQ(loaded_media->sequence_entries.size(), 3u);
    EXPECT_EQ(
        loaded_media->sequence_entries[2],
        "file:///D:/sequences/shotA_0003.png");
    EXPECT_EQ(loaded_media->width, 2048u);
    EXPECT_EQ(loaded_media->height, 1152u);
    EXPECT_EQ(loaded_media->interpret_fps_num, 24u);
    EXPECT_EQ(loaded_media->interpret_fps_den, 1u);
    EXPECT_EQ(loaded_media->duration_frames, 72u);
    EXPECT_EQ(
        loaded_media->timing_mode,
        AnimationAPP::MediaTimingMode::UseCompositionFps);
    EXPECT_EQ(loaded_media->source_revision, 77u);

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}

TEST(ProjectIoTest, LoadRejectsCorruptCompositionCycleInDocumentChunk) {
    AnimationAPP::ProjectDocument source_document =
        AnimationAPP::make_default_project_document();
    AnimationAPP::Composition* root =
        AnimationAPP::find_default_composition(source_document);
    ASSERT_NE(root, nullptr);
    const std::uint32_t root_id = root->id;

    AnimationAPP::CompositionCreateParams params;
    params.width = 320u;
    params.height = 180u;
    params.duration_frames = 48u;
    AnimationAPP::Composition* child =
        AnimationAPP::create_composition(source_document, params);
    ASSERT_NE(child, nullptr);
    const std::uint32_t child_id = child->id;

    root = AnimationAPP::find_composition_by_id(source_document, root_id);
    ASSERT_NE(root, nullptr);
    ASSERT_NE(AnimationAPP::create_composition_layer(
                  source_document,
                  root_id,
                  child_id),
              nullptr);

    AnimationAPP::ProjectRuntimeRasterSource source;
    source.user_context = nullptr;
    source.read_layer_linear_rgba16f = read_unexpected_layer;

    const std::filesystem::path file_path =
        unique_test_path("project_corrupt_cycle");
    ASSERT_TRUE(AnimationAPP::save_project(
        source_document,
        source,
        file_path.string().c_str()));

    std::vector<std::uint8_t> bytes = read_file_bytes(file_path);
    ASSERT_GE(bytes.size(), 16u);

    const auto read_u32_le = [&bytes](std::size_t offset, std::uint32_t* out_value) -> bool {
        if (!out_value || offset > bytes.size() || bytes.size() - offset < 4u) {
            return false;
        }
        *out_value =
            static_cast<std::uint32_t>(bytes[offset + 0u]) |
            (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
            (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
            (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
        return true;
    };
    const auto write_u32_le =
        [](std::vector<std::uint8_t>* out_bytes,
           std::uint32_t value) {
            out_bytes->push_back(static_cast<std::uint8_t>(value & 0xFFu));
            out_bytes->push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
            out_bytes->push_back(static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
            out_bytes->push_back(static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
        };

    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t document_size = 0u;
    std::uint32_t raster_count = 0u;
    ASSERT_TRUE(read_u32_le(0u, &magic));
    ASSERT_TRUE(read_u32_le(4u, &version));
    ASSERT_TRUE(read_u32_le(8u, &document_size));
    ASSERT_TRUE(read_u32_le(12u, &raster_count));
    ASSERT_EQ(raster_count, 0u);
    ASSERT_GE(bytes.size(), static_cast<std::size_t>(16u + document_size));

    AnimationAPP::ProjectDocument corrupt_document;
    try {
        const auto* archive_bytes =
            reinterpret_cast<const unsigned char*>(bytes.data() + 16u);
        zpp::serializer::memory_view_input_archive archive(
            archive_bytes,
            static_cast<std::size_t>(document_size));
        archive(corrupt_document);
        ASSERT_EQ(archive.offset(), document_size);
    } catch (...) {
        FAIL() << "Failed to decode saved project document chunk";
    }

    AnimationAPP::Composition* corrupt_child =
        AnimationAPP::find_composition_by_id(corrupt_document, child_id);
    const AnimationAPP::Composition* corrupt_root =
        AnimationAPP::find_composition_by_id(corrupt_document, root_id);
    ASSERT_NE(corrupt_child, nullptr);
    ASSERT_NE(corrupt_root, nullptr);

    AnimationAPP::Layer cycle_layer;
    cycle_layer.id = AnimationAPP::next_layer_id(*corrupt_child);
    cycle_layer.name = "Corrupt Cycle";
    cycle_layer.kind = AnimationAPP::LayerKind::Composition;
    cycle_layer.visible = true;
    cycle_layer.opacity = 1.0f;
    cycle_layer.frame_range.start_frame = 0;
    cycle_layer.frame_range.end_frame_exclusive =
        static_cast<std::int64_t>(corrupt_child->duration_frames);
    cycle_layer.content.composition.source_composition_id = root_id;
    cycle_layer.transform.anchor = {
        static_cast<float>(corrupt_root->width) * 0.5f,
        static_cast<float>(corrupt_root->height) * 0.5f};
    cycle_layer.render_revision = 1u;
    cycle_layer.transform_revision = 1u;
    cycle_layer.content_revision = 1u;
    corrupt_child->layers.push_back(cycle_layer);
    ++corrupt_child->render_revision;
    ++corrupt_child->structure_revision;

    std::vector<unsigned char> corrupt_archive_bytes;
    try {
        zpp::serializer::memory_output_archive archive(corrupt_archive_bytes);
        archive(corrupt_document);
    } catch (...) {
        FAIL() << "Failed to encode corrupt project document chunk";
    }
    ASSERT_GT(corrupt_archive_bytes.size(), 0u);
    ASSERT_LE(
        corrupt_archive_bytes.size(),
        static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()));

    std::vector<std::uint8_t> corrupt_file_bytes;
    corrupt_file_bytes.reserve(
        16u +
        corrupt_archive_bytes.size() +
        (bytes.size() - (16u + static_cast<std::size_t>(document_size))));
    write_u32_le(&corrupt_file_bytes, magic);
    write_u32_le(&corrupt_file_bytes, version);
    write_u32_le(
        &corrupt_file_bytes,
        static_cast<std::uint32_t>(corrupt_archive_bytes.size()));
    write_u32_le(&corrupt_file_bytes, raster_count);
    corrupt_file_bytes.insert(
        corrupt_file_bytes.end(),
        corrupt_archive_bytes.begin(),
        corrupt_archive_bytes.end());
    corrupt_file_bytes.insert(
        corrupt_file_bytes.end(),
        bytes.begin() + 16u + static_cast<std::size_t>(document_size),
        bytes.end());
    ASSERT_TRUE(write_file_bytes(file_path, corrupt_file_bytes));

    AnimationAPP::ProjectDocument loaded_document;
    SinkContext sink_context;
    AnimationAPP::ProjectRuntimeRasterSink sink;
    sink.user_context = &sink_context;
    sink.write_layer_linear_rgba16f = write_collect_layer;
    EXPECT_FALSE(AnimationAPP::load_project(
        &loaded_document,
        sink,
        file_path.string().c_str()));

    std::error_code ec;
    std::filesystem::remove(file_path, ec);
}
