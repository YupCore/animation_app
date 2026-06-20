#include "io/project/raster_payload_store.h"

#include "common/lz4_compression.h"
#include "rendering/raster/raster_tile.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>
#include <vector>

namespace AnimationAPP {
namespace {

constexpr std::uint32_t kRasterPayloadBlobMagic = 0x4C505241u; // "ARPL"
constexpr std::uint32_t kRasterPayloadBlobVersion = 2u;
constexpr std::size_t kRasterPayloadBlobHeaderBytes = 32u;
constexpr std::size_t kRasterPayloadTileRecordHeaderBytes = 16u;
constexpr std::size_t kTileSolidPixelBytes = 8u;
constexpr std::size_t kRgba16ChannelsPerPixel = 4u;
constexpr std::size_t kRgba16BytesPerPixel = kRgba16ChannelsPerPixel * sizeof(std::uint16_t);

enum class RasterPayloadTileEncoding : std::uint32_t {
    Empty = 0u,
    Solid = 1u,
    RawShuffled = 2u,
    Lz4Shuffled = 3u,
};

struct TilePackAnalysis {
    std::vector<std::uint8_t> shuffled_bytes;
    std::array<std::uint16_t, 4u> first_pixel{};
    bool all_zero = true;
    bool all_same = true;
};

bool write_u16_le(std::vector<std::uint8_t>* out_bytes, std::uint16_t value) {
    if (!out_bytes) {
        return false;
    }
    out_bytes->push_back(static_cast<std::uint8_t>(value & 0xFFu));
    out_bytes->push_back(static_cast<std::uint8_t>((value >> 8u) & 0xFFu));
    return true;
}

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

bool read_u16_le(
    const std::uint8_t* bytes,
    std::size_t size,
    std::size_t* cursor,
    std::uint16_t* out_value) {
    if (!bytes || !cursor || !out_value ||
        *cursor > size || size - *cursor < sizeof(std::uint16_t)) {
        return false;
    }

    const std::size_t offset = *cursor;
    *out_value =
        static_cast<std::uint16_t>(bytes[offset + 0u]) |
        (static_cast<std::uint16_t>(bytes[offset + 1u]) << 8u);
    *cursor += sizeof(std::uint16_t);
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

bool checked_mul_size(
    std::size_t left,
    std::size_t right,
    std::size_t* out_value) {
    if (!out_value) {
        return false;
    }
    if (left != 0u && right > (std::numeric_limits<std::size_t>::max)() / left) {
        return false;
    }
    *out_value = left * right;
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
    std::size_t pixel_words = 0u;
    if (!checked_mul_size(width, height, &pixel_words) ||
        !checked_mul_size(pixel_words, kRgba16ChannelsPerPixel, &pixel_words)) {
        return false;
    }
    if (pixel_words != image.pixels.size()) {
        return false;
    }

    std::size_t uncompressed_bytes = 0u;
    if (!checked_mul_size(pixel_words, sizeof(std::uint16_t), &uncompressed_bytes)) {
        return false;
    }
    if (out_pixel_words) {
        *out_pixel_words = pixel_words;
    }
    if (out_uncompressed_bytes) {
        *out_uncompressed_bytes = uncompressed_bytes;
    }
    return true;
}

std::uint32_t tile_grid_dimension(std::uint32_t dimension) {
    return dimension == 0u
        ? 0u
        : (dimension + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
            static_cast<std::uint32_t>(kRasterTileSize);
}

bool raster_payload_tile_bounds(
    std::uint32_t payload_width,
    std::uint32_t payload_height,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    std::uint32_t* out_x,
    std::uint32_t* out_y,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (!out_x || !out_y || !out_width || !out_height ||
        payload_width == 0u ||
        payload_height == 0u) {
        return false;
    }

    const std::uint32_t x =
        tile_x * static_cast<std::uint32_t>(kRasterTileSize);
    const std::uint32_t y =
        tile_y * static_cast<std::uint32_t>(kRasterTileSize);
    if (x >= payload_width || y >= payload_height) {
        return false;
    }

    *out_x = x;
    *out_y = y;
    *out_width = (std::min)(
        static_cast<std::uint32_t>(kRasterTileSize),
        payload_width - x);
    *out_height = (std::min)(
        static_cast<std::uint32_t>(kRasterTileSize),
        payload_height - y);
    return *out_width > 0u && *out_height > 0u;
}

bool read_pixel_in_storage_row_order(
    const LinearRgba16Image& image,
    std::uint32_t x,
    std::uint32_t y_top_to_bottom,
    std::array<std::uint16_t, 4u>* out_pixel) {
    if (!out_pixel ||
        x >= static_cast<std::uint32_t>(image.width) ||
        y_top_to_bottom >= static_cast<std::uint32_t>(image.height)) {
        return false;
    }

    const std::uint32_t gl_y =
        static_cast<std::uint32_t>(image.height - 1) - y_top_to_bottom;
    const std::size_t pixel_index =
        (static_cast<std::size_t>(gl_y) * static_cast<std::size_t>(image.width) +
         static_cast<std::size_t>(x)) * kRgba16ChannelsPerPixel;
    if (pixel_index > image.pixels.size() ||
        image.pixels.size() - pixel_index < kRgba16ChannelsPerPixel) {
        return false;
    }

    for (std::size_t channel = 0u; channel < kRgba16ChannelsPerPixel; ++channel) {
        (*out_pixel)[channel] = image.pixels[pixel_index + channel];
    }
    return true;
}

bool write_pixel_in_storage_row_order(
    std::uint32_t payload_width,
    std::uint32_t payload_height,
    std::uint32_t x,
    std::uint32_t y_top_to_bottom,
    const std::array<std::uint16_t, 4u>& pixel,
    LinearRgba16Image* out_image) {
    if (!out_image ||
        payload_width == 0u ||
        payload_height == 0u ||
        x >= payload_width ||
        y_top_to_bottom >= payload_height ||
        out_image->width != static_cast<int>(payload_width) ||
        out_image->height != static_cast<int>(payload_height)) {
        return false;
    }

    const std::uint32_t gl_y = payload_height - 1u - y_top_to_bottom;
    const std::size_t pixel_index =
        (static_cast<std::size_t>(gl_y) * static_cast<std::size_t>(payload_width) +
         static_cast<std::size_t>(x)) * kRgba16ChannelsPerPixel;
    if (pixel_index > out_image->pixels.size() ||
        out_image->pixels.size() - pixel_index < kRgba16ChannelsPerPixel) {
        return false;
    }

    for (std::size_t channel = 0u; channel < kRgba16ChannelsPerPixel; ++channel) {
        out_image->pixels[pixel_index + channel] = pixel[channel];
    }
    return true;
}

bool pack_tile_shuffled(
    const LinearRgba16Image& image,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    TilePackAnalysis* out_analysis) {
    if (!out_analysis) {
        return false;
    }
    out_analysis->shuffled_bytes.clear();
    out_analysis->first_pixel = {0u, 0u, 0u, 0u};
    out_analysis->all_zero = true;
    out_analysis->all_same = true;

    std::uint32_t bounds_x = 0u;
    std::uint32_t bounds_y = 0u;
    std::uint32_t bounds_width = 0u;
    std::uint32_t bounds_height = 0u;
    if (!raster_payload_tile_bounds(
            static_cast<std::uint32_t>(image.width),
            static_cast<std::uint32_t>(image.height),
            tile_x,
            tile_y,
            &bounds_x,
            &bounds_y,
            &bounds_width,
            &bounds_height)) {
        return false;
    }

    std::size_t pixel_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(bounds_width),
            static_cast<std::size_t>(bounds_height),
            &pixel_count)) {
        return false;
    }
    std::size_t shuffled_bytes_size = 0u;
    if (!checked_mul_size(pixel_count, kRgba16BytesPerPixel, &shuffled_bytes_size)) {
        return false;
    }
    out_analysis->shuffled_bytes.resize(shuffled_bytes_size, 0u);

    bool first_pixel_set = false;
    for (std::uint32_t row = 0u; row < bounds_height; ++row) {
        for (std::uint32_t column = 0u; column < bounds_width; ++column) {
            const std::size_t pixel_offset =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(bounds_width) +
                static_cast<std::size_t>(column);
            std::array<std::uint16_t, 4u> pixel{};
            if (!read_pixel_in_storage_row_order(
                    image,
                    bounds_x + column,
                    bounds_y + row,
                    &pixel)) {
                return false;
            }
            if (!first_pixel_set) {
                out_analysis->first_pixel = pixel;
                first_pixel_set = true;
            } else if (pixel != out_analysis->first_pixel) {
                out_analysis->all_same = false;
            }

            for (std::size_t channel = 0u; channel < kRgba16ChannelsPerPixel; ++channel) {
                if (pixel[channel] != 0u) {
                    out_analysis->all_zero = false;
                }
                const std::size_t channel_offset = channel * 2u * pixel_count;
                out_analysis->shuffled_bytes[channel_offset + pixel_offset] =
                    static_cast<std::uint8_t>(pixel[channel] & 0xFFu);
                out_analysis->shuffled_bytes[channel_offset + pixel_count + pixel_offset] =
                    static_cast<std::uint8_t>((pixel[channel] >> 8u) & 0xFFu);
            }
        }
    }
    return true;
}

bool unpack_tile_shuffled(
    std::uint32_t payload_width,
    std::uint32_t payload_height,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    const std::uint8_t* bytes,
    std::size_t size,
    LinearRgba16Image* out_image) {
    if (!bytes || !out_image) {
        return false;
    }

    std::uint32_t bounds_x = 0u;
    std::uint32_t bounds_y = 0u;
    std::uint32_t bounds_width = 0u;
    std::uint32_t bounds_height = 0u;
    if (!raster_payload_tile_bounds(
            payload_width,
            payload_height,
            tile_x,
            tile_y,
            &bounds_x,
            &bounds_y,
            &bounds_width,
            &bounds_height)) {
        return false;
    }

    std::size_t pixel_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(bounds_width),
            static_cast<std::size_t>(bounds_height),
            &pixel_count)) {
        return false;
    }
    std::size_t expected_size = 0u;
    if (!checked_mul_size(pixel_count, kRgba16BytesPerPixel, &expected_size) ||
        expected_size != size) {
        return false;
    }

    for (std::uint32_t row = 0u; row < bounds_height; ++row) {
        for (std::uint32_t column = 0u; column < bounds_width; ++column) {
            const std::size_t pixel_offset =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(bounds_width) +
                static_cast<std::size_t>(column);
            std::array<std::uint16_t, 4u> pixel{};
            for (std::size_t channel = 0u; channel < kRgba16ChannelsPerPixel; ++channel) {
                const std::size_t channel_offset = channel * 2u * pixel_count;
                pixel[channel] =
                    static_cast<std::uint16_t>(bytes[channel_offset + pixel_offset]) |
                    (static_cast<std::uint16_t>(
                        bytes[channel_offset + pixel_count + pixel_offset]) << 8u);
            }
            if (!write_pixel_in_storage_row_order(
                    payload_width,
                    payload_height,
                    bounds_x + column,
                    bounds_y + row,
                    pixel,
                    out_image)) {
                return false;
            }
        }
    }
    return true;
}

bool write_tile_record_header(
    std::vector<std::uint8_t>* out_bytes,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    RasterPayloadTileEncoding encoding,
    std::uint32_t payload_bytes) {
    return write_u32_le(out_bytes, tile_x) &&
        write_u32_le(out_bytes, tile_y) &&
        write_u32_le(out_bytes, static_cast<std::uint32_t>(encoding)) &&
        write_u32_le(out_bytes, payload_bytes);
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
    const std::uint32_t payload_width = static_cast<std::uint32_t>(image.width);
    const std::uint32_t payload_height = static_cast<std::uint32_t>(image.height);
    const std::uint32_t tile_grid_width = tile_grid_dimension(payload_width);
    const std::uint32_t tile_grid_height = tile_grid_dimension(payload_height);
    if (tile_grid_width == 0u || tile_grid_height == 0u) {
        return false;
    }

    std::vector<std::uint8_t> tile_records;
    std::uint32_t tile_record_count = 0u;
    for (std::uint32_t tile_y = 0u; tile_y < tile_grid_height; ++tile_y) {
        for (std::uint32_t tile_x = 0u; tile_x < tile_grid_width; ++tile_x) {
            TilePackAnalysis analysis;
            if (!pack_tile_shuffled(image, tile_x, tile_y, &analysis)) {
                return false;
            }
            if (analysis.all_zero) {
                continue;
            }

            if (analysis.all_same) {
                if (!write_tile_record_header(
                        &tile_records,
                        tile_x,
                        tile_y,
                        RasterPayloadTileEncoding::Solid,
                        static_cast<std::uint32_t>(kTileSolidPixelBytes))) {
                    return false;
                }
                for (std::size_t channel = 0u; channel < analysis.first_pixel.size(); ++channel) {
                    if (!write_u16_le(&tile_records, analysis.first_pixel[channel])) {
                        return false;
                    }
                }
                ++tile_record_count;
                continue;
            }

            std::vector<std::uint8_t> compressed_bytes;
            if (!compression::lz4_compress_block(
                    analysis.shuffled_bytes.data(),
                    analysis.shuffled_bytes.size(),
                    &compressed_bytes)) {
                return false;
            }
            const bool use_lz4 =
                !compressed_bytes.empty() &&
                compressed_bytes.size() < analysis.shuffled_bytes.size();
            const RasterPayloadTileEncoding encoding = use_lz4
                ? RasterPayloadTileEncoding::Lz4Shuffled
                : RasterPayloadTileEncoding::RawShuffled;
            const std::vector<std::uint8_t>& payload_bytes =
                use_lz4 ? compressed_bytes : analysis.shuffled_bytes;
            if (payload_bytes.size() >
                static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
                return false;
            }
            if (!write_tile_record_header(
                    &tile_records,
                    tile_x,
                    tile_y,
                    encoding,
                    static_cast<std::uint32_t>(payload_bytes.size()))) {
                return false;
            }
            tile_records.insert(
                tile_records.end(),
                payload_bytes.begin(),
                payload_bytes.end());
            ++tile_record_count;
        }
    }

    out_bytes->reserve(kRasterPayloadBlobHeaderBytes + tile_records.size());
    write_u32_le(out_bytes, kRasterPayloadBlobMagic);
    write_u32_le(out_bytes, kRasterPayloadBlobVersion);
    write_u32_le(out_bytes, payload_width);
    write_u32_le(out_bytes, payload_height);
    write_u32_le(out_bytes, static_cast<std::uint32_t>(kRasterTileSize));
    write_u32_le(out_bytes, tile_grid_width);
    write_u32_le(out_bytes, tile_grid_height);
    write_u32_le(out_bytes, tile_record_count);
    out_bytes->insert(
        out_bytes->end(),
        tile_records.begin(),
        tile_records.end());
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
    std::uint32_t payload_width = 0u;
    std::uint32_t payload_height = 0u;
    std::uint32_t tile_size = 0u;
    std::uint32_t tile_grid_width = 0u;
    std::uint32_t tile_grid_height = 0u;
    std::uint32_t tile_record_count = 0u;
    if (!read_u32_le(bytes, size, &cursor, &magic) ||
        !read_u32_le(bytes, size, &cursor, &version) ||
        !read_u32_le(bytes, size, &cursor, &payload_width) ||
        !read_u32_le(bytes, size, &cursor, &payload_height) ||
        !read_u32_le(bytes, size, &cursor, &tile_size) ||
        !read_u32_le(bytes, size, &cursor, &tile_grid_width) ||
        !read_u32_le(bytes, size, &cursor, &tile_grid_height) ||
        !read_u32_le(bytes, size, &cursor, &tile_record_count)) {
        return false;
    }

    if (magic != kRasterPayloadBlobMagic ||
        version != kRasterPayloadBlobVersion ||
        payload_width == 0u ||
        payload_height == 0u ||
        tile_size != static_cast<std::uint32_t>(kRasterTileSize) ||
        tile_grid_width != tile_grid_dimension(payload_width) ||
        tile_grid_height != tile_grid_dimension(payload_height)) {
        return false;
    }

    std::size_t pixel_words = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(payload_width),
            static_cast<std::size_t>(payload_height),
            &pixel_words) ||
        !checked_mul_size(pixel_words, kRgba16ChannelsPerPixel, &pixel_words)) {
        return false;
    }

    LinearRgba16Image image;
    image.width = static_cast<int>(payload_width);
    image.height = static_cast<int>(payload_height);
    image.pixels.assign(pixel_words, 0u);

    std::size_t tile_slot_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(tile_grid_width),
            static_cast<std::size_t>(tile_grid_height),
            &tile_slot_count)) {
        return false;
    }
    std::vector<std::uint8_t> seen_tiles(tile_slot_count, 0u);

    for (std::uint32_t record_index = 0u; record_index < tile_record_count; ++record_index) {
        std::uint32_t tile_x = 0u;
        std::uint32_t tile_y = 0u;
        std::uint32_t raw_encoding = 0u;
        std::uint32_t payload_bytes = 0u;
        if (!read_u32_le(bytes, size, &cursor, &tile_x) ||
            !read_u32_le(bytes, size, &cursor, &tile_y) ||
            !read_u32_le(bytes, size, &cursor, &raw_encoding) ||
            !read_u32_le(bytes, size, &cursor, &payload_bytes)) {
            return false;
        }
        if (tile_x >= tile_grid_width || tile_y >= tile_grid_height) {
            return false;
        }
        const std::size_t tile_slot_index =
            static_cast<std::size_t>(tile_y) * static_cast<std::size_t>(tile_grid_width) +
            static_cast<std::size_t>(tile_x);
        if (tile_slot_index >= seen_tiles.size() || seen_tiles[tile_slot_index] != 0u) {
            return false;
        }
        seen_tiles[tile_slot_index] = 1u;

        std::uint32_t bounds_x = 0u;
        std::uint32_t bounds_y = 0u;
        std::uint32_t bounds_width = 0u;
        std::uint32_t bounds_height = 0u;
        if (!raster_payload_tile_bounds(
                payload_width,
                payload_height,
                tile_x,
                tile_y,
                &bounds_x,
                &bounds_y,
                &bounds_width,
                &bounds_height)) {
            return false;
        }

        std::size_t tile_pixel_count = 0u;
        std::size_t tile_raw_bytes = 0u;
        if (!checked_mul_size(
                static_cast<std::size_t>(bounds_width),
                static_cast<std::size_t>(bounds_height),
                &tile_pixel_count) ||
            !checked_mul_size(tile_pixel_count, kRgba16BytesPerPixel, &tile_raw_bytes)) {
            return false;
        }

        if (cursor > size || size - cursor < static_cast<std::size_t>(payload_bytes)) {
            return false;
        }
        const std::uint8_t* payload_data = bytes + cursor;
        cursor += static_cast<std::size_t>(payload_bytes);

        const RasterPayloadTileEncoding encoding =
            static_cast<RasterPayloadTileEncoding>(raw_encoding);
        switch (encoding) {
            case RasterPayloadTileEncoding::Empty:
                if (payload_bytes != 0u) {
                    return false;
                }
                break;
            case RasterPayloadTileEncoding::Solid: {
                if (payload_bytes != static_cast<std::uint32_t>(kTileSolidPixelBytes)) {
                    return false;
                }
                std::size_t solid_cursor = 0u;
                std::array<std::uint16_t, 4u> solid_pixel{};
                for (std::size_t channel = 0u; channel < solid_pixel.size(); ++channel) {
                    if (!read_u16_le(payload_data, payload_bytes, &solid_cursor, &solid_pixel[channel])) {
                        return false;
                    }
                }
                for (std::uint32_t row = 0u; row < bounds_height; ++row) {
                    for (std::uint32_t column = 0u; column < bounds_width; ++column) {
                        if (!write_pixel_in_storage_row_order(
                                payload_width,
                                payload_height,
                                bounds_x + column,
                                bounds_y + row,
                                solid_pixel,
                                &image)) {
                            return false;
                        }
                    }
                }
                break;
            }
            case RasterPayloadTileEncoding::RawShuffled:
                if (payload_bytes != tile_raw_bytes ||
                    !unpack_tile_shuffled(
                        payload_width,
                        payload_height,
                        tile_x,
                        tile_y,
                        payload_data,
                        tile_raw_bytes,
                        &image)) {
                    return false;
                }
                break;
            case RasterPayloadTileEncoding::Lz4Shuffled: {
                std::vector<std::uint8_t> decoded_bytes;
                if (!compression::lz4_decompress_block(
                        payload_data,
                        payload_bytes,
                        tile_raw_bytes,
                        &decoded_bytes) ||
                    !unpack_tile_shuffled(
                        payload_width,
                        payload_height,
                        tile_x,
                        tile_y,
                        decoded_bytes.data(),
                        decoded_bytes.size(),
                        &image)) {
                    return false;
                }
                break;
            }
            default:
                return false;
        }
    }

    if (cursor != size || !linear_rgba16_image_layout_valid(image)) {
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
