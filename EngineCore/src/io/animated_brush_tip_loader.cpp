#include "io/animated_brush_tip_loader.h"

#include "platform/log.h"
#include "utils/utilities.h"
#include "utils/zip_util.h"

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>

namespace AnimationAPP {

uint32_t AnimatedBrushTipLoader::readBE32(const uint8_t* data) {
    return (static_cast<uint32_t>(data[0]) << 24) |
           (static_cast<uint32_t>(data[1]) << 16) |
           (static_cast<uint32_t>(data[2]) << 8) | static_cast<uint32_t>(data[3]);
}

LayerSelectionMode AnimatedBrushTipLoader::parseSelectionMode(const std::string& mode) {
    if (mode == "random") {
        return LayerSelectionMode::Random;
    }
    if (mode == "incremental" || mode == "constant") {
        return LayerSelectionMode::Incremental;
    }
    if (mode == "pressure") {
        return LayerSelectionMode::Pressure;
    }
    if (mode == "velocity") {
        return LayerSelectionMode::Velocity;
    }
    if (mode == "angular") {
        return LayerSelectionMode::Angular;
    }
    return LayerSelectionMode::Random;
}

bool AnimatedBrushTipLoader::parseGIHHeader(const std::string& line2,
                                            int& outCells,
                                            int& outCellWidth,
                                            int& outCellHeight,
                                            float& outSpacing,
                                            std::vector<GIHDimensionInfo>& outDims) {
    outCells = 0;
    outCellWidth = 128;
    outCellHeight = 128;
    outSpacing = 0.25f;
    outDims.clear();
    outDims.resize(1);
    outDims[0].rank = 0;
    outDims[0].selection = LayerSelectionMode::Random;

    std::istringstream iss(line2);
    std::string token;

    if (iss >> token) {
        try {
            outCells = std::stoi(token);
        } catch (...) {
        }
    }

    while (iss >> token) {
        const std::size_t colon_pos = token.find(':');
        if (colon_pos == std::string::npos) {
            continue;
        }

        const std::string key = token.substr(0, colon_pos);
        const std::string value = token.substr(colon_pos + 1);

        if (key == "ncells") {
            try {
                outCells = std::stoi(value);
            } catch (...) {
            }
        } else if (key == "cellwidth") {
            try {
                outCellWidth = std::stoi(value);
            } catch (...) {
            }
        } else if (key == "cellheight") {
            try {
                outCellHeight = std::stoi(value);
            } catch (...) {
            }
        } else if (key == "spacing") {
            try {
                outSpacing = std::stof(value);
            } catch (...) {
            }
        } else if (key == "step") {
            try {
                outSpacing = std::stof(value) / 100.0f;
            } catch (...) {
            }
        } else if (key == "dim") {
            try {
                const int dim = std::stoi(value);
                if (dim > 0 && dim < 16) {
                    outDims.resize(dim);
                }
            } catch (...) {
            }
        } else if (key.rfind("rank", 0) == 0) {
            try {
                const int idx = std::stoi(key.substr(4));
                if (idx >= 0 && idx < static_cast<int>(outDims.size())) {
                    outDims[idx].rank = std::stoi(value);
                }
            } catch (...) {
            }
        } else if (key.rfind("sel", 0) == 0) {
            try {
                const int idx = std::stoi(key.substr(3));
                if (idx >= 0 && idx < static_cast<int>(outDims.size())) {
                    outDims[idx].selection = parseSelectionMode(value);
                }
            } catch (...) {
            }
        }
    }

    return outCells > 0 && outCellWidth > 0 && outCellHeight > 0;
}

GBRPixelData AnimatedBrushTipLoader::loadGBRFromMemory(const uint8_t* data, size_t size) {
    if (size < 28) {
        ENGINE_LOG("AnimatedBrushTipLoader::loadGBRFromMemory - Data too small for GBR header");
        return {};
    }

    const uint32_t header_size = readBE32(data);
    const uint32_t version = readBE32(data + 4);
    const int width = static_cast<int>(readBE32(data + 8));
    const int height = static_cast<int>(readBE32(data + 12));
    const uint32_t bytes_per_pixel = readBE32(data + 16);

    if (version < 1 || version > 3) {
        ENGINE_LOG("AnimatedBrushTipLoader::loadGBRFromMemory - Unsupported GBR version: %u",
                   version);
        return {};
    }
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
        ENGINE_LOG("AnimatedBrushTipLoader::loadGBRFromMemory - Invalid dimensions: %dx%d",
                   width,
                   height);
        return {};
    }
    if (bytes_per_pixel != 1 && bytes_per_pixel != 4) {
        ENGINE_LOG(
            "AnimatedBrushTipLoader::loadGBRFromMemory - Unsupported bytes per pixel: %u",
            bytes_per_pixel);
        return {};
    }

    const std::size_t pixel_data_size =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * bytes_per_pixel;
    if (header_size + pixel_data_size > size) {
        ENGINE_LOG("AnimatedBrushTipLoader::loadGBRFromMemory - Insufficient data for pixels");
        return {};
    }

    GBRPixelData result;
    result.width = width;
    result.height = height;
    result.bytesPerPixel = static_cast<int>(bytes_per_pixel);
    result.pixels.assign(data + header_size, data + header_size + pixel_data_size);
    return result;
}

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decodeGIHFromMemory(
    const uint8_t* data,
    size_t size) {
    if (!data || size < 64) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeFromMemory - Invalid data");
        return std::nullopt;
    }

    const uint8_t* ptr = data;
    const uint8_t* end = data + size;

    const uint8_t* name_end = std::find(ptr, end, '\n');
    if (name_end == end) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeFromMemory - Could not find brush name");
        return std::nullopt;
    }
    std::string brush_name(reinterpret_cast<const char*>(ptr), name_end - ptr);
    ptr = name_end + 1;

    const uint8_t* params_end = std::find(ptr, end, '\n');
    if (params_end == end) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeFromMemory - Could not find parameters line");
        return std::nullopt;
    }
    std::string params_line(reinterpret_cast<const char*>(ptr), params_end - ptr);
    ptr = params_end + 1;

    int cell_count = 0;
    int cell_width = 0;
    int cell_height = 0;
    float spacing = 0.25f;
    std::vector<GIHDimensionInfo> dims;
    if (!parseGIHHeader(
            params_line, cell_count, cell_width, cell_height, spacing, dims)) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeFromMemory - Failed to parse GIH header");
        return std::nullopt;
    }

    int loaded_layers = 0;
    int native_bytes_per_pixel = 0;
    std::vector<uint8_t> all_layers_data;
    const uint8_t* layer_ptr = ptr;

    while (layer_ptr < end && loaded_layers < cell_count) {
        const std::size_t remaining = static_cast<std::size_t>(end - layer_ptr);
        if (remaining < 28) {
            break;
        }

        const uint32_t header_size = readBE32(layer_ptr);
        if (header_size < 28 || header_size > remaining) {
            ENGINE_LOG("AnimatedBrushTipLoader: Invalid GBR header size: %u", header_size);
            return std::nullopt;
        }

        const GBRPixelData gbr_data = loadGBRFromMemory(layer_ptr, remaining);
        if (gbr_data.empty()) {
            ENGINE_LOG("AnimatedBrushTipLoader: Failed to decode GBR layer %d", loaded_layers);
            return std::nullopt;
        }

        if (loaded_layers == 0) {
            native_bytes_per_pixel = gbr_data.bytesPerPixel;
            if (gbr_data.width != cell_width || gbr_data.height != cell_height) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Header dims (%dx%d) differ from first layer "
                    "(%dx%d). Using layer dims.",
                    cell_width,
                    cell_height,
                    gbr_data.width,
                    gbr_data.height);
                cell_width = gbr_data.width;
                cell_height = gbr_data.height;
            }
            const std::size_t layer_size =
                static_cast<std::size_t>(cell_width) * static_cast<std::size_t>(cell_height) *
                static_cast<std::size_t>(native_bytes_per_pixel);
            all_layers_data.reserve(layer_size * static_cast<std::size_t>(cell_count));
        } else {
            if (gbr_data.width != cell_width || gbr_data.height != cell_height) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Layer %d dimension mismatch (%dx%d). Expected "
                    "%dx%d.",
                    loaded_layers,
                    gbr_data.width,
                    gbr_data.height,
                    cell_width,
                    cell_height);
                return std::nullopt;
            }
            if (gbr_data.bytesPerPixel != native_bytes_per_pixel) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Layer %d format mismatch (%d bpp). Expected %d bpp.",
                    loaded_layers,
                    gbr_data.bytesPerPixel,
                    native_bytes_per_pixel);
                return std::nullopt;
            }
        }

        all_layers_data.insert(
            all_layers_data.end(), gbr_data.pixels.begin(), gbr_data.pixels.end());
        ++loaded_layers;

        const std::size_t gbr_size = header_size +
                                     static_cast<std::size_t>(gbr_data.width) *
                                         static_cast<std::size_t>(gbr_data.height) *
                                         static_cast<std::size_t>(gbr_data.bytesPerPixel);
        if (gbr_size > remaining) {
            ENGINE_LOG("AnimatedBrushTipLoader: GBR chunk size calculation error");
            return std::nullopt;
        }
        layer_ptr += gbr_size;
    }

    if (loaded_layers == 0) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeFromMemory - No valid brush layers found");
        return std::nullopt;
    }

    AnimatedBrushTipDecoded result;
    result.name = std::move(brush_name);
    result.cellWidth = cell_width;
    result.cellHeight = cell_height;
    result.cellCount = loaded_layers;
    result.bytesPerPixel = native_bytes_per_pixel;
    result.spacing = spacing;
    result.dimensions = std::move(dims);
    result.selectionMode =
        result.dimensions.empty() ? LayerSelectionMode::Random : result.dimensions[0].selection;
    result.layerPixels = std::move(all_layers_data);
    return result;
}

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decodeABTT(
    const std::string& path) {
    zip_t* zip = ZipUtil::LoadZip(path);
    if (!zip) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Failed to open %s", path.c_str());
        return std::nullopt;
    }

    std::vector<FileDesc> files = ZipUtil::ListFiles(zip);
    std::string metadata_filename;
    std::string texture_filename;

    for (const auto& file : files) {
        if (file.filepath.size() > 13 &&
            file.filepath.substr(file.filepath.size() - 13) == ".metadata.txt") {
            metadata_filename = file.filepath;
        } else if (file.filepath.size() > 4 &&
                   file.filepath.substr(file.filepath.size() - 4) == ".png") {
            texture_filename = file.filepath;
        }
    }

    if (metadata_filename.empty() || texture_filename.empty()) {
        ZipUtil::CloseZip(zip);
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Missing .metadata.txt or .png");
        return std::nullopt;
    }

    std::vector<uint8_t> metadata_bytes;
    if (!ZipUtil::ReadFile(zip, metadata_filename, metadata_bytes)) {
        ZipUtil::CloseZip(zip);
        return std::nullopt;
    }

    std::vector<uint8_t> texture_bytes;
    if (!ZipUtil::ReadFile(zip, texture_filename, texture_bytes)) {
        ZipUtil::CloseZip(zip);
        return std::nullopt;
    }
    ZipUtil::CloseZip(zip);

    AnimatedBrushTipMetadata metadata = parseMetadataFromString(
        std::string(metadata_bytes.begin(), metadata_bytes.end()));

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(false);
    uint8_t* pixels = stbi_load_from_memory(
        texture_bytes.data(), static_cast<int>(texture_bytes.size()), &width, &height, &channels, 0);
    if (!pixels) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Failed to decode PNG");
        return std::nullopt;
    }

    if (channels != 1 && channels != 3 && channels != 4) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Unsupported channel count: %d", channels);
        stbi_image_free(pixels);
        return std::nullopt;
    }

    if (metadata.cellWidth > 0 && width != metadata.cellWidth) {
        ENGINE_LOG(
            "AnimatedBrushTipLoader::decodeABTT - Width mismatch metadata=%d png=%d",
            metadata.cellWidth,
            width);
        stbi_image_free(pixels);
        return std::nullopt;
    }
    if (metadata.cellWidth <= 0) {
        metadata.cellWidth = width;
    }

    if (metadata.cellHeight <= 0) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Invalid cell height in metadata");
        stbi_image_free(pixels);
        return std::nullopt;
    }

    const int inferred_layers = height / metadata.cellHeight;
    if (inferred_layers <= 0) {
        ENGINE_LOG("AnimatedBrushTipLoader::decodeABTT - Invalid inferred layer count");
        stbi_image_free(pixels);
        return std::nullopt;
    }
    if (height % metadata.cellHeight != 0) {
        ENGINE_LOG(
            "AnimatedBrushTipLoader::decodeABTT - PNG height %d not divisible by cell height %d",
            height,
            metadata.cellHeight);
    }
    if (metadata.cellCount != inferred_layers) {
        ENGINE_LOG(
            "AnimatedBrushTipLoader::decodeABTT - Layer mismatch metadata=%d inferred=%d "
            "(using inferred)",
            metadata.cellCount,
            inferred_layers);
        metadata.cellCount = inferred_layers;
    }

    const std::size_t pixel_count = static_cast<std::size_t>(width) *
                                    static_cast<std::size_t>(height) *
                                    static_cast<std::size_t>(channels);
    std::vector<uint8_t> layer_pixels;
    layer_pixels.assign(pixels, pixels + pixel_count);
    stbi_image_free(pixels);

    AnimatedBrushTipDecoded result;
    static_cast<AnimatedBrushTipMetadata&>(result) = std::move(metadata);
    result.bytesPerPixel = channels;
    result.layerPixels = std::move(layer_pixels);
    result.selectionMode =
        result.dimensions.empty() ? LayerSelectionMode::Random : result.dimensions[0].selection;
    return result;
}

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decode(
    const std::string& path) {
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    if (extension == ".abtt") {
        return decodeABTT(path);
    }

    std::vector<uint8_t> file_data;
    if (!Utilities::LoadFile(path.c_str(), file_data)) {
        ENGINE_LOG("AnimatedBrushTipLoader::decode - Failed to load file: %s", path.c_str());
        return std::nullopt;
    }
    return decodeGIHFromMemory(file_data.data(), file_data.size());
}

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decodeFromMemory(
    const uint8_t* data,
    size_t size) {
    return decodeGIHFromMemory(data, size);
}

AnimatedBrushTipMetadata AnimatedBrushTipLoader::parseMetadataFromString(
    const std::string& str) {
    AnimatedBrushTipMetadata metadata;
    if (str.empty()) {
        return metadata;
    }

    std::string params_line;
    const std::size_t newline_pos = str.find('\n');
    if (newline_pos != std::string::npos) {
        metadata.name = str.substr(0, newline_pos);
        if (!metadata.name.empty() && metadata.name.back() == '\r') {
            metadata.name.pop_back();
        }
        if (newline_pos + 1 < str.length()) {
            params_line = str.substr(newline_pos + 1);
        }
    } else {
        const std::size_t space_pos = str.find(' ');
        if (space_pos != std::string::npos) {
            metadata.name = str.substr(0, space_pos);
            params_line = str.substr(space_pos + 1);
        } else {
            metadata.name = str;
        }
    }

    if (!params_line.empty()) {
        parseGIHHeader(
            params_line,
            metadata.cellCount,
            metadata.cellWidth,
            metadata.cellHeight,
            metadata.spacing,
            metadata.dimensions);
        if (!metadata.dimensions.empty()) {
            metadata.selectionMode = metadata.dimensions[0].selection;
        }
    }
    return metadata;
}

} // namespace AnimationAPP
