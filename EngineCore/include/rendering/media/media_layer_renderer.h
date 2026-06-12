#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct Composition;
struct Layer;
struct MediaLayerSourceResult;
class FrameCache;
class Framebuffer;
class LayerPostProcessor;
class MediaSourceResolver;

class MediaLayerRenderer {
public:
    struct Request {
        const Composition* composition = nullptr;
        const Layer* layer = nullptr;
        FrameTime frame;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
    };

    explicit MediaLayerRenderer(
        MediaSourceResolver* source_resolver,
        LayerPostProcessor* post_processor);

    bool renderLayer(
        const Request& request,
        std::vector<LayerStepResult>* out_items);

private:
    bool buildLayerOutput(
        const MediaLayerSourceResult& source,
        const Framebuffer& source_framebuffer,
        FrameTime frame,
        FrameCache* cache,
        std::uint32_t quality_tier,
        std::vector<LayerStepResult>* out_items) const;

    MediaSourceResolver* m_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
};

} // namespace AnimationAPP
