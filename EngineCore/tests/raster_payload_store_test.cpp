#include "io/project/raster_payload_store.h"
#include "rendering/raster/raster_tile.h"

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

constexpr std::uint32_t kRasterPayloadBlobMagic = 0x4C505241u; // "ARPL"
constexpr std::uint32_t kRasterPayloadBlobVersion = 2u;
constexpr std::uint32_t kTileEncodingEmpty = 0u;
constexpr std::uint32_t kTileEncodingSolid = 1u;
constexpr std::uint32_t kTileEncodingRawShuffled = 2u;
constexpr std::uint32_t kTileEncodingLz4Shuffled = 3u;

struct BlobTileRecord {
    std::uint32_t tile_x = 0u;
    std::uint32_t tile_y = 0u;
    std::uint32_t encoding = 0u;
    std::vector<std::uint8_t> payload;
};

struct BlobHeader {
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t tile_size = 0u;
    std::uint32_t tile_grid_width = 0u;
    std::uint32_t tile_grid_height = 0u;
    std::uint32_t tile_record_count = 0u;
};

std::filesystem::path unique_payload_store_root() {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
        ("animationapp_payload_store_" + std::to_string(stamp));
}

bool read_u16_le(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint16_t* out_value) {
    if (!out_value || offset > bytes.size() || bytes.size() - offset < 2u) {
        return false;
    }
    *out_value =
        static_cast<std::uint16_t>(bytes[offset + 0u]) |
        (static_cast<std::uint16_t>(bytes[offset + 1u]) << 8u);
    return true;
}

bool read_u32_le(
    const std::vector<std::uint8_t>& bytes,
    std::size_t offset,
    std::uint32_t* out_value) {
    if (!out_value || offset > bytes.size() || bytes.size() - offset < 4u) {
        return false;
    }
    *out_value =
        static_cast<std::uint32_t>(bytes[offset + 0u]) |
        (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
        (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
        (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
    return true;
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

AnimationAPP::LinearRgba16Image make_sparse_tile_image() {
    AnimationAPP::LinearRgba16Image image;
    image.width = 300;
    image.height = 300;
    image.pixels.assign(
        static_cast<std::size_t>(image.width) *
            static_cast<std::size_t>(image.height) * 4u,
        0u);

    const auto set_pixel = [&](int x, int y, std::uint16_t r, std::uint16_t g,
                               std::uint16_t b, std::uint16_t a) {
        const std::size_t gl_y = static_cast<std::size_t>(image.height - 1 - y);
        const std::size_t index =
            (gl_y * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x)) * 4u;
        image.pixels[index + 0u] = r;
        image.pixels[index + 1u] = g;
        image.pixels[index + 2u] = b;
        image.pixels[index + 3u] = a;
    };

    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            set_pixel(
                x,
                y,
                static_cast<std::uint16_t>((x * 3 + y * 5) & 0xFFFFu),
                static_cast<std::uint16_t>((x * 7 + y * 2) & 0xFFFFu),
                static_cast<std::uint16_t>((x + y * 11) & 0xFFFFu),
                0x3C00u);
        }
    }

    for (int y = 0; y < 256; ++y) {
        for (int x = 256; x < 300; ++x) {
            set_pixel(x, y, 0x3555u, 0x3666u, 0x3777u, 0x3C00u);
        }
    }

    return image;
}

AnimationAPP::LinearRgba16Image make_small_raw_tile_image() {
    AnimationAPP::LinearRgba16Image image;
    image.width = 2;
    image.height = 1;
    image.pixels = {
        0x1000u, 0x2000u, 0x3000u, 0x3C00u,
        0x1001u, 0x2002u, 0x3003u, 0x3C00u,
    };
    return image;
}

AnimationAPP::LinearRgba16Image make_lz4_friendly_tile_image() {
    AnimationAPP::LinearRgba16Image image;
    image.width = AnimationAPP::kRasterTileSize;
    image.height = AnimationAPP::kRasterTileSize;
    image.pixels.resize(
        static_cast<std::size_t>(image.width) *
        static_cast<std::size_t>(image.height) * 4u,
        0u);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const std::size_t gl_y = static_cast<std::size_t>(image.height - 1 - y);
            const std::size_t index =
                (gl_y * static_cast<std::size_t>(image.width) +
                 static_cast<std::size_t>(x)) * 4u;
            image.pixels[index + 0u] = static_cast<std::uint16_t>((x & 1) == 0 ? 0x3C00u : 0x0000u);
            image.pixels[index + 1u] = 0x3400u;
            image.pixels[index + 2u] = static_cast<std::uint16_t>((y & 3) == 0 ? 0x3555u : 0x3554u);
            image.pixels[index + 3u] = 0x3C00u;
        }
    }
    return image;
}

bool parse_blob(
    const std::vector<std::uint8_t>& bytes,
    BlobHeader* out_header,
    std::vector<BlobTileRecord>* out_records) {
    if (!out_header || !out_records || bytes.size() < 32u) {
        return false;
    }

    BlobHeader header;
    if (!read_u32_le(bytes, 0u, &header.magic) ||
        !read_u32_le(bytes, 4u, &header.version) ||
        !read_u32_le(bytes, 8u, &header.width) ||
        !read_u32_le(bytes, 12u, &header.height) ||
        !read_u32_le(bytes, 16u, &header.tile_size) ||
        !read_u32_le(bytes, 20u, &header.tile_grid_width) ||
        !read_u32_le(bytes, 24u, &header.tile_grid_height) ||
        !read_u32_le(bytes, 28u, &header.tile_record_count)) {
        return false;
    }

    std::size_t cursor = 32u;
    std::vector<BlobTileRecord> records;
    records.reserve(header.tile_record_count);
    for (std::uint32_t record_index = 0u;
         record_index < header.tile_record_count;
         ++record_index) {
        BlobTileRecord record;
        std::uint32_t payload_bytes = 0u;
        if (!read_u32_le(bytes, cursor + 0u, &record.tile_x) ||
            !read_u32_le(bytes, cursor + 4u, &record.tile_y) ||
            !read_u32_le(bytes, cursor + 8u, &record.encoding) ||
            !read_u32_le(bytes, cursor + 12u, &payload_bytes)) {
            return false;
        }
        cursor += 16u;
        if (cursor > bytes.size() ||
            bytes.size() - cursor < static_cast<std::size_t>(payload_bytes)) {
            return false;
        }
        record.payload.assign(
            bytes.begin() + static_cast<std::ptrdiff_t>(cursor),
            bytes.begin() + static_cast<std::ptrdiff_t>(
                cursor + static_cast<std::size_t>(payload_bytes)));
        cursor += static_cast<std::size_t>(payload_bytes);
        records.push_back(std::move(record));
    }
    if (cursor != bytes.size()) {
        return false;
    }

    *out_header = header;
    *out_records = std::move(records);
    return true;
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

TEST(RasterPayloadStoreTest, EncodesSparseTilesWithOmittedEmptyRecordsAndSolidTileRecords) {
    const AnimationAPP::LinearRgba16Image source = make_sparse_tile_image();

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(AnimationAPP::encode_raster_payload_blob(source, &bytes));

    BlobHeader header;
    std::vector<BlobTileRecord> records;
    ASSERT_TRUE(parse_blob(bytes, &header, &records));
    EXPECT_EQ(header.magic, kRasterPayloadBlobMagic);
    EXPECT_EQ(header.version, kRasterPayloadBlobVersion);
    EXPECT_EQ(header.width, 300u);
    EXPECT_EQ(header.height, 300u);
    EXPECT_EQ(header.tile_size, static_cast<std::uint32_t>(AnimationAPP::kRasterTileSize));
    EXPECT_EQ(header.tile_grid_width, 2u);
    EXPECT_EQ(header.tile_grid_height, 2u);
    EXPECT_EQ(header.tile_record_count, 2u);
    ASSERT_EQ(records.size(), 2u);

    EXPECT_EQ(records[0].tile_x, 0u);
    EXPECT_EQ(records[0].tile_y, 0u);
    EXPECT_TRUE(
        records[0].encoding == kTileEncodingRawShuffled ||
        records[0].encoding == kTileEncodingLz4Shuffled);

    EXPECT_EQ(records[1].tile_x, 1u);
    EXPECT_EQ(records[1].tile_y, 0u);
    EXPECT_EQ(records[1].encoding, kTileEncodingSolid);
    ASSERT_EQ(records[1].payload.size(), 8u);

    std::array<std::uint16_t, 4u> solid_pixel{};
    ASSERT_TRUE(read_u16_le(records[1].payload, 0u, &solid_pixel[0u]));
    ASSERT_TRUE(read_u16_le(records[1].payload, 2u, &solid_pixel[1u]));
    ASSERT_TRUE(read_u16_le(records[1].payload, 4u, &solid_pixel[2u]));
    ASSERT_TRUE(read_u16_le(records[1].payload, 6u, &solid_pixel[3u]));
    EXPECT_EQ(solid_pixel[0u], 0x3555u);
    EXPECT_EQ(solid_pixel[1u], 0x3666u);
    EXPECT_EQ(solid_pixel[2u], 0x3777u);
    EXPECT_EQ(solid_pixel[3u], 0x3C00u);

    AnimationAPP::LinearRgba16Image decoded;
    ASSERT_TRUE(AnimationAPP::decode_raster_payload_blob(
        bytes.data(),
        bytes.size(),
        &decoded));
    EXPECT_EQ(decoded.width, source.width);
    EXPECT_EQ(decoded.height, source.height);
    EXPECT_EQ(decoded.pixels, source.pixels);
}

TEST(RasterPayloadStoreTest, ChoosesRawShuffledTileWhenLz4IsNotSmaller) {
    const AnimationAPP::LinearRgba16Image source = make_small_raw_tile_image();

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(AnimationAPP::encode_raster_payload_blob(source, &bytes));

    BlobHeader header;
    std::vector<BlobTileRecord> records;
    ASSERT_TRUE(parse_blob(bytes, &header, &records));
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].encoding, kTileEncodingRawShuffled);
}

TEST(RasterPayloadStoreTest, ChoosesLz4ShuffledTileWhenCompressedPayloadIsSmaller) {
    const AnimationAPP::LinearRgba16Image source = make_lz4_friendly_tile_image();

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(AnimationAPP::encode_raster_payload_blob(source, &bytes));

    BlobHeader header;
    std::vector<BlobTileRecord> records;
    ASSERT_TRUE(parse_blob(bytes, &header, &records));
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].encoding, kTileEncodingLz4Shuffled);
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

TEST(RasterPayloadStoreTest, DecodeRejectsCorruptHeader) {
    const AnimationAPP::LinearRgba16Image source = make_sparse_tile_image();

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(AnimationAPP::encode_raster_payload_blob(source, &bytes));
    ASSERT_GE(bytes.size(), 32u + 16u);

    bytes[8u] = 0x2Cu;  // width low byte = 300 still
    bytes[9u] = 0x01u;
    bytes[10u] = 0x00u;
    bytes[11u] = 0x00u;
    bytes[12u] = 0x2Cu; // height low byte = 300 still
    bytes[13u] = 0x01u;
    bytes[14u] = 0x00u;
    bytes[15u] = 0x00u;
    bytes[20u] = 0x02u; // corrupt tile grid width = 2, but corrupt next line below
    bytes[21u] = 0x00u;
    bytes[22u] = 0x00u;
    bytes[23u] = 0x00u;
    bytes[24u] = 0x01u; // corrupt tile grid height = 1, should be 2
    bytes[25u] = 0x00u;
    bytes[26u] = 0x00u;
    bytes[27u] = 0x00u;

    AnimationAPP::LinearRgba16Image decoded;
    EXPECT_FALSE(AnimationAPP::decode_raster_payload_blob(
        bytes.data(),
        bytes.size(),
        &decoded));
}

TEST(RasterPayloadStoreTest, DecodeRejectsCorruptTileRecord) {
    const AnimationAPP::LinearRgba16Image source = make_sparse_tile_image();

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(AnimationAPP::encode_raster_payload_blob(source, &bytes));
    ASSERT_GE(bytes.size(), 32u + 16u);

    // First record encoded byte count low word. Force a truncated payload claim.
    bytes[44u] = 0xFFu;
    bytes[45u] = 0xFFu;
    bytes[46u] = 0xFFu;
    bytes[47u] = 0x7Fu;

    AnimationAPP::LinearRgba16Image decoded;
    EXPECT_FALSE(AnimationAPP::decode_raster_payload_blob(
        bytes.data(),
        bytes.size(),
        &decoded));
}

} // namespace
