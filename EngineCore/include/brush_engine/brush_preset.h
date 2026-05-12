#pragma once
#include <vector>
#include <cstdint>
#include <optional>
#include <exception>
#include <serializer.h>
#include "brush_engine/brush.h"
#include "utils/compression.h"

/**
 * @file brush_preset.h
 * @brief Compact binary brush preset format for QR code sharing
 * 
 * Binary Format:
 * ┌────────────────────────────────────────┐
 * │ Magic Number (4 bytes): "BRSH"         │
 * │ Version (1 byte): 0x01                 │
 * │ Compressed Size (4 bytes, LE)          │
 * │ Decompressed Size (4 bytes, LE)        │
 * ├────────────────────────────────────────┤
 * │ Zlib-compressed binary payload         │
 * └────────────────────────────────────────┘
 * 
 * Header: 13 bytes total
 * Payload: BrushSettings serialized with zpp::serializer, then zlib compressed
 */

namespace AnimationAPP {
namespace BrushPreset {

    // File format constants
    constexpr uint8_t MAGIC[4] = {'B', 'R', 'S', 'H'};
    constexpr uint8_t VERSION = 1;
    constexpr size_t HEADER_SIZE = 13;  // 4 + 1 + 4 + 4

    // File extension for new format
    constexpr const char* FILE_EXTENSION = ".abp";

    /**
     * @brief Serialize BrushSettings to compact binary format
     * 
     * Uses zpp::serializer binary payload, zlib for compression.
     * Textures are NOT embedded - only URIs are stored.
     * 
     * @param brush Brush settings to serialize
     * @return Binary data ready for file or QR code, empty on failure
     */
    inline std::vector<uint8_t> serialize(const BrushSettings& brush) {
        try {
            // Step 1: Serialize to compact binary
            std::vector<unsigned char> payload;
            zpp::serializer::memory_output_archive archive(payload);
            archive(brush);

            // Step 2: Compress with zlib (max compression)
            std::vector<uint8_t> compressed = Compression::compress(
                reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
            if (compressed.empty()) {
                return {};  // Compression failed
            }
            
            // Step 3: Build final binary with header
            size_t compressedSize = compressed.size();
            size_t decompressedSize = payload.size();
            
            std::vector<uint8_t> result;
            result.reserve(HEADER_SIZE + compressedSize);
            
            // Magic number (4 bytes)
            result.insert(result.end(), MAGIC, MAGIC + 4);
            
            // Version (1 byte)
            result.push_back(VERSION);
            
            // Compressed size (4 bytes, little-endian)
            result.push_back(static_cast<uint8_t>(compressedSize & 0xFF));
            result.push_back(static_cast<uint8_t>((compressedSize >> 8) & 0xFF));
            result.push_back(static_cast<uint8_t>((compressedSize >> 16) & 0xFF));
            result.push_back(static_cast<uint8_t>((compressedSize >> 24) & 0xFF));
            
            // Decompressed size (4 bytes, little-endian)
            result.push_back(static_cast<uint8_t>(decompressedSize & 0xFF));
            result.push_back(static_cast<uint8_t>((decompressedSize >> 8) & 0xFF));
            result.push_back(static_cast<uint8_t>((decompressedSize >> 16) & 0xFF));
            result.push_back(static_cast<uint8_t>((decompressedSize >> 24) & 0xFF));
            
            // Compressed payload
            result.insert(result.end(), compressed.begin(), compressed.end());
            
            return result;
            
        } catch (const std::exception&) {
            return {};  // Serialization failed
        }
    }

    /**
     * @brief Deserialize binary data to BrushSettings
     * 
     * @param data Binary data from file or QR code
     * @return BrushSettings if successful, nullopt on failure
     */
    inline std::optional<BrushSettings> deserialize(const std::vector<uint8_t>& data) {
        try {
            // Validate minimum size
            if (data.size() < HEADER_SIZE) {
                return std::nullopt;
            }
            
            // Check magic number
            if (data[0] != MAGIC[0] || data[1] != MAGIC[1] ||
                data[2] != MAGIC[2] || data[3] != MAGIC[3]) {
                return std::nullopt;
            }
            
            // Check version
            if (data[4] != VERSION) {
                return std::nullopt;  // Unsupported version
            }
            
            // Read compressed size (little-endian)
            size_t compressedSize = 
                static_cast<size_t>(data[5]) |
                (static_cast<size_t>(data[6]) << 8) |
                (static_cast<size_t>(data[7]) << 16) |
                (static_cast<size_t>(data[8]) << 24);
            
            // Read decompressed size (little-endian)
            size_t decompressedSize = 
                static_cast<size_t>(data[9]) |
                (static_cast<size_t>(data[10]) << 8) |
                (static_cast<size_t>(data[11]) << 16) |
                (static_cast<size_t>(data[12]) << 24);
            
            // Validate sizes
            if (data.size() < HEADER_SIZE + compressedSize) {
                return std::nullopt;
            }
            
            // Decompress
            std::vector<uint8_t> payload = Compression::decompress(
                data.data() + HEADER_SIZE, compressedSize, decompressedSize);
            if (payload.empty()) {
                return std::nullopt;
            }

            // Decode BrushSettings
            BrushSettings brush;
            zpp::serializer::memory_view_input_archive archive(
                reinterpret_cast<const unsigned char*>(payload.data()),
                payload.size());
            archive(brush);
            if (archive.offset() != payload.size()) {
                return std::nullopt;
            }
            return brush;
            
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }

    /**
     * @brief Check if binary data has valid brush preset header
     */
    inline bool isValidHeader(const std::vector<uint8_t>& data) {
        if (data.size() < HEADER_SIZE) return false;
        return data[0] == MAGIC[0] && data[1] == MAGIC[1] &&
               data[2] == MAGIC[2] && data[3] == MAGIC[3] &&
               data[4] == VERSION;
    }

} // namespace BrushPreset
} // namespace AnimationAPP
