#include "io/project/project_runtime_payload_io.h"

#include "io/project/project_io.h"

#include <utility>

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

} // namespace

bool save_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::string& path) {
    if (path.empty()) {
        return false;
    }
    if (!runtimes.rebuild(document)) {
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
        auto* context =
            static_cast<std::pair<ProjectDocument*, RasterLayerRuntimeTable*>*>(user_context);

        Composition* composition = nullptr;
        Layer* layer = nullptr;
        RasterLayer* raster = nullptr;
        if (!find_raster_payload(
                *context->first,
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
            if (!context->second->ensureDrawingRuntime(
                    key,
                    raster->width,
                    raster->height)) {
                return false;
            }
            runtime = context->second->find(key);
        } else {
            runtime = context->second->findByDrawingId(drawing_id);
        }
        if (!runtime) {
            return false;
        }

        out_image->width = static_cast<int>(runtime->width);
        out_image->height = static_cast<int>(runtime->height);
        return export_raster_runtime_stored_rgba16f(*runtime, &out_image->pixels);
    };

    std::pair<ProjectDocument*, RasterLayerRuntimeTable*> context{&document, &runtimes};
    ProjectRuntimeRasterSource source;
    source.user_context = &context;
    source.read_layer_stored_rgba16f = read_layer;
    return save_project(document, source, path.c_str());
}

bool load_project_runtime_payloads(
    const std::string& path,
    ProjectDocument* out_document,
    std::vector<LoadedPaintPayload>* out_payloads) {
    if (path.empty() || !out_document || !out_payloads) {
        return false;
    }
    out_payloads->clear();

    const auto write_layer = [](void* user_context,
                                std::uint32_t composition_id,
                                std::uint32_t layer_id,
                                DrawingId drawing_id,
                                const LinearRgba16Image& image) -> bool {
        if (!user_context) {
            return false;
        }
        auto* payloads = static_cast<std::vector<LoadedPaintPayload>*>(user_context);
        LoadedPaintPayload payload;
        payload.composition_id = composition_id;
        payload.layer_id = layer_id;
        payload.drawing_id = drawing_id;
        payload.stored_image = image;
        payloads->push_back(std::move(payload));
        return true;
    };

    ProjectRuntimeRasterSink sink;
    sink.user_context = out_payloads;
    sink.write_layer_stored_rgba16f = write_layer;
    return load_project(out_document, sink, path.c_str());
}

bool import_project_runtime_payloads(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const std::vector<LoadedPaintPayload>& payloads) {
    if (!runtimes.rebuild(document)) {
        return false;
    }

    for (const LoadedPaintPayload& payload : payloads) {
        Composition* composition = nullptr;
        Layer* layer = nullptr;
        RasterLayer* raster = nullptr;
        if (!find_raster_payload(
                document,
                payload.composition_id,
                payload.layer_id,
                payload.drawing_id,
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
                payload.drawing_id,
            };
            if (!runtimes.ensureDrawingRuntime(key, raster->width, raster->height)) {
                return false;
            }
            runtime = runtimes.find(key);
        } else {
            runtime = runtimes.findByDrawingId(payload.drawing_id);
        }
        if (!runtime) {
            std::uint32_t width = 0u;
            std::uint32_t height = 0u;
            for (const RasterPayloadDescriptor& descriptor : document.raster_payloads) {
                if (descriptor.drawing_id == payload.drawing_id) {
                    width = descriptor.width;
                    height = descriptor.height;
                    break;
                }
            }
            if (!runtime || width == 0u || height == 0u) {
                return false;
            }
            if (!runtimes.ensurePayloadRuntime(payload.drawing_id, width, height)) {
                return false;
            }
            runtime = runtimes.findByDrawingId(payload.drawing_id);
            if (!runtime) {
                return false;
            }
        }

        if (!import_raster_runtime_stored_rgba16f(
                *runtime,
                payload.stored_image.pixels.data(),
                payload.stored_image.width,
                payload.stored_image.height,
                /*pixels_top_to_bottom=*/false)) {
            return false;
        }
    }

    return true;
}

} // namespace AnimationAPP
