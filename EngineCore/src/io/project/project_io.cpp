#include "io/project/project_io.h"
#include "io/project/raster_payload_store.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <serializer.h>

namespace AnimationAPP {

namespace {

constexpr std::uint32_t kProjectFileMagic = 0x4A525041u; // "APRJ"
constexpr std::uint32_t kProjectFileVersion = 21u;

struct RasterChunkHeader {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t payload_blob_bytes = 0u;
};

struct RasterPayloadRef {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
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

bool write_u64(std::ofstream& stream, std::uint64_t value) {
    stream.write(reinterpret_cast<const char*>(&value), sizeof(value));
    return static_cast<bool>(stream);
}

bool read_u64(
    const std::vector<std::uint8_t>& bytes,
    std::size_t* cursor,
    std::uint64_t* out_value) {
    if (!cursor || !out_value) {
        return false;
    }
    if (*cursor > bytes.size() ||
        bytes.size() - *cursor < sizeof(std::uint64_t)) {
        return false;
    }
    std::uint64_t value = 0u;
    std::memcpy(&value, bytes.data() + *cursor, sizeof(value));
    *cursor += sizeof(value);
    *out_value = value;
    return true;
}

const ImportedMediaSource* find_imported_source_by_id(
    const ProjectDocument& document,
    std::uint64_t source_id);

bool imported_media_registry_valid(const ProjectDocument& document);

bool document_has_valid_active_ids(const ProjectDocument& document) {
    if (!find_default_composition(document)) {
        return false;
    }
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
    if (active_composition->active_frame.to_frame_units() < 0 ||
        active_composition->active_frame.to_frame_units() >=
            static_cast<std::int64_t>(active_composition->duration_frames) *
                static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
        return false;
    }
    if (active_composition->active_layer_id == 0u) {
        return true;
    }
    return find_layer_by_id(*active_composition, active_composition->active_layer_id) != nullptr;
}

bool find_raster_dimensions(
    const ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    std::uint32_t* out_width,
    std::uint32_t* out_height) {
    if (composition_id == 0u && layer_id == 0u) {
        for (const RasterPayloadDescriptor& payload : document.raster_payloads) {
            if (payload.drawing_id != drawing_id) {
                continue;
            }
            if (payload.width == 0u || payload.height == 0u) {
                return false;
            }
            if (out_width) {
                *out_width = payload.width;
            }
            if (out_height) {
                *out_height = payload.height;
            }
            return true;
        }
        return false;
    }
    for (const Composition& composition : document.compositions) {
        if (composition.id != composition_id) {
            continue;
        }
        for (const Layer& layer : composition.layers) {
            if (layer.id != layer_id || layer.kind != LayerKind::Raster) {
                continue;
            }
            const RasterLayer* raster =
                find_raster_layer_by_layer_id(composition, layer_id);
            if (!raster) {
                return false;
            }
            if (raster->width == 0u || raster->height == 0u) {
                return false;
            }
            bool payload_found = false;
            for (const ExposureSpan& exposure : raster->exposures) {
                if (exposure.drawing_id == drawing_id) {
                    payload_found = true;
                    break;
                }
            }
            if (!payload_found) {
                return false;
            }
            if (out_width) {
                *out_width = raster->width;
            }
            if (out_height) {
                *out_height = raster->height;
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
    if (!imported_media_registry_valid(document)) {
        return false;
    }
    if (!validate_raster_layer_schema(document)) {
        return false;
    }
    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(document, &payloads)) {
        return false;
    }
    for (const Composition& composition : document.compositions) {
        if (composition.width == 0u || composition.height == 0u) {
            return false;
        }
        if (composition.fps_num == 0u || composition.fps_den == 0u) {
            return false;
        }
        if (composition.duration_frames == 0u) {
            return false;
        }
        if (composition.active_frame.to_frame_units() < 0 ||
            composition.active_frame.to_frame_units() >=
                static_cast<std::int64_t>(composition.duration_frames) *
                    static_cast<std::int64_t>(FrameTime::kSubframeResolution)) {
            return false;
        }
        if (composition.active_layer_id != 0u &&
            !find_layer_by_id(composition, composition.active_layer_id)) {
            return false;
        }
        for (const Layer& layer : composition.layers) {
            if (!is_supported_layer_kind(layer.kind)) {
                return false;
            }
            if (!layer.frame_range.is_valid()) {
                return false;
            }
            if (layer.frame_range.start_frame < 0 ||
                layer.frame_range.end_frame_exclusive > static_cast<std::int64_t>(composition.duration_frames)) {
                return false;
            }
            if (const CompositionLayerContent* content = composition_content(layer)) {
                if (!find_composition_by_id(document, content->source_composition_id)) {
                    return false;
                }
                continue;
            }
            if (const MediaLayerContent* content = media_content(layer)) {
                if (!media_content_schema_valid(*content)) {
                    return false;
                }
                continue;
            }
            if (const AudioLayerContent* content = audio_content(layer)) {
                if (!audio_content_schema_valid(*content)) {
                    return false;
                }
                const ImportedMediaSource* imported =
                    find_imported_source_by_id(document, content->imported_source_id);
                if (!imported ||
                    !imported->can_create_audio_layer ||
                    !imported->has_audio ||
                    imported->audio_sample_rate == 0u ||
                    imported->audio_channel_count == 0u ||
                    imported->audio_duration_seconds <= 0.0) {
                    return false;
                }
                continue;
            }
            const RasterLayer* canonical = raster_content(layer);
            if (!canonical) {
                continue;
            }
            if (canonical->width == 0u || canonical->height == 0u) {
                return false;
            }
            for (const ExposureSpan& exposure : canonical->exposures) {
                if (exposure.start < 0 ||
                    exposure.length <= 0 ||
                    exposure.start + exposure.length > static_cast<std::int64_t>(composition.duration_frames)) {
                    return false;
                }
            }
        }
    }
    for (const Composition& composition : document.compositions) {
        for (const Layer& layer : composition.layers) {
            const CompositionLayerContent* content = composition_content(layer);
            if (!content || content->source_composition_id == 0u) {
                continue;
            }
            if (composition_reference_would_cycle(
                    document,
                    composition.id,
                    content->source_composition_id)) {
                return false;
            }
        }
    }
    return true;
}

const ImportedMediaSource* find_imported_source_by_id(
    const ProjectDocument& document,
    std::uint64_t source_id) {
    if (source_id == 0u) {
        return nullptr;
    }
    for (const ImportedMediaSource& source : document.imported_media) {
        if (source.source_id == source_id) {
            return &source;
        }
    }
    return nullptr;
}

bool imported_media_registry_valid(const ProjectDocument& document) {
    std::vector<std::uint64_t> seen_ids;
    seen_ids.reserve(document.imported_media.size());
    for (const ImportedMediaSource& source : document.imported_media) {
        if (source.source_id == 0u) {
            return false;
        }
        if (std::find(seen_ids.begin(), seen_ids.end(), source.source_id) !=
            seen_ids.end()) {
            return false;
        }
        seen_ids.push_back(source.source_id);
        if (source.content.source_type == MediaSourceType::Audio) {
            if (source.content.primary_uri.empty() ||
                source.content.duration_frames == 0u ||
                source.content.source_in_frame < 0 ||
                source.content.source_out_frame_exclusive <=
                    source.content.source_in_frame ||
                !std::isfinite(source.content.source_in_seconds) ||
                !std::isfinite(source.content.source_out_seconds) ||
                source.content.source_out_seconds <
                    source.content.source_in_seconds ||
                !std::isfinite(source.content.playback_rate) ||
                source.content.playback_rate <= 0.0f) {
                return false;
            }
            if (!source.has_audio || !source.can_create_audio_layer) {
                return false;
            }
            if (source.can_create_media_layer) {
                return false;
            }
            if (source.audio_sample_rate == 0u ||
                source.audio_channel_count == 0u ||
                source.audio_duration_seconds <= 0.0) {
                return false;
            }
        } else if (!media_content_schema_valid(source.content)) {
            return false;
        }
        if (source.can_create_media_layer &&
            source.content.source_type == MediaSourceType::Audio) {
            return false;
        }
        if (source.can_create_audio_layer) {
            if (!source.has_audio ||
                (source.content.source_type == MediaSourceType::Audio &&
                 source.audio_stream_index != source.content.stream_index) ||
                source.audio_sample_rate == 0u ||
                source.audio_channel_count == 0u ||
                source.audio_duration_seconds <= 0.0) {
                return false;
            }
        }
    }
    return true;
}

bool payload_key_already_seen(
    const std::vector<std::tuple<std::uint32_t, std::uint32_t, DrawingId>>& seen,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    DrawingId drawing_id) {
    for (const auto& entry : seen) {
        if (std::get<0>(entry) == composition_id &&
            std::get<1>(entry) == layer_id &&
            std::get<2>(entry) == drawing_id) {
            return true;
        }
    }
    return false;
}

bool collect_raster_payload_refs(
    const ProjectDocument& document,
    std::vector<RasterPayloadRef>* out_payloads) {
    if (!out_payloads) {
        return false;
    }

    out_payloads->clear();
    std::vector<DrawingId> seen_drawing_ids;
    for (const Composition& composition : document.compositions) {
        for (const Layer& layer : composition.layers) {
            const RasterLayer* canonical = raster_content(layer);
            if (!canonical) {
                continue;
            }
            if (canonical->width == 0u || canonical->height == 0u) {
                return false;
            }

            std::vector<DrawingId> drawing_ids;
            if (!collect_raster_drawing_ids(*canonical, &drawing_ids)) {
                return false;
            }

            for (const DrawingId drawing_id : drawing_ids) {
                auto seen_it = std::find(
                    seen_drawing_ids.begin(),
                    seen_drawing_ids.end(),
                    drawing_id);
                if (seen_it != seen_drawing_ids.end()) {
                    auto payload_it = std::find_if(
                        out_payloads->begin(),
                        out_payloads->end(),
                        [drawing_id](const RasterPayloadRef& payload) {
                            return payload.drawing_id == drawing_id;
                        });
                    if (payload_it == out_payloads->end() ||
                        payload_it->width != canonical->width ||
                        payload_it->height != canonical->height) {
                        return false;
                    }
                    continue;
                }
                seen_drawing_ids.push_back(drawing_id);
                out_payloads->push_back(
                    {composition.id, layer.id, drawing_id, canonical->width, canonical->height});
            }
        }
    }
    for (const RasterPayloadDescriptor& payload : document.raster_payloads) {
        if (payload.drawing_id == kInvalidDrawingId ||
            payload.width == 0u ||
            payload.height == 0u) {
            return false;
        }
        if (std::find(
                seen_drawing_ids.begin(),
                seen_drawing_ids.end(),
                payload.drawing_id) != seen_drawing_ids.end()) {
            continue;
        }
        seen_drawing_ids.push_back(payload.drawing_id);
        out_payloads->push_back(
            {0u, 0u, payload.drawing_id, payload.width, payload.height});
    }
    return true;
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
    if (!raster_source.read_layer_tiles) {
        return false;
    }
    if (!document_raster_topology_valid(document)) {
        return false;
    }
    std::vector<RasterPayloadRef> payload_refs;
    if (!collect_raster_payload_refs(document, &payload_refs)) {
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

    if (payload_refs.size() >
        static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
        return false;
    }
    const std::uint32_t raster_count =
        static_cast<std::uint32_t>(payload_refs.size());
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

    const RasterPayloadStore payload_store;
    for (const RasterPayloadRef& payload_ref : payload_refs) {
        RasterPayloadManifest manifest;
        std::vector<RasterPayloadTilePixels> tiles;
        if (!raster_source.read_layer_tiles(
                raster_source.user_context,
                payload_ref.composition_id,
                payload_ref.layer_id,
                payload_ref.drawing_id,
                &manifest,
                &tiles)) {
            return false;
        }
        if (manifest.drawing_id != payload_ref.drawing_id ||
            manifest.width != payload_ref.width ||
            manifest.height != payload_ref.height ||
            manifest.pixel_format != RasterPayloadPixelFormat::Rgba8Srgb ||
            manifest.tile_size != static_cast<std::uint32_t>(kRasterTileSize) ||
            manifest.tile_grid_width !=
                (payload_ref.width + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
                    static_cast<std::uint32_t>(kRasterTileSize) ||
            manifest.tile_grid_height !=
                (payload_ref.height + static_cast<std::uint32_t>(kRasterTileSize) - 1u) /
                    static_cast<std::uint32_t>(kRasterTileSize)) {
            return false;
        }

        std::vector<std::uint8_t> payload_blob;
        if (!payload_store.buildTilePayloadBlob(manifest, tiles, &payload_blob) ||
            payload_blob.size() >
                static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            return false;
        }

        const RasterChunkHeader chunk{
            payload_ref.composition_id,
            payload_ref.layer_id,
            payload_ref.drawing_id,
            static_cast<std::uint32_t>(payload_blob.size()),
        };
        if (!write_u32(stream, chunk.composition_id) ||
            !write_u32(stream, chunk.layer_id) ||
            !write_u64(stream, chunk.drawing_id) ||
            !write_u32(stream, chunk.payload_blob_bytes)) {
            return false;
        }
        stream.write(
            reinterpret_cast<const char*>(payload_blob.data()),
            static_cast<std::streamsize>(payload_blob.size()));
        if (!stream.good()) {
            return false;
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
    if (!raster_sink.write_layer_tiles) {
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
    std::vector<RasterPayloadRef> expected_payloads;
    if (!collect_raster_payload_refs(loaded_document, &expected_payloads)) {
        return false;
    }
    if (expected_payloads.size() != raster_count) {
        return false;
    }

    std::vector<std::tuple<std::uint32_t, std::uint32_t, DrawingId>> seen_payloads;
    seen_payloads.reserve(raster_count);

    const RasterPayloadStore payload_store;
    for (std::uint32_t i = 0u; i < raster_count; ++i) {
        RasterChunkHeader chunk;
        if (!read_u32(bytes, &cursor, &chunk.composition_id) ||
            !read_u32(bytes, &cursor, &chunk.layer_id) ||
            !read_u64(bytes, &cursor, &chunk.drawing_id) ||
            !read_u32(bytes, &cursor, &chunk.payload_blob_bytes)) {
            return false;
        }
        if (payload_key_already_seen(
                seen_payloads,
                chunk.composition_id,
                chunk.layer_id,
                chunk.drawing_id)) {
            return false;
        }
        seen_payloads.push_back(
            {chunk.composition_id, chunk.layer_id, chunk.drawing_id});

        std::uint32_t expected_width = 0u;
        std::uint32_t expected_height = 0u;
        if (!find_raster_dimensions(
                loaded_document,
                chunk.composition_id,
                chunk.layer_id,
                chunk.drawing_id,
                &expected_width,
                &expected_height)) {
            return false;
        }

        if (cursor > bytes.size() ||
            bytes.size() - cursor < static_cast<std::size_t>(chunk.payload_blob_bytes)) {
            return false;
        }
        RasterPayloadManifest manifest;
        std::vector<RasterPayloadTilePixels> tiles;
        if (!payload_store.parseTilePayloadBlob(
                bytes.data() + cursor,
                static_cast<std::size_t>(chunk.payload_blob_bytes),
                &manifest,
                &tiles)) {
            return false;
        }
        cursor += static_cast<std::size_t>(chunk.payload_blob_bytes);
        manifest.drawing_id = chunk.drawing_id;
        if (manifest.width != expected_width ||
            manifest.height != expected_height) {
            return false;
        }
        if (!raster_sink.write_layer_tiles(
                raster_sink.user_context,
                chunk.composition_id,
                chunk.layer_id,
                chunk.drawing_id,
                manifest,
                tiles)) {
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
