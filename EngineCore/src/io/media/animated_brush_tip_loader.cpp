#include "io/media/animated_brush_tip_loader.h"

#include "common/byte_io.h"
#include "common/log.h"
#include "common/utilities.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <sstream>

namespace AnimationAPP {

namespace {

std::uint8_t brush_mask_luma(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    const float luma = 0.2126f * static_cast<float>(r) +
                       0.7152f * static_cast<float>(g) +
                       0.0722f * static_cast<float>(b);
    return static_cast<std::uint8_t>(std::clamp(
        static_cast<int>(std::lround(luma)),
        0,
        255));
}

struct NormalizedBrushLayer {
    std::vector<uint8_t> pixels;
    int width = 0;
    int height = 0;
    int bytesPerPixel = 0;
};

NormalizedBrushLayer normalize_gbr_layer_for_engine(const GBRPixelData& gbr_data) {
    NormalizedBrushLayer result;
    result.width = gbr_data.width;
    result.height = gbr_data.height;
    result.bytesPerPixel = gbr_data.bytesPerPixel;
    result.pixels = gbr_data.pixels;

    if (gbr_data.empty()) {
        return result;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(gbr_data.width) * static_cast<std::size_t>(gbr_data.height);
    if (gbr_data.bytesPerPixel == 1 && gbr_data.pixels.size() >= pixel_count) {
        return result;
    }

    if (gbr_data.bytesPerPixel == 2 && gbr_data.pixels.size() >= pixel_count * 2u) {
        result.bytesPerPixel = 1;
        result.pixels.resize(pixel_count);
        for (std::size_t i = 0; i < pixel_count; ++i) {
            const std::uint8_t gray = gbr_data.pixels[i * 2u];
            const std::uint8_t alpha = gbr_data.pixels[i * 2u + 1u];
            const int coverage =
                (static_cast<int>(gray) * static_cast<int>(alpha) + 127) / 255;
            result.pixels[i] = static_cast<std::uint8_t>(std::clamp(coverage, 0, 255));
        }
        return result;
    }

    if (gbr_data.bytesPerPixel == 4 && gbr_data.pixels.size() >= pixel_count * 4u) {
        bool alpha_is_solid = true;
        for (std::size_t i = 0; i < pixel_count; ++i) {
            if (gbr_data.pixels[i * 4u + 3u] != 255u) {
                alpha_is_solid = false;
                break;
            }
        }
        if (alpha_is_solid) {
            result.bytesPerPixel = 1;
            result.pixels.resize(pixel_count);
            for (std::size_t i = 0; i < pixel_count; ++i) {
                const std::uint8_t luma = brush_mask_luma(
                    gbr_data.pixels[i * 4u],
                    gbr_data.pixels[i * 4u + 1u],
                    gbr_data.pixels[i * 4u + 2u]);
                result.pixels[i] = luma;
            }
        }
        return result;
    }

    return result;
}

} // namespace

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

    const uint32_t header_size = read_u32_be(data);
    const uint32_t version = read_u32_be(data + 4);
    const int width = static_cast<int>(read_u32_be(data + 8));
    const int height = static_cast<int>(read_u32_be(data + 12));
    const uint32_t bytes_per_pixel = read_u32_be(data + 16);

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
    if (bytes_per_pixel != 1 && bytes_per_pixel != 2 &&
        bytes_per_pixel != 3 && bytes_per_pixel != 4) {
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

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decodeGBRFromMemory(
    const uint8_t* data,
    size_t size,
    const std::string& name_hint) {
    const GBRPixelData gbr_data = loadGBRFromMemory(data, size);
    NormalizedBrushLayer layer = normalize_gbr_layer_for_engine(gbr_data);
    if (layer.pixels.empty()) {
        return std::nullopt;
    }

    AnimatedBrushTipDecoded result;
    result.name = name_hint.empty() ? "GBR Brush" : name_hint;
    result.cellWidth = layer.width;
    result.cellHeight = layer.height;
    result.cellCount = 1;
    result.bytesPerPixel = layer.bytesPerPixel;
    result.spacing = 0.25f;
    result.selectionMode = LayerSelectionMode::Incremental;
    result.dimensions.resize(1);
    result.dimensions[0].rank = 1;
    result.dimensions[0].selection = LayerSelectionMode::Incremental;
    result.layerPixels = std::move(layer.pixels);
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

        const uint32_t header_size = read_u32_be(layer_ptr);
        if (header_size < 28 || header_size > remaining) {
            ENGINE_LOG("AnimatedBrushTipLoader: Invalid GBR header size: %u", header_size);
            return std::nullopt;
        }

        const GBRPixelData gbr_data = loadGBRFromMemory(layer_ptr, remaining);
        if (gbr_data.empty()) {
            ENGINE_LOG("AnimatedBrushTipLoader: Failed to decode GBR layer %d", loaded_layers);
            return std::nullopt;
        }
        NormalizedBrushLayer layer = normalize_gbr_layer_for_engine(gbr_data);
        if (layer.pixels.empty()) {
            ENGINE_LOG("AnimatedBrushTipLoader: Failed to normalize GBR layer %d", loaded_layers);
            return std::nullopt;
        }

        if (loaded_layers == 0) {
            native_bytes_per_pixel = layer.bytesPerPixel;
            if (layer.width != cell_width || layer.height != cell_height) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Header dims (%dx%d) differ from first layer "
                    "(%dx%d). Using layer dims.",
                    cell_width,
                    cell_height,
                    layer.width,
                    layer.height);
                cell_width = layer.width;
                cell_height = layer.height;
            }
            const std::size_t layer_size =
                static_cast<std::size_t>(cell_width) * static_cast<std::size_t>(cell_height) *
                static_cast<std::size_t>(native_bytes_per_pixel);
            all_layers_data.reserve(layer_size * static_cast<std::size_t>(cell_count));
        } else {
            if (layer.width != cell_width || layer.height != cell_height) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Layer %d dimension mismatch (%dx%d). Expected "
                    "%dx%d.",
                    loaded_layers,
                    layer.width,
                    layer.height,
                    cell_width,
                    cell_height);
                return std::nullopt;
            }
            if (layer.bytesPerPixel != native_bytes_per_pixel) {
                ENGINE_LOG(
                    "AnimatedBrushTipLoader: Layer %d format mismatch (%d bpp). Expected %d bpp.",
                    loaded_layers,
                    layer.bytesPerPixel,
                    native_bytes_per_pixel);
                return std::nullopt;
            }
        }

        all_layers_data.insert(
            all_layers_data.end(), layer.pixels.begin(), layer.pixels.end());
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

std::optional<AnimatedBrushTipDecoded> AnimatedBrushTipLoader::decode(
    const std::string& path) {
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });

    std::vector<uint8_t> file_data;
    if (!Utilities::LoadFile(path.c_str(), file_data)) {
        ENGINE_LOG("AnimatedBrushTipLoader::decode - Failed to load file: %s", path.c_str());
        return std::nullopt;
    }
    if (extension == ".gbr") {
        return decodeGBRFromMemory(
            file_data.data(),
            file_data.size(),
            std::filesystem::path(path).stem().generic_string());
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
