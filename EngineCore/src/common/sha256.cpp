#include "common/sha256.h"

#include <cstdio>
#include <cstring>

namespace AnimationAPP::common {

namespace {

constexpr std::uint32_t kK[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

inline std::uint32_t rotr(std::uint32_t value, std::uint32_t amount) {
  return (value >> amount) | (value << (32u - amount));
}

void process_block(Sha256* ctx, const std::uint8_t* block) {
  std::uint32_t w[64] = {};
  for (int i = 0; i < 16; ++i) {
    w[i] = (static_cast<std::uint32_t>(block[i * 4 + 0]) << 24) |
           (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
           (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) |
           (static_cast<std::uint32_t>(block[i * 4 + 3]));
  }
  for (int i = 16; i < 64; ++i) {
    const std::uint32_t s0 =
        rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    const std::uint32_t s1 =
        rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }

  std::uint32_t a = ctx->state[0];
  std::uint32_t b = ctx->state[1];
  std::uint32_t cc = ctx->state[2];
  std::uint32_t d = ctx->state[3];
  std::uint32_t e = ctx->state[4];
  std::uint32_t f = ctx->state[5];
  std::uint32_t g = ctx->state[6];
  std::uint32_t h = ctx->state[7];

  for (int i = 0; i < 64; ++i) {
    const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
    const std::uint32_t ch = (e & f) ^ (~e & g);
    const std::uint32_t t1 = h + s1 + ch + kK[i] + w[i];
    const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
    const std::uint32_t mj = (a & b) ^ (a & cc) ^ (b & cc);
    const std::uint32_t t2 = s0 + mj;
    h = g;
    g = f;
    f = e;
    e = d + t1;
    d = cc;
    cc = b;
    b = a;
    a = t1 + t2;
  }

  ctx->state[0] += a;
  ctx->state[1] += b;
  ctx->state[2] += cc;
  ctx->state[3] += d;
  ctx->state[4] += e;
  ctx->state[5] += f;
  ctx->state[6] += g;
  ctx->state[7] += h;
}

}  // namespace

void sha256_init(Sha256* ctx) {
  if (!ctx) {
    return;
  }
  ctx->state[0] = 0x6a09e667u;
  ctx->state[1] = 0xbb67ae85u;
  ctx->state[2] = 0x3c6ef372u;
  ctx->state[3] = 0xa54ff53au;
  ctx->state[4] = 0x510e527fu;
  ctx->state[5] = 0x9b05688cu;
  ctx->state[6] = 0x1f83d9abu;
  ctx->state[7] = 0x5be0cd19u;
  ctx->bit_count = 0;
  ctx->buffer_used = 0;
}

void sha256_update(Sha256* ctx, const std::uint8_t* data, std::size_t size) {
  if (!ctx || (!data && size != 0)) {
    return;
  }
  ctx->bit_count += static_cast<std::uint64_t>(size) * 8u;
  while (size > 0) {
    const std::size_t want = 64u - ctx->buffer_used;
    const std::size_t take = (size < want) ? size : want;
    std::memcpy(ctx->buffer + ctx->buffer_used, data, take);
    ctx->buffer_used += take;
    data += take;
    size -= take;
    if (ctx->buffer_used == 64u) {
      process_block(ctx, ctx->buffer);
      ctx->buffer_used = 0;
    }
  }
}

void sha256_finalize(Sha256* ctx, std::uint8_t out_digest[kSha256DigestBytes]) {
  if (!ctx || !out_digest) {
    return;
  }
  // Append the 0x80 byte, then zero-pad so that the final 8 bytes hold
  // the bit count.
  ctx->buffer[ctx->buffer_used++] = 0x80u;
  if (ctx->buffer_used > 56u) {
    std::memset(ctx->buffer + ctx->buffer_used, 0, 64u - ctx->buffer_used);
    process_block(ctx, ctx->buffer);
    ctx->buffer_used = 0;
  }
  std::memset(ctx->buffer + ctx->buffer_used, 0, 56u - ctx->buffer_used);

  const std::uint64_t bit_count = ctx->bit_count;
  for (int i = 0; i < 8; ++i) {
    ctx->buffer[56 + i] = static_cast<std::uint8_t>(bit_count >> (56 - i * 8));
  }
  process_block(ctx, ctx->buffer);

  for (int i = 0; i < 8; ++i) {
    out_digest[i * 4 + 0] = static_cast<std::uint8_t>(ctx->state[i] >> 24);
    out_digest[i * 4 + 1] = static_cast<std::uint8_t>(ctx->state[i] >> 16);
    out_digest[i * 4 + 2] = static_cast<std::uint8_t>(ctx->state[i] >> 8);
    out_digest[i * 4 + 3] = static_cast<std::uint8_t>(ctx->state[i]);
  }
}

std::string sha256_hex(const void* data, std::size_t size) {
  Sha256 ctx;
  sha256_init(&ctx);
  if (data && size > 0) {
    sha256_update(&ctx, static_cast<const std::uint8_t*>(data), size);
  }
  std::uint8_t digest[kSha256DigestBytes] = {};
  sha256_finalize(&ctx, digest);
  char hex[kSha256DigestHexChars + 1] = {};
  static constexpr char kHex[] = "0123456789abcdef";
  for (std::size_t i = 0; i < kSha256DigestBytes; ++i) {
    hex[i * 2 + 0] = kHex[(digest[i] >> 4) & 0x0fu];
    hex[i * 2 + 1] = kHex[digest[i] & 0x0fu];
  }
  hex[kSha256DigestHexChars] = '\0';
  return std::string(hex, kSha256DigestHexChars);
}

std::string sha256_hex(std::string_view text) {
  return sha256_hex(text.data(), text.size());
}

}  // namespace AnimationAPP::common
