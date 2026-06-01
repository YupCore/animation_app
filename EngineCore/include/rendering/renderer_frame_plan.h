#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class RendererFrameNodeKind : std::uint8_t {
    PresentComposition = 0u,
    RenderOverlay = 1u,
    ReadbackOutput = 2u,
};

struct RendererFramePlanInfo {
    std::uint32_t composition_id = 0u;
    std::int64_t frame_index = 0;
    std::uint32_t output_width = 0u;
    std::uint32_t output_height = 0u;
};

struct RendererFrameNode {
    RendererFrameNodeKind kind = RendererFrameNodeKind::PresentComposition;
    std::uint32_t composition_id = 0u;
    std::uint32_t source_fbo_id = 0u;
    std::uint32_t source_texture_id = 0u;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    std::uint32_t target_fbo_id = 0u;
    std::uint32_t target_width = 0u;
    std::uint32_t target_height = 0u;
    int readback_stride = 0;
    bool executed = false;
};

class RendererFramePlan {
public:
    void clear(const RendererFramePlanInfo& info);
    RendererFrameNode& append(RendererFrameNodeKind kind);

    const RendererFramePlanInfo& info() const { return m_info; }
    const std::vector<RendererFrameNode>& nodes() const { return m_nodes; }
    std::vector<RendererFrameNode>& mutableNodes() { return m_nodes; }
    bool empty() const { return m_nodes.empty(); }
    std::size_t size() const { return m_nodes.size(); }

    std::string debugDump() const;

private:
    RendererFramePlanInfo m_info;
    std::vector<RendererFrameNode> m_nodes;
};

} // namespace AnimationAPP
