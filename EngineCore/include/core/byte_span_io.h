#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace AnimationAPP {

inline bool write_u32_at(
    std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t value) {
    if (bytes.size() < offset + sizeof(value)) {
        return false;
    }
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
    return true;
}

inline bool write_u64_at(
    std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint64_t value) {
    if (bytes.size() < offset + sizeof(value)) {
        return false;
    }
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
    return true;
}

inline bool read_u32_at(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t* out_value) {
    if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
        return false;
    }
    std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
    return true;
}

inline bool read_u64_at(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint64_t* out_value) {
    if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
        return false;
    }
    std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
    return true;
}

} // namespace AnimationAPP
