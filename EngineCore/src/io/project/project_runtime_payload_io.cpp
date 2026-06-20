#include "io/project/project_runtime_payload_io.h"

#include "io/project/project_io.h"
#include "io/project/raster_payload_runtime_bridge.h"

#include <vector>

namespace AnimationAPP {

namespace {

bool find_raster_payload(
    ProjectDocument& document,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    Composition** out_composition,
    Layer** out_layer,
    RasterLayer** out_raster) {
    if (composition_id == 0u && layer_id == 0u) {
        for (const RasterPayloadDescriptor& payload : document.raster_payloads) {
            if (payload.drawing_id == drawing_id &&
                payload.width > 0u &&
                payload.height > 0u) {
                return true;
            }
        }
        return false;
    }
    Composition* composition = find_composition_by_id(document, composition_id);
    if (!composition) {
        return false;
    }
    Layer* layer = find_layer_by_id(*composition, layer_id);
    RasterLayer* raster = layer ? raster_content(*layer) : nullptr;
    if (!layer || !raster || raster->width == 0u || raster->height == 0u) {
        return false;
    }
    for (const ExposureSpan& exposure : raster->exposures) {
        if (exposure.drawing_id != drawing_id) {
            continue;
        }
        if (out_composition) {
            *out_composition = composition;
        }
        if (out_layer) {
            *out_layer = layer;
        }
        if (out_raster) {
            *out_raster = raster;
        }
        return true;
    }
    return false;
}

bool write_payload_tiles_from_runtime(
    const RasterLayerRuntimeState& runtime,
    const RasterPayloadStore& payload_store) {
    RasterPayloadManifest manifest;
    std::vector<RasterPayloadTilePixels> tiles;
    if (!make_raster_payload_manifest(
            runtime.drawing_id,
            runtime.width,
            runtime.height,
            &manifest) ||
        !export_all_raster_runtime_payload_tiles_rgba8(runtime, &tiles)) {
        return false;
    }
    return payload_store.writePayloadTiles(runtime.drawing_id, manifest, tiles);
}

} // namespace

bool save_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::string& path,
    RasterPayloadStore* session_store) {
    if (path.empty() || !runtimes.rebuild(document)) {
        return false;
    }
    if (session_store && !session_store->ensureRootExists()) {
        return false;
    }

    struct SaveContext {
        ProjectDocument* document = nullptr;
        RasterLayerRuntimeTable* runtimes = nullptr;
        RasterPayloadStore* session_store = nullptr;
    };

    const auto read_layer = [](void* user_context,
                               std::uint32_t composition_id,
                               std::uint32_t layer_id,
                               DrawingId drawing_id,
                               RasterPayloadManifest* out_manifest,
                               std::vector<RasterPayloadTilePixels>* out_tiles) -> bool {
        if (!user_context || !out_manifest || !out_tiles) {
            return false;
        }
        auto* context = static_cast<SaveContext*>(user_context);

        Composition* composition = nullptr;
        Layer* layer = nullptr;
        RasterLayer* raster = nullptr;
        if (!find_raster_payload(
                *context->document,
                composition_id,
                layer_id,
                drawing_id,
                &composition,
                &layer,
                &raster)) {
            return false;
        }

        RasterLayerRuntimeState* runtime = nullptr;
        if (composition && layer && raster) {
            const RasterLayerRuntimeKey key{
                composition->id,
                layer->id,
                drawing_id,
            };
            if (!context->runtimes->ensureDrawingRuntime(
                    key,
                    raster->width,
                    raster->height)) {
                return false;
            }
            runtime = context->runtimes->find(key);
        } else {
            std::uint32_t payload_width = 0u;
            std::uint32_t payload_height = 0u;
            for (const RasterPayloadDescriptor& descriptor :
                 context->document->raster_payloads) {
                if (descriptor.drawing_id != drawing_id) {
                    continue;
                }
                payload_width = descriptor.width;
                payload_height = descriptor.height;
                break;
            }
            if (payload_width == 0u ||
                payload_height == 0u ||
                !context->runtimes->ensurePayloadRuntime(
                    drawing_id,
                    payload_width,
                    payload_height)) {
                return false;
            }
            runtime = context->runtimes->findByDrawingId(drawing_id);
        }
        if (!runtime) {
            return false;
        }

        if (context->session_store &&
            context->session_store->readPayloadTiles(
                drawing_id,
                out_manifest,
                out_tiles) &&
            out_manifest->drawing_id == drawing_id &&
            out_manifest->width == runtime->width &&
            out_manifest->height == runtime->height) {
            return true;
        }

        if (!make_raster_payload_manifest(
                drawing_id,
                runtime->width,
                runtime->height,
                out_manifest) ||
            !export_all_raster_runtime_payload_tiles_rgba8(*runtime, out_tiles)) {
            return false;
        }

        return !context->session_store ||
            context->session_store->writePayloadTiles(drawing_id, *out_manifest, *out_tiles);
    };

    SaveContext context{
        &document,
        &runtimes,
        session_store,
    };
    ProjectRuntimeRasterSource source;
    source.user_context = &context;
    source.read_layer_tiles = read_layer;
    return save_project(document, source, path.c_str());
}

bool load_project_runtime_payloads(
    const std::string& path,
    ProjectDocument* out_document,
    RasterPayloadStore* session_store) {
    if (path.empty() || !out_document) {
        return false;
    }
    if (session_store && !session_store->ensureRootExists()) {
        return false;
    }

    const auto write_layer = [](void* user_context,
                                std::uint32_t,
                                std::uint32_t,
                                DrawingId drawing_id,
                                const RasterPayloadManifest& manifest,
                                const std::vector<RasterPayloadTilePixels>& tiles) -> bool {
        auto* payload_store = static_cast<RasterPayloadStore*>(user_context);
        if (!payload_store) {
            return true;
        }
        return payload_store->writePayloadTiles(drawing_id, manifest, tiles);
    };

    ProjectRuntimeRasterSink sink;
    sink.user_context = session_store;
    sink.write_layer_tiles = write_layer;
    return load_project(out_document, sink, path.c_str());
}

bool initialize_project_runtime_payload_store(
    const ProjectDocument& document,
    const RasterLayerRuntimeTable& runtimes,
    const RasterPayloadStore& payload_store) {
    if (!payload_store.ensureRootExists()) {
        return false;
    }

    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(document, &payloads)) {
        return false;
    }

    for (const RasterPayloadDescriptor& payload : payloads) {
        RasterPayloadManifest manifest;
        if (!make_raster_payload_manifest(
                payload.drawing_id,
                payload.width,
                payload.height,
                &manifest)) {
            return false;
        }

        const RasterLayerRuntimeState* runtime =
            runtimes.findByDrawingId(payload.drawing_id);
        if (!runtime || !runtime->tiled_runtime || !runtime->tiled_runtime->isInitialized()) {
            if (!payload_store.writePayloadTiles(payload.drawing_id, manifest, {})) {
                return false;
            }
            continue;
        }
        if (!write_payload_tiles_from_runtime(*runtime, payload_store)) {
            return false;
        }
    }

    return true;
}

} // namespace AnimationAPP
