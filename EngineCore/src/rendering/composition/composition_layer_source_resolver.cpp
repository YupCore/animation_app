#include "rendering/composition/composition_layer_source_resolver.h"

#include "rendering/raster/raster_proxy_level.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/visual_transform.h"

#include <utility>

namespace AnimationAPP {

namespace {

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
    FrameTime source_frame;
    if (!map_composition_layer_frame_time(
            parent,
            layer,
            *source_composition,
            frame,
            &source_frame) ||
        source_frame.frame_index < 0 ||
        source_frame.frame_index >=
            static_cast<std::int64_t>(source_composition->duration_frames)) {
        *out_source = CompositionLayerSourceResult{};
        return true;
    }

    CompositionLayerSourceResult result;
    result.layer = &layer;
    result.parent_composition_id = parent.id;
    result.source_composition = source_composition;
    result.source_frame = source_frame;
    if (!build_composition_layer_render_transform(
            parent,
            layer,
            *source_composition,
            frame,
            &result.render_transform)) {
        return false;
    }

    *out_source = std::move(result);
    return true;
}

Framebuffer* CompositionLayerSourceResolver::acquireRenderTarget(
    std::size_t recursion_depth,
    const Composition& source_composition,
    std::uint32_t quality_tier) {
    const RasterProxyLevel proxy_level =
        raster_proxy_level_from_quality_tier(quality_tier);
    const int target_width = static_cast<int>(raster_proxy_dimension(
        source_composition.width,
        proxy_level));
    const int target_height = static_cast<int>(raster_proxy_dimension(
        source_composition.height,
        proxy_level));
    return ensure_depth_framebuffer(
        m_output_by_depth,
        recursion_depth,
        "CompositionLayerOutput",
        make_composition_output_desc(
            target_width,
            target_height));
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
