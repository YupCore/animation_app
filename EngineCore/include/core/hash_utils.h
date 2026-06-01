#pragma once

#include <cstdint>

namespace AnimationAPP {

constexpr std::uint64_t kHashSeed64 = 1469598103934665603ull;

constexpr std::uint64_t hash_combine(
    std::uint64_t hash,
    std::uint64_t value) noexcept {
    return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
}

} // namespace AnimationAPP
