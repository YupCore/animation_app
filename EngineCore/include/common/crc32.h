#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

// Standard ZIP CRC-32 with reflected polynomial 0xEDB88320, matching the ZIP /
// PNG / zlib spec. The 256-entry table is computed once at first use and
// reused for every byte.

class Crc32 {
public:
    Crc32() : state_(0xFFFFFFFFu) {}

    void reset() { state_ = 0xFFFFFFFFu; }

    void update(const std::uint8_t* data, std::size_t size) {
        if (!data || size == 0u) {
            return;
        }
        for (std::size_t i = 0; i < size; ++i) {
            state_ = (state_ >> 8) ^ kTable[(state_ ^ data[i]) & 0xFFu];
        }
    }

    void update(const std::uint8_t byte) {
        state_ = (state_ >> 8) ^ kTable[(state_ ^ byte) & 0xFFu];
    }

    std::uint32_t value() const { return state_ ^ 0xFFFFFFFFu; }

    // One-shot helper for the common case.
    static std::uint32_t compute(const std::uint8_t* data, std::size_t size) {
        Crc32 c;
        c.update(data, size);
        return c.value();
    }

private:
    static const std::array<std::uint32_t, 256> kTable;

    std::uint32_t state_;
};

} // namespace AnimationAPP
