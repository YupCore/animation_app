#pragma once

#include "project/frame_time.h"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace AnimationAPP {

struct ProjectDocument;
struct Composition;
struct Layer;
struct LayerRenderOutput;
class Framebuffer;
class FrameCache;
class CompositionLayerSourceResolver;
class LayerPostProcessor;

class CompositionLayerRenderer {
public:
    using ChildRenderFn = std::function<bool(
        const Composition& child_composition,
        Framebuffer& output_target,
        const Framebuffer** out_final_output)>;

    struct Request {
        const ProjectDocument* document = nullptr;
        const Composition* parent_composition = nullptr;
        const Layer* layer = nullptr;
        FrameTime frame;
        std::size_t recursion_depth = 0u;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
        ChildRenderFn render_child;
    };

    explicit CompositionLayerRenderer(
        CompositionLayerSourceResolver* source_resolver,
        LayerPostProcessor* post_processor);

    bool renderLayer(
        const Request& request,
        LayerRenderOutput* out_output);

private:
    CompositionLayerSourceResolver* m_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
};

} // namespace AnimationAPP
