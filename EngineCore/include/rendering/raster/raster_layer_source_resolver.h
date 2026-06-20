#pragma once

#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "gpu/framebuffer.h"
#include "rendering/raster/raster_layer_runtime.h"
#include "rendering/raster/tiled_layer_assembler.h"
#include "rendering/visual_transform.h"

#include <cstddef>
#include <cstdint>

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
    LayerRenderTransform render_transform;
};

class RasterLayerSourceResolver {
public:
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
        std::uint32_t quality_tier,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);
    bool resolveDrawingFramebuffer(
        std::size_t render_depth,
        const RasterLayerRuntimeLookup& runtime_lookup,
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::uint32_t quality_tier,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);

    void shutdown();

private:
    bool resolveRuntimeFramebuffer(
        std::size_t render_depth,
        const RasterLayerRuntimeState& runtime,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::uint32_t quality_tier,
        bool allow_invalid_workspace_source,
        const Framebuffer** out_source_framebuffer);

    TiledLayerAssembler m_tiled_layer_assembler;
};

} // namespace AnimationAPP
