#include "io/animated_brush_tip_loader.h"
#include "utils/utilities.h"
#include "utils/zip_util.h"
#include <SDL3/SDL_log.h>
#include <stb_image.h>
#include <sstream>
#include <algorithm>
#include <filesystem>

namespace AnimationAPP {

    uint32_t AnimatedBrushTipLoader::readBE32(const uint8_t* data) {
        return (static_cast<uint32_t>(data[0]) << 24) |
            (static_cast<uint32_t>(data[1]) << 16) |
            (static_cast<uint32_t>(data[2]) << 8) |
            static_cast<uint32_t>(data[3]);
    }

    LayerSelectionMode AnimatedBrushTipLoader::parseSelectionMode(const std::string& mode) {
        if (mode == "random") return LayerSelectionMode::Random;
        if (mode == "incremental" || mode == "constant") return LayerSelectionMode::Incremental;
        if (mode == "pressure") return LayerSelectionMode::Pressure;
        if (mode == "velocity") return LayerSelectionMode::Velocity;
        if (mode == "angular") return LayerSelectionMode::Angular;
        return LayerSelectionMode::Random; // Default
    }

    bool AnimatedBrushTipLoader::parseGIHHeader(const std::string& line2, int& outCells,
        int& outCellWidth, int& outCellHeight,
        float& outSpacing, std::vector<GIHDimensionInfo>& outDims) {
        // Example: "7 ncells:7 cellwidth:128 cellheight:128 step:0 dim:1 cols:1 rows:1 placement:(null) rank0:7 sel0:random"

        outCells = 0;
        outCellWidth = 128;
        outCellHeight = 128;
        outSpacing = 0.25f;
        outDims.clear();
        outDims.resize(1); // Default to 1D
        outDims[0].rank = 0;
        outDims[0].selection = LayerSelectionMode::Random;

        std::istringstream iss(line2);
        std::string token;

        // First token is usually the cell count
        if (iss >> token) {
            try {
                outCells = std::stoi(token);
            }
            catch (...) {}
        }

        // Parse key:value pairs
        while (iss >> token) {
            size_t colonPos = token.find(':');
            if (colonPos == std::string::npos) continue;

            std::string key = token.substr(0, colonPos);
            std::string value = token.substr(colonPos + 1);

            if (key == "ncells") {
                try { outCells = std::stoi(value); }
                catch (...) {}
            }
            else if (key == "cellwidth") {
                try { outCellWidth = std::stoi(value); }
                catch (...) {}
            }
            else if (key == "cellheight") {
                try { outCellHeight = std::stoi(value); }
                catch (...) {}
            }
            else if (key == "spacing") {
                try { outSpacing = std::stof(value); }
                catch (...) {}
            }
            else if (key == "step") {
                try { outSpacing = std::stof(value) / 100.0f; }
                catch (...) {}
            }
            else if (key == "dim") {
                try {
                    int d = std::stoi(value);
                    if (d > 0 && d < 16) outDims.resize(d);
                }
                catch (...) {}
            }
            else if (key.rfind("rank", 0) == 0) { // Starts with "rank"
                try {
                    int idx = std::stoi(key.substr(4));
                    if (idx >= 0 && idx < (int)outDims.size()) {
                        outDims[idx].rank = std::stoi(value);
                    }
                }
                catch (...) {}
            }
            else if (key.rfind("sel", 0) == 0) { // Starts with "sel"
                try {
                    int idx = std::stoi(key.substr(3));
                    if (idx >= 0 && idx < (int)outDims.size()) {
                        outDims[idx].selection = parseSelectionMode(value);
                    }
                }
                catch (...) {}
            }
        }

        return outCells > 0 && outCellWidth > 0 && outCellHeight > 0;
    }

    GBRPixelData AnimatedBrushTipLoader::loadGBRFromMemory(const uint8_t* data, size_t size) {
        if (size < 28) {
            SDL_Log("AnimatedBrushTipLoader::loadGBRFromMemory - Data too small for GBR header");
            return {};
        }

        uint32_t headerSize = readBE32(data);
        uint32_t version = readBE32(data + 4);
        int width = static_cast<int>(readBE32(data + 8));
        int height = static_cast<int>(readBE32(data + 12));
        uint32_t bytesPerPixel = readBE32(data + 16);

        if (version < 1 || version > 3) {
            SDL_Log("AnimatedBrushTipLoader::loadGBRFromMemory - Unsupported GBR version: %u", version);
            return {};
        }

        if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
            SDL_Log("AnimatedBrushTipLoader::loadGBRFromMemory - Invalid dimensions: %dx%d", width, height);
            return {};
        }

        if (bytesPerPixel != 1 && bytesPerPixel != 4) {
            SDL_Log("AnimatedBrushTipLoader::loadGBRFromMemory - Unsupported bytes per pixel: %u", bytesPerPixel);
            return {};
        }

        size_t pixelDataSize = static_cast<size_t>(width) * height * bytesPerPixel;
        if (headerSize + pixelDataSize > size) {
            SDL_Log("AnimatedBrushTipLoader::loadGBRFromMemory - Insufficient data for pixels");
            return {};
        }

        const uint8_t* pixelData = data + headerSize;

        GBRPixelData result;
        result.width = width;
        result.height = height;
        result.bytesPerPixel = static_cast<int>(bytesPerPixel);
        result.pixels.assign(pixelData, pixelData + pixelDataSize);

        return result;
    }

    std::optional<AnimatedBrushTip> AnimatedBrushTipLoader::loadGIHFromMemory(const uint8_t* data, size_t size) {
        if (!data || size < 64) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - Invalid data");
            return std::nullopt;
        }

        // Find first newline (end of name)
        const uint8_t* ptr = data;
        const uint8_t* end = data + size;

        // Line 1: Brush name
        const uint8_t* nameEnd = std::find(ptr, end, '\n');
        if (nameEnd == end) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - Could not find brush name");
            return std::nullopt;
        }
        std::string brushName(reinterpret_cast<const char*>(ptr), nameEnd - ptr);
        ptr = nameEnd + 1;

        // Line 2: Parameters
        const uint8_t* paramsEnd = std::find(ptr, end, '\n');
        if (paramsEnd == end) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - Could not find parameters line");
            return std::nullopt;
        }
        std::string paramsLine(reinterpret_cast<const char*>(ptr), paramsEnd - ptr);
        ptr = paramsEnd + 1;

        int cellCount, cellWidth, cellHeight;
        float spacing;
        std::vector<GIHDimensionInfo> dims;

        if (!parseGIHHeader(paramsLine, cellCount, cellWidth, cellHeight, spacing, dims)) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - Failed to parse GIH header");
            return std::nullopt;
        }

        SDL_Log("AnimatedBrushTipLoader: Loading '%s' with %d cells (%dx%d)",
            brushName.c_str(), cellCount, cellWidth, cellHeight);

        // First pass: determine consistent format from first valid layer
        int nativeBytesPerPixel = 0;
        std::vector<uint8_t> allLayersData;

        int loadedLayers = 0;
        const uint8_t* layerPtr = ptr;

        while (layerPtr < end && loadedLayers < cellCount) {
            size_t remaining = end - layerPtr;
            if (remaining < 28) break;

            uint32_t headerSize = readBE32(layerPtr);
            if (headerSize < 28 || headerSize > remaining) {
                SDL_Log("AnimatedBrushTipLoader: Invalid GBR header size: %u", headerSize);
                return std::nullopt;
            }

            auto gbrData = loadGBRFromMemory(layerPtr, remaining);

            if (gbrData.empty()) {
                SDL_Log("AnimatedBrushTipLoader: Failed to load GBR layer %d", loadedLayers);
                return std::nullopt;
            }

            // Track bytes per pixel from first layer
            if (loadedLayers == 0) {
                nativeBytesPerPixel = gbrData.bytesPerPixel;
                if (gbrData.width != cellWidth || gbrData.height != cellHeight) {
                    SDL_Log("AnimatedBrushTipLoader: Header dimensions (%dx%d) differ from first layer (%dx%d). Using layer dimensions.",
                        cellWidth, cellHeight, gbrData.width, gbrData.height);
                    cellWidth = gbrData.width;
                    cellHeight = gbrData.height;
                }
                // Pre-allocate for all layers
                size_t layerSize = static_cast<size_t>(cellWidth) * cellHeight * nativeBytesPerPixel;
                allLayersData.reserve(layerSize * cellCount);
            }
            else {
                // Validate dimensions and format consistency
                if (gbrData.width != cellWidth || gbrData.height != cellHeight) {
                    SDL_Log("AnimatedBrushTipLoader: Layer %d dimension mismatch (%dx%d). Expected %dx%d.",
                        loadedLayers, gbrData.width, gbrData.height, cellWidth, cellHeight);
                    return std::nullopt;
                }
                if (gbrData.bytesPerPixel != nativeBytesPerPixel) {
                    SDL_Log("AnimatedBrushTipLoader: Layer %d format mismatch (%d bpp). Expected %d bpp. Mixed formats not supported.",
                        loadedLayers, gbrData.bytesPerPixel, nativeBytesPerPixel);
                    return std::nullopt;
                }
            }

            // Append to contiguous buffer
            allLayersData.insert(allLayersData.end(), gbrData.pixels.begin(), gbrData.pixels.end());
            loadedLayers++;

            // Advance to next GBR
            uint32_t bytesPerPixelGBR = readBE32(layerPtr + 16);
            size_t gbrSize = headerSize + static_cast<size_t>(gbrData.width) * gbrData.height * bytesPerPixelGBR;
            if (gbrSize > remaining) {
                SDL_Log("AnimatedBrushTipLoader: GBR chunk size calculation error");
                return std::nullopt;
            }
            layerPtr += gbrSize;
        }

        if (loadedLayers == 0) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - No valid brush layers found");
            return std::nullopt;
        }

        // Determine OpenGL format based on native bit depth
        GLenum internalFormat, format;
        if (nativeBytesPerPixel == 1) {
            internalFormat = GL_R8;
            format = GL_RED;
            SDL_Log("AnimatedBrushTipLoader: Using grayscale format (GL_R8) - %d bpp", nativeBytesPerPixel);
        }
        else {
            internalFormat = GL_RGBA8;
            format = GL_RGBA;
            SDL_Log("AnimatedBrushTipLoader: Using RGBA format (GL_RGBA8) - %d bpp", nativeBytesPerPixel);
        }

        // Create texture array directly from contiguous buffer - single GPU upload
        auto textureArray = std::make_shared<Texture2DArray>();
        textureArray->setName(brushName);

        if (!textureArray->createFromContiguousBuffer(allLayersData.data(),
            cellWidth, cellHeight, loadedLayers,
            internalFormat, format, GL_UNSIGNED_BYTE)) {
            SDL_Log("AnimatedBrushTipLoader::loadFromMemory - Failed to create texture array");
            return std::nullopt;
        }

        textureArray->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);

        AnimatedBrushTip result;
        result.name = brushName;
        result.textureArray = textureArray;
        result.cellWidth = cellWidth;
        result.cellHeight = cellHeight;
        result.cellCount = loadedLayers;
        result.bytesPerPixel = nativeBytesPerPixel;
        result.spacing = spacing;
        result.dimensions = dims;
        result.selectionMode = dims.empty() ? LayerSelectionMode::Random : dims[0].selection;

        SDL_Log("AnimatedBrushTipLoader: Loaded brush '%s' with %d layers (%s format)",
            brushName.c_str(), result.cellCount,
            nativeBytesPerPixel == 1 ? "grayscale" : "RGBA");
        return result;
    }

    std::optional<AnimatedBrushTip> AnimatedBrushTipLoader::loadABTT(const std::string& path) {
        SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
        if (!io) {
            SDL_Log("Failed to open ABTT file: %s", path.c_str());
            return std::nullopt;
        }

        zip_t* zip = ZipUtil::LoadZipFromSDL_IO(io);
        if (!zip) {
            SDL_CloseIO(io);
            SDL_Log("Failed to parse zip from ABTT file");
            return std::nullopt;
        }

        std::vector<FileDesc> files = ZipUtil::ListFiles(zip);
        std::string metadataFilename;
        std::string textureFilename;

        // Find metadata and texture files
        for (const auto& f : files) {
            if (f.filepath.size() > 13 && f.filepath.substr(f.filepath.size() - 13) == ".metadata.txt") {
                metadataFilename = f.filepath;
            }
            else if (f.filepath.size() > 4 && f.filepath.substr(f.filepath.size() - 4) == ".png") {
                textureFilename = f.filepath;
            }
        }

        if (metadataFilename.empty() || textureFilename.empty()) {
            ZipUtil::CloseZip(zip); // Closes IO too
            SDL_Log("ABTT missing required files (need .metadata.txt and .png)");
            return std::nullopt;
        }

        // Load Metadata
        std::vector<uint8_t> metaData;
        if (!ZipUtil::ReadFile(zip, metadataFilename, metaData)) {
            ZipUtil::CloseZip(zip);
            return std::nullopt;
        }
        std::string metaStr(metaData.begin(), metaData.end());
        AnimatedBrushTipMetadata meta = loadMetadataFromString(metaStr);

        // Load Texture
        std::vector<uint8_t> textureData;
        if (!ZipUtil::ReadFile(zip, textureFilename, textureData)) {
            ZipUtil::CloseZip(zip);
            return std::nullopt;
        }

        ZipUtil::CloseZip(zip); // Close zip after reading

        // Decode PNG
        int w, h, c;
        stbi_set_flip_vertically_on_load(false); // DO NOT FLIP, already flattened
        uint8_t* pixels = stbi_load_from_memory(textureData.data(), textureData.size(), &w, &h, &c, 0);

        if (!pixels) {
            SDL_Log("Failed to decode PNG in ABTT");
            return std::nullopt;
        }

        if (w != meta.cellWidth) {
            SDL_Log("ABTT texture width mismatch. Meta says %d, PNG is %d", meta.cellWidth, w);
            stbi_image_free(pixels);
            return std::nullopt;
        }

        // Calculate layers from height
        int layers = h / meta.cellHeight;
        if (h % meta.cellHeight != 0) {
            SDL_Log("ABTT texture height %d not divisible by cell height %d", h, meta.cellHeight);
            // Warning, but proceed?
        }
        
        if (layers != meta.cellCount) {
             SDL_Log("ABTT layer count mismatch. Meta says %d, Texture implies %d", meta.cellCount, layers);
             // Update meta?
             meta.cellCount = layers;
        }

        GLenum internalFormat, format;
        if (c == 1) {
            internalFormat = GL_R8;
            format = GL_RED;
            meta.bytesPerPixel = 1;
        } else if (c == 3) {
            internalFormat = GL_RGB8;
            format = GL_RGB;
             meta.bytesPerPixel = 3;
        } else {
            internalFormat = GL_RGBA8;
            format = GL_RGBA;
             meta.bytesPerPixel = 4;
        }

        auto textureArray = std::make_shared<Texture2DArray>();
        textureArray->setName(meta.name);
        
        if (!textureArray->createFromContiguousBuffer(pixels, meta.cellWidth, meta.cellHeight, meta.cellCount, internalFormat, format, GL_UNSIGNED_BYTE)) {
             stbi_image_free(pixels);
             SDL_Log("Failed to create texture array from ABTT");
             return std::nullopt;
        }
        
        textureArray->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        stbi_image_free(pixels);

        AnimatedBrushTip result;
        static_cast<AnimatedBrushTipMetadata&>(result) = meta;
        result.textureArray = textureArray;

        return result;
    }

    std::optional<AnimatedBrushTip> AnimatedBrushTipLoader::load(const std::string& path) {
        // Detect extension
        if (path.length() >= 5 && path.substr(path.length() - 5) == ".abtt") {
            return loadABTT(path);
        }

        // Fallback to GIH
        std::vector<uint8_t> fileData;
        if (!Utilities::LoadFileSDL3(path.c_str(), fileData)) {
            SDL_Log("AnimatedBrushTipLoader::load - Failed to load file: %s", path.c_str());
            return std::nullopt;
        }
        return loadGIHFromMemory(fileData.data(), fileData.size());
    }

    std::optional<AnimatedBrushTip> AnimatedBrushTipLoader::loadFromMemory(const uint8_t* data, size_t size) {
        return loadGIHFromMemory(data, size);
    }

    std::shared_ptr<Texture2D> AnimatedBrushTipLoader::loadGBR(const std::string& path) {
        std::vector<uint8_t> fileData;
        if (!Utilities::LoadFileSDL3(path.c_str(), fileData)) {
            SDL_Log("AnimatedBrushTipLoader::loadGBR - Failed to load file: %s", path.c_str());
            return nullptr;
        }

        auto gbrData = loadGBRFromMemory(fileData.data(), fileData.size());
        if (gbrData.empty()) {
            return nullptr;
        }

        // Determine format based on native bit depth
        GLenum internalFormat, format;
        if (gbrData.isGrayscale()) {
            internalFormat = GL_R8;
            format = GL_RED;
        }
        else {
            internalFormat = GL_RGBA8;
            format = GL_RGBA;
        }

        auto texture = std::make_shared<Texture2D>();
        if (!texture->create(std::filesystem::path(path).stem().generic_string(), gbrData.width, gbrData.height, gbrData.pixels.data(),
            internalFormat, format, GL_UNSIGNED_BYTE, true)) {
            return nullptr;
        }
        texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);

        SDL_Log("AnimatedBrushTipLoader::loadGBR - Loaded '%s' (%dx%d, %s format)",
            path.c_str(), gbrData.width, gbrData.height,
            gbrData.isGrayscale() ? "grayscale" : "RGBA");
        return texture;
    }

    AnimatedBrushTipMetadata AnimatedBrushTipLoader::loadMetadataFromString(const std::string& str) {
        AnimatedBrushTipMetadata meta;
        if (str.empty()) return meta;

        std::string paramsLine;

        // Check for newline to split Name and Params
        size_t newlinePos = str.find('\n');
        if (newlinePos != std::string::npos) {
            meta.name = str.substr(0, newlinePos);
            // Trim \r if present
            if (!meta.name.empty() && meta.name.back() == '\r') meta.name.pop_back();

            if (newlinePos + 1 < str.length()) {
                paramsLine = str.substr(newlinePos + 1);
            }
        }
        else {
            // No newline, assume "Name Params..."
            // Split by first space
            size_t spacePos = str.find(' ');
            if (spacePos != std::string::npos) {
                meta.name = str.substr(0, spacePos);
                paramsLine = str.substr(spacePos + 1);
            }
            else {
                // Only name?
                meta.name = str;
            }
        }

        if (!paramsLine.empty()) {
            parseGIHHeader(paramsLine, meta.cellCount, meta.cellWidth, meta.cellHeight,
                meta.spacing, meta.dimensions);

            // Update selection mode from dimensions
            if (!meta.dimensions.empty()) {
                meta.selectionMode = meta.dimensions[0].selection;
            }
        }

        return meta;
    }

} // namespace AnimationAPP
