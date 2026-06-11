#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>

namespace AnimationAPP {

	inline std::uint32_t float_bits(float value) noexcept {
		std::uint32_t bits = 0u;
		static_assert(sizeof(bits) == sizeof(value), "float bit cast requires 32-bit float");
		std::memcpy(&bits, &value, sizeof(bits));
		return bits;
	}

	constexpr std::uint64_t kHashSeed64 = 1469598103934665603ull;
	constexpr std::uint64_t kFnvPrime64 = 1099511628211ull;

	constexpr std::uint64_t hash_combine(
		std::uint64_t hash,
		std::uint64_t value) noexcept {
		return hash ^ (value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2));
	}

	constexpr std::uint64_t hash_byte(
		std::uint64_t hash,
		std::uint8_t byte) noexcept {
		return (hash ^ byte) * kFnvPrime64;
	}

	inline std::uint64_t hash_bytes(
		const void* data,
		std::size_t size,
		std::uint64_t hash = kHashSeed64) noexcept {
		const auto* bytes = static_cast<const std::uint8_t*>(data);

		for (std::size_t i = 0; i < size; ++i) {
			hash = hash_byte(hash, bytes[i]);
		}

		return hash;
	}

	inline std::uint64_t hash_string(
		std::string_view value,
		std::uint64_t hash = kHashSeed64) noexcept {
		return hash_bytes(value.data(), value.size(), hash);
	}

	inline std::uint64_t hash_combine_string(
		std::uint64_t hash,
		std::string_view value) noexcept {
		// Include length to distinguish certain composition cases.
		hash = hash_combine(hash, static_cast<std::uint64_t>(value.size()));
		return hash_string(value, hash);
	}

} // namespace AnimationAPP