#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct Composition;
struct Layer;
struct MediaLayerSourceResult;
struct RasterLayerRuntimeLookup;
class FrameCache;
class Framebuffer;
class LayerPostProcessor;
class MediaSourceResolver;
class RasterLayerSourceResolver;

class MediaLayerRenderer {
public:
    struct Request {
        const Composition* composition = nullptr;
        const Layer* layer = nullptr;
        const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
        FrameTime frame;
        std::size_t render_depth = 0u;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
    };

    explicit MediaLayerRenderer(
        MediaSourceResolver* source_resolver,
        RasterLayerSourceResolver* raster_source_resolver,
        LayerPostProcessor* post_processor);

    bool renderLayer(
        const Request& request,
        std::vector<LayerStepResult>* out_items);

private:
    MediaSourceResolver* m_source_resolver = nullptr;
    RasterLayerSourceResolver* m_raster_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
};

} // namespace AnimationAPP
