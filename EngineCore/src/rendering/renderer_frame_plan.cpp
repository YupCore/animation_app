#include "rendering/renderer_frame_plan.h"

#include <cstdio>

namespace AnimationAPP {

namespace {

const char* node_kind_name(const RendererFrameNodeKind kind) {
    switch (kind) {
    case RendererFrameNodeKind::PresentComposition:
        return "PresentComposition";
    case RendererFrameNodeKind::RenderOverlay:
        return "RenderOverlay";
    case RendererFrameNodeKind::ReadbackOutput:
        return "ReadbackOutput";
    }
    return "Unknown";
}

void format_node_line(
    char* out,
    std::size_t out_size,
    std::size_t index,
    const RendererFrameNode& node) {
    std::snprintf(
        out,
        out_size,
        "\n  [%zu] kind=%s comp=%u src_tex=%u src_fbo=%u src=%ux%u dst_fbo=%u dst=%ux%u stride=%d",
        index,
        node_kind_name(node.kind),
        node.composition_id,
        node.fb_metadata.source_texture_id,
        node.fb_metadata.source_fbo_id,
        node.fb_metadata.source_width,
        node.fb_metadata.source_height,
        node.fb_metadata.target_fbo_id,
        node.fb_metadata.target_width,
        node.fb_metadata.target_height,
        node.readback_stride);
}

} // namespace

std::string RendererFramePlan::debugDump() const {
    return base::debugDump("RendererFramePlan", &node_kind_name, &format_node_line);
}

std::string RendererFrameTrace::debugDump(const RendererFramePlan& plan) const {
    char header[256];
    std::snprintf(
        header,
        sizeof(header),
        "RendererFrameTrace plan_nodes=%zu trace_nodes=%zu",
        plan.nodes().size(),
        m_executed.size());
    std::string dump(header);
    for (std::size_t i = 0u; i < plan.nodes().size(); ++i) {
        const RendererFrameNode& node = plan.nodes()[i];
        char line[512];
        std::snprintf(
            line,
            sizeof(line),
            "\n  [%zu] kind=%s comp=%u executed=%u",
            i,
            node_kind_name(node.kind),
            node.composition_id,
            wasExecuted(i) ? 1u : 0u);
        dump += line;
    }
    return dump;
}

} // namespace AnimationAPP
