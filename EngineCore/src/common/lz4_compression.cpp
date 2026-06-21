#include "common/lz4_compression.h"

#include <limits>

#include <lz4.h>

namespace AnimationAPP::compression {

bool lz4_compress_block(
    const std::uint8_t* input_bytes,
    std::size_t input_size,
    std::vector<std::uint8_t>* out_bytes) {
    std::size_t compressed_size = 0u;
    if (!lz4_compress_block_reuse(
            input_bytes,
            input_size,
            out_bytes,
            &compressed_size)) {
        return false;
    }
    out_bytes->resize(compressed_size);
    return true;
}

bool lz4_compress_block_reuse(
    const std::uint8_t* input_bytes,
    std::size_t input_size,
    std::vector<std::uint8_t>* out_bytes,
    std::size_t* out_compressed_size) {
    if (!out_bytes) {
        return false;
    }
    if (out_compressed_size) {
        *out_compressed_size = 0u;
    }
    if (input_size == 0u) {
        out_bytes->clear();
        return true;
    }
    if (!input_bytes ||
        input_size > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return false;
    }

    const int input_size_int = static_cast<int>(input_size);
    const int compressed_capacity = LZ4_compressBound(input_size_int);
    if (compressed_capacity <= 0) {
        return false;
    }

    const std::size_t required_capacity =
        static_cast<std::size_t>(compressed_capacity);
    if (out_bytes->size() < required_capacity) {
        out_bytes->resize(required_capacity);
    }
    const int compressed_size = LZ4_compress_default(
        reinterpret_cast<const char*>(input_bytes),
        reinterpret_cast<char*>(out_bytes->data()),
        input_size_int,
        compressed_capacity);
    if (compressed_size <= 0) {
        out_bytes->clear();
        return false;
    }

    if (out_compressed_size) {
        *out_compressed_size = static_cast<std::size_t>(compressed_size);
    }
    return true;
}

bool lz4_decompress_block(
    const std::uint8_t* compressed_bytes,
    std::size_t compressed_size,
    std::size_t output_size,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    out_bytes->clear();
    if (output_size == 0u) {
        return compressed_size == 0u;
    }
    if (!compressed_bytes ||
        compressed_size == 0u ||
        compressed_size > static_cast<std::size_t>((std::numeric_limits<int>::max)()) ||
        output_size > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
        return false;
    }

    out_bytes->resize(output_size);
    const int decoded_size = LZ4_decompress_safe(
        reinterpret_cast<const char*>(compressed_bytes),
        reinterpret_cast<char*>(out_bytes->data()),
        static_cast<int>(compressed_size),
        static_cast<int>(output_size));
    if (decoded_size < 0 ||
        static_cast<std::size_t>(decoded_size) != output_size) {
        out_bytes->clear();
        return false;
    }

    return true;
}

} // namespace AnimationAPP::compression
