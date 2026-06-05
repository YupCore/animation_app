#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"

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
        std::vector<LayerRenderOutput>* out_outputs,
        std::vector<LayerStepResult>* out_steps);

private:
    bool buildLayerOutput(
        const RasterLayerSourceResult& source,
        const Framebuffer& source_framebuffer,
        FrameTime frame,
        FrameCache* cache,
        std::uint32_t quality_tier,
        LayerRenderOutput* out_output,
        std::vector<LayerStepResult>* out_steps) const;
    bool buildOverlayOutput(
        const Composition& composition,
        const RasterLayerSourceResult& source,
        const LayerOverlayInsert& overlay,
        const RasterLayerRuntimeLookup& runtime_lookup,
        std::size_t render_depth,
        LayerRenderOutput* out_output) const;

    RasterLayerSourceResolver* m_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
    OverlayPlanner* m_overlay_planner = nullptr;
};

} // namespace AnimationAPP
