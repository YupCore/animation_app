#include "common/rgba8_shuffle.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <vector>

#if defined(_OPENMP)
#include <omp.h>
#endif

#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
#define ANIMATIONAPP_RGBA8_SHUFFLE_X86 1
#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#else
#define ANIMATIONAPP_RGBA8_SHUFFLE_X86 0
#endif

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#define ANIMATIONAPP_RGBA8_SHUFFLE_NEON 1
#include <arm_neon.h>
#else
#define ANIMATIONAPP_RGBA8_SHUFFLE_NEON 0
#endif

#if defined(_MSC_VER)
#define ANIMATIONAPP_RESTRICT __restrict
#define ANIMATIONAPP_FORCE_INLINE __forceinline
#else
#define ANIMATIONAPP_RESTRICT __restrict__
#define ANIMATIONAPP_FORCE_INLINE inline __attribute__((always_inline))
#endif

#if defined(__GNUC__) || defined(__clang__)
#define ANIMATIONAPP_TARGET_SSSE3 __attribute__((target("ssse3")))
#define ANIMATIONAPP_TARGET_AVX2 __attribute__((target("avx2")))
#else
#define ANIMATIONAPP_TARGET_SSSE3
#define ANIMATIONAPP_TARGET_AVX2
#endif

#if ANIMATIONAPP_RGBA8_SHUFFLE_X86 && (!defined(_MSC_VER) || defined(__AVX2__) || defined(ANIMATIONAPP_RGBA8_SHUFFLE_ENABLE_MSVC_AVX2))
#define ANIMATIONAPP_RGBA8_SHUFFLE_AVX2 1
#else
#define ANIMATIONAPP_RGBA8_SHUFFLE_AVX2 0
#endif

namespace AnimationAPP {
namespace {

constexpr std::size_t kBytesPerPixel = 4u;
constexpr std::size_t kParallelMinPixels = 1u << 22u;     // 4 MP: below this, OpenMP overhead usually loses.
constexpr std::size_t kParallelBlockPixels = 1u << 18u;   // 256 K pixels per work item.
constexpr int kMaxParallelThreads = 4;

std::uint64_t rgba8_byte_count(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) {
        return 0u;
    }
    if (width > (std::numeric_limits<std::uint64_t>::max() / kBytesPerPixel) / height) {
        return 0u;
    }
    return static_cast<std::uint64_t>(width) *
           static_cast<std::uint64_t>(height) *
           static_cast<std::uint64_t>(kBytesPerPixel);
}

bool validate_rgba8_size(
    std::size_t input_size,
    std::uint32_t width,
    std::uint32_t height,
    std::size_t* out_raw_bytes,
    std::size_t* out_pixel_count) {
    const std::uint64_t raw_bytes64 = rgba8_byte_count(width, height);
    if (raw_bytes64 == 0u ||
        raw_bytes64 > static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
        return false;
    }

    const std::size_t raw_bytes = static_cast<std::size_t>(raw_bytes64);
    if (input_size != raw_bytes) {
        return false;
    }

    if (out_raw_bytes) {
        *out_raw_bytes = raw_bytes;
    }
    if (out_pixel_count) {
        *out_pixel_count = raw_bytes / kBytesPerPixel;
    }
    return true;
}

void resize_overwrite(std::vector<std::uint8_t>* out, std::size_t size) {
    if (out->size() != size) {
        out->resize(size);
    }
}

ANIMATIONAPP_FORCE_INLINE void shuffle_rgba8_scalar_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    std::uint8_t* ANIMATIONAPP_RESTRICT r = output;
    std::uint8_t* ANIMATIONAPP_RESTRICT g = output + total_pixel_count;
    std::uint8_t* ANIMATIONAPP_RESTRICT b = output + total_pixel_count * 2u;
    std::uint8_t* ANIMATIONAPP_RESTRICT a = output + total_pixel_count * 3u;

    for (std::size_t pixel_index = begin_pixel; pixel_index < end_pixel; ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * kBytesPerPixel;
        r[pixel_index] = input[rgba_offset + 0u];
        g[pixel_index] = input[rgba_offset + 1u];
        b[pixel_index] = input[rgba_offset + 2u];
        a[pixel_index] = input[rgba_offset + 3u];
    }
}

ANIMATIONAPP_FORCE_INLINE void unshuffle_rgba8_scalar_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const std::uint8_t* ANIMATIONAPP_RESTRICT r = input;
    const std::uint8_t* ANIMATIONAPP_RESTRICT g = input + total_pixel_count;
    const std::uint8_t* ANIMATIONAPP_RESTRICT b = input + total_pixel_count * 2u;
    const std::uint8_t* ANIMATIONAPP_RESTRICT a = input + total_pixel_count * 3u;

    for (std::size_t pixel_index = begin_pixel; pixel_index < end_pixel; ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * kBytesPerPixel;
        output[rgba_offset + 0u] = r[pixel_index];
        output[rgba_offset + 1u] = g[pixel_index];
        output[rgba_offset + 2u] = b[pixel_index];
        output[rgba_offset + 3u] = a[pixel_index];
    }
}

#if ANIMATIONAPP_RGBA8_SHUFFLE_X86

bool cpu_supports_ssse3() {
    static const bool supported = []() {
#if defined(_MSC_VER)
        int regs[4] = {};
        __cpuid(regs, 1);
        return (regs[2] & (1 << 9)) != 0;
#elif defined(__GNUC__) || defined(__clang__)
        __builtin_cpu_init();
        return __builtin_cpu_supports("ssse3");
#else
        return false;
#endif
    }();
    return supported;
}

bool cpu_supports_avx2() {
#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
    static const bool supported = []() {
#if defined(_MSC_VER)
        int regs[4] = {};
        __cpuid(regs, 1);
        const bool osxsave = (regs[2] & (1 << 27)) != 0;
        const bool avx = (regs[2] & (1 << 28)) != 0;
        if (!osxsave || !avx) {
            return false;
        }
        const unsigned long long xcr0 = _xgetbv(0);
        if ((xcr0 & 0x6u) != 0x6u) {
            return false;
        }
        __cpuidex(regs, 7, 0);
        return (regs[1] & (1 << 5)) != 0;
#elif defined(__GNUC__) || defined(__clang__)
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2");
#else
        return false;
#endif
    }();
    return supported;
#else
    return false;
#endif
}

ANIMATIONAPP_TARGET_SSSE3
void shuffle_rgba8_ssse3_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const __m128i compact_mask = _mm_setr_epi8(
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15);

    std::uint8_t* ANIMATIONAPP_RESTRICT r = output;
    std::uint8_t* ANIMATIONAPP_RESTRICT g = output + total_pixel_count;
    std::uint8_t* ANIMATIONAPP_RESTRICT b = output + total_pixel_count * 2u;
    std::uint8_t* ANIMATIONAPP_RESTRICT a = output + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 16u <= end_pixel; pixel_index += 16u) {
        const std::uint8_t* src = input + pixel_index * kBytesPerPixel;

        const __m128i q0 = _mm_shuffle_epi8(
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 0u)),
            compact_mask);
        const __m128i q1 = _mm_shuffle_epi8(
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 16u)),
            compact_mask);
        const __m128i q2 = _mm_shuffle_epi8(
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 32u)),
            compact_mask);
        const __m128i q3 = _mm_shuffle_epi8(
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 48u)),
            compact_mask);

        const __m128i rg01 = _mm_unpacklo_epi32(q0, q1);
        const __m128i ba01 = _mm_unpackhi_epi32(q0, q1);
        const __m128i rg23 = _mm_unpacklo_epi32(q2, q3);
        const __m128i ba23 = _mm_unpackhi_epi32(q2, q3);

        _mm_storeu_si128(
            reinterpret_cast<__m128i*>(r + pixel_index),
            _mm_unpacklo_epi64(rg01, rg23));
        _mm_storeu_si128(
            reinterpret_cast<__m128i*>(g + pixel_index),
            _mm_unpackhi_epi64(rg01, rg23));
        _mm_storeu_si128(
            reinterpret_cast<__m128i*>(b + pixel_index),
            _mm_unpacklo_epi64(ba01, ba23));
        _mm_storeu_si128(
            reinterpret_cast<__m128i*>(a + pixel_index),
            _mm_unpackhi_epi64(ba01, ba23));
    }

    shuffle_rgba8_scalar_range(input, total_pixel_count, output, pixel_index, end_pixel);
}

ANIMATIONAPP_TARGET_SSSE3
void unshuffle_rgba8_ssse3_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const __m128i compact_mask = _mm_setr_epi8(
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15);

    const std::uint8_t* ANIMATIONAPP_RESTRICT r = input;
    const std::uint8_t* ANIMATIONAPP_RESTRICT g = input + total_pixel_count;
    const std::uint8_t* ANIMATIONAPP_RESTRICT b = input + total_pixel_count * 2u;
    const std::uint8_t* ANIMATIONAPP_RESTRICT a = input + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 16u <= end_pixel; pixel_index += 16u) {
        const __m128i rv = _mm_loadu_si128(reinterpret_cast<const __m128i*>(r + pixel_index));
        const __m128i gv = _mm_loadu_si128(reinterpret_cast<const __m128i*>(g + pixel_index));
        const __m128i bv = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + pixel_index));
        const __m128i av = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + pixel_index));

        const __m128i rg_lo = _mm_unpacklo_epi32(rv, gv);
        const __m128i rg_hi = _mm_unpackhi_epi32(rv, gv);
        const __m128i ba_lo = _mm_unpacklo_epi32(bv, av);
        const __m128i ba_hi = _mm_unpackhi_epi32(bv, av);

        const __m128i q0 = _mm_shuffle_epi8(_mm_unpacklo_epi64(rg_lo, ba_lo), compact_mask);
        const __m128i q1 = _mm_shuffle_epi8(_mm_unpackhi_epi64(rg_lo, ba_lo), compact_mask);
        const __m128i q2 = _mm_shuffle_epi8(_mm_unpacklo_epi64(rg_hi, ba_hi), compact_mask);
        const __m128i q3 = _mm_shuffle_epi8(_mm_unpackhi_epi64(rg_hi, ba_hi), compact_mask);

        std::uint8_t* dst = output + pixel_index * kBytesPerPixel;
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 0u), q0);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 16u), q1);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 32u), q2);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 48u), q3);
    }

    unshuffle_rgba8_scalar_range(input, total_pixel_count, output, pixel_index, end_pixel);
}

#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2

ANIMATIONAPP_TARGET_AVX2
void shuffle_rgba8_avx2_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const __m256i compact_mask = _mm256_setr_epi8(
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15,
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15);

    std::uint8_t* ANIMATIONAPP_RESTRICT r = output;
    std::uint8_t* ANIMATIONAPP_RESTRICT g = output + total_pixel_count;
    std::uint8_t* ANIMATIONAPP_RESTRICT b = output + total_pixel_count * 2u;
    std::uint8_t* ANIMATIONAPP_RESTRICT a = output + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 32u <= end_pixel; pixel_index += 32u) {
        const std::uint8_t* src = input + pixel_index * kBytesPerPixel;

        const __m256i q0 = _mm256_shuffle_epi8(
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 0u)),
            compact_mask);
        const __m256i q1 = _mm256_shuffle_epi8(
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 32u)),
            compact_mask);
        const __m256i q2 = _mm256_shuffle_epi8(
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 64u)),
            compact_mask);
        const __m256i q3 = _mm256_shuffle_epi8(
            _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 96u)),
            compact_mask);

        const __m256i q04 = _mm256_permute2x128_si256(q0, q2, 0x20);
        const __m256i q15 = _mm256_permute2x128_si256(q0, q2, 0x31);
        const __m256i q26 = _mm256_permute2x128_si256(q1, q3, 0x20);
        const __m256i q37 = _mm256_permute2x128_si256(q1, q3, 0x31);

        const __m256i rg01 = _mm256_unpacklo_epi32(q04, q15);
        const __m256i ba01 = _mm256_unpackhi_epi32(q04, q15);
        const __m256i rg23 = _mm256_unpacklo_epi32(q26, q37);
        const __m256i ba23 = _mm256_unpackhi_epi32(q26, q37);

        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(r + pixel_index),
            _mm256_unpacklo_epi64(rg01, rg23));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(g + pixel_index),
            _mm256_unpackhi_epi64(rg01, rg23));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(b + pixel_index),
            _mm256_unpacklo_epi64(ba01, ba23));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(a + pixel_index),
            _mm256_unpackhi_epi64(ba01, ba23));
    }

    _mm256_zeroupper();
    if (pixel_index < end_pixel) {
        shuffle_rgba8_ssse3_range(
            input,
            total_pixel_count,
            output,
            pixel_index,
            end_pixel);
    }
}

ANIMATIONAPP_TARGET_AVX2
void unshuffle_rgba8_avx2_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const __m256i compact_mask = _mm256_setr_epi8(
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15,
        0, 4, 8, 12,
        1, 5, 9, 13,
        2, 6, 10, 14,
        3, 7, 11, 15);

    const std::uint8_t* ANIMATIONAPP_RESTRICT r = input;
    const std::uint8_t* ANIMATIONAPP_RESTRICT g = input + total_pixel_count;
    const std::uint8_t* ANIMATIONAPP_RESTRICT b = input + total_pixel_count * 2u;
    const std::uint8_t* ANIMATIONAPP_RESTRICT a = input + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 32u <= end_pixel; pixel_index += 32u) {
        const __m256i rv = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(r + pixel_index));
        const __m256i gv = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(g + pixel_index));
        const __m256i bv = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(b + pixel_index));
        const __m256i av = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(a + pixel_index));

        const __m256i rg_lo = _mm256_unpacklo_epi32(rv, gv);
        const __m256i rg_hi = _mm256_unpackhi_epi32(rv, gv);
        const __m256i ba_lo = _mm256_unpacklo_epi32(bv, av);
        const __m256i ba_hi = _mm256_unpackhi_epi32(bv, av);

        const __m256i q04 = _mm256_shuffle_epi8(_mm256_unpacklo_epi64(rg_lo, ba_lo), compact_mask);
        const __m256i q15 = _mm256_shuffle_epi8(_mm256_unpackhi_epi64(rg_lo, ba_lo), compact_mask);
        const __m256i q26 = _mm256_shuffle_epi8(_mm256_unpacklo_epi64(rg_hi, ba_hi), compact_mask);
        const __m256i q37 = _mm256_shuffle_epi8(_mm256_unpackhi_epi64(rg_hi, ba_hi), compact_mask);

        std::uint8_t* dst = output + pixel_index * kBytesPerPixel;
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(dst + 0u),
            _mm256_permute2x128_si256(q04, q15, 0x20));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(dst + 32u),
            _mm256_permute2x128_si256(q26, q37, 0x20));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(dst + 64u),
            _mm256_permute2x128_si256(q04, q15, 0x31));
        _mm256_storeu_si256(
            reinterpret_cast<__m256i*>(dst + 96u),
            _mm256_permute2x128_si256(q26, q37, 0x31));
    }

    _mm256_zeroupper();
    if (pixel_index < end_pixel) {
        unshuffle_rgba8_ssse3_range(
            input,
            total_pixel_count,
            output,
            pixel_index,
            end_pixel);
    }
}

#endif // ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
#endif // ANIMATIONAPP_RGBA8_SHUFFLE_X86

#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON

void shuffle_rgba8_neon_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    std::uint8_t* ANIMATIONAPP_RESTRICT r = output;
    std::uint8_t* ANIMATIONAPP_RESTRICT g = output + total_pixel_count;
    std::uint8_t* ANIMATIONAPP_RESTRICT b = output + total_pixel_count * 2u;
    std::uint8_t* ANIMATIONAPP_RESTRICT a = output + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 16u <= end_pixel; pixel_index += 16u) {
        const uint8x16x4_t rgba = vld4q_u8(input + pixel_index * kBytesPerPixel);
        vst1q_u8(r + pixel_index, rgba.val[0]);
        vst1q_u8(g + pixel_index, rgba.val[1]);
        vst1q_u8(b + pixel_index, rgba.val[2]);
        vst1q_u8(a + pixel_index, rgba.val[3]);
    }

    shuffle_rgba8_scalar_range(input, total_pixel_count, output, pixel_index, end_pixel);
}

void unshuffle_rgba8_neon_range(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    const std::uint8_t* ANIMATIONAPP_RESTRICT r = input;
    const std::uint8_t* ANIMATIONAPP_RESTRICT g = input + total_pixel_count;
    const std::uint8_t* ANIMATIONAPP_RESTRICT b = input + total_pixel_count * 2u;
    const std::uint8_t* ANIMATIONAPP_RESTRICT a = input + total_pixel_count * 3u;

    std::size_t pixel_index = begin_pixel;
    for (; pixel_index + 16u <= end_pixel; pixel_index += 16u) {
        uint8x16x4_t rgba;
        rgba.val[0] = vld1q_u8(r + pixel_index);
        rgba.val[1] = vld1q_u8(g + pixel_index);
        rgba.val[2] = vld1q_u8(b + pixel_index);
        rgba.val[3] = vld1q_u8(a + pixel_index);
        vst4q_u8(output + pixel_index * kBytesPerPixel, rgba);
    }

    unshuffle_rgba8_scalar_range(input, total_pixel_count, output, pixel_index, end_pixel);
}

#endif // ANIMATIONAPP_RGBA8_SHUFFLE_NEON

enum class Rgba8Kernel {
    Scalar,
#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
    Ssse3,
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
    Avx2,
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON
    Neon,
#endif
};

Rgba8Kernel best_rgba8_kernel() {
    static const int forced_kernel = []() {
        const char* const value = std::getenv("ANIMATIONAPP_RGBA8_SHUFFLE_KERNEL");
        if (!value || value[0] == '\0') {
            return -1;
        }
        const std::string_view kernel(value);
        if (kernel == "scalar") {
            return static_cast<int>(Rgba8Kernel::Scalar);
        }
#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
        if (kernel == "ssse3" && cpu_supports_ssse3()) {
            return static_cast<int>(Rgba8Kernel::Ssse3);
        }
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
        if (kernel == "avx2" && cpu_supports_avx2()) {
            return static_cast<int>(Rgba8Kernel::Avx2);
        }
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON
        if (kernel == "neon") {
            return static_cast<int>(Rgba8Kernel::Neon);
        }
#endif
        return -1;
    }();
    if (forced_kernel >= 0) {
        return static_cast<Rgba8Kernel>(forced_kernel);
    }

#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON
    return Rgba8Kernel::Neon;
#elif ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
    if (cpu_supports_avx2()) {
        return Rgba8Kernel::Avx2;
    }
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
    if (cpu_supports_ssse3()) {
        return Rgba8Kernel::Ssse3;
    }
#endif
    return Rgba8Kernel::Scalar;
}

void shuffle_rgba8_range(
    Rgba8Kernel kernel,
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    switch (kernel) {
#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
        case Rgba8Kernel::Avx2:
            shuffle_rgba8_avx2_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
        case Rgba8Kernel::Ssse3:
            shuffle_rgba8_ssse3_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON
        case Rgba8Kernel::Neon:
            shuffle_rgba8_neon_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
        case Rgba8Kernel::Scalar:
        default:
            shuffle_rgba8_scalar_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
    }
}

void unshuffle_rgba8_range(
    Rgba8Kernel kernel,
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t total_pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output,
    std::size_t begin_pixel,
    std::size_t end_pixel) {
    switch (kernel) {
#if ANIMATIONAPP_RGBA8_SHUFFLE_AVX2
        case Rgba8Kernel::Avx2:
            unshuffle_rgba8_avx2_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
        case Rgba8Kernel::Ssse3:
            unshuffle_rgba8_ssse3_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
#if ANIMATIONAPP_RGBA8_SHUFFLE_NEON
        case Rgba8Kernel::Neon:
            unshuffle_rgba8_neon_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
#endif
        case Rgba8Kernel::Scalar:
        default:
            unshuffle_rgba8_scalar_range(input, total_pixel_count, output, begin_pixel, end_pixel);
            return;
    }
}

bool should_parallelize(std::size_t pixel_count) {
#if defined(_OPENMP)
    return pixel_count >= kParallelMinPixels && omp_get_max_threads() > 1;
#else
    (void)pixel_count;
    return false;
#endif
}

int parallel_thread_count() {
#if defined(_OPENMP)
    return std::min(kMaxParallelThreads, omp_get_max_threads());
#else
    return 1;
#endif
}

void shuffle_rgba8_dispatch(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output) {
    const Rgba8Kernel kernel = best_rgba8_kernel();

#if defined(_OPENMP)
    if (should_parallelize(pixel_count)) {
        const std::size_t block_count =
            (pixel_count + kParallelBlockPixels - 1u) / kParallelBlockPixels;
        const auto signed_block_count = static_cast<std::ptrdiff_t>(block_count);
#pragma omp parallel for schedule(static) num_threads(parallel_thread_count())
        for (std::ptrdiff_t block = 0; block < signed_block_count; ++block) {
            const std::size_t begin_pixel = static_cast<std::size_t>(block) * kParallelBlockPixels;
            const std::size_t end_pixel = std::min(begin_pixel + kParallelBlockPixels, pixel_count);
            shuffle_rgba8_range(kernel, input, pixel_count, output, begin_pixel, end_pixel);
        }
        return;
    }
#endif

    shuffle_rgba8_range(kernel, input, pixel_count, output, 0u, pixel_count);
}

void unshuffle_rgba8_dispatch(
    const std::uint8_t* ANIMATIONAPP_RESTRICT input,
    std::size_t pixel_count,
    std::uint8_t* ANIMATIONAPP_RESTRICT output) {
    const Rgba8Kernel kernel = best_rgba8_kernel();

#if defined(_OPENMP)
    if (should_parallelize(pixel_count)) {
        const std::size_t block_count =
            (pixel_count + kParallelBlockPixels - 1u) / kParallelBlockPixels;
        const auto signed_block_count = static_cast<std::ptrdiff_t>(block_count);
#pragma omp parallel for schedule(static) num_threads(parallel_thread_count())
        for (std::ptrdiff_t block = 0; block < signed_block_count; ++block) {
            const std::size_t begin_pixel = static_cast<std::size_t>(block) * kParallelBlockPixels;
            const std::size_t end_pixel = std::min(begin_pixel + kParallelBlockPixels, pixel_count);
            unshuffle_rgba8_range(kernel, input, pixel_count, output, begin_pixel, end_pixel);
        }
        return;
    }
#endif

    unshuffle_rgba8_range(kernel, input, pixel_count, output, 0u, pixel_count);
}

} // namespace

bool shuffle_rgba8_to_channel_major(
    const std::vector<std::uint8_t>& input_pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes || out_bytes == &input_pixels) {
        return false;
    }

    std::size_t raw_bytes = 0u;
    std::size_t pixel_count = 0u;
    if (!validate_rgba8_size(input_pixels.size(), width, height, &raw_bytes, &pixel_count)) {
        return false;
    }

    resize_overwrite(out_bytes, raw_bytes);
    shuffle_rgba8_dispatch(input_pixels.data(), pixel_count, out_bytes->data());
    return true;
}

bool unshuffle_rgba8_from_channel_major(
    const std::vector<std::uint8_t>& shuffled_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels || out_pixels == &shuffled_bytes) {
        return false;
    }

    std::size_t raw_bytes = 0u;
    std::size_t pixel_count = 0u;
    if (!validate_rgba8_size(shuffled_bytes.size(), width, height, &raw_bytes, &pixel_count)) {
        return false;
    }

    resize_overwrite(out_pixels, raw_bytes);
    unshuffle_rgba8_dispatch(shuffled_bytes.data(), pixel_count, out_pixels->data());
    return true;
}

} // namespace AnimationAPP
