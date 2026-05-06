#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <zlib.h>

/**
 * @file compression.h
 * @brief Zlib compression utilities for brush preset serialization
 * 
 * Provides maximum compression (level 9) wrappers around zlib's
 * deflate/inflate functions. Used for compact brush preset storage
 * and QR code sharing.
 */

namespace AnimationAPP {
namespace Compression {

    /**
     * @brief Compress data using zlib with maximum compression (level 9)
     * @param data Pointer to raw data
     * @param size Size of data in bytes
     * @return Compressed data, or empty vector on failure
     */
    inline std::vector<uint8_t> compress(const uint8_t* data, size_t size) {
        if (!data || size == 0) return {};
        
        // Calculate worst-case output size
        uLongf compressedSize = compressBound(static_cast<uLong>(size));
        std::vector<uint8_t> compressed(compressedSize);
        
        // Compress with maximum compression level (9)
        int result = compress2(
            compressed.data(), &compressedSize,
            data, static_cast<uLong>(size),
            Z_BEST_COMPRESSION  // Level 9
        );
        
        if (result != Z_OK) {
            return {};  // Compression failed
        }
        
        // Shrink to actual compressed size
        compressed.resize(compressedSize);
        return compressed;
    }

    /**
     * @brief Compress data from vector using zlib with maximum compression
     * @param data Vector of raw data
     * @return Compressed data, or empty vector on failure
     */
    inline std::vector<uint8_t> compress(const std::vector<uint8_t>& data) {
        return compress(data.data(), data.size());
    }

    /**
     * @brief Decompress zlib-compressed data
     * @param data Pointer to compressed data
     * @param compressedSize Size of compressed data
     * @param expectedSize Expected decompressed size (from header)
     * @return Decompressed data, or empty vector on failure
     */
    inline std::vector<uint8_t> decompress(const uint8_t* data, size_t compressedSize, size_t expectedSize) {
        if (!data || compressedSize == 0 || expectedSize == 0) return {};
        
        std::vector<uint8_t> decompressed(expectedSize);
        uLongf actualSize = static_cast<uLongf>(expectedSize);
        
        int result = ::uncompress(
            decompressed.data(), &actualSize,
            data, static_cast<uLong>(compressedSize)
        );
        
        if (result != Z_OK) {
            return {};  // Decompression failed
        }
        
        // Verify we got the expected size
        if (actualSize != expectedSize) {
            decompressed.resize(actualSize);  // Adjust if different
        }
        
        return decompressed;
    }

    /**
     * @brief Decompress zlib-compressed data from vector
     * @param data Compressed data vector
     * @param expectedSize Expected decompressed size
     * @return Decompressed data, or empty vector on failure
     */
    inline std::vector<uint8_t> decompress(const std::vector<uint8_t>& data, size_t expectedSize) {
        return decompress(data.data(), data.size(), expectedSize);
    }

} // namespace Compression
} // namespace AnimationAPP
