#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace AnimationAPP::common {

// Self-contained SHA-256 (FIPS 180-4). Used by the FFmpeg hardware caps
// prober to hash the FFmpeg configuration string and the probe asset
// bytes for the re-probe cache key. Public-domain reference; no
// external dependency.

constexpr std::size_t kSha256DigestBytes = 32;
constexpr std::size_t kSha256DigestHexChars = 64;

struct Sha256 {
  std::uint32_t state[8] = {};
  std::uint64_t bit_count = 0;
  std::uint8_t buffer[64] = {};
  std::size_t buffer_used = 0;
};

void sha256_init(Sha256* ctx);
void sha256_update(Sha256* ctx, const std::uint8_t* data, std::size_t size);
void sha256_finalize(Sha256* ctx, std::uint8_t out_digest[kSha256DigestBytes]);

// Convenience: hash a single byte buffer in one call.
std::string sha256_hex(const void* data, std::size_t size);

// Convenience: hash a string view in one call.
std::string sha256_hex(std::string_view text);

}  // namespace AnimationAPP::common
