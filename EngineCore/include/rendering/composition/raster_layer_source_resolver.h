#pragma once

#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct RasterLayerSourceIdentity {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::int64_t frame_index = 0;
    DrawingId drawing_id = kInvalidDrawingId;
};

struct RasterLayerSourceResult {
    const Layer* layer = nullptr;
    const RasterLayerRuntimeState* runtime_state = nullptr;
    RasterLayerSourceIdentity identity;
    LayerCompositeState composite_state;
    std::vector<DrawingId> previous_onion_drawings;
    std::vector<DrawingId> next_onion_drawings;
};

class RasterLayerSourceResolver {
public:
    struct TiledLayerSourceCache {
        Framebuffer framebuffer;
        std::uint32_t layer_id = 0u;
        DrawingId drawing_id = kInvalidDrawingId;
        const void* runtime_identity = nullptr;
        std::uint64_t revision = 0u;
        std::size_t tile_count = 0u;
        std::uint64_t tile_coord_hash = 0u;
        bool valid = false;
    };

    explicit RasterLayerSourceResolver(LayerCompositePass* layer_composite_pass);

    bool resolveLayer(
        const Composition& composition,
        const Layer& layer,
        const RasterLayerRuntimeLookup& runtime_lookup,
        FrameTime frame,
        RasterLayerSourceResult* out_source) const;
    bool resolveCurrentFramebuffer(
        std::size_t render_depth,
        const RasterLayerSourceResult& source,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);
    bool resolveDrawingFramebuffer(
        std::size_t render_depth,
        const RasterLayerRuntimeLookup& runtime_lookup,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);

    void shutdown();

    static LayerCompositeState compositeStateForFramebuffer(
        LayerCompositeState state,
        const Framebuffer& source_framebuffer);

private:
    bool resolveRuntimeFramebuffer(
        std::size_t render_depth,
        const RasterLayerRuntimeState& runtime,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    std::vector<TiledLayerSourceCache> m_tiled_layer_source_by_depth;
};

} // namespace AnimationAPP
