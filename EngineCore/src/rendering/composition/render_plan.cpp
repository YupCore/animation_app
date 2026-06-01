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
    case RenderNodeKind::CompositeItem:
        return "CompositeItem";
    case RenderNodeKind::Present:
        return "Present";
    case RenderNodeKind::Readback:
        return "Readback";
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

} // namespace

void RenderPlan::clear(const RenderPlanInfo& info) {
    m_info = info;
    m_nodes.clear();
}

RenderNode& RenderPlan::append(RenderNodeKind kind) {
    RenderNode node;
    node.kind = kind;
    m_nodes.push_back(node);
    return m_nodes.back();
}

std::string RenderPlan::debugDump() const {
    char header[256];
    std::snprintf(
        header,
        sizeof(header),
        "RenderPlan comp=%u frame=%lld output=%ux%u nodes=%zu",
        m_info.composition_id,
        static_cast<long long>(m_info.frame_index),
        m_info.output_width,
        m_info.output_height,
        m_nodes.size());
    std::string dump(header);
    for (std::size_t i = 0u; i < m_nodes.size(); ++i) {
        const RenderNode& node = m_nodes[i];
        char line[512];
        std::snprintf(
            line,
            sizeof(line),
            "\n  [%zu] kind=%s comp=%u layer=%u layer_index=%zu layer_kind=%s placement=%s mask=%u effects=%u onion=%u src_tex=%u src_fbo=%u src=%ux%u dst_fbo=%u dst=%ux%u preserve=%u",
            i,
            node_kind_name(node.kind),
            node.composition_id,
            node.layer_id,
            node.layer_index,
            layer_kind_name(node.layer_kind),
            output_placement_name(node.output_placement),
            node.include_mask_step ? 1u : 0u,
            node.include_effect_step ? 1u : 0u,
            node.include_onion_skin ? 1u : 0u,
            node.source_texture_id,
            node.source_fbo_id,
            node.source_width,
            node.source_height,
            node.target_fbo_id,
            node.target_width,
            node.target_height,
            node.preserve_output_target ? 1u : 0u);
        dump += line;
    }
    return dump;
}

} // namespace AnimationAPP
