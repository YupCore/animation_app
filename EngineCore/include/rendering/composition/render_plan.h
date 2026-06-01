#pragma once

#include "project/layer.h"
#include "rendering/layer_render_output.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace AnimationAPP {

enum class RenderNodeKind : std::uint8_t {
    RenderLayer = 0u,
    ApplyMask = 1u,
    ApplyEffects = 2u,
    CompositeItem = 3u,
    Present = 4u,
    Readback = 5u,
};

struct RenderPlanInfo {
    std::uint32_t composition_id = 0u;
    std::int64_t frame_index = 0;
    std::uint32_t output_width = 0u;
    std::uint32_t output_height = 0u;
};

struct RenderNode {
    RenderNodeKind kind = RenderNodeKind::RenderLayer;
    std::size_t layer_index = 0u;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    LayerKind layer_kind = LayerKind::Raster;
    LayerRenderOutputPlacement output_placement =
        LayerRenderOutputPlacement::LayerContent;
    bool include_mask_step = false;
    bool include_effect_step = false;
    bool include_onion_skin = false;
    bool preserve_output_target = false;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    std::uint32_t source_texture_id = 0u;
    std::uint32_t source_fbo_id = 0u;
    std::uint32_t target_fbo_id = 0u;
    std::uint32_t target_width = 0u;
    std::uint32_t target_height = 0u;
};

class RenderPlan {
public:
    void clear(const RenderPlanInfo& info);
    RenderNode& append(RenderNodeKind kind);

    const RenderPlanInfo& info() const { return m_info; }
    const std::vector<RenderNode>& nodes() const { return m_nodes; }
    std::vector<RenderNode>& mutableNodes() { return m_nodes; }
    bool empty() const { return m_nodes.empty(); }
    std::size_t size() const { return m_nodes.size(); }

    std::string debugDump() const;

private:
    RenderPlanInfo m_info;
    std::vector<RenderNode> m_nodes;
};

} // namespace AnimationAPP
