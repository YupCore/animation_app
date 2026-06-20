#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP::compression {

bool lz4_compress_block(
    const std::uint8_t* input_bytes,
    std::size_t input_size,
    std::vector<std::uint8_t>* out_bytes);

bool lz4_decompress_block(
    const std::uint8_t* compressed_bytes,
    std::size_t compressed_size,
    std::size_t output_size,
    std::vector<std::uint8_t>* out_bytes);

} // namespace AnimationAPP::compression
