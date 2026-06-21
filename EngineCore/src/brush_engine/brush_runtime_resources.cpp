#include "brush_engine/brush_runtime_resources.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "assets/asset_resolver.h"
#include "io/media/animated_brush_tip_loader.h"
#include "io/media/media_importer.h"
#include "common/log.h"
#include "common/utilities.h"
#include "rendering/render_debug.h"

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
                                       std::shared_ptr<Texture>& out_texture_array) {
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

    auto texture_array = std::make_shared<Texture>();
    TextureDesc texture_array_desc;
    texture_array_desc.target = GL_TEXTURE_2D_ARRAY;
    texture_array_desc.width = decoded.cellWidth;
    texture_array_desc.height = decoded.cellHeight;
    texture_array_desc.layer_count = decoded.cellCount;
    texture_array_desc.internal_format = internal_format;
    texture_array_desc.format = format;
    texture_array_desc.type = GL_UNSIGNED_BYTE;
    texture_array_desc.usage_intent = ResourceUsageIntent::SourceTexture;
    texture_array_desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] create_texture_array_from_decoded name=%s size=%dx%dx%d bpp=%d bytes=%zu internal=0x%x format=0x%x",
            decoded.name.c_str(),
            decoded.cellWidth,
            decoded.cellHeight,
            decoded.cellCount,
            decoded.bytesPerPixel,
            decoded.layerPixels.size(),
            internal_format,
            format);
        render_debug_log_gl_errors("create_texture_array_from_decoded before Texture::create");
    }
    if (!texture_array->create(
            decoded.name,
            texture_array_desc,
            decoded.layerPixels.data())) {
        return false;
    }

    texture_array->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] create_texture_array_from_decoded created id=%u name=%s",
            texture_array->getID(),
            decoded.name.c_str());
        render_debug_log_gl_errors("create_texture_array_from_decoded after setParameters");
    }
    out_texture_array = std::move(texture_array);
    return true;
}

} // namespace

std::shared_ptr<Texture> load_brush_texture_2d(const std::string& resolved_path) {
    if (resolved_path.empty()) {
        return nullptr;
    }

    std::vector<std::uint8_t> file_data;
    if (!Utilities::LoadFile(resolved_path.c_str(), file_data)) {
        ENGINE_LOG("Failed to read brush texture file: %s", resolved_path.c_str());
        return nullptr;
    }
    ENGINE_LOG(
        "BrushRuntimeResources::load_brush_texture_2d - read file=%s bytes=%zu",
        resolved_path.c_str(),
        file_data.size());

    ImageRgba8 decoded;
    if (!read_image_rgba8(
            file_data.data(),
            file_data.size(),
            resolved_path.c_str(),
            &decoded)) {
        ENGINE_LOG("Failed to decode brush texture file: %s", resolved_path.c_str());
        return nullptr;
    }
    ENGINE_LOG(
        "BrushRuntimeResources::load_brush_texture_2d - decoded file=%s size=%dx%d bytes=%zu",
        resolved_path.c_str(),
        decoded.width,
        decoded.height,
        decoded.pixels.size());

    // MediaDecoder always returns RGBA8.
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = decoded.width;
    desc.height = decoded.height;
    desc.internal_format = GL_RGBA8;
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;
    desc.usage_intent = ResourceUsageIntent::SourceTexture;
    desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;

    auto texture = std::make_shared<Texture>();
    const bool created = texture->create(
        std::filesystem::path(resolved_path).stem().generic_string(),
        desc,
        decoded.pixels.data());

    if (!created) {
        ENGINE_LOG("Failed to create brush texture GPU resource: %s", resolved_path.c_str());
        return nullptr;
    }

    texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    ENGINE_LOG(
        "BrushRuntimeResources::load_brush_texture_2d - created texture id=%u file=%s",
        texture->getID(),
        resolved_path.c_str());
    return texture;
}

void clear_main_brush_runtime_resources(BrushRuntimeResources& runtime) {
    runtime.brushTexture.reset();
    runtime.brushTextureArray.reset();
    runtime.brushTipOutlineTexture.reset();
    runtime.brushTipOutlineTextureArray.reset();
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
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] load_main_brush_runtime_resources uri=%s path=%s ext=%s",
            settings.brushTipURI.c_str(),
            resolved_path.c_str(),
            extension.c_str());
        render_debug_log_gl_errors("load_main_brush_runtime_resources before load");
    }
    if (extension == ".gih" || extension == ".gbr") {
        const auto animated_tip = AnimatedBrushTipLoader::decode(resolved_path);
        std::shared_ptr<Texture> texture_array;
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
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("load_main_brush_runtime_resources after animated load");
        }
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
    if (extension == ".gih" || extension == ".gbr") {
        const auto animated_tip = AnimatedBrushTipLoader::decode(resolved_path);
        std::shared_ptr<Texture> texture_array;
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
