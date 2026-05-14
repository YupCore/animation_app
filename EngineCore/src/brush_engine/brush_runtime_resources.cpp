#include "brush_engine/brush_runtime_resources.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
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
        auto animated_tip = AnimatedBrushTipLoader::load(resolved_path);
        if (!animated_tip || !animated_tip->textureArray ||
            !animated_tip->textureArray->isValid()) {
            ENGINE_LOG("Failed to load animated brush tip: %s", settings.brushTipURI.c_str());
            return false;
        }

        runtime.brushTexture.reset();
        runtime.brushTextureArray = animated_tip->textureArray;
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
        auto animated_tip = AnimatedBrushTipLoader::load(resolved_path);
        if (!animated_tip || !animated_tip->textureArray ||
            !animated_tip->textureArray->isValid()) {
            ENGINE_LOG("Failed to load animated mask brush tip: %s", settings.maskURI.c_str());
            return false;
        }

        runtime.maskTexture.reset();
        runtime.maskTextureArray = animated_tip->textureArray;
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
