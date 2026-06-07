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

constexpr std::uint64_t kHashSeed64 = 1469598103934665603ull;

constexpr std::uint64_t hash_combine(
    std::uint64_t hash,
    std::uint64_t value) noexcept {
    return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
}

} // namespace AnimationAPP
