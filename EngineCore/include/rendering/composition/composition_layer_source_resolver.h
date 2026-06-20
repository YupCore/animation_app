#pragma once

#include "project/composition_time_mapping.h"
#include "project/project_document.h"
#include "rendering/composition/layer_composite_pass.h"
#include "gpu/framebuffer.h"
#include "rendering/visual_transform.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace AnimationAPP {

struct CompositionLayerSourceResult {
    const Layer* layer = nullptr;
    std::uint32_t parent_composition_id = 0u;
    const Composition* source_composition = nullptr;
    FrameTime source_frame;
    LayerRenderTransform render_transform;
};

class CompositionLayerSourceResolver {
public:
    bool resolveLayer(
        const ProjectDocument& document,
        const Composition& parent,
        const Layer& layer,
        FrameTime frame,
        CompositionLayerSourceResult* out_source) const;
    Framebuffer* acquireRenderTarget(
        std::size_t recursion_depth,
        const Composition& source_composition,
        std::uint32_t quality_tier);
    void reserveDepth(std::size_t depth_count);

    void shutdown();

private:
    std::vector<Framebuffer> m_output_by_depth;
};

} // namespace AnimationAPP
