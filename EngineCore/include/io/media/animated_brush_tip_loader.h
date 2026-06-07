#pragma once

#include "brush_engine/brush.h"

#include <optional>
#include <string>
#include <vector>

namespace AnimationAPP {

/**
 * Raw pixel data returned from GBR parsing, preserving native format.
 */
struct GBRPixelData {
    std::vector<uint8_t> pixels;
    int width = 0;
    int height = 0;
    int bytesPerPixel = 1; // 1 = grayscale, 4 = RGBA

    bool isGrayscale() const { return bytesPerPixel == 1; }
    bool isRGBA() const { return bytesPerPixel == 4; }
    bool empty() const { return pixels.empty(); }
};

struct AnimatedBrushTipMetadata {
    std::string name;
    int cellWidth = 0;
    int cellHeight = 0;
    int cellCount = 0;
    int bytesPerPixel = 1; // 1=R, 3=RGB, 4=RGBA
    float spacing = 0.25f;
    LayerSelectionMode selectionMode = LayerSelectionMode::Random;
    std::vector<GIHDimensionInfo> dimensions;
};

// CPU decode payload for GIH/GBR brush tips. GPU upload belongs to runtime resources.
struct AnimatedBrushTipDecoded : public AnimatedBrushTipMetadata {
    std::vector<uint8_t> layerPixels;

    bool empty() const { return layerPixels.empty() || cellWidth <= 0 || cellHeight <= 0; }
};

class AnimatedBrushTipLoader {
public:
    // Decode brush tip bytes from filesystem path (.gih or .gbr) without GL upload.
    static std::optional<AnimatedBrushTipDecoded> decode(const std::string& path);

    // Decode GIH bytes from memory buffer without GL upload.
    static std::optional<AnimatedBrushTipDecoded> decodeFromMemory(
        const uint8_t* data,
        size_t size);

    static AnimatedBrushTipMetadata parseMetadataFromString(const std::string& str);

    // Decode single GBR brush payload from memory without GL upload.
    static GBRPixelData loadGBRFromMemory(const uint8_t* data, size_t size);

private:
    static std::optional<AnimatedBrushTipDecoded> decodeGBRFromMemory(
        const uint8_t* data,
        size_t size,
        const std::string& name_hint);
    static std::optional<AnimatedBrushTipDecoded> decodeGIHFromMemory(
        const uint8_t* data,
        size_t size);

    static LayerSelectionMode parseSelectionMode(const std::string& mode);
    static bool parseGIHHeader(
        const std::string& line2,
        int& outCells,
        int& outCellWidth,
        int& outCellHeight,
        float& outSpacing,
        std::vector<GIHDimensionInfo>& outDims);
};

} // namespace AnimationAPP
