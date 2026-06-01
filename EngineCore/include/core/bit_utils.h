#pragma once

#include <cstdint>
#include <cstring>

namespace AnimationAPP {

inline std::uint32_t float_bits(float value) noexcept {
    std::uint32_t bits = 0u;
    static_assert(sizeof(bits) == sizeof(value), "float bit cast requires 32-bit float");
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

} // namespace AnimationAPP
