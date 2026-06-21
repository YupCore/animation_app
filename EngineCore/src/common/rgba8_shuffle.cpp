#include "common/rgba8_shuffle.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>

#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
#define ANIMATIONAPP_RGBA8_SHUFFLE_X86 1
#include <tmmintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#elif defined(__GNUC__) || defined(__clang__)
#include <cpuid.h>
#endif
#endif

namespace AnimationAPP {

namespace {

std::uint64_t rgba8_byte_count(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) {
        return 0u;
    }
    if (width > (std::numeric_limits<std::uint64_t>::max() / 4ull) / height) {
        return 0u;
    }
    return static_cast<std::uint64_t>(width) *
           static_cast<std::uint64_t>(height) * 4ull;
}

bool validate_rgba8_size(
    std::size_t input_size,
    std::uint32_t width,
    std::uint32_t height,
    std::size_t* out_raw_bytes,
    std::size_t* out_pixel_count) {
    const std::uint64_t raw_bytes64 = rgba8_byte_count(width, height);
    if (raw_bytes64 == 0u ||
        raw_bytes64 >
            static_cast<std::uint64_t>((std::numeric_limits<std::size_t>::max)())) {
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
        *out_pixel_count = raw_bytes / 4u;
    }
    return true;
}

void resize_overwrite(std::vector<std::uint8_t>* out, std::size_t size) {
    if (out->size() != size) {
        out->resize(size);
    }
}

void shuffle_rgba8_scalar(
    const std::uint8_t* input,
    std::size_t pixel_count,
    std::uint8_t* output,
    std::size_t start_pixel = 0u) {
    std::uint8_t* r = output;
    std::uint8_t* g = output + pixel_count;
    std::uint8_t* b = output + pixel_count * 2u;
    std::uint8_t* a = output + pixel_count * 3u;
    for (std::size_t pixel_index = start_pixel;
         pixel_index < pixel_count;
         ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * 4u;
        r[pixel_index] = input[rgba_offset + 0u];
        g[pixel_index] = input[rgba_offset + 1u];
        b[pixel_index] = input[rgba_offset + 2u];
        a[pixel_index] = input[rgba_offset + 3u];
    }
}

void unshuffle_rgba8_scalar(
    const std::uint8_t* input,
    std::size_t pixel_count,
    std::uint8_t* output) {
    const std::uint8_t* r = input;
    const std::uint8_t* g = input + pixel_count;
    const std::uint8_t* b = input + pixel_count * 2u;
    const std::uint8_t* a = input + pixel_count * 3u;
    for (std::size_t pixel_index = 0u; pixel_index < pixel_count; ++pixel_index) {
        const std::size_t rgba_offset = pixel_index * 4u;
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
        unsigned int eax = 0u;
        unsigned int ebx = 0u;
        unsigned int ecx = 0u;
        unsigned int edx = 0u;
        if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) {
            return false;
        }
        return (ecx & bit_SSSE3) != 0u;
#else
        return false;
#endif
    }();
    return supported;
}

std::uint32_t gather_4_channel_bytes(__m128i rgba, __m128i mask) {
    const __m128i packed = _mm_shuffle_epi8(rgba, mask);
    return static_cast<std::uint32_t>(_mm_cvtsi128_si32(packed));
}

void store_16_channel_bytes(
    std::uint8_t* out,
    std::uint32_t c0,
    std::uint32_t c1,
    std::uint32_t c2,
    std::uint32_t c3) {
    const __m128i packed = _mm_set_epi32(
        static_cast<int>(c3),
        static_cast<int>(c2),
        static_cast<int>(c1),
        static_cast<int>(c0));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out), packed);
}

std::size_t shuffle_rgba8_ssse3(
    const std::uint8_t* input,
    std::size_t pixel_count,
    std::uint8_t* output) {
    const __m128i r_mask = _mm_set_epi8(
        -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, 12, 8, 4, 0);
    const __m128i g_mask = _mm_set_epi8(
        -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, 13, 9, 5, 1);
    const __m128i b_mask = _mm_set_epi8(
        -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, 14, 10, 6, 2);
    const __m128i a_mask = _mm_set_epi8(
        -1, -1, -1, -1, -1, -1, -1, -1,
        -1, -1, -1, -1, 15, 11, 7, 3);

    std::uint8_t* r = output;
    std::uint8_t* g = output + pixel_count;
    std::uint8_t* b = output + pixel_count * 2u;
    std::uint8_t* a = output + pixel_count * 3u;

    std::size_t pixel_index = 0u;
    for (; pixel_index + 15u < pixel_count; pixel_index += 16u) {
        const std::uint8_t* src = input + pixel_index * 4u;
        const __m128i p0 =
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 0u));
        const __m128i p1 =
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 16u));
        const __m128i p2 =
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 32u));
        const __m128i p3 =
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 48u));

        store_16_channel_bytes(
            r + pixel_index,
            gather_4_channel_bytes(p0, r_mask),
            gather_4_channel_bytes(p1, r_mask),
            gather_4_channel_bytes(p2, r_mask),
            gather_4_channel_bytes(p3, r_mask));
        store_16_channel_bytes(
            g + pixel_index,
            gather_4_channel_bytes(p0, g_mask),
            gather_4_channel_bytes(p1, g_mask),
            gather_4_channel_bytes(p2, g_mask),
            gather_4_channel_bytes(p3, g_mask));
        store_16_channel_bytes(
            b + pixel_index,
            gather_4_channel_bytes(p0, b_mask),
            gather_4_channel_bytes(p1, b_mask),
            gather_4_channel_bytes(p2, b_mask),
            gather_4_channel_bytes(p3, b_mask));
        store_16_channel_bytes(
            a + pixel_index,
            gather_4_channel_bytes(p0, a_mask),
            gather_4_channel_bytes(p1, a_mask),
            gather_4_channel_bytes(p2, a_mask),
            gather_4_channel_bytes(p3, a_mask));
    }
    return pixel_index;
}

#endif

} // namespace

bool shuffle_rgba8_to_channel_major(
    const std::vector<std::uint8_t>& input_pixels,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    std::size_t raw_bytes = 0u;
    std::size_t pixel_count = 0u;
    if (!validate_rgba8_size(
            input_pixels.size(),
            width,
            height,
            &raw_bytes,
            &pixel_count)) {
        return false;
    }

    resize_overwrite(out_bytes, raw_bytes);
    std::uint8_t* output = out_bytes->data();
    const std::uint8_t* input = input_pixels.data();

#if ANIMATIONAPP_RGBA8_SHUFFLE_X86
    if (cpu_supports_ssse3()) {
        const std::size_t scalar_start =
            shuffle_rgba8_ssse3(input, pixel_count, output);
        shuffle_rgba8_scalar(input, pixel_count, output, scalar_start);
        return true;
    }
#endif

    shuffle_rgba8_scalar(input, pixel_count, output);
    return true;
}

bool unshuffle_rgba8_from_channel_major(
    const std::vector<std::uint8_t>& shuffled_bytes,
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t>* out_pixels) {
    if (!out_pixels) {
        return false;
    }
    std::size_t raw_bytes = 0u;
    std::size_t pixel_count = 0u;
    if (!validate_rgba8_size(
            shuffled_bytes.size(),
            width,
            height,
            &raw_bytes,
            &pixel_count)) {
        return false;
    }

    resize_overwrite(out_pixels, raw_bytes);
    unshuffle_rgba8_scalar(
        shuffled_bytes.data(),
        pixel_count,
        out_pixels->data());
    return true;
}

} // namespace AnimationAPP
