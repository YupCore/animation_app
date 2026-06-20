#include "io/project/raster_payload_store.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

std::filesystem::path unique_payload_store_root() {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
        ("animationapp_payload_store_" + std::to_string(stamp));
}

AnimationAPP::LinearRgba16Image make_test_image(int width, int height) {
    AnimationAPP::LinearRgba16Image image;
    image.width = width;
    image.height = height;
    image.pixels.resize(
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u,
        0u);
    for (std::size_t i = 0; i < image.pixels.size(); ++i) {
        image.pixels[i] = static_cast<std::uint16_t>((i * 11u) & 0xFFFFu);
    }
    return image;
}

TEST(RasterPayloadStoreTest, WriteReadRoundTripsPayload) {
    const std::filesystem::path root = unique_payload_store_root();
    AnimationAPP::RasterPayloadStore store(root.string());
    const AnimationAPP::DrawingId drawing_id = 42u;
    const AnimationAPP::LinearRgba16Image source = make_test_image(5, 3);

    ASSERT_TRUE(store.writePayload(drawing_id, source));
    ASSERT_TRUE(store.hasPayload(drawing_id));

    AnimationAPP::LinearRgba16Image loaded;
    ASSERT_TRUE(store.readPayload(drawing_id, &loaded));
    EXPECT_EQ(loaded.width, source.width);
    EXPECT_EQ(loaded.height, source.height);
    EXPECT_EQ(loaded.pixels, source.pixels);

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

TEST(RasterPayloadStoreTest, ClearRemovesRoot) {
    const std::filesystem::path root = unique_payload_store_root();
    AnimationAPP::RasterPayloadStore store(root.string());
    ASSERT_TRUE(store.writePayload(7u, make_test_image(2, 2)));
    ASSERT_TRUE(std::filesystem::exists(root));

    ASSERT_TRUE(store.clear());
    EXPECT_FALSE(std::filesystem::exists(root));
}

TEST(RasterPayloadStoreTest, ReadRejectsCorruptPayloadFile) {
    const std::filesystem::path root = unique_payload_store_root();
    AnimationAPP::RasterPayloadStore store(root.string());
    ASSERT_TRUE(store.ensureRootExists());

    const std::filesystem::path file = root / "drawing_9.arpayload";
    {
        std::ofstream output(file, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(output.is_open());
        const std::array<std::uint8_t, 8> corrupt_bytes{{1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u}};
        output.write(
            reinterpret_cast<const char*>(corrupt_bytes.data()),
            static_cast<std::streamsize>(corrupt_bytes.size()));
        ASSERT_TRUE(output.good());
    }

    AnimationAPP::LinearRgba16Image loaded;
    EXPECT_FALSE(store.readPayload(9u, &loaded));

    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

} // namespace
