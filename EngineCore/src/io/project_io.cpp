#include "io/project_io.h"

#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <serializer.h>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kProjectFileMagic = 0x4A525041u; // "APRJ"
constexpr std::uint32_t kProjectFileVersion = 1u;

struct RasterChunkHeader {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::uint32_t png_bytes = 0u;
};

bool write_u32(std::ofstream& stream, std::uint32_t value) {
    stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
    return static_cast<bool>(stream);
}

bool read_u32(
    const std::vector<std::uint8_t>& bytes,
    std::size_t* cursor,
    std::uint32_t* out_value) {
    if (!cursor || !out_value) {
        return false;
    }
    if (*cursor > bytes.size() ||
        bytes.size() - *cursor < sizeof(std::uint32_t)) {
        return false;
    }
    std::uint32_t value = 0u;
    std::memcpy(&value, bytes.data() + *cursor, sizeof(value));
    *cursor += sizeof(value);
    *out_value = value;
    return true;
}

bool document_has_valid_active_ids(const ProjectDocument& document) {
    const Composition* active_composition = nullptr;
    for (const Composition& composition : document.compositions) {
        if (composition.id == document.active_composition_id) {
            active_composition = &composition;
            break;
        }
    }
    if (!active_composition) {
        return false;
    }
    if (active_composition->duration_frames == 0u) {
        return false;
    }
    if (active_composition->active_frame.frame_index < 0 ||
        active_composition->active_frame.frame_index >= static_cast<std::int64_t>(active_composition->duration_frames)) {
        return false;
    }
    for (const Layer& layer : active_composition->layers) {
        if (layer.id == document.active_layer_id) {
            return true;
        }
    }
    return false;
}

bool find_raster_dimensions(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    for (const Composition& composition : document.compositions) {
        if (composition.id != composition_id) {
            continue;
        }
        for (const Layer& layer : composition.layers) {
            if (layer.id != layer_id || layer.kind != LayerKind::Raster) {
                continue;
            }
            if (layer.payload_index >= composition.raster_layers.size()) {
                return false;
            }
            const RasterLayer& raster = composition.raster_layers[layer.payload_index];
            if (raster.layer_id != layer.id || raster.width == 0u || raster.height == 0u) {
                return false;
            }
            if (out_width) {
                *out_width = raster.width;
            }
            if (out_height) {
                *out_height = raster.height;
            }
            return true;
        }
        return false;
    }
    return false;
}

bool document_raster_topology_valid(const ProjectDocument& document) {
    if (document.compositions.empty()) {
        return false;
    }
    if (!document_has_valid_active_ids(document)) {
        return false;
    }
    for (const Composition& composition : document.compositions) {
        if (composition.width == 0u || composition.height == 0u) {
            return false;
        }
        if (composition.duration_frames == 0u) {
            return false;
        }
        if (composition.active_frame.frame_index < 0 ||
            composition.active_frame.frame_index >= static_cast<std::int64_t>(composition.duration_frames)) {
            return false;
        }
        for (const Layer& layer : composition.layers) {
            if (!layer.frame_range.is_valid()) {
                return false;
            }
            if (layer.frame_range.start_frame < 0 ||
                layer.frame_range.end_frame_exclusive > static_cast<std::int64_t>(composition.duration_frames)) {
                return false;
            }
            if (layer.kind != LayerKind::Raster) {
                continue;
            }
            if (layer.payload_index >= composition.raster_layers.size()) {
                return false;
            }
            const RasterLayer& canonical = composition.raster_layers[layer.payload_index];
            if (canonical.layer_id != layer.id || canonical.width == 0u || canonical.height == 0u) {
                return false;
            }
            if (canonical.exposures.empty()) {
                return false;
            }
            for (const RasterLayer::RasterFrameExposure& exposure : canonical.exposures) {
                if (exposure.frame_index < 0 ||
                    exposure.frame_index >= static_cast<std::int64_t>(composition.duration_frames)) {
                    return false;
                }
                if (exposure.raster_payload_index >= composition.raster_layers.size()) {
                    return false;
                }
                const RasterLayer& raster =
                    composition.raster_layers[exposure.raster_payload_index];
                if (raster.layer_id != layer.id || raster.width == 0u || raster.height == 0u) {
                    return false;
                }
            }
        }
    }
    return true;
}

std::uint32_t count_raster_layers(const ProjectDocument& document) {
    std::uint32_t count = 0u;
    for (const Composition& composition : document.compositions) {
        for (const Layer& layer : composition.layers) {
            if (layer.kind == LayerKind::Raster) {
                ++count;
            }
        }
    }
    return count;
}

bool pair_already_seen(
    const std::vector<std::pair<std::uint32_t, std::uint32_t>>& seen,
    std::uint32_t composition_id,
    std::uint32_t layer_id) {
    for (const auto& entry : seen) {
        if (entry.first == composition_id && entry.second == layer_id) {
            return true;
        }
    }
    return false;
}

template <typename TValue>
bool serialize_to_bytes(const TValue& value, std::vector<std::uint8_t>* out_bytes) {
    if (!out_bytes) {
        return false;
    }
    try {
        std::vector<unsigned char> buffer;
        zpp::serializer::memory_output_archive archive(buffer);
        archive(value);
        out_bytes->assign(buffer.begin(), buffer.end());
        return true;
    } catch (...) {
        return false;
    }
}

template <typename TValue>
bool deserialize_from_bytes(
    const std::uint8_t* bytes,
    std::size_t size,
    TValue* out_value) {
    if (!bytes || !out_value) {
        return false;
    }
    try {
        const auto* archive_bytes = reinterpret_cast<const unsigned char*>(bytes);
        zpp::serializer::memory_view_input_archive archive(archive_bytes, size);
        archive(*out_value);
        return archive.offset() == size;
    } catch (...) {
        return false;
    }
}

} // namespace

bool save_project(
    const ProjectDocument& document,
    const ProjectRuntimeRasterSource& raster_source,
    const char* path) {
    if (!path || !*path) {
        return false;
    }
    if (!raster_source.read_layer_rgba8) {
        return false;
    }
    if (!document_raster_topology_valid(document)) {
        return false;
    }

    std::vector<std::uint8_t> document_bytes;
    if (!serialize_to_bytes(document, &document_bytes)) {
        return false;
    }
    if (document_bytes.size() >
        static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
        return false;
    }

    const std::uint32_t raster_count = count_raster_layers(document);
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream.is_open()) {
        return false;
    }

    if (!write_u32(stream, kProjectFileMagic) ||
        !write_u32(stream, kProjectFileVersion) ||
        !write_u32(stream, static_cast<std::uint32_t>(document_bytes.size())) ||
        !write_u32(stream, raster_count)) {
        return false;
    }
    stream.write(
        reinterpret_cast<const char*>(document_bytes.data()),
        static_cast<std::streamsize>(document_bytes.size()));
    if (!stream.good()) {
        return false;
    }

    for (const Composition& composition : document.compositions) {
        for (const Layer& layer : composition.layers) {
            if (layer.kind != LayerKind::Raster) {
                continue;
            }
            if (layer.payload_index >= composition.raster_layers.size()) {
                return false;
            }
            const RasterLayer& raster = composition.raster_layers[layer.payload_index];
            if (raster.layer_id != layer.id || raster.width == 0u || raster.height == 0u) {
                return false;
            }

            ImageRgba8 image;
            if (!raster_source.read_layer_rgba8(
                    raster_source.user_context,
                    composition.id,
                    layer.id,
                    &image)) {
                return false;
            }
            if (image.width != static_cast<int>(raster.width) ||
                image.height != static_cast<int>(raster.height)) {
                return false;
            }

            std::vector<std::uint8_t> png_bytes;
            if (!write_png_rgba8(&png_bytes, image)) {
                return false;
            }
            if (png_bytes.size() >
                static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
                return false;
            }

            const RasterChunkHeader chunk{
                composition.id,
                layer.id,
                raster.width,
                raster.height,
                static_cast<std::uint32_t>(png_bytes.size()),
            };
            if (!write_u32(stream, chunk.composition_id) ||
                !write_u32(stream, chunk.layer_id) ||
                !write_u32(stream, chunk.width) ||
                !write_u32(stream, chunk.height) ||
                !write_u32(stream, chunk.png_bytes)) {
                return false;
            }
            stream.write(
                reinterpret_cast<const char*>(png_bytes.data()),
                static_cast<std::streamsize>(png_bytes.size()));
            if (!stream.good()) {
                return false;
            }
        }
    }

    return true;
}

bool load_project(
    ProjectDocument* document,
    const ProjectRuntimeRasterSink& raster_sink,
    const char* path) {
    if (!document || !path || !*path) {
        return false;
    }
    if (!raster_sink.write_layer_rgba8) {
        return false;
    }

    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream.is_open()) {
        return false;
    }
    const std::streamsize size = stream.tellg();
    if (size <= 0) {
        return false;
    }
    stream.seekg(0, std::ios::beg);

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return false;
    }

    std::size_t cursor = 0u;
    std::uint32_t magic = 0u;
    std::uint32_t version = 0u;
    std::uint32_t document_size = 0u;
    std::uint32_t raster_count = 0u;
    if (!read_u32(bytes, &cursor, &magic) ||
        !read_u32(bytes, &cursor, &version) ||
        !read_u32(bytes, &cursor, &document_size) ||
        !read_u32(bytes, &cursor, &raster_count)) {
        return false;
    }
    if (magic != kProjectFileMagic || version != kProjectFileVersion) {
        return false;
    }
    if (cursor > bytes.size() || bytes.size() - cursor < document_size) {
        return false;
    }

    ProjectDocument loaded_document;
    if (!deserialize_from_bytes(
            bytes.data() + cursor,
            static_cast<std::size_t>(document_size),
            &loaded_document)) {
        return false;
    }
    cursor += static_cast<std::size_t>(document_size);

    if (!document_raster_topology_valid(loaded_document)) {
        return false;
    }
    if (count_raster_layers(loaded_document) != raster_count) {
        return false;
    }

    std::vector<std::pair<std::uint32_t, std::uint32_t>> seen_layers;
    seen_layers.reserve(raster_count);

    for (std::uint32_t i = 0u; i < raster_count; ++i) {
        RasterChunkHeader chunk;
        if (!read_u32(bytes, &cursor, &chunk.composition_id) ||
            !read_u32(bytes, &cursor, &chunk.layer_id) ||
            !read_u32(bytes, &cursor, &chunk.width) ||
            !read_u32(bytes, &cursor, &chunk.height) ||
            !read_u32(bytes, &cursor, &chunk.png_bytes)) {
            return false;
        }
        if (pair_already_seen(seen_layers, chunk.composition_id, chunk.layer_id)) {
            return false;
        }
        seen_layers.push_back({chunk.composition_id, chunk.layer_id});

        std::uint32_t expected_width = 0u;
        std::uint32_t expected_height = 0u;
        if (!find_raster_dimensions(
                loaded_document,
                chunk.composition_id,
                chunk.layer_id,
                &expected_width,
                &expected_height)) {
            return false;
        }
        if (chunk.width != expected_width || chunk.height != expected_height) {
            return false;
        }

        if (cursor > bytes.size() || bytes.size() - cursor < chunk.png_bytes) {
            return false;
        }

        ImageRgba8 image;
        if (!read_png_rgba8(
                bytes.data() + cursor,
                static_cast<std::size_t>(chunk.png_bytes),
                &image)) {
            return false;
        }
        cursor += static_cast<std::size_t>(chunk.png_bytes);

        if (image.width != static_cast<int>(chunk.width) ||
            image.height != static_cast<int>(chunk.height)) {
            return false;
        }

        if (!raster_sink.write_layer_rgba8(
                raster_sink.user_context,
                chunk.composition_id,
                chunk.layer_id,
                image)) {
            return false;
        }
    }

    if (cursor != bytes.size()) {
        return false;
    }

    *document = std::move(loaded_document);
    return true;
}

} // namespace AnimationAPP
