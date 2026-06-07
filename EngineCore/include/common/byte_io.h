#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace AnimationAPP {

inline std::uint32_t read_u32_be(const std::uint8_t* data) {
    return (static_cast<std::uint32_t>(data[0]) << 24) |
           (static_cast<std::uint32_t>(data[1]) << 16) |
           (static_cast<std::uint32_t>(data[2]) << 8) |
           static_cast<std::uint32_t>(data[3]);
}

inline std::uint16_t read_u16_le(const std::uint8_t* data) {
    return static_cast<std::uint16_t>(data[0]) |
           (static_cast<std::uint16_t>(data[1]) << 8);
}

inline std::uint32_t read_u32_le(const std::uint8_t* data) {
    return static_cast<std::uint32_t>(data[0]) |
           (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) |
           (static_cast<std::uint32_t>(data[3]) << 24);
}

inline bool read_u16_le(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t offset,
    std::uint16_t* out_value) {
    if (!out_value || size < offset + sizeof(*out_value)) {
        return false;
    }
    *out_value = read_u16_le(bytes + offset);
    return true;
}

inline bool read_u32_le(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t offset,
    std::uint32_t* out_value) {
    if (!out_value || size < offset + sizeof(*out_value)) {
        return false;
    }
    *out_value = read_u32_le(bytes + offset);
    return true;
}

inline void write_u16_le(std::uint8_t* data, std::uint16_t value) {
    data[0] = static_cast<std::uint8_t>(value & 0xffu);
    data[1] = static_cast<std::uint8_t>((value >> 8) & 0xffu);
}

inline void write_u32_le(std::uint8_t* data, std::uint32_t value) {
    data[0] = static_cast<std::uint8_t>(value & 0xffu);
    data[1] = static_cast<std::uint8_t>((value >> 8) & 0xffu);
    data[2] = static_cast<std::uint8_t>((value >> 16) & 0xffu);
    data[3] = static_cast<std::uint8_t>((value >> 24) & 0xffu);
}

inline bool write_u16_le_at(
    std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint16_t value) {
    if (bytes.size() < offset + sizeof(value)) {
        return false;
    }
    write_u16_le(bytes.data() + offset, value);
    return true;
}

inline bool write_u32_le_at(
    std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t value) {
    if (bytes.size() < offset + sizeof(value)) {
        return false;
    }
    write_u32_le(bytes.data() + offset, value);
    return true;
}

inline bool read_u32_le_at(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t* out_value) {
    if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
        return false;
    }
    *out_value = read_u32_le(bytes.data() + offset);
    return true;
}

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
