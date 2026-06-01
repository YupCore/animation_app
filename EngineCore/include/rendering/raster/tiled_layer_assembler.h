#pragma once

#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/raster/raster_layer_runtime.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

namespace AnimationAPP {

struct TiledLayerSourceKey {
    std::uint32_t layer_id = 0u;
    DrawingId drawing_id = kInvalidDrawingId;
    std::uint64_t runtime_instance_id = 0u;
    std::uint64_t revision = 0u;
    std::size_t tile_count = 0u;
    std::uint64_t tile_coord_hash = 0u;
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
};

struct TiledLayerAssemblyStamp {
    TiledLayerSourceKey source_key;
};

struct TiledLayerAssemblySlot {
    std::size_t render_depth = 0u;
    Framebuffer target;
    std::optional<TiledLayerAssemblyStamp> assembled_source;
};

class TiledLayerAssembler {
public:
    explicit TiledLayerAssembler(LayerCompositePass* layer_composite_pass);

    bool assembleSource(
        std::size_t render_depth,
        const RasterLayerRuntimeState& runtime,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        const Framebuffer** out_source_framebuffer);

    void shutdown();

private:
    TiledLayerAssemblySlot* ensureAssemblySlot(
        std::size_t render_depth,
        const TiledLayerSourceKey& source_key,
        std::uint32_t width,
        std::uint32_t height);

    LayerCompositePass* m_layer_composite_pass = nullptr;
    std::deque<TiledLayerAssemblySlot> m_assembly_slots;
};

} // namespace AnimationAPP
