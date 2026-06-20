#include "io/project/raster_payload_store.h"

#include "common/lz4_compression.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>

namespace AnimationAPP {
namespace {

constexpr std::uint32_t kRasterPayloadBlobMagic = 0x4C505241u; // "ARPL"
constexpr std::uint32_t kRasterPayloadBlobVersion = 1u;
constexpr std::uint32_t kRasterPayloadCompressionLz4 = 1u;
constexpr std::size_t kRasterPayloadBlobHeaderBytes = 32u;

bool write_u32_le(std::vector<std::uint8_t>* out_bytes, std::uint32_t value) {
    if (!out_bytes) {
        return false;
    }
    out_bytes->push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 16u) & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 24u) & 0xFFu));
    return true;
}

bool read_u32_le(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t* cursor,
    std::uint32_t* out_value) {
    if (!bytes || !cursor || !out_value ||
        *cursor > size || size - *cursor < sizeof(std::uint32_t)) {
        return false;
    }

    const std::size_t offset = *cursor;
    *out_value =
        static_cast<std::uint32_t>(bytes[offset + 0u]) |
        (static_cast<std::uint32_t>(bytes[offset + 1u]) << 8u) |
        (static_cast<std::uint32_t>(bytes[offset + 2u]) << 16u) |
        (static_cast<std::uint32_t>(bytes[offset + 3u]) << 24u);
    *cursor += sizeof(std::uint32_t);
    return true;
}

bool image_uncompressed_layout(
    const LinearRgba16Image& image,
    std::size_t* out_pixel_words,
    std::size_t* out_uncompressed_bytes) {
    if (!linear_rgba16_image_layout_valid(image)) {
        return false;
    }

    const std::size_t width = static_cast<std::size_t>(image.width);
    const std::size_t height = static_cast<std::size_t>(image.height);
    if (width > (std::numeric_limits<std::size_t>::max)() / height / 4u) {
        return false;
    }

    const std::size_t pixel_words = width * height * 4u;
    if (pixel_words != image.pixels.size() ||
        pixel_words > (std::numeric_limits<std::size_t>::max)() / sizeof(std::uint16_t)) {
        return false;
    }

    const std::size_t uncompressed_bytes = pixel_words * sizeof(std::uint16_t);
    if (out_pixel_words) {
        *out_pixel_words = pixel_words;
    }
    if (out_uncompressed_bytes) {
        *out_uncompressed_bytes = uncompressed_bytes;
    }
    return true;
}

bool file_to_bytes(const std::filesystem::path& path, std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes || path.empty()) {
        return false;
    }
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        return false;
    }
    const std::streamsize size = stream.tellg();
    if (size < 0) {
        return false;
    }
    stream.seekg(0, std::ios::beg);
    out_bytes->resize(static_cast<std::size_t>(size));
    if (size == 0) {
        return true;
    }
    return static_cast<bool>(stream.read(
        reinterpret_cast<char*>(out_bytes->data()),
        size));
}

} // namespace

bool encode_raster_payload_blob(
    const LinearRgba16Image& image,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    out_bytes->clear();

    std::size_t pixel_words = 0u;
    std::size_t uncompressed_bytes = 0u;
    if (!image_uncompressed_layout(image, &pixel_words, &uncompressed_bytes)) {
        return false;
    }
    if (pixel_words > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()) ||
        uncompressed_bytes > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }

    std::vector<std::uint8_t> compressed_bytes;
    if (!compression::lz4_compress_block(
            reinterpret_cast<const std::uint8_t*>(image.pixels.data()),
            uncompressed_bytes,
            &compressed_bytes)) {
        return false;
    }
    if (compressed_bytes.size() > static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }

    out_bytes->reserve(kRasterPayloadBlobHeaderBytes + compressed_bytes.size());
    write_u32_le(out_bytes, kRasterPayloadBlobMagic);
    write_u32_le(out_bytes, kRasterPayloadBlobVersion);
    write_u32_le(out_bytes, static_cast<std::uint32_t>(image.width));
    write_u32_le(out_bytes, static_cast<std::uint32_t>(image.height));
    write_u32_le(out_bytes, static_cast<std::uint32_t>(pixel_words));
    write_u32_le(out_bytes, static_cast<std::uint32_t>(uncompressed_bytes));
    write_u32_le(out_bytes, static_cast<std::uint32_t>(compressed_bytes.size()));
    write_u32_le(out_bytes, kRasterPayloadCompressionLz4);
    out_bytes->insert(
        out_bytes->end(),
        compressed_bytes.begin(),
        compressed_bytes.end());
    return true;
}

bool decode_raster_payload_blob(
    const std::uint8_t* bytes,
    std::size_t size,
    LinearRgba16Image* out_image) {
    if (!bytes || !out_image || size < kRasterPayloadBlobHeaderBytes) {
        return false;
    }

    std::size_t cursor = 0u;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t pixel_words = 0u;
    std::uint32_t uncompressed_bytes = 0u;
    std::uint32_t compressed_bytes = 0u;
    std::uint32_t compression = 0u;
    if (!read_u32_le(bytes, size, &cursor, &magic) ||
        !read_u32_le(bytes, size, &cursor, &version) ||
        !read_u32_le(bytes, size, &cursor, &width) ||
        !read_u32_le(bytes, size, &cursor, &height) ||
        !read_u32_le(bytes, size, &cursor, &pixel_words) ||
        !read_u32_le(bytes, size, &cursor, &uncompressed_bytes) ||
        !read_u32_le(bytes, size, &cursor, &compressed_bytes) ||
        !read_u32_le(bytes, size, &cursor, &compression)) {
        return false;
    }
    if (magic != kRasterPayloadBlobMagic ||
        version != kRasterPayloadBlobVersion ||
        compression != kRasterPayloadCompressionLz4 ||
        width == 0u ||
        height == 0u) {
        return false;
    }

    const std::size_t expected_pixel_words =
        static_cast<std::size_t>(width) *
        static_cast<std::size_t>(height) * 4u;
    if (expected_pixel_words != pixel_words ||
        expected_pixel_words > (std::numeric_limits<std::size_t>::max)() / sizeof(std::uint16_t)) {
        return false;
    }
    const std::size_t expected_uncompressed_bytes =
        expected_pixel_words * sizeof(std::uint16_t);
    if (expected_uncompressed_bytes != uncompressed_bytes ||
        cursor > size ||
        size - cursor != compressed_bytes) {
        return false;
    }

    std::vector<std::uint8_t> decoded_bytes;
    if (!compression::lz4_decompress_block(
            bytes + cursor,
            compressed_bytes,
            expected_uncompressed_bytes,
            &decoded_bytes) ||
        decoded_bytes.size() != expected_uncompressed_bytes) {
        return false;
    }

    LinearRgba16Image image;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.pixels.resize(expected_pixel_words);
    std::memcpy(
        image.pixels.data(),
        decoded_bytes.data(),
        expected_uncompressed_bytes);
    if (!linear_rgba16_image_layout_valid(image)) {
        return false;
    }

    *out_image = std::move(image);
    return true;
}

RasterPayloadStore::RasterPayloadStore(std::string root_path)
    : m_rootPath(std::move(root_path)) {}

void RasterPayloadStore::setRootPath(std::string root_path) {
    m_rootPath = std::move(root_path);
}

bool RasterPayloadStore::ensureRootExists() const {
    if (m_rootPath.empty()) {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(m_rootPath), ec);
    return !ec && std::filesystem::exists(std::filesystem::path(m_rootPath));
}

bool RasterPayloadStore::clear() const {
    if (m_rootPath.empty()) {
        return true;
    }
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(m_rootPath), ec);
    return !ec;
}

bool RasterPayloadStore::writePayload(
    DrawingId drawing_id,
    const LinearRgba16Image& image) const {
    if (drawing_id == kInvalidDrawingId || !ensureRootExists()) {
        return false;
    }

    std::vector<std::uint8_t> payload_bytes;
    if (!encode_raster_payload_blob(image, &payload_bytes)) {
        return false;
    }

    const std::filesystem::path path = payloadPath(drawing_id);
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        return false;
    }
    if (!payload_bytes.empty()) {
        stream.write(
            reinterpret_cast<const char*>(payload_bytes.data()),
            static_cast<std::streamsize>(payload_bytes.size()));
    }
    return static_cast<bool>(stream);
}

bool RasterPayloadStore::readPayload(
    DrawingId drawing_id,
    LinearRgba16Image* out_image) const {
    if (drawing_id == kInvalidDrawingId || !out_image) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!file_to_bytes(payloadPath(drawing_id), &bytes)) {
        return false;
    }
    return decode_raster_payload_blob(bytes.data(), bytes.size(), out_image);
}

bool RasterPayloadStore::hasPayload(DrawingId drawing_id) const {
    if (drawing_id == kInvalidDrawingId || m_rootPath.empty()) {
        return false;
    }
    std::error_code ec;
    return std::filesystem::exists(payloadPath(drawing_id), ec) && !ec;
}

bool RasterPayloadStore::deletePayload(DrawingId drawing_id) const {
    if (drawing_id == kInvalidDrawingId || m_rootPath.empty()) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path path = payloadPath(drawing_id);
    const bool removed = std::filesystem::remove(path, ec);
    return !ec && (removed || !std::filesystem::exists(path, ec));
}

std::filesystem::path RasterPayloadStore::payloadPath(DrawingId drawing_id) const {
    if (drawing_id == kInvalidDrawingId || m_rootPath.empty()) {
        return {};
    }
    return std::filesystem::path(m_rootPath) /
        ("drawing_" + std::to_string(static_cast<unsigned long long>(drawing_id)) + ".arpayload");
}

} // namespace AnimationAPP
