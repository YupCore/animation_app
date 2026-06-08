#include "io/media/media_importer.h"
#include "test_image_write.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

AnimationAPP::ImageRgba8 make_checkerboard(int width, int height) {
    AnimationAPP::ImageRgba8 image;
    image.width = width;
    image.height = height;
    image.pixels.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u,
        0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::size_t index = static_cast<std::size_t>(
                (y * width + x) * 4);
            const bool even = ((x + y) & 1) == 0;
            image.pixels[index + 0u] = even ? 230u : 25u;
            image.pixels[index + 1u] = even ? 60u : 200u;
            image.pixels[index + 2u] = even ? 90u : 40u;
            image.pixels[index + 3u] = 255u;
        }
    }
    return image;
}

bool pixels_equal(
    const AnimationAPP::ImageRgba8& a,
    const AnimationAPP::ImageRgba8& b) {
    if (a.width != b.width || a.height != b.height) {
        return false;
    }
    return a.pixels == b.pixels;
}

std::filesystem::path unique_path(const char* stem, const char* ext) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

std::filesystem::path engine_core_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path();
}

std::vector<std::uint8_t> read_file_bytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return {};
    }
    const std::streamsize size = file.tellg();
    if (size <= 0) {
        return {};
    }
    file.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return {};
    }
    return bytes;
}

} // namespace

TEST(MediaDecoderTest, PngRoundTripPreservesPixelsExactly) {
    const AnimationAPP::ImageRgba8 source = make_checkerboard(7, 5);
    std::vector<std::uint8_t> png_bytes;
    ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&png_bytes, source, "png"));
    ASSERT_FALSE(png_bytes.empty());
    // PNG signature: 89 50 4E 47 0D 0A 1A 0A
    ASSERT_GE(png_bytes.size(), 8u);
    EXPECT_EQ(png_bytes[0], 0x89u);
    EXPECT_EQ(png_bytes[1], 0x50u);
    EXPECT_EQ(png_bytes[2], 0x4Eu);
    EXPECT_EQ(png_bytes[3], 0x47u);

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(
        png_bytes.data(), png_bytes.size(), "memory.png", &decoded));
    EXPECT_TRUE(pixels_equal(decoded, source));
}

TEST(MediaDecoderTest, BundledNoisePngDecodesFromMemory) {
    const std::filesystem::path noise_path =
        engine_core_root() / "assets" / "textures" / "noise.png";
    const std::vector<std::uint8_t> noise_bytes = read_file_bytes(noise_path);
    ASSERT_FALSE(noise_bytes.empty());

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(
        noise_bytes.data(),
        noise_bytes.size(),
        noise_path.string().c_str(),
        &decoded));
    EXPECT_EQ(decoded.width, 64);
    EXPECT_EQ(decoded.height, 64);
    EXPECT_EQ(decoded.pixels.size(), 64u * 64u * 4u);
}

TEST(MediaDecoderTest, BmpRoundTripPreservesPixelsExactly) {
    const AnimationAPP::ImageRgba8 source = make_checkerboard(6, 4);
    std::vector<std::uint8_t> bmp_bytes;
    ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&bmp_bytes, source, "bmp"));
    ASSERT_FALSE(bmp_bytes.empty());
    EXPECT_EQ(bmp_bytes[0], 'B');
    EXPECT_EQ(bmp_bytes[1], 'M');

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(
        bmp_bytes.data(), bmp_bytes.size(), "memory.bmp", &decoded));
    EXPECT_TRUE(pixels_equal(decoded, source));
}

TEST(MediaDecoderTest, JpegRoundTripDecodesToCorrectDimensions) {
    // JPEG is lossy; we only assert dimensions and a non-degenerate decode.
    const AnimationAPP::ImageRgba8 source = make_checkerboard(8, 8);
    std::vector<std::uint8_t> jpg_bytes;
    ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&jpg_bytes, source, "jpg"));
    ASSERT_FALSE(jpg_bytes.empty());
    // JPEG SOI marker: FF D8
    EXPECT_EQ(jpg_bytes[0], 0xFFu);
    EXPECT_EQ(jpg_bytes[1], 0xD8u);

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(
        jpg_bytes.data(), jpg_bytes.size(), "memory.jpg", &decoded));
    EXPECT_EQ(decoded.width, source.width);
    EXPECT_EQ(decoded.height, source.height);
    EXPECT_FALSE(decoded.pixels.empty());
    // At least one pixel channel should be non-zero in the lossy decode.
    bool any_nonzero = false;
    for (std::uint8_t v : decoded.pixels) {
        if (v != 0u) {
            any_nonzero = true;
            break;
        }
    }
    EXPECT_TRUE(any_nonzero);
}

TEST(MediaDecoderTest, ProgressiveJpegsDecodeFromUserPaths) {
    const char* files[] = {
        "C:/Users/yup_c/Downloads/HKLwVUcaoAAEuSq.jpg",
        "C:/Users/yup_c/Downloads/HKJ1Tr8bgAAyigH.jpg",
    };
    for (const char* file : files) {
        AnimationAPP::ImageRgba8 decoded;
        ASSERT_TRUE(AnimationAPP::read_image_rgba8(file, &decoded)) << file;
        EXPECT_GT(decoded.width, 0);
        EXPECT_GT(decoded.height, 0);
        EXPECT_FALSE(decoded.pixels.empty());
    }
}

TEST(MediaDecoderTest, TargaRoundTripPreservesPixelsExactly) {
    // TGA lacks a fixed file signature, so the demuxer relies on the file
    // extension for auto-detection. Round-trip through a real file with a
    // .tga extension instead of the in-memory path.
    const AnimationAPP::ImageRgba8 source = make_checkerboard(5, 5);
    std::vector<std::uint8_t> tga_bytes;
    ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&tga_bytes, source, "tga"));
    ASSERT_FALSE(tga_bytes.empty());

    const std::filesystem::path file = unique_path("media_importer_tga", ".tga");
    FILE* fp = std::fopen(file.string().c_str(), "wb");
    ASSERT_NE(fp, nullptr);
    ASSERT_EQ(std::fwrite(tga_bytes.data(), 1u, tga_bytes.size(), fp), tga_bytes.size());
    std::fclose(fp);

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(file.string().c_str(), &decoded));
    EXPECT_TRUE(pixels_equal(decoded, source));

    std::error_code ec;
    std::filesystem::remove(file, ec);
}

TEST(MediaDecoderTest, PathBasedReadAndWriteRoundTrip) {
    const AnimationAPP::ImageRgba8 source = make_checkerboard(10, 6);
    const std::filesystem::path file = unique_path("media_importer_png", ".png");
    std::vector<std::uint8_t> written;
    ASSERT_TRUE(AnimationAPP::write_image_rgba8_for_test(&written, source, "png"));
    ASSERT_FALSE(written.empty());
    FILE* fp = std::fopen(file.string().c_str(), "wb");
    ASSERT_NE(fp, nullptr);
    ASSERT_EQ(std::fwrite(written.data(), 1u, written.size(), fp), written.size());
    std::fclose(fp);

    AnimationAPP::ImageRgba8 decoded;
    ASSERT_TRUE(AnimationAPP::read_image_rgba8(file.string().c_str(), &decoded));
    EXPECT_TRUE(pixels_equal(decoded, source));

    std::error_code ec;
    std::filesystem::remove(file, ec);
}

TEST(MediaDecoderTest, RejectsNullArguments) {
    const AnimationAPP::ImageRgba8 source = make_checkerboard(2, 2);
    std::vector<std::uint8_t> out;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        static_cast<const char*>(nullptr), nullptr));
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(
        static_cast<std::vector<std::uint8_t>*>(nullptr), source, "png"));
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(
        static_cast<const char*>(nullptr), source, "png"));
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, source, nullptr));
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, source, ""));
}

TEST(MediaDecoderTest, RejectsCorruptBytes) {
    const std::vector<std::uint8_t> garbage = {
        0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
        0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    };
    AnimationAPP::ImageRgba8 decoded;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        garbage.data(), garbage.size(), "garbage.bin", &decoded));

    // A 4-byte buffer cannot even satisfy the file-signature sniff for PNG.
    const std::vector<std::uint8_t> too_small = {0x89, 0x50, 0x4E, 0x47};
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        too_small.data(), too_small.size(), "tiny.png", &decoded));
}

TEST(MediaDecoderTest, RejectsEmptyBuffer) {
    AnimationAPP::ImageRgba8 decoded;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        static_cast<const std::uint8_t*>(nullptr), 16u, "memory.png", &decoded));
    const std::uint8_t dummy = 0;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(&dummy, 0u, "memory.png", &decoded));
}

TEST(MediaDecoderTest, RejectsMissingFile) {
    AnimationAPP::ImageRgba8 decoded;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        "D:/source/animation_app/EngineCore/tests/__definitely_missing__.png",
        &decoded));
}

TEST(MediaDecoderTest, RejectsUnsupportedFormatHint) {
    const AnimationAPP::ImageRgba8 source = make_checkerboard(2, 2);
    std::vector<std::uint8_t> out;
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, source, "gif"));
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, source, "abc"));
}

TEST(MediaDecoderTest, RejectsMismatchedPixelBufferSize) {
    AnimationAPP::ImageRgba8 bad = make_checkerboard(4, 4);
    bad.pixels.resize(bad.pixels.size() / 2u);  // too small
    std::vector<std::uint8_t> out;
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, bad, "png"));

    AnimationAPP::ImageRgba8 bad2 = make_checkerboard(4, 4);
    bad2.pixels.resize(bad2.pixels.size() * 2u);  // too large
    EXPECT_FALSE(AnimationAPP::write_image_rgba8_for_test(&out, bad2, "png"));
}

TEST(MediaDecoderTest, RejectsNonImageStream) {
    // A buffer of pure ASCII text is not a valid image. ffmpeg should refuse
    // to identify a video stream for it.
    const std::vector<std::uint8_t> text = {
        'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd',
    };
    AnimationAPP::ImageRgba8 decoded;
    EXPECT_FALSE(AnimationAPP::read_image_rgba8(
        text.data(), text.size(), "text.txt", &decoded));
}

