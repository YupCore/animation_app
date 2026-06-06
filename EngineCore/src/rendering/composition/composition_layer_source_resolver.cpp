#include "rendering/composition/composition_layer_source_resolver.h"

#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/visual_transform.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace AnimationAPP {

namespace {

bool build_composition_layer_composite_state(
    const Layer& layer,
    const Composition& parent,
    const Composition& source,
    FrameTime frame,
    LayerRenderTransform* out_state) {
    if (!out_state || layer.kind != LayerKind::Composition) {
        return false;
    }
    if (source.width == 0u || source.height == 0u) {
        return false;
    }
    return build_layer_render_transform(
        parent,
        layer,
        frame,
        TransformTargetKind::Layer,
        0u,
        ResolvedSourceGeometry{
            RasterIntRect{
                0,
                0,
                static_cast<int>(source.width),
                static_cast<int>(source.height),
            },
            RasterIntRect{
                0,
                0,
                static_cast<int>(source.width),
                static_cast<int>(source.height),
            },
            RasterIntRect{
                0,
                0,
                static_cast<int>(source.width),
                static_cast<int>(source.height),
            },
            RasterIntRect{0, 0, 0, 0},
            source.width,
            source.height,
            source.render_revision,
            true,
        },
        out_state);
}

Framebuffer* ensure_depth_framebuffer(
    std::vector<Framebuffer>& targets,
    std::size_t depth,
    const char* label,
    const FramebufferDesc& desc) {
    if (depth >= targets.size()) {
        targets.resize(depth + 1u);
    }
    Framebuffer& target = targets[depth];
    if (!ensure_framebuffer_target(target, label, desc)) {
        return nullptr;
    }
    return &target;
}

} // namespace

bool CompositionLayerSourceResolver::resolveLayer(
    const ProjectDocument& document,
    const Composition& parent,
    const Layer& layer,
    FrameTime frame,
    CompositionLayerSourceResult* out_source) const {
    if (!out_source) {
        return false;
    }
    if (layer.kind != LayerKind::Composition) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        *out_source = CompositionLayerSourceResult{};
        return true;
    }

    const CompositionLayerContent* content = composition_content(layer);
    if (!content) {
        return false;
    }

    const Composition* source_composition =
        find_composition_by_id(document, content->source_composition_id);
    if (!source_composition) {
        return false;
    }

    CompositionLayerSourceResult result;
    result.layer = &layer;
    result.parent_composition_id = parent.id;
    result.source_composition = source_composition;
    if (!build_composition_layer_composite_state(
            layer,
            parent,
            *source_composition,
            frame,
            &result.composite_state)) {
        return false;
    }

    *out_source = std::move(result);
    return true;
}

Framebuffer* CompositionLayerSourceResolver::acquireRenderTarget(
    std::size_t recursion_depth,
    const Composition& source_composition) {
    return ensure_depth_framebuffer(
        m_output_by_depth,
        recursion_depth,
        "CompositionLayerOutput",
        make_composition_output_desc(
            static_cast<int>(source_composition.width),
            static_cast<int>(source_composition.height)));
}

void CompositionLayerSourceResolver::reserveDepth(std::size_t depth_count) {
    m_output_by_depth.reserve(depth_count);
}

void CompositionLayerSourceResolver::shutdown() {
    for (Framebuffer& target : m_output_by_depth) {
        target.destroy();
    }
    m_output_by_depth.clear();
}

} // namespace AnimationAPP
