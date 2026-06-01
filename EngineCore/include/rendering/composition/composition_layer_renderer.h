#pragma once

#include "project/frame_time.h"
#include "rendering/layer_render_output.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct ProjectDocument;
struct Composition;
struct Layer;
struct RasterLayerRuntimeLookup;
class Framebuffer;
class FrameCache;
class CompositionLayerSourceResolver;
class LayerPostProcessor;

struct CompositionChildRenderRequest {
    const ProjectDocument* document = nullptr;
    const Composition* composition = nullptr;
    const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
    FrameCache* cache = nullptr;
    std::uint32_t quality_tier = 0u;
    FrameTime frame;
    std::size_t layer_end_exclusive = 0u;
    bool include_onion_skin = false;
    bool preserve_output_target = true;
    std::vector<std::uint32_t>* recursion_stack = nullptr;
};

class CompositionChildRenderExecutor {
public:
    virtual ~CompositionChildRenderExecutor() = default;

    virtual bool renderChildComposition(
        const CompositionChildRenderRequest& request,
        Framebuffer& output_target,
        const Framebuffer** out_final_output) = 0;
};

class CompositionLayerRenderer {
public:
    struct Request {
        const ProjectDocument* document = nullptr;
        const Composition* parent_composition = nullptr;
        const Layer* layer = nullptr;
        FrameTime frame;
        std::size_t recursion_depth = 0u;
        const RasterLayerRuntimeLookup* runtime_lookup = nullptr;
        FrameCache* cache = nullptr;
        std::uint32_t quality_tier = 0u;
        std::vector<std::uint32_t>* recursion_stack = nullptr;
        CompositionChildRenderExecutor* child_executor = nullptr;
    };

    explicit CompositionLayerRenderer(
        CompositionLayerSourceResolver* source_resolver,
        LayerPostProcessor* post_processor);

    bool renderLayer(
        const Request& request,
        LayerRenderOutput* out_output,
        std::vector<LayerStepResult>* out_steps);

private:
    CompositionLayerSourceResolver* m_source_resolver = nullptr;
    LayerPostProcessor* m_post_processor = nullptr;
};

} // namespace AnimationAPP
