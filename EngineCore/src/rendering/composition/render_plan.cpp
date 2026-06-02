#include "rendering/composition/render_plan.h"

#include <cstdio>

namespace AnimationAPP {

namespace {

const char* node_kind_name(RenderNodeKind kind) {
    switch (kind) {
    case RenderNodeKind::RenderLayer:
        return "RenderLayer";
    case RenderNodeKind::ApplyMask:
        return "ApplyMask";
    case RenderNodeKind::ApplyEffects:
        return "ApplyEffects";
    case RenderNodeKind::ApplyAdjustments:
        return "ApplyAdjustments";
    case RenderNodeKind::CompositeItem:
        return "CompositeItem";
    }
    return "Unknown";
}

const char* layer_kind_name(LayerKind kind) {
    switch (kind) {
    case LayerKind::Raster:
        return "Raster";
    case LayerKind::Image:
        return "Image";
    case LayerKind::Video:
        return "Video";
    case LayerKind::Text:
        return "Text";
    case LayerKind::Shape:
        return "Shape";
    case LayerKind::Adjustment:
        return "Adjustment";
    case LayerKind::Audio:
        return "Audio";
    case LayerKind::Composition:
        return "Composition";
    }
    return "Unknown";
}

const char* output_placement_name(LayerRenderOutputPlacement placement) {
    switch (placement) {
    case LayerRenderOutputPlacement::LayerContent:
        return "LayerContent";
    case LayerRenderOutputPlacement::OverlayBeforeLayer:
        return "OverlayBeforeLayer";
    case LayerRenderOutputPlacement::OverlayAfterLayer:
        return "OverlayAfterLayer";
    }
    return "Unknown";
}

void format_node_line(
    char* out,
    std::size_t out_size,
    std::size_t index,
    const RenderNode& node) {
    std::snprintf(
        out,
        out_size,
        "\n  [%zu] kind=%s comp=%u layer=%u layer_index=%zu layer_kind=%s placement=%s src_tex=%u src_fbo=%u src=%ux%u dst_fbo=%u dst=%ux%u cached=%u preserve=%u",
        index,
        node_kind_name(node.kind),
        node.composition_id,
        node.layer_id,
        node.layer_index,
        layer_kind_name(node.layer_kind),
        output_placement_name(node.output_placement),
        node.fb_metadata.source_texture_id,
        node.fb_metadata.source_fbo_id,
        node.fb_metadata.source_width,
        node.fb_metadata.source_height,
        node.fb_metadata.target_fbo_id,
        node.fb_metadata.target_width,
        node.fb_metadata.target_height,
        node.from_cache ? 1u : 0u,
        node.preserve_output_target ? 1u : 0u);
}

} // namespace

std::string RenderPlan::debugDump() const {
    return base::debugDump("RenderPlan", &node_kind_name, &format_node_line);
}

} // namespace AnimationAPP
