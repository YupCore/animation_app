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
constexpr std::uint32_t kRasterPayloadBlobVersion = 3u;
constexpr std::size_t kRasterPayloadBlobHeaderBytes = 36u;
constexpr std::size_t kRasterPayloadTileRecordHeaderBytes = 16u;
constexpr std::size_t kTileSolidPixelBytes = 4u;
constexpr std::size_t kRgba8ChannelsPerPixel = 4u;
constexpr std::size_t kRgba8BytesPerPixel = kRgba8ChannelsPerPixel * sizeof(std::uint8_t);

enum class RasterPayloadTileEncoding : std::uint32_t {
    Empty = 0u,
    Solid = 1u,
    RawShuffled = 2u,
    Lz4Shuffled = 3u,
};

struct TilePackAnalysis {
    std::vector<std::uint8_t> shuffled_bytes;
    std::array<std::uint8_t, 4u> first_pixel{};
    bool all_zero = true;
    bool all_same = true;
};

struct RasterPayloadBlobDiagnosticsAccumulator {
    std::uint32_t payload_tile_count = 0u;
    std::uint32_t empty_tile_count = 0u;
    std::uint32_t solid_tile_count = 0u;
    std::uint32_t raw_tile_count = 0u;
    std::uint32_t lz4_tile_count = 0u;
    std::uint64_t bytes_before_shuffle = 0u;
    std::uint64_t bytes_after_preconditioning = 0u;
    std::uint64_t bytes_after_compression = 0u;
};

bool read_raster_payload_manifest(
    const std::uint8_t* bytes,
    std::size_t size,
    RasterPayloadManifest* out_manifest);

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

bool checked_add_u64(
    std::uint64_t left,
    std::uint64_t right,
    std::uint64_t* out_value) {
    if (!out_value || right > (std::numeric_limits<std::uint64_t>::max)() - left) {
        return false;
    }
    *out_value = left + right;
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

bool manifest_matches_dimensions(const RasterPayloadManifest& manifest) {
    return manifest.width > 0u &&
        manifest.height > 0u &&
        manifest.pixel_format == RasterPayloadPixelFormat::Rgba8Srgb &&
        manifest.tile_size == static_cast<std::uint32_t>(kRasterTileSize) &&
        manifest.tile_grid_width == tile_grid_dimension(manifest.width) &&
        manifest.tile_grid_height == tile_grid_dimension(manifest.height);
}

bool tile_pixels_layout_valid(const RasterPayloadTilePixels& tile) {
    std::size_t expected_words = 0u;
    return checked_mul_size(
               static_cast<std::size_t>(tile.width),
               static_cast<std::size_t>(tile.height),
               &expected_words) &&
        checked_mul_size(expected_words, kRgba8ChannelsPerPixel, &expected_words) &&
        tile.pixels_top_to_bottom.size() == expected_words;
}

bool pack_tile_pixels_shuffled(
    const RasterPayloadTilePixels& tile,
    TilePackAnalysis* out_analysis) {
    if (!out_analysis || !tile_pixels_layout_valid(tile)) {
        return false;
    }
    out_analysis->shuffled_bytes.clear();
    out_analysis->first_pixel = {0u, 0u, 0u, 0u};
    out_analysis->all_zero = true;
    out_analysis->all_same = true;

    std::size_t pixel_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(tile.width),
            static_cast<std::size_t>(tile.height),
            &pixel_count)) {
        return false;
    }
    std::size_t shuffled_bytes_size = 0u;
    if (!checked_mul_size(pixel_count, kRgba8BytesPerPixel, &shuffled_bytes_size)) {
        return false;
    }
    out_analysis->shuffled_bytes.resize(shuffled_bytes_size, 0u);

    bool first_pixel_set = false;
    for (std::uint32_t row = 0u; row < tile.height; ++row) {
        for (std::uint32_t column = 0u; column < tile.width; ++column) {
            const std::size_t pixel_offset =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(tile.width) +
                static_cast<std::size_t>(column);
            std::array<std::uint8_t, 4u> pixel{};
            const std::size_t pixel_index = pixel_offset * kRgba8ChannelsPerPixel;
            for (std::size_t channel = 0u; channel < kRgba8ChannelsPerPixel; ++channel) {
                pixel[channel] = tile.pixels_top_to_bottom[pixel_index + channel];
            }
            if (!first_pixel_set) {
                out_analysis->first_pixel = pixel;
                first_pixel_set = true;
            } else if (pixel != out_analysis->first_pixel) {
                out_analysis->all_same = false;
            }

            for (std::size_t channel = 0u; channel < kRgba8ChannelsPerPixel; ++channel) {
                if (pixel[channel] != 0u) {
                    out_analysis->all_zero = false;
                }
                const std::size_t channel_offset = channel * pixel_count;
                out_analysis->shuffled_bytes[channel_offset + pixel_offset] = pixel[channel];
            }
        }
    }
    return true;
}

bool decode_tile_payload_to_pixels(
    const RasterPayloadManifest& manifest,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    RasterPayloadTileEncoding encoding,
    const std::uint8_t* payload_data,
    std::uint32_t payload_bytes,
    RasterPayloadTilePixels* out_tile) {
    if (!payload_data || !out_tile || !manifest_matches_dimensions(manifest)) {
        return false;
    }

    std::uint32_t bounds_x = 0u;
    std::uint32_t bounds_y = 0u;
    std::uint32_t bounds_width = 0u;
    std::uint32_t bounds_height = 0u;
    if (!raster_payload_tile_bounds(
            manifest.width,
            manifest.height,
            tile_x,
            tile_y,
            &bounds_x,
            &bounds_y,
            &bounds_width,
            &bounds_height)) {
        return false;
    }

    std::size_t pixel_count = 0u;
    std::size_t tile_raw_bytes = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(bounds_width),
            static_cast<std::size_t>(bounds_height),
            &pixel_count) ||
        !checked_mul_size(pixel_count, kRgba8BytesPerPixel, &tile_raw_bytes)) {
        return false;
    }

    out_tile->coord = RasterTileCoord{
        static_cast<int>(tile_x),
        static_cast<int>(tile_y),
    };
    out_tile->width = bounds_width;
    out_tile->height = bounds_height;
    out_tile->pixels_top_to_bottom.assign(pixel_count * kRgba8ChannelsPerPixel, 0u);

    if (encoding == RasterPayloadTileEncoding::Solid) {
        if (payload_bytes != static_cast<std::uint32_t>(kTileSolidPixelBytes)) {
            return false;
        }
        const std::array<std::uint8_t, 4u> solid_pixel{
            payload_data[0u], payload_data[1u], payload_data[2u], payload_data[3u]};
        for (std::size_t pixel_index = 0u; pixel_index < pixel_count; ++pixel_index) {
            const std::size_t base = pixel_index * kRgba8ChannelsPerPixel;
            for (std::size_t channel = 0u; channel < kRgba8ChannelsPerPixel; ++channel) {
                out_tile->pixels_top_to_bottom[base + channel] = solid_pixel[channel];
            }
        }
        return true;
    }

    const std::uint8_t* shuffled_bytes = payload_data;
    std::vector<std::uint8_t> decoded_bytes;
    if (encoding == RasterPayloadTileEncoding::Lz4Shuffled) {
        if (!compression::lz4_decompress_block(
                payload_data,
                payload_bytes,
                tile_raw_bytes,
                &decoded_bytes)) {
            return false;
        }
        shuffled_bytes = decoded_bytes.data();
        payload_bytes = static_cast<std::uint32_t>(decoded_bytes.size());
    }

    if (encoding != RasterPayloadTileEncoding::RawShuffled &&
        encoding != RasterPayloadTileEncoding::Lz4Shuffled) {
        return false;
    }
    if (payload_bytes != tile_raw_bytes) {
        return false;
    }

    for (std::uint32_t row = 0u; row < bounds_height; ++row) {
        for (std::uint32_t column = 0u; column < bounds_width; ++column) {
            const std::size_t pixel_offset =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(bounds_width) +
                static_cast<std::size_t>(column);
            const std::size_t base = pixel_offset * kRgba8ChannelsPerPixel;
            for (std::size_t channel = 0u; channel < kRgba8ChannelsPerPixel; ++channel) {
                const std::size_t channel_offset = channel * pixel_count;
                out_tile->pixels_top_to_bottom[base + channel] =
                    shuffled_bytes[channel_offset + pixel_offset];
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

bool accumulate_tile_diagnostic_bytes(
    std::uint32_t tile_width,
    std::uint32_t tile_height,
    RasterPayloadTileEncoding encoding,
    std::uint32_t payload_bytes,
    RasterPayloadBlobDiagnosticsAccumulator* out_diagnostics) {
    if (!out_diagnostics || tile_width == 0u || tile_height == 0u) {
        return false;
    }
    std::size_t pixel_count = 0u;
    std::size_t raw_tile_bytes = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(tile_width),
            static_cast<std::size_t>(tile_height),
            &pixel_count) ||
        !checked_mul_size(pixel_count, kRgba8BytesPerPixel, &raw_tile_bytes)) {
        return false;
    }
    if (!checked_add_u64(
            out_diagnostics->bytes_before_shuffle,
            static_cast<std::uint64_t>(raw_tile_bytes),
            &out_diagnostics->bytes_before_shuffle)) {
        return false;
    }

    switch (encoding) {
        case RasterPayloadTileEncoding::Empty:
            ++out_diagnostics->empty_tile_count;
            return true;
        case RasterPayloadTileEncoding::Solid:
            ++out_diagnostics->solid_tile_count;
            return checked_add_u64(
                out_diagnostics->bytes_after_preconditioning,
                static_cast<std::uint64_t>(kTileSolidPixelBytes),
                &out_diagnostics->bytes_after_preconditioning) &&
                checked_add_u64(
                    out_diagnostics->bytes_after_compression,
                    static_cast<std::uint64_t>(payload_bytes),
                    &out_diagnostics->bytes_after_compression);
        case RasterPayloadTileEncoding::RawShuffled:
            ++out_diagnostics->raw_tile_count;
            return checked_add_u64(
                out_diagnostics->bytes_after_preconditioning,
                static_cast<std::uint64_t>(raw_tile_bytes),
                &out_diagnostics->bytes_after_preconditioning) &&
                checked_add_u64(
                    out_diagnostics->bytes_after_compression,
                    static_cast<std::uint64_t>(payload_bytes),
                    &out_diagnostics->bytes_after_compression);
        case RasterPayloadTileEncoding::Lz4Shuffled:
            ++out_diagnostics->lz4_tile_count;
            return checked_add_u64(
                out_diagnostics->bytes_after_preconditioning,
                static_cast<std::uint64_t>(raw_tile_bytes),
                &out_diagnostics->bytes_after_preconditioning) &&
                checked_add_u64(
                    out_diagnostics->bytes_after_compression,
                    static_cast<std::uint64_t>(payload_bytes),
                    &out_diagnostics->bytes_after_compression);
    }
    return false;
}

bool read_blob_diagnostics(
    DrawingId drawing_id,
    const std::uint8_t* bytes,
    std::size_t size,
    RasterPayloadStorageDiagnostics* out_diagnostics) {
    if (!bytes || !out_diagnostics) {
        return false;
    }
    RasterPayloadManifest manifest;
    if (!read_raster_payload_manifest(bytes, size, &manifest)) {
        return false;
    }
    manifest.drawing_id = drawing_id;

    RasterPayloadBlobDiagnosticsAccumulator accumulated;
    accumulated.payload_tile_count = manifest.tile_grid_width * manifest.tile_grid_height;

    std::size_t cursor = kRasterPayloadBlobHeaderBytes;
    std::size_t tile_slot_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(manifest.tile_grid_width),
            static_cast<std::size_t>(manifest.tile_grid_height),
            &tile_slot_count)) {
        return false;
    }
    std::vector<std::uint8_t> seen_tiles(tile_slot_count, 0u);
    for (std::uint32_t record_index = 0u;
         record_index < manifest.tile_record_count;
         ++record_index) {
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
        if (tile_x >= manifest.tile_grid_width || tile_y >= manifest.tile_grid_height) {
            return false;
        }
        const std::size_t tile_slot_index =
            static_cast<std::size_t>(tile_y) * static_cast<std::size_t>(manifest.tile_grid_width) +
            static_cast<std::size_t>(tile_x);
        if (seen_tiles[tile_slot_index] != 0u) {
            return false;
        }
        seen_tiles[tile_slot_index] = 1u;

        std::uint32_t bounds_x = 0u;
        std::uint32_t bounds_y = 0u;
        std::uint32_t bounds_width = 0u;
        std::uint32_t bounds_height = 0u;
        if (!raster_payload_tile_bounds(
                manifest.width,
                manifest.height,
                tile_x,
                tile_y,
                &bounds_x,
                &bounds_y,
                &bounds_width,
                &bounds_height)) {
            return false;
        }
        const RasterPayloadTileEncoding encoding =
            static_cast<RasterPayloadTileEncoding>(raw_encoding);
        if (encoding == RasterPayloadTileEncoding::Empty) {
            return false;
        }
        if (!accumulate_tile_diagnostic_bytes(
                bounds_width,
                bounds_height,
                encoding,
                payload_bytes,
                &accumulated)) {
            return false;
        }
        if (cursor > size || size - cursor < static_cast<std::size_t>(payload_bytes)) {
            return false;
        }
        cursor += static_cast<std::size_t>(payload_bytes);
    }
    if (cursor != size) {
        return false;
    }

    if (accumulated.payload_tile_count <
        accumulated.solid_tile_count +
            accumulated.raw_tile_count +
            accumulated.lz4_tile_count) {
        return false;
    }
    accumulated.empty_tile_count =
        accumulated.payload_tile_count -
        (accumulated.solid_tile_count +
         accumulated.raw_tile_count +
         accumulated.lz4_tile_count);
    *out_diagnostics = RasterPayloadStorageDiagnostics{
        drawing_id,
        accumulated.payload_tile_count,
        accumulated.empty_tile_count,
        accumulated.solid_tile_count,
        accumulated.raw_tile_count,
        accumulated.lz4_tile_count,
        0u,
        accumulated.bytes_before_shuffle,
        accumulated.bytes_after_preconditioning,
        accumulated.bytes_after_compression,
    };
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

bool read_raster_payload_manifest(
    const std::uint8_t* bytes,
    std::size_t size,
    RasterPayloadManifest* out_manifest) {
    if (!bytes || !out_manifest || size < kRasterPayloadBlobHeaderBytes) {
        return false;
    }

    std::size_t cursor = 0u;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t raw_pixel_format = 0u;
    RasterPayloadManifest manifest;
    if (!read_u32_le(bytes, size, &cursor, &magic) ||
        !read_u32_le(bytes, size, &cursor, &version) ||
        !read_u32_le(bytes, size, &cursor, &manifest.width) ||
        !read_u32_le(bytes, size, &cursor, &manifest.height) ||
        !read_u32_le(bytes, size, &cursor, &raw_pixel_format) ||
        !read_u32_le(bytes, size, &cursor, &manifest.tile_size) ||
        !read_u32_le(bytes, size, &cursor, &manifest.tile_grid_width) ||
        !read_u32_le(bytes, size, &cursor, &manifest.tile_grid_height) ||
        !read_u32_le(bytes, size, &cursor, &manifest.tile_record_count)) {
        return false;
    }
    if (magic != kRasterPayloadBlobMagic ||
        version != kRasterPayloadBlobVersion) {
        return false;
    }
    manifest.drawing_id = kInvalidDrawingId;
    manifest.pixel_format = static_cast<RasterPayloadPixelFormat>(raw_pixel_format);
    if (!manifest_matches_dimensions(manifest)) {
        return false;
    }
    *out_manifest = manifest;
    return true;
}

bool encode_tile_payload_blob_from_tiles(
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes || !manifest_matches_dimensions(manifest)) {
        return false;
    }
    out_bytes->clear();

    std::vector<std::size_t> sorted_indices;
    sorted_indices.reserve(tiles.size());
    for (std::size_t i = 0u; i < tiles.size(); ++i) {
        sorted_indices.push_back(i);
    }
    std::sort(
        sorted_indices.begin(),
        sorted_indices.end(),
        [&tiles](std::size_t left_index, std::size_t right_index) {
            const RasterPayloadTilePixels& left = tiles[left_index];
            const RasterPayloadTilePixels& right = tiles[right_index];
            if (left.coord.y != right.coord.y) {
                return left.coord.y < right.coord.y;
            }
            return left.coord.x < right.coord.x;
        });

    std::size_t tile_slot_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(manifest.tile_grid_width),
            static_cast<std::size_t>(manifest.tile_grid_height),
            &tile_slot_count)) {
        return false;
    }
    std::vector<std::uint8_t> seen_tiles(tile_slot_count, 0u);
    std::vector<std::uint8_t> tile_records;
    std::vector<std::uint8_t> compressed_bytes;
    std::uint32_t tile_record_count = 0u;
    for (std::size_t tile_index : sorted_indices) {
        const RasterPayloadTilePixels& tile = tiles[tile_index];
        if (tile.coord.x < 0 || tile.coord.y < 0) {
            return false;
        }
        const std::uint32_t tile_x = static_cast<std::uint32_t>(tile.coord.x);
        const std::uint32_t tile_y = static_cast<std::uint32_t>(tile.coord.y);
        if (tile_x >= manifest.tile_grid_width || tile_y >= manifest.tile_grid_height) {
            return false;
        }
        const std::size_t tile_slot_index =
            static_cast<std::size_t>(tile_y) * static_cast<std::size_t>(manifest.tile_grid_width) +
            static_cast<std::size_t>(tile_x);
        if (seen_tiles[tile_slot_index] != 0u) {
            return false;
        }
        seen_tiles[tile_slot_index] = 1u;

        std::uint32_t bounds_x = 0u;
        std::uint32_t bounds_y = 0u;
        std::uint32_t bounds_width = 0u;
        std::uint32_t bounds_height = 0u;
        if (!raster_payload_tile_bounds(
                manifest.width,
                manifest.height,
                tile_x,
                tile_y,
                &bounds_x,
                &bounds_y,
                &bounds_width,
                &bounds_height) ||
            tile.width != bounds_width ||
            tile.height != bounds_height) {
            return false;
        }

        TilePackAnalysis analysis;
        if (!pack_tile_pixels_shuffled(tile, &analysis)) {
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
            tile_records.insert(
                tile_records.end(),
                analysis.first_pixel.begin(),
                analysis.first_pixel.end());
            ++tile_record_count;
            continue;
        }

        std::size_t compressed_size = 0u;
        if (!compression::lz4_compress_block_reuse(
                analysis.shuffled_bytes.data(),
                analysis.shuffled_bytes.size(),
                &compressed_bytes,
                &compressed_size)) {
            return false;
        }
        const bool use_lz4 =
            compressed_size != 0u &&
            compressed_size < analysis.shuffled_bytes.size();
        const RasterPayloadTileEncoding encoding = use_lz4
            ? RasterPayloadTileEncoding::Lz4Shuffled
            : RasterPayloadTileEncoding::RawShuffled;
        const std::uint8_t* payload_bytes =
            use_lz4 ? compressed_bytes.data() : analysis.shuffled_bytes.data();
        const std::size_t payload_size =
            use_lz4 ? compressed_size : analysis.shuffled_bytes.size();
        if (payload_size >
            static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
            return false;
        }
        if (!write_tile_record_header(
                &tile_records,
                tile_x,
                tile_y,
                encoding,
                static_cast<std::uint32_t>(payload_size))) {
            return false;
        }
        tile_records.insert(
            tile_records.end(),
            payload_bytes,
            payload_bytes + payload_size);
        ++tile_record_count;
    }

    out_bytes->reserve(kRasterPayloadBlobHeaderBytes + tile_records.size());
    write_u32_le(out_bytes, kRasterPayloadBlobMagic);
    write_u32_le(out_bytes, kRasterPayloadBlobVersion);
    write_u32_le(out_bytes, manifest.width);
    write_u32_le(out_bytes, manifest.height);
    write_u32_le(out_bytes, static_cast<std::uint32_t>(manifest.pixel_format));
    write_u32_le(out_bytes, manifest.tile_size);
    write_u32_le(out_bytes, manifest.tile_grid_width);
    write_u32_le(out_bytes, manifest.tile_grid_height);
    write_u32_le(out_bytes, tile_record_count);
    out_bytes->insert(
        out_bytes->end(),
        tile_records.begin(),
        tile_records.end());
    return true;
}

constexpr std::uint32_t kRasterPayloadContainerMagic = 0x43505241u; // "ARPC"
constexpr std::uint32_t kRasterPayloadContainerVersion = 1u;
constexpr std::size_t kRasterPayloadContainerHeaderBytes = 12u;
constexpr std::size_t kRasterPayloadContainerSectionHeaderBytes = 12u;

struct RasterPayloadContainerSection {
    RasterPayloadBlobSectionKind kind = RasterPayloadBlobSectionKind::TileRecords;
    RasterProxyLevel proxy_level = RasterProxyLevel::Full;
    std::vector<std::uint8_t> blob_bytes;
};

bool raster_proxy_level_valid(std::uint32_t raw_level, RasterProxyLevel* out_level) {
    if (!out_level) {
        return false;
    }
    switch (raw_level) {
        case static_cast<std::uint32_t>(RasterProxyLevel::Full):
            *out_level = RasterProxyLevel::Full;
            return true;
        case static_cast<std::uint32_t>(RasterProxyLevel::Half):
            *out_level = RasterProxyLevel::Half;
            return true;
        case static_cast<std::uint32_t>(RasterProxyLevel::Third):
            *out_level = RasterProxyLevel::Third;
            return true;
        case static_cast<std::uint32_t>(RasterProxyLevel::Quarter):
            *out_level = RasterProxyLevel::Quarter;
            return true;
        default:
            return false;
    }
}

bool container_section_key_valid(
    RasterPayloadBlobSectionKind kind,
    RasterProxyLevel proxy_level) {
    switch (kind) {
        case RasterPayloadBlobSectionKind::TileRecords:
            return raster_proxy_level_is_full(proxy_level);
        case RasterPayloadBlobSectionKind::ProxyPayloads:
            return !raster_proxy_level_is_full(proxy_level);
        default:
            return false;
    }
}

int find_container_section_index(
    const std::vector<RasterPayloadContainerSection>& sections,
    RasterPayloadBlobSectionKind kind,
    RasterProxyLevel proxy_level) {
    for (std::size_t index = 0u; index < sections.size(); ++index) {
        if (sections[index].kind == kind &&
            sections[index].proxy_level == proxy_level) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

bool parse_tile_payload_blob(
    const std::uint8_t* bytes,
    std::size_t size,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!bytes || !out_manifest || !out_tiles) {
        return false;
    }

    RasterPayloadManifest manifest;
    if (!read_raster_payload_manifest(bytes, size, &manifest)) {
        return false;
    }

    std::size_t cursor = kRasterPayloadBlobHeaderBytes;
    std::vector<RasterPayloadTilePixels> tiles;
    tiles.reserve(manifest.tile_record_count);
    std::size_t tile_slot_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(manifest.tile_grid_width),
            static_cast<std::size_t>(manifest.tile_grid_height),
            &tile_slot_count)) {
        return false;
    }
    std::vector<std::uint8_t> seen_tiles(tile_slot_count, 0u);
    for (std::uint32_t record_index = 0u;
         record_index < manifest.tile_record_count;
         ++record_index) {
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
        if (tile_x >= manifest.tile_grid_width || tile_y >= manifest.tile_grid_height) {
            return false;
        }
        const std::size_t tile_slot_index =
            static_cast<std::size_t>(tile_y) * static_cast<std::size_t>(manifest.tile_grid_width) +
            static_cast<std::size_t>(tile_x);
        if (seen_tiles[tile_slot_index] != 0u) {
            return false;
        }
        seen_tiles[tile_slot_index] = 1u;
        if (cursor > size || size - cursor < static_cast<std::size_t>(payload_bytes)) {
            return false;
        }

        const auto encoding = static_cast<RasterPayloadTileEncoding>(raw_encoding);
        if (encoding == RasterPayloadTileEncoding::Empty) {
            return false;
        }

        RasterPayloadTilePixels tile;
        if (!decode_tile_payload_to_pixels(
                manifest,
                tile_x,
                tile_y,
                encoding,
                bytes + cursor,
                payload_bytes,
                &tile)) {
            return false;
        }
        tiles.push_back(std::move(tile));
        cursor += static_cast<std::size_t>(payload_bytes);
    }
    if (cursor != size) {
        return false;
    }

    *out_manifest = manifest;
    *out_tiles = std::move(tiles);
    return true;
}

bool payload_tile_in_rect(
    const RasterPayloadManifest& manifest,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    RasterIntRect layer_rect);

bool parse_tile_payload_blob_filtered(
    const std::uint8_t* bytes,
    std::size_t size,
    const std::vector<RasterTileCoord>* requested_coords,
    const RasterIntRect* requested_rect,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) {
    if (!bytes || !out_manifest || !out_tiles) {
        return false;
    }

    RasterPayloadManifest manifest;
    if (!read_raster_payload_manifest(bytes, size, &manifest)) {
        return false;
    }

    std::size_t cursor = kRasterPayloadBlobHeaderBytes;
    std::vector<RasterPayloadTilePixels> tiles;
    tiles.reserve(manifest.tile_record_count);
    std::size_t tile_slot_count = 0u;
    if (!checked_mul_size(
            static_cast<std::size_t>(manifest.tile_grid_width),
            static_cast<std::size_t>(manifest.tile_grid_height),
            &tile_slot_count)) {
        return false;
    }
    std::vector<std::uint8_t> seen_tiles(tile_slot_count, 0u);
    for (std::uint32_t record_index = 0u;
         record_index < manifest.tile_record_count;
         ++record_index) {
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
        if (tile_x >= manifest.tile_grid_width || tile_y >= manifest.tile_grid_height) {
            return false;
        }
        const std::size_t tile_slot_index =
            static_cast<std::size_t>(tile_y) * static_cast<std::size_t>(manifest.tile_grid_width) +
            static_cast<std::size_t>(tile_x);
        if (seen_tiles[tile_slot_index] != 0u) {
            return false;
        }
        seen_tiles[tile_slot_index] = 1u;
        if (cursor > size || size - cursor < static_cast<std::size_t>(payload_bytes)) {
            return false;
        }

        const RasterPayloadTileEncoding encoding =
            static_cast<RasterPayloadTileEncoding>(raw_encoding);
        if (encoding == RasterPayloadTileEncoding::Empty) {
            return false;
        }

        bool include_tile = true;
        if (requested_coords) {
            include_tile = std::find(
                               requested_coords->begin(),
                               requested_coords->end(),
                               RasterTileCoord{
                                   static_cast<int>(tile_x),
                                   static_cast<int>(tile_y),
                               }) != requested_coords->end();
        }
        if (include_tile && requested_rect) {
            include_tile = payload_tile_in_rect(
                manifest,
                tile_x,
                tile_y,
                *requested_rect);
        }

        if (include_tile) {
            RasterPayloadTilePixels tile;
            if (!decode_tile_payload_to_pixels(
                    manifest,
                    tile_x,
                    tile_y,
                    encoding,
                    bytes + cursor,
                    payload_bytes,
                    &tile)) {
                return false;
            }
            tiles.push_back(std::move(tile));
        }
        cursor += static_cast<std::size_t>(payload_bytes);
    }
    if (cursor != size) {
        return false;
    }

    *out_manifest = manifest;
    *out_tiles = std::move(tiles);
    return true;
}

bool encode_payload_container(
    const std::vector<RasterPayloadContainerSection>& sections,
    std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes || sections.empty() ||
        sections.size() >
            static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
        return false;
    }
    out_bytes->clear();
    if (!write_u32_le(out_bytes, kRasterPayloadContainerMagic) ||
        !write_u32_le(out_bytes, kRasterPayloadContainerVersion) ||
        !write_u32_le(out_bytes, static_cast<std::uint32_t>(sections.size()))) {
        return false;
    }
    for (const RasterPayloadContainerSection& section : sections) {
        if (!container_section_key_valid(section.kind, section.proxy_level) ||
            section.blob_bytes.empty() ||
            section.blob_bytes.size() >
                static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)())) {
            return false;
        }
        if (!write_u32_le(out_bytes, static_cast<std::uint32_t>(section.kind)) ||
            !write_u32_le(
                out_bytes,
                static_cast<std::uint32_t>(section.proxy_level)) ||
            !write_u32_le(
                out_bytes,
                static_cast<std::uint32_t>(section.blob_bytes.size()))) {
            return false;
        }
        out_bytes->insert(
            out_bytes->end(),
            section.blob_bytes.begin(),
            section.blob_bytes.end());
    }
    return true;
}

bool parse_payload_container(
    const std::uint8_t* bytes,
    std::size_t size,
    std::vector<RasterPayloadContainerSection>* out_sections) {
    if (!bytes || !out_sections || size < kRasterPayloadContainerHeaderBytes) {
        return false;
    }
    std::size_t cursor = 0u;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t section_count = 0u;
    if (!read_u32_le(bytes, size, &cursor, &magic) ||
        !read_u32_le(bytes, size, &cursor, &version) ||
        !read_u32_le(bytes, size, &cursor, &section_count) ||
        magic != kRasterPayloadContainerMagic ||
        version != kRasterPayloadContainerVersion) {
        return false;
    }

    std::vector<RasterPayloadContainerSection> sections;
    sections.reserve(section_count);
    for (std::uint32_t index = 0u; index < section_count; ++index) {
        std::uint32_t raw_kind = 0u;
        std::uint32_t raw_level = 0u;
        std::uint32_t blob_bytes = 0u;
        if (!read_u32_le(bytes, size, &cursor, &raw_kind) ||
            !read_u32_le(bytes, size, &cursor, &raw_level) ||
            !read_u32_le(bytes, size, &cursor, &blob_bytes)) {
            return false;
        }
        RasterProxyLevel proxy_level = RasterProxyLevel::Full;
        if (!raster_proxy_level_valid(raw_level, &proxy_level)) {
            return false;
        }
        const auto kind = static_cast<RasterPayloadBlobSectionKind>(raw_kind);
        if (!container_section_key_valid(kind, proxy_level) ||
            cursor > size ||
            size - cursor < static_cast<std::size_t>(blob_bytes) ||
            find_container_section_index(sections, kind, proxy_level) >= 0) {
            return false;
        }
        RasterPayloadContainerSection section;
        section.kind = kind;
        section.proxy_level = proxy_level;
        section.blob_bytes.assign(
            bytes + cursor,
            bytes + cursor + static_cast<std::size_t>(blob_bytes));
        sections.push_back(std::move(section));
        cursor += static_cast<std::size_t>(blob_bytes);
    }
    if (cursor != size ||
        find_container_section_index(
            sections,
            RasterPayloadBlobSectionKind::TileRecords,
            RasterProxyLevel::Full) < 0) {
        return false;
    }
    *out_sections = std::move(sections);
    return true;
}

bool file_to_container_sections(
    const std::filesystem::path& path,
    std::vector<RasterPayloadContainerSection>* out_sections) {
    if (!out_sections) {
        return false;
    }
    std::vector<std::uint8_t> bytes;
    if (!file_to_bytes(path, &bytes)) {
        return false;
    }
    return parse_payload_container(bytes.data(), bytes.size(), out_sections);
}

bool write_container_sections_to_file(
    const std::filesystem::path& path,
    const std::vector<RasterPayloadContainerSection>& sections) {
    std::vector<std::uint8_t> bytes;
    if (!encode_payload_container(sections, &bytes)) {
        return false;
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        return false;
    }
    stream.write(
        reinterpret_cast<const char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(stream);
}

} // namespace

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

void RasterPayloadStore::recordReadStats(
    bool proxy_payload,
    std::size_t blob_bytes,
    const RasterPayloadStorageDiagnostics& diagnostics) const {
    if (proxy_payload) {
        ++m_stats.proxy_read_ops;
    } else {
        ++m_stats.payload_read_ops;
    }
    m_stats.bytes_read += static_cast<std::uint64_t>(blob_bytes);
    m_stats.bytes_before_shuffle_read += diagnostics.bytes_before_shuffle;
    m_stats.bytes_after_preconditioning_read +=
        diagnostics.bytes_after_preconditioning;
    m_stats.bytes_after_compression_read +=
        diagnostics.bytes_after_compression;
}

void RasterPayloadStore::recordWriteStats(
    bool proxy_payload,
    std::size_t blob_bytes,
    const RasterPayloadStorageDiagnostics& diagnostics) const {
    if (proxy_payload) {
        ++m_stats.proxy_write_ops;
    } else {
        ++m_stats.payload_write_ops;
    }
    m_stats.bytes_written += static_cast<std::uint64_t>(blob_bytes);
    m_stats.bytes_before_shuffle_written += diagnostics.bytes_before_shuffle;
    m_stats.bytes_after_preconditioning_written +=
        diagnostics.bytes_after_preconditioning;
    m_stats.bytes_after_compression_written +=
        diagnostics.bytes_after_compression;
}

bool RasterPayloadStore::buildTilePayloadBlob(
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles,
    std::vector<std::uint8_t>* out_bytes) const {
    return encode_tile_payload_blob_from_tiles(manifest, tiles, out_bytes);
}

bool RasterPayloadStore::parseTilePayloadBlob(
    const std::uint8_t* bytes,
    std::size_t size,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) const {
    return parse_tile_payload_blob(bytes, size, out_manifest, out_tiles);
}

bool RasterPayloadStore::writePayloadTiles(
    DrawingId drawing_id,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles) const {
    if (drawing_id == kInvalidDrawingId || !ensureRootExists()) {
        return false;
    }

    RasterPayloadManifest normalized_manifest = manifest;
    normalized_manifest.drawing_id = drawing_id;
    if (!manifest_matches_dimensions(normalized_manifest)) {
        return false;
    }

    std::vector<std::uint8_t> payload_bytes;
    if (!encode_tile_payload_blob_from_tiles(
            normalized_manifest,
            tiles,
            &payload_bytes)) {
        return false;
    }

    std::vector<RasterPayloadContainerSection> sections;
    const std::filesystem::path path = payloadPath(drawing_id);
    if (std::filesystem::exists(path) &&
        !file_to_container_sections(path, &sections)) {
        return false;
    }
    const int full_section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    RasterPayloadContainerSection full_section;
    full_section.kind = RasterPayloadBlobSectionKind::TileRecords;
    full_section.proxy_level = RasterProxyLevel::Full;
    full_section.blob_bytes = payload_bytes;
    if (full_section_index >= 0) {
        sections[static_cast<std::size_t>(full_section_index)] = std::move(full_section);
    } else {
        sections.insert(sections.begin(), std::move(full_section));
    }
    if (!write_container_sections_to_file(path, sections)) {
        return false;
    }
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            payload_bytes.data(),
            payload_bytes.size(),
            &diagnostics)) {
        return false;
    }
    diagnostics.dirty_tiles_written =
        static_cast<std::uint32_t>(tiles.size());
    m_lastWriteDiagnostics = diagnostics;
    recordWriteStats(false, payload_bytes.size(), diagnostics);
    return true;
}

bool RasterPayloadStore::patchPayloadTiles(
    DrawingId drawing_id,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles) const {
    if (drawing_id == kInvalidDrawingId) {
        return false;
    }

    RasterPayloadManifest normalized_manifest = manifest;
    normalized_manifest.drawing_id = drawing_id;
    if (!manifest_matches_dimensions(normalized_manifest)) {
        return false;
    }

    RasterPayloadManifest existing_manifest;
    std::vector<RasterPayloadTilePixels> existing_tiles;
    if (hasPayload(drawing_id)) {
        if (!readPayloadTiles(drawing_id, &existing_manifest, &existing_tiles) ||
            existing_manifest.width != normalized_manifest.width ||
            existing_manifest.height != normalized_manifest.height ||
            existing_manifest.pixel_format != normalized_manifest.pixel_format ||
            existing_manifest.tile_size != normalized_manifest.tile_size ||
            existing_manifest.tile_grid_width != normalized_manifest.tile_grid_width ||
            existing_manifest.tile_grid_height != normalized_manifest.tile_grid_height) {
            return false;
        }
    }

    auto same_coord = [](const RasterPayloadTilePixels& left, const RasterPayloadTilePixels& right) {
        return left.coord == right.coord;
    };
    for (const RasterPayloadTilePixels& tile : tiles) {
        const auto existing_it = std::find_if(
            existing_tiles.begin(),
            existing_tiles.end(),
            [&tile, &same_coord](const RasterPayloadTilePixels& current) {
                return same_coord(current, tile);
            });
        if (existing_it != existing_tiles.end()) {
            *existing_it = tile;
        } else {
            existing_tiles.push_back(tile);
        }
    }

    std::vector<RasterPayloadTilePixels> merged_tiles;
    merged_tiles.reserve(existing_tiles.size());
    for (RasterPayloadTilePixels& tile : existing_tiles) {
        if (!tile_pixels_layout_valid(tile)) {
            return false;
        }
        const bool all_zero = std::all_of(
            tile.pixels_top_to_bottom.begin(),
            tile.pixels_top_to_bottom.end(),
            [](std::uint8_t value) { return value == 0u; });
        if (!all_zero) {
            merged_tiles.push_back(std::move(tile));
        }
    }
    const bool wrote =
        writePayloadTiles(drawing_id, normalized_manifest, merged_tiles);
    if (wrote && m_lastWriteDiagnostics.has_value()) {
        m_lastWriteDiagnostics->dirty_tiles_written =
            static_cast<std::uint32_t>(tiles.size());
    }
    return wrote;
}

namespace {

bool payload_tile_in_rect(
    const RasterPayloadManifest& manifest,
    std::uint32_t tile_x,
    std::uint32_t tile_y,
    RasterIntRect layer_rect) {
    const RasterIntRect tile_bounds = raster_tile_bounds(
        RasterTileCoord{
            static_cast<int>(tile_x),
            static_cast<int>(tile_y),
        },
        static_cast<int>(manifest.width),
        static_cast<int>(manifest.height));
    return !raster_rect_empty(raster_rect_intersection(tile_bounds, layer_rect));
}

} // namespace

bool RasterPayloadStore::readPayloadTiles(
    DrawingId drawing_id,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) const {
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!parse_tile_payload_blob(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            out_manifest,
            out_tiles)) {
        return false;
    }
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            &diagnostics)) {
        return false;
    }
    recordReadStats(false, section.blob_bytes.size(), diagnostics);
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::readPayloadTile(
    DrawingId drawing_id,
    RasterTileCoord coord,
    RasterPayloadManifest* out_manifest,
    RasterPayloadTilePixels* out_tile) const {
    if (drawing_id == kInvalidDrawingId || !out_manifest || !out_tile) {
        return false;
    }
    std::vector<RasterPayloadTilePixels> tiles;
    if (!readPayloadTileList(
            drawing_id,
            std::vector<RasterTileCoord>{coord},
            out_manifest,
            &tiles)) {
        return false;
    }
    if (tiles.empty()) {
        *out_tile = RasterPayloadTilePixels{};
        return true;
    }
    if (tiles.size() != 1u || !(tiles.front().coord == coord)) {
        return false;
    }
    *out_tile = std::move(tiles.front());
    return true;
}

bool RasterPayloadStore::readPayloadTileList(
    DrawingId drawing_id,
    const std::vector<RasterTileCoord>& coords,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) const {
    if (drawing_id == kInvalidDrawingId || !out_manifest || !out_tiles) {
        return false;
    }
    if (coords.empty()) {
        out_tiles->clear();
        return readPayloadManifest(drawing_id, out_manifest);
    }
    std::vector<RasterTileCoord> unique_coords = coords;
    std::sort(
        unique_coords.begin(),
        unique_coords.end(),
        [](RasterTileCoord left, RasterTileCoord right) {
            if (left.y != right.y) {
                return left.y < right.y;
            }
            return left.x < right.x;
        });
    unique_coords.erase(
        std::unique(
            unique_coords.begin(),
            unique_coords.end(),
            [](RasterTileCoord left, RasterTileCoord right) {
                return left == right;
            }),
        unique_coords.end());
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!parse_tile_payload_blob_filtered(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            &unique_coords,
            nullptr,
            out_manifest,
            out_tiles)) {
        return false;
    }
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            &diagnostics)) {
        return false;
    }
    recordReadStats(false, section.blob_bytes.size(), diagnostics);
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::readPayloadTileRect(
    DrawingId drawing_id,
    RasterIntRect layer_rect,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) const {
    if (drawing_id == kInvalidDrawingId || !out_manifest || !out_tiles) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!parse_tile_payload_blob_filtered(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            nullptr,
            &layer_rect,
            out_manifest,
            out_tiles)) {
        return false;
    }
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            &diagnostics)) {
        return false;
    }
    recordReadStats(false, section.blob_bytes.size(), diagnostics);
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::readPayloadManifest(
    DrawingId drawing_id,
    RasterPayloadManifest* out_manifest) const {
    if (drawing_id == kInvalidDrawingId || !out_manifest) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!read_raster_payload_manifest(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            out_manifest)) {
        return false;
    }
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::readPayloadDiagnostics(
    DrawingId drawing_id,
    RasterPayloadStorageDiagnostics* out_diagnostics) const {
    if (drawing_id == kInvalidDrawingId || !out_diagnostics) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::TileRecords,
        RasterProxyLevel::Full);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    const bool ok = read_blob_diagnostics(
        drawing_id,
        section.blob_bytes.data(),
        section.blob_bytes.size(),
        out_diagnostics);
    if (ok) {
        recordReadStats(false, section.blob_bytes.size(), *out_diagnostics);
    }
    return ok;
}

bool RasterPayloadStore::writeProxyPayloadTiles(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles) const {
    if (raster_proxy_level_is_full(proxy_level) ||
        drawing_id == kInvalidDrawingId ||
        !ensureRootExists()) {
        return false;
    }

    RasterPayloadManifest normalized_manifest = manifest;
    normalized_manifest.drawing_id = drawing_id;
    if (!manifest_matches_dimensions(normalized_manifest)) {
        return false;
    }

    std::vector<RasterPayloadContainerSection> sections;
    const std::filesystem::path path = payloadPath(drawing_id);
    if (!file_to_container_sections(path, &sections)) {
        return false;
    }
    std::vector<std::uint8_t> payload_bytes;
    if (!encode_tile_payload_blob_from_tiles(
            normalized_manifest,
            tiles,
            &payload_bytes)) {
        return false;
    }
    const std::size_t payload_blob_bytes = payload_bytes.size();
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            payload_bytes.data(),
            payload_bytes.size(),
            &diagnostics)) {
        return false;
    }
    diagnostics.dirty_tiles_written = static_cast<std::uint32_t>(tiles.size());

    RasterPayloadContainerSection proxy_section;
    proxy_section.kind = RasterPayloadBlobSectionKind::ProxyPayloads;
    proxy_section.proxy_level = proxy_level;
    proxy_section.blob_bytes = std::move(payload_bytes);
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::ProxyPayloads,
        proxy_level);
    if (section_index >= 0) {
        sections[static_cast<std::size_t>(section_index)] = std::move(proxy_section);
    } else {
        sections.push_back(std::move(proxy_section));
    }
    if (!write_container_sections_to_file(path, sections)) {
        return false;
    }
    m_lastWriteDiagnostics = diagnostics;
    recordWriteStats(true, payload_blob_bytes, diagnostics);
    return true;
}

bool RasterPayloadStore::patchProxyPayloadTiles(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles) const {
    if (drawing_id == kInvalidDrawingId ||
        raster_proxy_level_is_full(proxy_level)) {
        return false;
    }

    RasterPayloadManifest normalized_manifest = manifest;
    normalized_manifest.drawing_id = drawing_id;
    if (!manifest_matches_dimensions(normalized_manifest)) {
        return false;
    }

    RasterPayloadManifest existing_manifest;
    std::vector<RasterPayloadTilePixels> existing_tiles;
    if (hasProxyPayload(drawing_id, proxy_level)) {
        if (!readProxyPayloadTiles(drawing_id, proxy_level, &existing_manifest, &existing_tiles) ||
            existing_manifest.width != normalized_manifest.width ||
            existing_manifest.height != normalized_manifest.height ||
            existing_manifest.pixel_format != normalized_manifest.pixel_format ||
            existing_manifest.tile_size != normalized_manifest.tile_size ||
            existing_manifest.tile_grid_width != normalized_manifest.tile_grid_width ||
            existing_manifest.tile_grid_height != normalized_manifest.tile_grid_height) {
            return false;
        }
    }

    for (const RasterPayloadTilePixels& tile : tiles) {
        const auto existing_it = std::find_if(
            existing_tiles.begin(),
            existing_tiles.end(),
            [&tile](const RasterPayloadTilePixels& current) {
                return current.coord == tile.coord;
            });
        if (existing_it != existing_tiles.end()) {
            *existing_it = tile;
        } else {
            existing_tiles.push_back(tile);
        }
    }

    std::vector<RasterPayloadTilePixels> merged_tiles;
    merged_tiles.reserve(existing_tiles.size());
    for (RasterPayloadTilePixels& tile : existing_tiles) {
        if (!tile_pixels_layout_valid(tile)) {
            return false;
        }
        const bool all_zero = std::all_of(
            tile.pixels_top_to_bottom.begin(),
            tile.pixels_top_to_bottom.end(),
            [](std::uint8_t value) { return value == 0u; });
        if (!all_zero) {
            merged_tiles.push_back(std::move(tile));
        }
    }
    return writeProxyPayloadTiles(
        drawing_id,
        proxy_level,
        normalized_manifest,
        merged_tiles);
}

bool RasterPayloadStore::readProxyPayloadTiles(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level,
    RasterPayloadManifest* out_manifest,
    std::vector<RasterPayloadTilePixels>* out_tiles) const {
    if (raster_proxy_level_is_full(proxy_level)) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::ProxyPayloads,
        proxy_level);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!parse_tile_payload_blob(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            out_manifest,
            out_tiles)) {
        return false;
    }
    RasterPayloadStorageDiagnostics diagnostics;
    if (!read_blob_diagnostics(
            drawing_id,
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            &diagnostics)) {
        return false;
    }
    recordReadStats(true, section.blob_bytes.size(), diagnostics);
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::readProxyPayloadManifest(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level,
    RasterPayloadManifest* out_manifest) const {
    if (drawing_id == kInvalidDrawingId ||
        !out_manifest ||
        raster_proxy_level_is_full(proxy_level)) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    if (!file_to_container_sections(payloadPath(drawing_id), &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::ProxyPayloads,
        proxy_level);
    if (section_index < 0) {
        return false;
    }
    const RasterPayloadContainerSection& section =
        sections[static_cast<std::size_t>(section_index)];
    if (!read_raster_payload_manifest(
            section.blob_bytes.data(),
            section.blob_bytes.size(),
            out_manifest)) {
        return false;
    }
    out_manifest->drawing_id = drawing_id;
    return true;
}

bool RasterPayloadStore::hasProxyPayload(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level) const {
    if (drawing_id == kInvalidDrawingId ||
        m_rootPath.empty() ||
        raster_proxy_level_is_full(proxy_level)) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    return file_to_container_sections(payloadPath(drawing_id), &sections) &&
        find_container_section_index(
            sections,
            RasterPayloadBlobSectionKind::ProxyPayloads,
            proxy_level) >= 0;
}

bool RasterPayloadStore::deleteProxyPayload(
    DrawingId drawing_id,
    RasterProxyLevel proxy_level) const {
    if (drawing_id == kInvalidDrawingId ||
        m_rootPath.empty() ||
        raster_proxy_level_is_full(proxy_level)) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    const std::filesystem::path path = payloadPath(drawing_id);
    if (!file_to_container_sections(path, &sections)) {
        return false;
    }
    const int section_index = find_container_section_index(
        sections,
        RasterPayloadBlobSectionKind::ProxyPayloads,
        proxy_level);
    if (section_index < 0) {
        return true;
    }
    sections.erase(sections.begin() + section_index);
    return write_container_sections_to_file(path, sections);
}

const RasterPayloadStorageDiagnostics* RasterPayloadStore::lastWriteDiagnostics() const {
    return m_lastWriteDiagnostics ? &*m_lastWriteDiagnostics : nullptr;
}

bool RasterPayloadStore::hasPayload(DrawingId drawing_id) const {
    if (drawing_id == kInvalidDrawingId || m_rootPath.empty()) {
        return false;
    }
    std::vector<RasterPayloadContainerSection> sections;
    return file_to_container_sections(payloadPath(drawing_id), &sections) &&
        find_container_section_index(
            sections,
            RasterPayloadBlobSectionKind::TileRecords,
            RasterProxyLevel::Full) >= 0;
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
