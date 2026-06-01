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

} // namespace

void RendererFramePlan::clear(const RendererFramePlanInfo& info) {
    m_info = info;
    m_nodes.clear();
}

RendererFrameNode& RendererFramePlan::append(const RendererFrameNodeKind kind) {
    RendererFrameNode node;
    node.kind = kind;
    m_nodes.push_back(node);
    return m_nodes.back();
}

std::string RendererFramePlan::debugDump() const {
    char header[256];
    std::snprintf(
        header,
        sizeof(header),
        "RendererFramePlan comp=%u frame=%lld output=%ux%u nodes=%zu",
        m_info.composition_id,
        static_cast<long long>(m_info.frame_index),
        m_info.output_width,
        m_info.output_height,
        m_nodes.size());
    std::string dump(header);
    for (std::size_t i = 0u; i < m_nodes.size(); ++i) {
        const RendererFrameNode& node = m_nodes[i];
        char line[512];
        std::snprintf(
            line,
            sizeof(line),
            "\n  [%zu] kind=%s comp=%u src_tex=%u src_fbo=%u src=%ux%u dst_fbo=%u dst=%ux%u stride=%d executed=%u",
            i,
            node_kind_name(node.kind),
            node.composition_id,
            node.source_texture_id,
            node.source_fbo_id,
            node.source_width,
            node.source_height,
            node.target_fbo_id,
            node.target_width,
            node.target_height,
            node.readback_stride,
            node.executed ? 1u : 0u);
        dump += line;
    }
    return dump;
}

} // namespace AnimationAPP
