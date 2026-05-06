#pragma once

#include "rendering/gl/texture_array.h"
#include "rendering/gl/texture.h"
#include "brush_engine/brush.h"
#include <string>
#include <memory>
#include <optional>
#include <vector>

namespace AnimationAPP {

    /**
     * @brief Result of loading an animated brush tip (GIH or ABTT)
     */

     /**
      * @brief Raw pixel data returned from GBR parsing, preserving native format
      */
    struct GBRPixelData {
        std::vector<uint8_t> pixels;
        int width = 0;
        int height = 0;
        int bytesPerPixel = 1;  // 1 = grayscale, 4 = RGBA

        bool isGrayscale() const { return bytesPerPixel == 1; }
        bool isRGBA() const { return bytesPerPixel == 4; }
        bool empty() const { return pixels.empty(); }
    };

    struct AnimatedBrushTipMetadata {
        std::string name;
        int cellWidth = 0;
        int cellHeight = 0;
        int cellCount = 0;
        int bytesPerPixel = 1;  // 1 = grayscale (GL_R8), 4 = RGBA (GL_RGBA8)
        float spacing = 0.25f;
        LayerSelectionMode selectionMode = LayerSelectionMode::Random; // Primary/legacy selection mode
        std::vector<GIHDimensionInfo> dimensions; // Multi-dimensional rank info (Spec compliance)
    };

    struct AnimatedBrushTip : public AnimatedBrushTipMetadata {
        std::shared_ptr<Texture2DArray> textureArray;
    };

    /**
     * @brief Loader for animated brush tip formats (GIH and ABTT)
     *
     * Supports:
     * - GIH (GIMP Image Hose): Multiple GBRs with header.
     * - ABTT (Animated Brush Tip Texture): Zip archive with flattened PNG + metadata.
     */
    class AnimatedBrushTipLoader {
    public:
        /**
         * @brief Load an animated brush tip from filesystem path
         * @param path Path to .gih or .abtt file
         * @return AnimatedBrushTip data if successful
         */
        static std::optional<AnimatedBrushTip> load(const std::string& path);

        /**
         * @brief Load from memory buffer (auto-detects format if possible, defaulting to GIH for now)
         * @param data Raw file data
         * @param size Data size in bytes
         * @return AnimatedBrushTip data if successful
         */
        static std::optional<AnimatedBrushTip> loadFromMemory(const uint8_t* data, size_t size);

        /**
         * @brief Load metadata from a string (GIH style)
         * @param str Metadata string (name + params)
         * @return AnimatedBrushTipMetadata
         */
        static AnimatedBrushTipMetadata loadMetadataFromString(const std::string& str);

        /**
         * @brief Load a single GBR brush file
         * @param path Path to .gbr file
         * @return Texture2D of the brush tip, or nullptr on failure
         */
        static std::shared_ptr<Texture2D> loadGBR(const std::string& path);

        /**
         * @brief Load GBR from memory buffer, preserving native format
         * @param data Raw GBR data
         * @param size Data size
         * @return GBRPixelData with native pixel data and format info, empty on failure
         */
        static GBRPixelData loadGBRFromMemory(const uint8_t* data, size_t size);

    private:
        static std::optional<AnimatedBrushTip> loadGIHFromMemory(const uint8_t* data, size_t size);
        static std::optional<AnimatedBrushTip> loadABTT(const std::string& path);

        static LayerSelectionMode parseSelectionMode(const std::string& mode);
        static bool parseGIHHeader(const std::string& line2, int& outCells,
            int& outCellWidth, int& outCellHeight,
            float& outSpacing, std::vector<GIHDimensionInfo>& outDims);

        static uint32_t readBE32(const uint8_t* data);
    };

} // namespace AnimationAPP
