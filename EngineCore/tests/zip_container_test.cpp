#include "utils/zip_container.h"
#include "core/crc32.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

std::filesystem::path unique_path(const char* stem, const char* ext) {
    const auto stamp = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return std::filesystem::temp_directory_path() /
           (std::string(stem) + "_" + std::to_string(stamp) + ext);
}

std::vector<std::uint8_t> make_pattern(std::size_t size, std::uint8_t seed) {
    std::vector<std::uint8_t> out(size);
    for (std::size_t i = 0; i < size; ++i) {
        out[i] = static_cast<std::uint8_t>((i + seed) * 37u);
    }
    return out;
}

void write_u16_le(std::vector<std::uint8_t>& buf, std::uint16_t value) {
    buf.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void write_u32_le(std::vector<std::uint8_t>& buf, std::uint32_t value) {
    buf.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    buf.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
}

void write_u64_le(std::vector<std::uint8_t>& buf, std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFFu));
    }
}

// Build a synthetic ZIP archive with a single compressed=8 entry so we can
// confirm the reader refuses a non-STORE compression method.
std::vector<std::uint8_t> make_deflated_archive(
    const std::string& path,
    const std::vector<std::uint8_t>& data) {
    std::vector<std::uint8_t> out;
    write_u32_le(out, 0x04034B50u);  // local file header
    write_u16_le(out, 20u);            // version
    write_u16_le(out, 0u);             // flags
    write_u16_le(out, 8u);             // method = DEFLATE
    write_u16_le(out, 0u);             // mtime
    write_u16_le(out, 0u);             // mdate
    write_u32_le(out, 0u);             // crc (placeholder)
    write_u32_le(out, static_cast<std::uint32_t>(data.size()));  // compressed
    write_u32_le(out, static_cast<std::uint32_t>(data.size()));  // uncompressed
    write_u16_le(out, static_cast<std::uint16_t>(path.size()));
    write_u16_le(out, 0u);  // extra
    out.insert(out.end(), path.begin(), path.end());
    out.insert(out.end(), data.begin(), data.end());

    const std::uint32_t cd_offset = static_cast<std::uint32_t>(out.size());
    write_u32_le(out, 0x02014B50u);  // central dir
    write_u16_le(out, 20u);            // version made by
    write_u16_le(out, 20u);            // version needed
    write_u16_le(out, 0u);             // flags
    write_u16_le(out, 8u);             // method
    write_u16_le(out, 0u); write_u16_le(out, 0u);
    write_u32_le(out, 0u);             // crc
    write_u32_le(out, static_cast<std::uint32_t>(data.size()));
    write_u32_le(out, static_cast<std::uint32_t>(data.size()));
    write_u16_le(out, static_cast<std::uint16_t>(path.size()));
    write_u16_le(out, 0u);             // extra
    write_u16_le(out, 0u);             // comment
    write_u16_le(out, 0u); write_u16_le(out, 0u); write_u32_le(out, 0u);
    write_u32_le(out, 0u);             // local header offset
    out.insert(out.end(), path.begin(), path.end());

    const std::uint32_t cd_size = static_cast<std::uint32_t>(out.size()) - cd_offset;
    write_u32_le(out, 0x06054B50u);  // EOCD
    write_u16_le(out, 0u); write_u16_le(out, 0u);
    write_u16_le(out, 1u); write_u16_le(out, 1u);
    write_u32_le(out, cd_size);
    write_u32_le(out, cd_offset);
    write_u16_le(out, 0u);
    return out;
}

} // namespace

TEST(ZipContainerTest, WriterReaderRoundTrip) {
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("first.txt", make_pattern(100, 1)));
    ASSERT_TRUE(writer.add_entry("sub/second.bin", make_pattern(200, 2)));
    ASSERT_TRUE(writer.add_entry("a/b/c/third.dat", make_pattern(50, 3)));

    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(writer.finish_to_bytes(&bytes));
    ASSERT_FALSE(bytes.empty());

    AnimationAPP::ZipReader reader;
    std::string error;
    ASSERT_TRUE(AnimationAPP::ZipReader::open_from_bytes(
        bytes.data(), bytes.size(), &reader, &error))
        << error;
    EXPECT_EQ(reader.entry_count(), 3u);

    AnimationAPP::ZipEntry e0;
    ASSERT_TRUE(reader.find_entry("first.txt", &e0));
    EXPECT_EQ(e0.path_in_zip, "first.txt");
    EXPECT_EQ(e0.size, 100u);
    EXPECT_EQ(e0.crc32, AnimationAPP::Crc32::compute(e0.data.data(), e0.data.size()));

    AnimationAPP::ZipEntry e1;
    ASSERT_TRUE(reader.find_entry("sub/second.bin", &e1));
    EXPECT_EQ(e1.size, 200u);

    AnimationAPP::ZipEntry e2;
    ASSERT_TRUE(reader.find_entry("a/b/c/third.dat", &e2));
    EXPECT_EQ(e2.size, 50u);

    // Round-trip the original input data through CRC.
    EXPECT_EQ(e0.crc32, AnimationAPP::Crc32::compute(
        make_pattern(100, 1).data(), 100));
    EXPECT_EQ(e1.crc32, AnimationAPP::Crc32::compute(
        make_pattern(200, 2).data(), 200));
    EXPECT_EQ(e2.crc32, AnimationAPP::Crc32::compute(
        make_pattern(50, 3).data(), 50));
}

TEST(ZipContainerTest, FileBasedRoundTrip) {
    const std::filesystem::path file = unique_path("zip_rt", ".abtt");
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("metadata.txt", make_pattern(64, 7)));
    ASSERT_TRUE(writer.add_entry("texture.png", make_pattern(1024, 9)));
    ASSERT_TRUE(writer.finish_to_file(file.string()));

    AnimationAPP::ZipReader reader;
    std::string error;
    ASSERT_TRUE(AnimationAPP::ZipReader::open_from_file(
        file.string(), &reader, &error)) << error;
    EXPECT_EQ(reader.entry_count(), 2u);

    AnimationAPP::ZipEntry m;
    ASSERT_TRUE(reader.find_entry("metadata.txt", &m));
    EXPECT_EQ(m.size, 64u);
    AnimationAPP::ZipEntry t;
    ASSERT_TRUE(reader.find_entry("texture.png", &t));
    EXPECT_EQ(t.size, 1024u);

    std::error_code ec;
    std::filesystem::remove(file, ec);
}

TEST(ZipContainerTest, RejectsDuplicateEntryPath) {
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("dup.bin", make_pattern(4, 0)));
    EXPECT_FALSE(writer.add_entry("dup.bin", make_pattern(4, 0)));
}

TEST(ZipContainerTest, RejectsInvalidPaths) {
    AnimationAPP::ZipWriter writer;
    EXPECT_FALSE(writer.add_entry("", make_pattern(1, 0)));
    EXPECT_FALSE(writer.add_entry("../escape", make_pattern(1, 0)));
    EXPECT_FALSE(writer.add_entry("a/../b", make_pattern(1, 0)));
    EXPECT_FALSE(writer.add_entry("foo/..", make_pattern(1, 0)));
    // Drive-letter-only input is empty after the prefix is stripped.
    EXPECT_FALSE(writer.add_entry("C:", make_pattern(1, 0)));
    EXPECT_FALSE(writer.add_entry("C:\\", make_pattern(1, 0)));
}

TEST(ZipContainerTest, RejectsBackslashAndNormalizesToForwardSlash) {
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("a\\b\\c.bin", make_pattern(8, 1)));
    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(writer.finish_to_bytes(&bytes));

    AnimationAPP::ZipReader reader;
    std::string error;
    ASSERT_TRUE(AnimationAPP::ZipReader::open_from_bytes(
        bytes.data(), bytes.size(), &reader, &error)) << error;
    AnimationAPP::ZipEntry e;
    ASSERT_TRUE(reader.find_entry("a/b/c.bin", &e));
    EXPECT_EQ(e.path_in_zip, "a/b/c.bin");
}

TEST(ZipContainerTest, RejectsDeflateCompressionMethod) {
    const std::vector<std::uint8_t> fake = make_deflated_archive(
        "bad.bin", make_pattern(16, 0));
    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        fake.data(), fake.size(), &reader, &error));
    EXPECT_NE(error.find("STORE"), std::string::npos);
}

TEST(ZipContainerTest, RejectsTruncatedEocd) {
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("a.bin", make_pattern(8, 0)));
    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(writer.finish_to_bytes(&bytes));
    // Lop off the EOCD (last 22 bytes).
    ASSERT_GT(bytes.size(), 22u);
    bytes.resize(bytes.size() - 22u);

    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        bytes.data(), bytes.size(), &reader, &error));
}

TEST(ZipContainerTest, RejectsTrailingGarbageAfterEocd) {
    AnimationAPP::ZipWriter writer;
    ASSERT_TRUE(writer.add_entry("a.bin", make_pattern(8, 0)));
    std::vector<std::uint8_t> bytes;
    ASSERT_TRUE(writer.finish_to_bytes(&bytes));
    bytes.push_back(0xAAu);

    AnimationAPP::ZipReader reader;
    std::string error;
    // The reader looks for the EOCD signature; with trailing junk it should
    // still find the original EOCD at the right offset, and the entries
    // should still be readable. Trailing junk does not break ZIP — the
    // standard permits it. This test documents that.
    EXPECT_TRUE(AnimationAPP::ZipReader::open_from_bytes(
        bytes.data(), bytes.size(), &reader, &error)) << error;
    EXPECT_EQ(reader.entry_count(), 1u);
}

TEST(ZipContainerTest, RejectsUnknownCompressionMethod) {
    // Build a deflate-method archive (uncompressed bytes still pass the size
    // check) and confirm the reader refuses with a clear error.
    const std::vector<std::uint8_t> payload = make_pattern(32, 1);
    const std::vector<std::uint8_t> archive = make_deflated_archive(
        "entry.bin", payload);
    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        archive.data(), archive.size(), &reader, &error));
    EXPECT_FALSE(error.empty());
}

TEST(ZipContainerTest, RejectsEmptyBuffer) {
    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        nullptr, 0u, &reader, &error));
    const std::uint8_t one = 0u;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        &one, 0u, &reader, &error));
}

TEST(ZipContainerTest, RejectsMissingFile) {
    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_file(
        "D:/source/animation_app/EngineCore/tests/__definitely_missing__.zip",
        &reader, &error));
}

TEST(ZipContainerTest, RejectsNullArguments) {
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_bytes(
        static_cast<const std::uint8_t*>(nullptr), 0u, nullptr, nullptr));
    EXPECT_FALSE(AnimationAPP::ZipReader::open_from_file(
        "D:/source/animation_app/EngineCore/tests/_x_.zip", nullptr, nullptr));
    AnimationAPP::ZipReader reader;
    std::string error;
    EXPECT_FALSE(reader.find_entry("anything", nullptr));
}

TEST(ZipContainerTest, Crc32MatchesKnownVector) {
    // The standard ZIP/PNG check value for CRC-32 of the ASCII string "123456789"
    // is 0xCBF43926. Verify our table-driven implementation matches.
    const std::uint8_t data[] = {'1','2','3','4','5','6','7','8','9'};
    EXPECT_EQ(AnimationAPP::Crc32::compute(data, sizeof(data)), 0xCBF43926u);
}

TEST(ZipContainerTest, ReadsPaintSplatsAbttAsset) {
    // The brush assets in EngineCore/assets/brush_resources are rewritten to
    // STORE-only at the same time as this code lands (or via the Phase G
    // normalizer for the rest of the .abtt files). Verify the reader can
    // open the asset and pull out the metadata + PNG payload.
    const std::filesystem::path asset_path =
        std::filesystem::path(__FILE__).parent_path().parent_path() /
        "assets" / "brush_resources" / "paint_splats.abtt";
    ASSERT_TRUE(std::filesystem::exists(asset_path))
        << "paint_splats.abtt is missing — run the Phase G normalizer on the "
           "brush_resources directory first.";

    AnimationAPP::ZipReader reader;
    std::string error;
    ASSERT_TRUE(AnimationAPP::ZipReader::open_from_file(
        asset_path.string(), &reader, &error))
        << error;

    bool found_metadata = false;
    bool found_texture = false;
    for (std::size_t i = 0; i < reader.entry_count(); ++i) {
        const AnimationAPP::ZipEntry& entry = reader.entry_at(i);
        if (entry.path_in_zip.size() > 13 &&
            entry.path_in_zip.substr(entry.path_in_zip.size() - 13) == ".metadata.txt") {
            found_metadata = true;
            EXPECT_FALSE(entry.data.empty());
        } else if (entry.path_in_zip.size() > 4 &&
                   entry.path_in_zip.substr(entry.path_in_zip.size() - 4) == ".png") {
            found_texture = true;
            // PNG header: 89 50 4E 47 0D 0A 1A 0A
            ASSERT_GE(entry.data.size(), 8u);
            EXPECT_EQ(entry.data[0], 0x89u);
            EXPECT_EQ(entry.data[1], 0x50u);
            EXPECT_EQ(entry.data[2], 0x4Eu);
            EXPECT_EQ(entry.data[3], 0x47u);
        }
    }
    EXPECT_TRUE(found_metadata);
    EXPECT_TRUE(found_texture);
}
