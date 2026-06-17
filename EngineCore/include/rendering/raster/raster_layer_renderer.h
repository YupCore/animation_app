#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"
#include "rendering/overlays/overlay_planner.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct Composition;
struct Layer;
struct RasterLayerRuntimeLookup;
struct RasterLayerSourceResult;
struct LayerOverlayInsert;
class Framebuffer;
class FrameCache;
class RasterLayerSourceResolver;
class LayerPostProcessor;
class OverlayPlanner;

class RasterLayerRenderer {
public:
    struct Request {
        const Composition* composition = nullptr;
        const Layer* layer = nullptr;
        const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
        FrameTime frame;
        std::size_t render_depth = 0u;
        bool include_onion_skin = true;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
    };

    explicit RasterLayerRenderer(
        RasterLayerSourceResolver* source_resolver,
        LayerPostProcessor* post_processor,
        OverlayPlanner* overlay_planner);

    bool renderLayer(
        const Request& request,
        std::vector<LayerStepResult>* out_items);

private:
    bool buildOverlayOutput(
        const Composition& composition,
        const RasterLayerSourceResult& source,
        const LayerOverlayInsert& overlay,
        const RasterLayerRuntimeLookup& runtime_lookup,
        std::size_t render_depth,
        std::vector<LayerStepResult>* out_items) const;

    RasterLayerSourceResolver* m_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
    OverlayPlanner* m_overlay_planner = nullptr;
    RasterLayerOverlayPlan m_cached_overlay_plan;
    std::uint32_t m_plan_cache_composition_id = 0u;
    std::uint32_t m_plan_cache_layer_id = 0u;
    std::uint32_t m_plan_cache_active_layer_id = 0u;
    std::uint32_t m_plan_cache_duration_frames = 0u;
    std::int64_t m_plan_cache_frame_index = 0;
    std::uint64_t m_plan_cache_layer_content_revision = 0u;
    std::uint64_t m_plan_cache_onion_skin_revision = 0u;
    bool m_plan_cache_include_onion_skin = false;
    bool m_plan_cache_valid = false;
};

} // namespace AnimationAPP
