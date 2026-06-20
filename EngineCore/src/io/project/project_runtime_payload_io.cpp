#include "io/project/project_runtime_payload_io.h"

#include "io/project/project_io.h"

#include <utility>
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
    if (!layer || !raster) {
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

bool write_all_payloads_to_store(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const RasterPayloadStore& payload_store) {
    if (!payload_store.ensureRootExists()) {
        return false;
    }
    if (!runtimes.rebuild(document)) {
        return false;
    }

    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(document, &payloads)) {
        return false;
    }

    for (const RasterPayloadDescriptor& payload : payloads) {
        if (!runtimes.ensurePayloadRuntime(
                payload.drawing_id,
                payload.width,
                payload.height)) {
            return false;
        }
        RasterLayerRuntimeState* runtime = runtimes.findByDrawingId(payload.drawing_id);
        if (!runtime) {
            return false;
        }

        LinearRgba16Image image;
        image.width = static_cast<int>(runtime->width);
        image.height = static_cast<int>(runtime->height);
        if (!export_raster_runtime_linear_rgba16f(*runtime, &image.pixels) ||
            !payload_store.writePayload(payload.drawing_id, image)) {
            return false;
        }
    }

    return true;
}

bool import_payload_tiles_to_runtime(
    RasterLayerRuntimeState& runtime,
    const RasterPayloadManifest& manifest,
    const std::vector<RasterPayloadTilePixels>& tiles) {
    if (!runtime.tiled_runtime ||
        !runtime.tiled_runtime->isInitialized() ||
        runtime.width != manifest.width ||
        runtime.height != manifest.height) {
        return false;
    }
    for (const RasterPayloadTilePixels& tile : tiles) {
        if (!runtime.tiled_runtime->importTileLinearRgba16(
                tile.coord,
                tile.pixels_top_to_bottom.data(),
                static_cast<int>(tile.width),
                static_cast<int>(tile.height),
                /*pixels_top_to_bottom=*/true)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool save_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::string& path,
    RasterPayloadStore* session_store) {
    if (path.empty()) {
        return false;
    }
    if (!runtimes.rebuild(document)) {
        return false;
    }
    if (session_store && !session_store->ensureRootExists()) {
        return false;
    }

    const auto read_layer = [](void* user_context,
                               std::uint32_t composition_id,
                               std::uint32_t layer_id,
                               DrawingId drawing_id,
                               LinearRgba16Image* out_image) -> bool {
        if (!user_context || !out_image) {
            return false;
        }
        auto* context = static_cast<
            std::pair<std::pair<ProjectDocument*, RasterLayerRuntimeTable*>, RasterPayloadStore*>*>(
            user_context);

        Composition* composition = nullptr;
        Layer* layer = nullptr;
        RasterLayer* raster = nullptr;
        if (!find_raster_payload(
                *context->first.first,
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
            if (!context->first.second->ensureDrawingRuntime(
                    key,
                    raster->width,
                    raster->height)) {
                return false;
            }
            runtime = context->first.second->find(key);
        } else {
            std::uint32_t payload_width = 0u;
            std::uint32_t payload_height = 0u;
            for (const RasterPayloadDescriptor& descriptor :
                 context->first.first->raster_payloads) {
                if (descriptor.drawing_id != drawing_id) {
                    continue;
                }
                payload_width = descriptor.width;
                payload_height = descriptor.height;
                break;
            }
            if (payload_width == 0u ||
                payload_height == 0u ||
                !context->first.second->ensurePayloadRuntime(
                    drawing_id,
                    payload_width,
                    payload_height)) {
                return false;
            }
            runtime = context->first.second->findByDrawingId(drawing_id);
        }
        if (!runtime) {
            return false;
        }

        if (context->second) {
            RasterPayloadManifest manifest;
            if (context->second->readPayloadManifest(drawing_id, &manifest) &&
                manifest.width == runtime->width &&
                manifest.height == runtime->height &&
                context->second->readPayload(drawing_id, out_image)) {
                return out_image->width == static_cast<int>(runtime->width) &&
                    out_image->height == static_cast<int>(runtime->height);
            }
        }

        out_image->width = static_cast<int>(runtime->width);
        out_image->height = static_cast<int>(runtime->height);
        if (!export_raster_runtime_linear_rgba16f(*runtime, &out_image->pixels)) {
            return false;
        }
        if (context->second &&
            !context->second->writePayload(drawing_id, *out_image)) {
            return false;
        }
        return true;
    };

    std::pair<std::pair<ProjectDocument*, RasterLayerRuntimeTable*>, RasterPayloadStore*> context{
        {&document, &runtimes},
        session_store,
    };
    ProjectRuntimeRasterSource source;
    source.user_context = &context;
    source.read_layer_linear_rgba16f = read_layer;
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
                                const LinearRgba16Image& image) -> bool {
        auto* payload_store = static_cast<RasterPayloadStore*>(user_context);
        if (!payload_store) {
            return true;
        }
        return payload_store->writePayload(drawing_id, image);
    };

    ProjectRuntimeRasterSink sink;
    sink.user_context = session_store;
    sink.write_layer_linear_rgba16f = write_layer;
    return load_project(out_document, sink, path.c_str());
}

bool hydrate_all_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const RasterPayloadStore& payload_store) {
    if (!runtimes.rebuild(document)) {
        return false;
    }

    std::vector<RasterPayloadDescriptor> payloads;
    if (!collect_raster_payload_descriptors(document, &payloads)) {
        return false;
    }

    for (const RasterPayloadDescriptor& payload : payloads) {
        RasterPayloadManifest manifest;
        std::vector<RasterPayloadTilePixels> tiles;
        if (!payload_store.readPayloadTiles(payload.drawing_id, &manifest, &tiles) ||
            manifest.width != payload.width ||
            manifest.height != payload.height) {
            return false;
        }
        if (!runtimes.ensurePayloadRuntime(
                payload.drawing_id,
                payload.width,
                payload.height)) {
            return false;
        }
        RasterLayerRuntimeState* runtime = runtimes.findByDrawingId(payload.drawing_id);
        if (!runtime) {
            return false;
        }
        if (!import_payload_tiles_to_runtime(*runtime, manifest, tiles) ||
            !sync_paint_workspace_from_tiled_runtime(*runtime)) {
            return false;
        }
    }

    return true;
}

bool seed_project_runtime_payload_store(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const RasterPayloadStore& payload_store) {
    return write_all_payloads_to_store(document, runtimes, payload_store);
}

} // namespace AnimationAPP
