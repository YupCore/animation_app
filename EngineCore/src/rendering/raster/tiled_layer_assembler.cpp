#include "rendering/raster/tiled_layer_assembler.h"

#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/raster/tiled_raster_runtime.h"

namespace AnimationAPP {

namespace {

LayerRenderTransform state_for_source_tile(
    std::uint32_t layer_id,
    std::uint32_t layer_width,
    std::uint32_t layer_height,
    RasterTileCoord coord) {
    const RasterIntRect bounds = raster_tile_bounds(
        coord,
        static_cast<int>(layer_width),
        static_cast<int>(layer_height));
    LayerRenderTransform state;
    state.layer_id = layer_id;
    state.opacity = 1.0f;
    state.composition_to_local = glm::mat3(1.0f);
    state.local_to_composition = glm::mat3(1.0f);
    state.source_geometry.full_local_rect = RasterIntRect{
        0,
        0,
        static_cast<int>(layer_width),
        static_cast<int>(layer_height),
    };
    state.source_geometry.visible_local_rect = state.source_geometry.full_local_rect;
    state.source_geometry.sample_local_rect = bounds;
    state.source_geometry.texture_width = static_cast<std::uint32_t>(bounds.width);
    state.source_geometry.texture_height = static_cast<std::uint32_t>(bounds.height);
    state.source_geometry.has_visible_content = true;
    return state;
}

TiledLayerSourceKey make_source_key(
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id) {
    TiledLayerSourceKey key;
    key.layer_id = layer_id;
    key.drawing_id = drawing_id;
    key.width = runtime.width;
    key.height = runtime.height;

    if (runtime.tiled_runtime) {
        key.runtime_instance_id = runtime.tiled_runtime->instanceId();
        key.revision = runtime.tiled_runtime->revision();
        key.tile_count = runtime.tiled_runtime->tileCount();
        key.tile_coord_hash = runtime.tiled_runtime->tileCoordHash();
    }
    return key;
}

bool requires_full_rebuild(
    const std::optional<TiledLayerAssemblyStamp>& previous,
    const TiledLayerSourceKey& next) {
    if (!previous.has_value()) {
        return true;
    }

    const TiledLayerSourceKey& current = previous->source_key;
    return current.layer_id != next.layer_id ||
           current.drawing_id != next.drawing_id ||
           current.runtime_instance_id != next.runtime_instance_id ||
           current.tile_count != next.tile_count ||
           current.tile_coord_hash != next.tile_coord_hash ||
           current.width != next.width ||
           current.height != next.height ||
           current.revision > next.revision;
}

} // namespace

TiledLayerAssembler::TiledLayerAssembler(LayerCompositePass* layer_composite_pass)
    : m_layer_composite_pass(layer_composite_pass) {}

bool TiledLayerAssembler::assembleSource(
    std::size_t render_depth,
    const RasterLayerRuntimeState& runtime,
    std::uint32_t layer_id,
    DrawingId drawing_id,
    const Framebuffer** out_source_framebuffer) {
    if (!out_source_framebuffer) {
        return false;
    }
    *out_source_framebuffer = nullptr;

    if (!m_layer_composite_pass ||
        !runtime.tiled_runtime ||
        !runtime.tiled_runtime->isInitialized() ||
        runtime.width == 0u ||
        runtime.height == 0u) {
        return false;
    }

    const TiledLayerSourceKey next_key = make_source_key(runtime, layer_id, drawing_id);
    TiledLayerAssemblySlot* slot =
        ensureAssemblySlot(render_depth, next_key, runtime.width, runtime.height);
    if (!slot || !slot->target.isValid()) {
        return false;
    }

    const bool full_rebuild = requires_full_rebuild(slot->assembled_source, next_key);
    if (full_rebuild) {
        m_layer_composite_pass->beginCompositionTarget(slot->target, glm::vec4(0.0f));
    } else if (slot->assembled_source->source_key.revision == next_key.revision) {
        *out_source_framebuffer = &slot->target;
        return true;
    }

    for (const RasterTileRuntime& tile : runtime.tiled_runtime->tiles()) {
        const std::uint64_t previous_revision =
            slot->assembled_source.has_value()
                ? slot->assembled_source->source_key.revision
                : 0u;
        if (!full_rebuild && tile.revision <= previous_revision) {
            continue;
        }

        RasterIntRect dirty_rect;
        if (!full_rebuild &&
            (!runtime.tiled_runtime->dirtyRectSince(tile, previous_revision, &dirty_rect) ||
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

        LayerRenderTransform draw_state = state_for_source_tile(
            layer_id,
            runtime.width,
            runtime.height,
            tile.coord);
        if (!full_rebuild) {
            draw_state.source_geometry.clip_local_rect = dirty_rect;
        }
        if (!m_layer_composite_pass->compositeRasterLayerOverColor(
                draw_state,
                tile_texture_id,
                glm::vec4(0.0f),
                slot->target)) {
            return false;
        }
    }

    slot->assembled_source = TiledLayerAssemblyStamp{next_key};
    *out_source_framebuffer = &slot->target;
    return true;
}

void TiledLayerAssembler::shutdown() {
    for (TiledLayerAssemblySlot& slot : m_assembly_slots) {
        slot.target.destroy();
        slot.assembled_source.reset();
    }
    m_assembly_slots.clear();
}

TiledLayerAssemblySlot* TiledLayerAssembler::ensureAssemblySlot(
    std::size_t render_depth,
    const TiledLayerSourceKey& source_key,
    std::uint32_t width,
    std::uint32_t height) {
    if (width == 0u || height == 0u) {
        return nullptr;
    }
    auto matches_source = [&](const TiledLayerAssemblySlot& slot) {
        if (slot.render_depth != render_depth || !slot.assembled_source.has_value()) {
            return false;
        }
        const TiledLayerSourceKey& current = slot.assembled_source->source_key;
        return current.layer_id == source_key.layer_id &&
               current.drawing_id == source_key.drawing_id &&
               current.width == source_key.width &&
               current.height == source_key.height;
    };

    TiledLayerAssemblySlot* selected = nullptr;
    for (TiledLayerAssemblySlot& slot : m_assembly_slots) {
        if (matches_source(slot)) {
            selected = &slot;
            break;
        }
    }
    if (!selected) {
        m_assembly_slots.push_back(TiledLayerAssemblySlot{});
        selected = &m_assembly_slots.back();
        selected->render_depth = render_depth;
    }

    const bool size_changed =
        !selected->target.isValid() ||
        selected->target.getWidth() != static_cast<int>(width) ||
        selected->target.getHeight() != static_cast<int>(height);
    if (!ensure_framebuffer_target(
            selected->target,
            "TiledLayerSource",
            make_linear_canvas_desc(static_cast<int>(width), static_cast<int>(height)))) {
        return nullptr;
    }
    if (size_changed) {
        selected->assembled_source.reset();
    }
    return selected;
}

} // namespace AnimationAPP
