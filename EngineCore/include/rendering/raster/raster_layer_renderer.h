#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"

#include <cstddef>
#include <vector>

namespace AnimationAPP {

struct Composition;
struct Layer;
struct RasterLayerRuntimeLookup;
struct RasterLayerSourceResult;
struct LayerOverlayInsert;
class Framebuffer;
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
    };

    explicit RasterLayerRenderer(
        RasterLayerSourceResolver* source_resolver,
        LayerPostProcessor* post_processor,
        OverlayPlanner* overlay_planner);

    bool renderLayer(
        const Request& request,
        std::vector<LayerRenderOutput>* out_outputs);

private:
    bool buildLayerOutput(
        const RasterLayerSourceResult& source,
        const Framebuffer& source_framebuffer,
        LayerRenderOutput* out_output) const;
    bool buildOverlayOutput(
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
