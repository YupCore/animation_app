#include "rendering/composition/layer_composite_state_builder.h"
#include "rendering/composition/raster_layer_source_resolver.h"

#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/raster/tiled_raster_runtime.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <utility>

namespace AnimationAPP {

namespace {

void collect_onion_drawings(
    const Composition& composition,
    const Layer& layer,
    const OnionSkinSettings& settings,
    FrameTime frame,
    std::vector<DrawingId>* out_previous_drawings,
    std::vector<DrawingId>* out_next_drawings) {
    if (!out_previous_drawings || !out_next_drawings) {
        return;
    }
    out_previous_drawings->clear();
    out_next_drawings->clear();

    if (!settings.enabled || layer.id != composition.active_layer_id) {
        return;
    }
    const RasterLayer* raster = raster_content(layer);
    if (!raster || raster->width == 0u || raster->height == 0u) {
        return;
    }

    collect_raster_drawings_for_onion_skin(
        *raster,
        frame,
        static_cast<std::int64_t>(composition.duration_frames),
        settings,
        out_previous_drawings,
        out_next_drawings);
}

bool has_tiled_runtime_source(const RasterLayerRuntimeState& runtime) {
    return runtime.tiled_runtime &&
           runtime.tiled_runtime->isInitialized() &&
           runtime.tiled_runtime->tileCount() > 0u;
}

enum class WorkspaceFramebufferStatus : std::uint8_t {
    kUnavailable = 0u,
    kReady = 1u,
    kInvalid = 2u,
};

WorkspaceFramebufferStatus resolve_workspace_framebuffer_source(
    const RasterLayerRuntimeState& runtime,
    bool allow_idle_workspace_fallback,
    const Framebuffer** out_source_framebuffer) {
    if (out_source_framebuffer) {
        *out_source_framebuffer = nullptr;
    }
    if (!runtime.paint_workspace ||
        runtime.paint_workspace->usesBoundedWorkspace()) {
        return WorkspaceFramebufferStatus::kUnavailable;
    }

    const bool prefer_workspace =
        runtime.paint_workspace->isDrawing() ||
        (allow_idle_workspace_fallback && !has_tiled_runtime_source(runtime));
    if (!prefer_workspace) {
        return WorkspaceFramebufferStatus::kUnavailable;
    }

    const Framebuffer* source_framebuffer = runtime.paint_workspace->getDisplayFramebuffer();
    if (!source_framebuffer || !source_framebuffer->isValid()) {
        return WorkspaceFramebufferStatus::kInvalid;
    }
    if (out_source_framebuffer) {
        *out_source_framebuffer = source_framebuffer;
    }
    return WorkspaceFramebufferStatus::kReady;
}

LayerCompositeState state_for_source_tile(
    LayerCompositeState state,
    RasterTileCoord coord,
    int layer_width,
    int layer_height) {
    const RasterIntRect bounds = raster_tile_bounds(coord, layer_width, layer_height);
    state.source_origin =
        glm::vec2(static_cast<float>(bounds.x), static_cast<float>(bounds.y));
    state.source_texture_width = static_cast<std::uint32_t>(bounds.width);
    state.source_texture_height = static_cast<std::uint32_t>(bounds.height);
    return state;
}

RasterLayerSourceResolver::TiledLayerSourceCache* ensure_tiled_layer_source_cache(
    std::vector<RasterLayerSourceResolver::TiledLayerSourceCache>& caches,
    std::size_t depth,
    const RasterLayerRuntimeState& runtime) {
    if (runtime.width == 0u || runtime.height == 0u) {
        return nullptr;
    }
    if (depth >= caches.size()) {
        caches.resize(depth + 1u);
    }
    RasterLayerSourceResolver::TiledLayerSourceCache& cache = caches[depth];
    const bool size_changed =
        !cache.framebuffer.isValid() ||
        cache.framebuffer.getWidth() != static_cast<int>(runtime.width) ||
        cache.framebuffer.getHeight() != static_cast<int>(runtime.height);
    if (!ensure_framebuffer_target(
            cache.framebuffer,
            "TiledLayerSource",
            make_linear_canvas_desc(
                static_cast<int>(runtime.width),
                static_cast<int>(runtime.height)))) {
        return nullptr;
    }
    if (size_changed) {
        cache.layer_id = 0u;
        cache.drawing_id = kInvalidDrawingId;
        cache.runtime_identity = nullptr;
        cache.revision = 0u;
        cache.tile_count = 0u;
        cache.tile_coord_hash = 0u;
        cache.valid = false;
    }
    return &cache;
}

bool assemble_tiled_layer_source(
    LayerCompositePass& composite_pass,
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    RasterLayerSourceResolver::TiledLayerSourceCache& cache) {
    if (!runtime.tiled_runtime ||
        !runtime.tiled_runtime->isInitialized() ||
        runtime.width == 0u ||
        runtime.height == 0u ||
        !cache.framebuffer.isValid()) {
        return false;
    }

    const void* runtime_identity = runtime.tiled_runtime.get();
    const bool full_rebuild =
        !cache.valid ||
        cache.layer_id != layer_id ||
        cache.drawing_id != drawing_id ||
        cache.runtime_identity != runtime_identity ||
        cache.tile_count != runtime.tiled_runtime->tileCount() ||
        cache.tile_coord_hash != runtime.tiled_runtime->tileCoordHash() ||
        cache.revision > runtime.tiled_runtime->revision();
    if (full_rebuild) {
        composite_pass.beginCompositionTarget(cache.framebuffer, glm::vec4(0.0f));
    } else if (cache.revision == runtime.tiled_runtime->revision()) {
        return true;
    }

    LayerCompositeState tile_state;
    tile_state.layer_id = layer_id;
    tile_state.opacity = 1.0f;
    tile_state.source_width = runtime.width;
    tile_state.source_height = runtime.height;
    tile_state.composition_to_layer = glm::mat3(1.0f);

    for (const RasterTileRuntime& tile : runtime.tiled_runtime->tiles()) {
        if (!full_rebuild && tile.revision <= cache.revision) {
            continue;
        }
        RasterIntRect dirty_rect;
        if (!full_rebuild &&
            (!runtime.tiled_runtime->dirtyRectSince(tile, cache.revision, &dirty_rect) ||
             raster_rect_empty(dirty_rect))) {
            continue;
        }
        if (!tile.framebuffer.isValid()) {
            continue;
        }
        const Texture* tile_texture = tile.framebuffer.getColorTexture();
        const GLuint tile_texture_id = tile_texture ? tile_texture->getID() : 0u;
        if (tile_texture_id == 0u) {
            continue;
        }

        LayerCompositeState draw_state = state_for_source_tile(
            tile_state,
            tile.coord,
            static_cast<int>(runtime.width),
            static_cast<int>(runtime.height));
        if (!full_rebuild) {
            draw_state.source_clip_rect = dirty_rect;
        }
        if (!composite_pass.compositeRasterLayerOverColor(
                draw_state,
                tile_texture_id,
                glm::vec4(0.0f),
                cache.framebuffer)) {
            return false;
        }
    }

    cache.revision = runtime.tiled_runtime->revision();
    cache.tile_count = runtime.tiled_runtime->tileCount();
    cache.tile_coord_hash = runtime.tiled_runtime->tileCoordHash();
    cache.layer_id = layer_id;
    cache.drawing_id = drawing_id;
    cache.runtime_identity = runtime_identity;
    cache.valid = true;
    return true;
}

} // namespace

RasterLayerSourceResolver::RasterLayerSourceResolver(
    LayerCompositePass* layer_composite_pass)
    : m_layer_composite_pass(layer_composite_pass) {}

bool RasterLayerSourceResolver::resolveLayer(
    const Composition& composition,
    const Layer& layer,
    const RasterLayerRuntimeLookup& runtime_lookup,
    FrameTime frame,
    RasterLayerSourceResult* out_source) const {
    if (!out_source) {
        return false;
    }

    const RasterLayer* canonical = raster_content(layer);
    if (!canonical) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        *out_source = RasterLayerSourceResult{};
        return true;
    }
    if (canonical->width == 0u || canonical->height == 0u) {
        return false;
    }

    LayerCompositeState state;
    if (!buildLayerCompositeStateForPayload(layer, composition, &state)) {
        return false;
    }

    RasterLayerSourceResult result;
    result.layer = &layer;
    result.identity.composition_id = composition.id;
    result.identity.layer_id = layer.id;
    result.identity.frame_index = frame.frame_index;
    result.composite_state = state;
    collect_onion_drawings(
        composition,
        layer,
        composition.onion_skin,
        frame,
        &result.previous_onion_drawings,
        &result.next_onion_drawings);

    DrawingId current_drawing_id = kInvalidDrawingId;
    if (!resolve_raster_drawing_for_frame(*canonical, frame, &current_drawing_id) ||
        current_drawing_id == kInvalidDrawingId) {
        *out_source = std::move(result);
        return true;
    }

    const RasterLayerRuntimeState* runtime =
        runtime_lookup.find(composition.id, layer.id, current_drawing_id);
    if (!runtime) {
        return false;
    }
    const bool has_tiled_source = has_tiled_runtime_source(*runtime);
    const bool has_paint_source =
        runtime->paint_workspace && runtime->paint_workspace->isValid();
    if (!has_tiled_source && !has_paint_source) {
        *out_source = std::move(result);
        return true;
    }
    if (runtime->width != state.source_width || runtime->height != state.source_height) {
        return false;
    }

    result.runtime_state = runtime;
    result.identity.drawing_id = current_drawing_id;
    *out_source = std::move(result);
    return true;
}

bool RasterLayerSourceResolver::resolveCurrentFramebuffer(
    std::size_t render_depth,
    const RasterLayerSourceResult& source,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    if (!source.runtime_state) {
        if (out_source_framebuffer) {
            *out_source_framebuffer = nullptr;
        }
        return true;
    }
    return resolveRuntimeFramebuffer(
        render_depth,
        *source.runtime_state,
        source.identity.layer_id,
        source.identity.drawing_id,
        allow_invalid_workspace_source,
        out_source_framebuffer);
}

bool RasterLayerSourceResolver::resolveDrawingFramebuffer(
    std::size_t render_depth,
    const RasterLayerRuntimeLookup& runtime_lookup,
    std::uint32_t composition_id,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    const RasterLayerRuntimeState* runtime =
        runtime_lookup.find(composition_id, layer_id, drawing_id);
    if (!runtime) {
        if (out_source_framebuffer) {
            *out_source_framebuffer = nullptr;
        }
        return true;
    }
    return resolveRuntimeFramebuffer(
        render_depth,
        *runtime,
        layer_id,
        drawing_id,
        allow_invalid_workspace_source,
        out_source_framebuffer);
}

bool RasterLayerSourceResolver::resolveRuntimeFramebuffer(
    std::size_t render_depth,
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    bool allow_invalid_workspace_source,
    const Framebuffer** out_source_framebuffer) {
    if (!out_source_framebuffer) {
        return false;
    }
    *out_source_framebuffer = nullptr;

    const Framebuffer* workspace_source = nullptr;
    const WorkspaceFramebufferStatus live_workspace_status =
        resolve_workspace_framebuffer_source(runtime, false, &workspace_source);
    if (live_workspace_status == WorkspaceFramebufferStatus::kReady) {
        *out_source_framebuffer = workspace_source;
        return true;
    }
    if (live_workspace_status == WorkspaceFramebufferStatus::kInvalid) {
        return allow_invalid_workspace_source;
    }

    if (has_tiled_runtime_source(runtime)) {
        if (!m_layer_composite_pass) {
            return false;
        }
        TiledLayerSourceCache* tiled_layer_source = ensure_tiled_layer_source_cache(
            m_tiled_layer_source_by_depth,
            render_depth,
            runtime);
        if (!tiled_layer_source ||
            !assemble_tiled_layer_source(
                *m_layer_composite_pass,
                runtime,
                layer_id,
                drawing_id,
                *tiled_layer_source)) {
            return false;
        }
        *out_source_framebuffer = &tiled_layer_source->framebuffer;
        return true;
    }

    const WorkspaceFramebufferStatus fallback_workspace_status =
        resolve_workspace_framebuffer_source(runtime, true, &workspace_source);
    if (fallback_workspace_status == WorkspaceFramebufferStatus::kReady) {
        *out_source_framebuffer = workspace_source;
        return true;
    }
    return fallback_workspace_status != WorkspaceFramebufferStatus::kInvalid ||
           allow_invalid_workspace_source;
}

void RasterLayerSourceResolver::shutdown() {
    for (TiledLayerSourceCache& cache : m_tiled_layer_source_by_depth) {
        cache.framebuffer.destroy();
        cache.layer_id = 0u;
        cache.drawing_id = kInvalidDrawingId;
        cache.runtime_identity = nullptr;
        cache.revision = 0u;
        cache.tile_count = 0u;
        cache.tile_coord_hash = 0u;
        cache.valid = false;
    }
    m_tiled_layer_source_by_depth.clear();
}

LayerCompositeState RasterLayerSourceResolver::compositeStateForFramebuffer(
    LayerCompositeState state,
    const Framebuffer& source_framebuffer) {
    state.source_origin = glm::vec2(0.0f);
    state.source_texture_width = static_cast<std::uint32_t>(source_framebuffer.getWidth());
    state.source_texture_height = static_cast<std::uint32_t>(source_framebuffer.getHeight());
    return state;
}

} // namespace AnimationAPP
