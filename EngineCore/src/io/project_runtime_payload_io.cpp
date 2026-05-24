#include "io/project_runtime_payload_io.h"

#include "io/project_io.h"
#include "rendering/paint_layer_runtime.h"

#include <limits>
#include <utility>

namespace AnimationAPP {

namespace {

bool scale_rgba8_nearest(
    const ImageRgba8& source,
    int dst_width,
    int dst_height,
    ImageRgba8* out_image) {
    if (!out_image) {
        return false;
    }
    if (source.width <= 0 ||
        source.height <= 0 ||
        dst_width <= 0 ||
        dst_height <= 0) {
        return false;
    }

    const std::size_t source_width = static_cast<std::size_t>(source.width);
    const std::size_t source_height = static_cast<std::size_t>(source.height);
    const std::size_t dst_width_size = static_cast<std::size_t>(dst_width);
    const std::size_t dst_height_size = static_cast<std::size_t>(dst_height);
    if (source.pixels.size() != source_width * source_height * 4u) {
        return false;
    }
    if (dst_width_size > (std::numeric_limits<std::size_t>::max)() / 4u ||
        dst_height_size >
            (std::numeric_limits<std::size_t>::max)() / (dst_width_size * 4u)) {
        return false;
    }

    ImageRgba8 scaled;
    scaled.width = dst_width;
    scaled.height = dst_height;
    scaled.pixels.resize(dst_width_size * dst_height_size * 4u);

    for (int y = 0; y < dst_height; ++y) {
        const int src_y = (y * source.height) / dst_height;
        for (int x = 0; x < dst_width; ++x) {
            const int src_x = (x * source.width) / dst_width;
            const std::size_t dst_index =
                static_cast<std::size_t>((y * dst_width + x) * 4);
            const std::size_t src_index =
                static_cast<std::size_t>((src_y * source.width + src_x) * 4);
            scaled.pixels[dst_index + 0u] = source.pixels[src_index + 0u];
            scaled.pixels[dst_index + 1u] = source.pixels[src_index + 1u];
            scaled.pixels[dst_index + 2u] = source.pixels[src_index + 2u];
            scaled.pixels[dst_index + 3u] = source.pixels[src_index + 3u];
        }
    }

    *out_image = std::move(scaled);
    return true;
}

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
    if (!layer || layer->kind != LayerKind::Raster) {
        return false;
    }
    if (layer->raster_layer_index >= composition->raster_layers.size()) {
        return false;
    }
    RasterLayer* raster = &composition->raster_layers[layer->raster_layer_index];
    if (raster->layer_id != layer->id || raster->width == 0u || raster->height == 0u) {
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
                               ImageRgba8* out_image) -> bool {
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
        if (!runtime || !runtime->paint_runtime) {
            return false;
        }

        out_image->width = runtime->paint_runtime->getWidth();
        out_image->height = runtime->paint_runtime->getHeight();
        return runtime->paint_runtime->exportSrgbRgba8(&out_image->pixels);
    };

    std::pair<ProjectDocument*, RasterLayerRuntimeTable*> context{&document, &runtimes};
    ProjectRuntimeRasterSource source;
    source.user_context = &context;
    source.read_layer_rgba8 = read_layer;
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
                                const ImageRgba8& image) -> bool {
        if (!user_context) {
            return false;
        }
        auto* payloads = static_cast<std::vector<LoadedPaintPayload>*>(user_context);
        LoadedPaintPayload payload;
        payload.composition_id = composition_id;
        payload.layer_id = layer_id;
        payload.drawing_id = drawing_id;
        payload.image = image;
        payloads->push_back(std::move(payload));
        return true;
    };

    ProjectRuntimeRasterSink sink;
    sink.user_context = out_payloads;
    sink.write_layer_rgba8 = write_layer;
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
        if (!runtime || !runtime->paint_runtime) {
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
            if (!runtime || !runtime->paint_runtime) {
                return false;
            }
        }

        if (!runtime->paint_runtime->importSrgbRgba8(
                payload.image.pixels.data(),
                payload.image.width,
                payload.image.height,
                /*pixels_top_to_bottom=*/true)) {
            return false;
        }
    }

    return true;
}

bool import_png_to_active_paint_payload(
    ProjectDocument& document,
    RasterLayerRuntimeTable& runtimes,
    const char* path,
    bool fit_to_layer_bounds) {
    if (!path || !*path) {
        return false;
    }
    ImageRgba8 decoded;
    if (!read_png_rgba8(decoded, path)) {
        return false;
    }

    DrawingId active_drawing_id = kInvalidDrawingId;
    Composition* active_composition = find_composition_by_id(
        document,
        document.active_composition_id);
    if (!active_composition) {
        return false;
    }
    if (!ensure_raster_drawing_for_edit(
            document,
            document.active_composition_id,
            active_composition->active_layer_id,
            active_composition->active_frame,
            &active_drawing_id) ||
        !runtimes.ensureActive(document)) {
        return false;
    }

    Composition* composition = nullptr;
    Layer* layer = nullptr;
    RasterLayer* raster = nullptr;
    if (!find_raster_payload(
            document,
            document.active_composition_id,
            active_composition->active_layer_id,
            active_drawing_id,
            &composition,
            &layer,
            &raster)) {
        return false;
    }
    const RasterLayerRuntimeKey key{
        composition->id,
        layer->id,
        active_drawing_id,
    };
    RasterLayerRuntimeState* runtime = runtimes.find(key);
    if (!runtime || !runtime->paint_runtime || !runtime->paint_runtime->isValid()) {
        return false;
    }

    ImageRgba8 import_image = std::move(decoded);
    const bool dimension_mismatch =
        import_image.width != static_cast<int>(runtime->width) ||
        import_image.height != static_cast<int>(runtime->height);
    if (dimension_mismatch) {
        if (!fit_to_layer_bounds) {
            return false;
        }
        ImageRgba8 fitted;
        if (!scale_rgba8_nearest(
                import_image,
                static_cast<int>(runtime->width),
                static_cast<int>(runtime->height),
                &fitted)) {
            return false;
        }
        import_image = std::move(fitted);
    }

    if (!runtime->paint_runtime->importSrgbRgba8(
            import_image.pixels.data(),
            import_image.width,
            import_image.height,
            /*pixels_top_to_bottom=*/true)) {
        return false;
    }

    if (layer->raster_layer_index < composition->raster_layers.size()) {
        ++composition->raster_layers[layer->raster_layer_index].drawing_token;
    }
    ++layer->render_revision;
    ++layer->content_revision;
    ++composition->render_revision;
    return true;
}

} // namespace AnimationAPP
