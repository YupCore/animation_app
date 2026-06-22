#pragma once
#include <vector>
#include <cstdint>
#include <optional>
#include <exception>
#include <limits>
#include <serializer.h>
#include "brush_engine/brush.h"
#include "common/byte_io.h"

/**
 * @file brush_preset.h
 * @brief Compact binary brush preset format for QR code sharing
 *
 * Binary Format (version 6, uncompressed):
 * ┌────────────────────────────────────────┐
 * │ Magic Number (4 bytes): "BRSH"         │
 * │ Version (1 byte): 0x06                 │
 * │ Payload Size (4 bytes, LE)            │
 * ├────────────────────────────────────────┤
 * │ Raw zpp::serializer payload            │
 * └────────────────────────────────────────┘
 *
 * Header: 9 bytes total.
 * Payload: BrushSettings serialized with zpp::serializer. No compression.
 *
 * v6: BrushSettings payload byte layout reordered so `color` lives next to
 * `smoothing/sizeFade/opacityFade/fill` and matches the Dart `writeTo` order.
 * v5 payloads are rejected as "unsupported version".
 *
 * NOTE: the Python helper at EngineCore/scripts/decode_brush.py predates this
 * format and still assumes the old msgpack / zlib pipeline. It is intentionally
 * left broken here; redo it against the BRSH v6 header if anyone needs it
 * back.
 */

namespace AnimationAPP {
namespace BrushPreset {

    // File format constants
    constexpr uint8_t MAGIC[4] = {'B', 'R', 'S', 'H'};
    constexpr uint8_t VERSION = 6;
    constexpr size_t HEADER_SIZE = 9;  // 4 + 1 + 4

    // File extension for this format
    constexpr const char* FILE_EXTENSION = ".abp";

    /**
     * @brief Serialize BrushSettings to compact binary format
     *
     * Uses zpp::serializer for the binary payload. Textures are NOT
     * embedded - only URIs are stored.
     *
     * @param brush Brush settings to serialize
     * @return Binary data ready for file or QR code, empty on failure
     */
    inline std::vector<uint8_t> serialize(const BrushSettings& brush) {
        try {
            std::vector<unsigned char> payload;
            zpp::serializer::memory_output_archive archive(payload);
            archive(brush);

            if (payload.size() > std::numeric_limits<std::uint32_t>::max()) {
                return {};
            }

            std::vector<uint8_t> result;
            result.resize(HEADER_SIZE);

            // Magic number (4 bytes)
            result[0] = MAGIC[0];
            result[1] = MAGIC[1];
            result[2] = MAGIC[2];
            result[3] = MAGIC[3];

            // Version (1 byte)
            result[4] = VERSION;

            // Payload size (4 bytes, little-endian)
            if (!write_u32_le_at(
                    result,
                    5u,
                    static_cast<std::uint32_t>(payload.size()))) {
                return {};
            }

            // Raw payload
            result.insert(
                result.end(),
                reinterpret_cast<const std::uint8_t*>(payload.data()),
                reinterpret_cast<const std::uint8_t*>(payload.data()) + payload.size());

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

            // Read payload size (little-endian)
            std::uint32_t payloadSizeValue = 0u;
            if (!read_u32_le_at(data, 5u, &payloadSizeValue)) {
                return std::nullopt;
            }
            const std::size_t payloadSize = payloadSizeValue;

            if (data.size() != HEADER_SIZE + payloadSize) {
                return std::nullopt;
            }

            BrushSettings brush;
            zpp::serializer::memory_view_input_archive archive(
                reinterpret_cast<const unsigned char*>(data.data() + HEADER_SIZE),
                payloadSize);
            archive(brush);
            if (archive.offset() != payloadSize) {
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
