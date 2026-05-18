#include "brush_engine/brush_runtime_resources.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <queue>
#include <stb_image.h>

#include "assets/asset_resolver.h"
#include "io/animated_brush_tip_loader.h"
#include "platform/log.h"
#include "utils/utilities.h"

namespace AnimationAPP {

namespace {

std::string lowercase_extension(const std::string& path) {
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

bool resolve_uri_path(const std::string& uri_string, std::string& out_path) {
    const AssetURI uri = AssetURI::parse(uri_string);
    if (!uri.isValid()) {
        ENGINE_LOG("Invalid texture URI: %s", uri_string.c_str());
        return false;
    }

    out_path = AssetResolver::instance().resolve(uri);
    if (out_path.empty()) {
        ENGINE_LOG("Failed to resolve texture URI: %s", uri_string.c_str());
        return false;
    }
    return true;
}

bool create_texture_array_from_decoded(const AnimatedBrushTipDecoded& decoded,
                                       std::shared_ptr<Texture2DArray>& out_texture_array) {
    if (decoded.empty() || decoded.cellCount <= 0) {
        return false;
    }

    GLenum internal_format = GL_RGBA8;
    GLenum format = GL_RGBA;
    if (decoded.bytesPerPixel == 1) {
        internal_format = GL_R8;
        format = GL_RED;
    } else if (decoded.bytesPerPixel == 3) {
        internal_format = GL_RGB8;
        format = GL_RGB;
    } else if (decoded.bytesPerPixel != 4) {
        ENGINE_LOG("Unsupported animated brush pixel format: %d bpp", decoded.bytesPerPixel);
        return false;
    }

    auto texture_array = std::make_shared<Texture2DArray>();
    texture_array->setName(decoded.name);
    if (!texture_array->createFromContiguousBuffer(decoded.layerPixels.data(),
                                                   decoded.cellWidth,
                                                   decoded.cellHeight,
                                                   decoded.cellCount,
                                                   internal_format,
                                                   format,
                                                   GL_UNSIGNED_BYTE)) {
        return false;
    }

    texture_array->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    out_texture_array = std::move(texture_array);
    return true;
}

float clamp01(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

float smoothstep(float edge0, float edge1, float value) {
    if (edge0 == edge1) {
        return value < edge0 ? 0.0f : 1.0f;
    }
    const float t = clamp01((value - edge0) / (edge1 - edge0));
    return t * t * (3.0f - 2.0f * t);
}

float fract(float value) {
    return value - std::floor(value);
}

float hash12(float x, float y) {
    float p3x = fract(x * 0.1031f);
    float p3y = fract(y * 0.1031f);
    float p3z = fract(x * 0.1031f);
    const float d =
        p3x * (p3y + 33.33f) +
        p3y * (p3z + 33.33f) +
        p3z * (p3x + 33.33f);
    p3x += d;
    p3y += d;
    p3z += d;
    return fract((p3x + p3y) * p3z);
}

float procedural_shape_metric(const BrushSettings& settings, float x, float y) {
    const float px = std::abs(x) * 2.0f;
    const float py = std::abs(y) * 2.0f;

    switch (settings.dabShape) {
    case DabShape::Rect:
        return std::max(px, py);
    case DabShape::Superellipse: {
        const float n = std::max(0.2f, settings.superellipsePower);
        return std::pow(
            std::pow(std::max(1e-5f, px), n) +
            std::pow(std::max(1e-5f, py), n),
            1.0f / n);
    }
    case DabShape::Spikes: {
        const float radius = std::sqrt(x * x + y * y) * 2.0f;
        const float angle = std::atan2(y, x);
        const float spike_count = std::max(2.0f, settings.spikeCount);
        const float spike_depth = clamp01(settings.spikeDepth);
        const float wave = 0.5f + 0.5f * std::cos(angle * spike_count);
        const float spike_radius = std::max(0.05f, 1.0f - spike_depth * wave);
        return radius / spike_radius;
    }
    case DabShape::Ellipse:
    default:
        return std::sqrt(px * px + py * py);
    }
}

std::uint8_t procedural_coverage_byte(
    const BrushSettings& settings,
    int x,
    int y,
    int width,
    int height)
{
    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width) - 0.5f;
    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height) - 0.5f;
    const float edge_metric = procedural_shape_metric(settings, u, v);
    if (edge_metric > 1.2f) {
        return 0u;
    }

    const float aa_base = 2.0f / static_cast<float>(std::min(width, height));
    const float aa =
        aa_base * (0.4f + (1.8f - 0.4f) * clamp01(settings.precision.antiAliasing));
    const float hardness = clamp01(settings.hardness.baseValue);
    const float inner_radius = 0.95f * hardness * hardness;
    const float outer_radius = 1.0f + aa;
    float coverage = 1.0f - smoothstep(inner_radius, outer_radius, edge_metric);

    const float hfade = clamp01(settings.hfade);
    const float vfade = clamp01(settings.vfade);
    const float fx = (1.0f - hfade) * std::max(0.0f, 1.0f - std::abs(u) * 2.0f) + hfade;
    const float fy = (1.0f - vfade) * std::max(0.0f, 1.0f - std::abs(v) * 2.0f) + vfade;
    coverage = clamp01(coverage * fx * fy);

    const float density = clamp01(settings.density);
    const float randomness = clamp01(settings.randomness);
    if (randomness > 0.001f || density < 0.999f) {
        const float noise = hash12(u * 97.0f, v * 97.0f);
        const float grain_mask = smoothstep(1.0f - density, 1.0f, noise);
        if (grain_mask <= 0.001f) {
            return 0u;
        }
        const float dry_grain = (1.0f - (0.65f + randomness * 0.35f)) +
            grain_mask * (0.65f + randomness * 0.35f);
        coverage *= (1.0f - std::max(randomness, 1.0f - density)) +
            dry_grain * std::max(randomness, 1.0f - density);
    }

    return static_cast<std::uint8_t>(std::round(clamp01(coverage) * 255.0f));
}

std::uint8_t source_alpha_byte(const std::uint8_t* pixels, int channels, std::size_t index) {
    const std::uint8_t r = pixels[index];
    if (channels >= 4) {
        const std::uint8_t a = pixels[index + 3u];
        return static_cast<std::uint8_t>(
            (static_cast<unsigned>(r) * static_cast<unsigned>(a) + 127u) / 255u);
    }
    return r;
}

void alpha_to_outline(
    const std::uint8_t* alpha,
    int width,
    int height,
    std::vector<std::uint8_t>& outline)
{
    outline.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0u);
    if (!alpha || width <= 0 || height <= 0) {
        return;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> inside(pixel_count, 0u);
    std::vector<std::uint8_t> outside(pixel_count, 0u);
    std::queue<int> pending;

    for (std::size_t i = 0; i < pixel_count; ++i) {
        inside[i] = alpha[i] > 8u ? 1u : 0u;
    }

    const auto enqueue_outside = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        const int index = y * width + x;
        if (inside[static_cast<std::size_t>(index)] ||
            outside[static_cast<std::size_t>(index)]) {
            return;
        }
        outside[static_cast<std::size_t>(index)] = 1u;
        pending.push(index);
    };

    for (int x = 0; x < width; ++x) {
        enqueue_outside(x, 0);
        enqueue_outside(x, height - 1);
    }
    for (int y = 0; y < height; ++y) {
        enqueue_outside(0, y);
        enqueue_outside(width - 1, y);
    }

    while (!pending.empty()) {
        const int index = pending.front();
        pending.pop();
        const int x = index % width;
        const int y = index / width;
        enqueue_outside(x - 1, y);
        enqueue_outside(x + 1, y);
        enqueue_outside(x, y - 1);
        enqueue_outside(x, y + 1);
    }

    const auto solid_at = [&](int x, int y) -> bool {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return false;
        }
        return outside[static_cast<std::size_t>(y * width + x)] == 0u;
    };

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            bool has_solid = false;
            bool has_empty = false;
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const bool solid = solid_at(x + ox, y + oy);
                    has_solid = has_solid || solid;
                    has_empty = has_empty || !solid;
                }
            }
            if (has_solid && has_empty) {
                outline[static_cast<std::size_t>(y * width + x)] = 255u;
            }
        }
    }
}

bool create_outline_texture(
    const char* name,
    int width,
    int height,
    const std::vector<std::uint8_t>& outline,
    std::shared_ptr<Texture2D>& out_texture)
{
    auto texture = std::make_shared<Texture2D>();
    if (!texture->create(
            name,
            width,
            height,
            outline.data(),
            GL_R8,
            GL_RED,
            GL_UNSIGNED_BYTE,
            true)) {
        return false;
    }
    texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    out_texture = std::move(texture);
    return true;
}

bool create_outline_texture_array(
    const char* name,
    int width,
    int height,
    int layers,
    const std::vector<std::uint8_t>& outline,
    std::shared_ptr<Texture2DArray>& out_texture_array)
{
    auto texture_array = std::make_shared<Texture2DArray>();
    texture_array->setName(name);
    if (!texture_array->createFromContiguousBuffer(
            outline.data(),
            width,
            height,
            layers,
            GL_R8,
            GL_RED,
            GL_UNSIGNED_BYTE)) {
        return false;
    }
    texture_array->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    out_texture_array = std::move(texture_array);
    return true;
}

} // namespace

std::shared_ptr<Texture2D> load_brush_texture_2d(const std::string& resolved_path) {
    if (resolved_path.empty()) {
        return nullptr;
    }

    std::vector<std::uint8_t> file_data;
    if (!Utilities::LoadFile(resolved_path.c_str(), file_data)) {
        ENGINE_LOG("Failed to read brush texture file: %s", resolved_path.c_str());
        return nullptr;
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    std::uint8_t* pixels = stbi_load_from_memory(
        file_data.data(),
        static_cast<int>(file_data.size()),
        &width,
        &height,
        &channels,
        0);
    if (!pixels) {
        ENGINE_LOG("Failed to decode brush texture file: %s", resolved_path.c_str());
        return nullptr;
    }

    GLenum internal_format = GL_RGB8;
    GLenum format = GL_RGB;
    if (channels == 1) {
        format = GL_RED;
        internal_format = GL_R8;
    } else if (channels == 4) {
        format = GL_RGBA;
        internal_format = GL_RGBA8;
    }

    auto texture = std::make_shared<Texture2D>();
    const bool created = texture->create(
        std::filesystem::path(resolved_path).stem().generic_string(),
        width,
        height,
        pixels,
        internal_format,
        format,
        GL_UNSIGNED_BYTE,
        true);
    stbi_image_free(pixels);

    if (!created) {
        ENGINE_LOG("Failed to create brush texture GPU resource: %s", resolved_path.c_str());
        return nullptr;
    }

    texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    return texture;
}

void clear_main_brush_runtime_resources(BrushRuntimeResources& runtime) {
    runtime.brushTexture.reset();
    runtime.brushTextureArray.reset();
    runtime.brushTipOutlineTexture.reset();
    runtime.brushTipOutlineTextureArray.reset();
    runtime.brushTipOutlineFromProcedural = false;
    runtime.layerSelection = LayerSelectionMode::Random;
    runtime.stampCounter = 0;
    runtime.gihDimensions.clear();
    runtime.dimensionCounters.clear();
    runtime.textureLayout = {};
}

void clear_mask_brush_runtime_resources(BrushRuntimeResources& runtime) {
    runtime.maskTexture.reset();
    runtime.maskTextureArray.reset();
    runtime.maskLayerSelection = LayerSelectionMode::Random;
}

bool load_main_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime) {
    if (settings.brushTipURI.empty()) {
        clear_main_brush_runtime_resources(runtime);
        return true;
    }

    std::string resolved_path;
    if (!resolve_uri_path(settings.brushTipURI, resolved_path)) {
        return false;
    }

    const std::string extension = lowercase_extension(resolved_path);
    if (extension == ".gih" || extension == ".abtt") {
        const auto animated_tip = AnimatedBrushTipLoader::decode(resolved_path);
        std::shared_ptr<Texture2DArray> texture_array;
        if (!animated_tip ||
            !create_texture_array_from_decoded(*animated_tip, texture_array) ||
            !texture_array || !texture_array->isValid()) {
            ENGINE_LOG("Failed to load animated brush tip: %s", settings.brushTipURI.c_str());
            return false;
        }

        runtime.brushTexture.reset();
        runtime.brushTextureArray = std::move(texture_array);
        runtime.layerSelection = animated_tip->selectionMode;
        runtime.stampCounter = 0;
        runtime.gihDimensions = animated_tip->dimensions;
        runtime.dimensionCounters.assign(runtime.gihDimensions.size(), 0);
        runtime.textureLayout.width = animated_tip->cellWidth;
        runtime.textureLayout.height = animated_tip->cellHeight;
        runtime.textureLayout.layers = animated_tip->cellCount;
        ENGINE_LOG("Loaded animated brush tip from URI: %s (%d layers)",
                   settings.brushTipURI.c_str(),
                   animated_tip->cellCount);
        return true;
    }

    auto texture = load_brush_texture_2d(resolved_path);
    if (!texture || !texture->isValid()) {
        ENGINE_LOG("Failed to load brush texture from URI: %s", settings.brushTipURI.c_str());
        return false;
    }

    runtime.brushTexture = std::move(texture);
    runtime.brushTextureArray.reset();
    runtime.layerSelection = LayerSelectionMode::Random;
    runtime.stampCounter = 0;
    runtime.gihDimensions.clear();
    runtime.dimensionCounters.clear();
    runtime.textureLayout = {};
    ENGINE_LOG("Loaded brush texture from URI: %s", settings.brushTipURI.c_str());
    return true;
}

bool rebuild_brush_tip_outline_resources(const BrushSettings& settings,
                                         BrushRuntimeResources& runtime) {
    runtime.brushTipOutlineTexture.reset();
    runtime.brushTipOutlineTextureArray.reset();
    runtime.brushTipOutlineFromProcedural = false;

    if (runtime.brushTextureArray && runtime.brushTextureArray->isValid()) {
        const int width = runtime.brushTextureArray->getWidth();
        const int height = runtime.brushTextureArray->getHeight();
        const int layers = runtime.brushTextureArray->getLayerCount();
        const int channels = runtime.brushTextureArray->getChannelCount();
        const std::vector<std::uint8_t> source = runtime.brushTextureArray->read();
        const std::size_t layer_pixels =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        if (width <= 0 || height <= 0 || layers <= 0 ||
            source.size() < layer_pixels * static_cast<std::size_t>(layers) *
                static_cast<std::size_t>(channels)) {
            return false;
        }

        std::vector<std::uint8_t> all_outlines(layer_pixels * static_cast<std::size_t>(layers));
        std::vector<std::uint8_t> alpha(layer_pixels);
        std::vector<std::uint8_t> outline;
        for (int layer = 0; layer < layers; ++layer) {
            const std::size_t layer_offset =
                layer_pixels * static_cast<std::size_t>(channels) * static_cast<std::size_t>(layer);
            for (std::size_t i = 0; i < layer_pixels; ++i) {
                alpha[i] = source_alpha_byte(
                    source.data() + layer_offset,
                    channels,
                    i * static_cast<std::size_t>(channels));
            }
            alpha_to_outline(alpha.data(), width, height, outline);
            std::copy(
                outline.begin(),
                outline.end(),
                all_outlines.begin() + layer_pixels * static_cast<std::size_t>(layer));
        }

        return create_outline_texture_array(
            "BrushTipOutlineArray",
            width,
            height,
            layers,
            all_outlines,
            runtime.brushTipOutlineTextureArray);
    }

    if (runtime.brushTexture && runtime.brushTexture->isValid()) {
        const int width = runtime.brushTexture->getWidth();
        const int height = runtime.brushTexture->getHeight();
        const int channels = runtime.brushTexture->getChannelCount();
        const std::vector<unsigned char> source = runtime.brushTexture->read();
        const std::size_t pixel_count =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        if (width <= 0 || height <= 0 ||
            source.size() < pixel_count * static_cast<std::size_t>(channels)) {
            return false;
        }

        std::vector<std::uint8_t> alpha(pixel_count);
        for (std::size_t i = 0; i < pixel_count; ++i) {
            alpha[i] = source_alpha_byte(
                source.data(),
                channels,
                i * static_cast<std::size_t>(channels));
        }

        std::vector<std::uint8_t> outline;
        alpha_to_outline(alpha.data(), width, height, outline);
        return create_outline_texture(
            "BrushTipOutline",
            width,
            height,
            outline,
            runtime.brushTipOutlineTexture);
    }

    constexpr int kProceduralOutlineSize = 128;
    std::vector<std::uint8_t> alpha(
        static_cast<std::size_t>(kProceduralOutlineSize) *
        static_cast<std::size_t>(kProceduralOutlineSize));
    for (int y = 0; y < kProceduralOutlineSize; ++y) {
        for (int x = 0; x < kProceduralOutlineSize; ++x) {
            alpha[static_cast<std::size_t>(y * kProceduralOutlineSize + x)] =
                procedural_coverage_byte(
                    settings,
                    x,
                    y,
                    kProceduralOutlineSize,
                    kProceduralOutlineSize);
        }
    }

    std::vector<std::uint8_t> outline;
    alpha_to_outline(alpha.data(), kProceduralOutlineSize, kProceduralOutlineSize, outline);
    const bool created = create_outline_texture(
        "BrushTipProceduralOutline",
        kProceduralOutlineSize,
        kProceduralOutlineSize,
        outline,
        runtime.brushTipOutlineTexture);
    runtime.brushTipOutlineFromProcedural = created;
    return created;
}

bool load_mask_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime) {
    if (settings.maskURI.empty()) {
        clear_mask_brush_runtime_resources(runtime);
        return true;
    }

    std::string resolved_path;
    if (!resolve_uri_path(settings.maskURI, resolved_path)) {
        return false;
    }

    const std::string extension = lowercase_extension(resolved_path);
    if (extension == ".gih" || extension == ".abtt") {
        const auto animated_tip = AnimatedBrushTipLoader::decode(resolved_path);
        std::shared_ptr<Texture2DArray> texture_array;
        if (!animated_tip ||
            !create_texture_array_from_decoded(*animated_tip, texture_array) ||
            !texture_array || !texture_array->isValid()) {
            ENGINE_LOG("Failed to load animated mask brush tip: %s", settings.maskURI.c_str());
            return false;
        }

        runtime.maskTexture.reset();
        runtime.maskTextureArray = std::move(texture_array);
        runtime.maskLayerSelection = animated_tip->selectionMode;
        ENGINE_LOG("Loaded animated mask brush tip from URI: %s (%d layers)",
                   settings.maskURI.c_str(),
                   animated_tip->cellCount);
        return true;
    }

    auto texture = load_brush_texture_2d(resolved_path);
    if (!texture || !texture->isValid()) {
        ENGINE_LOG("Failed to load mask texture from URI: %s", settings.maskURI.c_str());
        return false;
    }

    runtime.maskTexture = std::move(texture);
    runtime.maskTextureArray.reset();
    runtime.maskLayerSelection = LayerSelectionMode::Random;
    ENGINE_LOG("Loaded mask texture from URI: %s", settings.maskURI.c_str());
    return true;
}

} // namespace AnimationAPP
