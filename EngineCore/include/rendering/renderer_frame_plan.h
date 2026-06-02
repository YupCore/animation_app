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

// Work description for a single frame node. Pure data -- execution state
// lives in RendererFrameTrace.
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

// Observability side of the frame plan. Records which nodes from the most
// recent run of executeRendererFramePlan actually executed. Decoupled from
// the work (RendererFramePlan) so the plan stays a pure work list.
class RendererFrameTrace {
public:
    // Resize the per-node executed flags to match a plan of `node_count`
    // nodes. All flags are reset to false. Callers that want to run a
    // fresh plan call this once before each execution pass.
    void resize(std::size_t node_count) {
        m_executed.assign(node_count, false);
    }

    // True if the i-th node of the most recent execution pass was actually
    // executed. False for nodes that were skipped (e.g. readback with
    // nullptr dst) or for indices past the trace's current size.
    bool wasExecuted(std::size_t i) const {
        return i < m_executed.size() && m_executed[i];
    }

    // Mark the i-th node as executed. executeRendererFramePlan calls this
    // for every node it actually runs.
    void markExecuted(std::size_t i) {
        if (i < m_executed.size()) {
            m_executed[i] = true;
        }
    }

    // Clear the executed flag for a single node, so a follow-up run will
    // re-execute it. The readback path uses this to re-run only the
    // readback node while skipping already-executed work.
    void reset(std::size_t i) {
        if (i < m_executed.size()) {
            m_executed[i] = false;
        }
    }

    std::size_t size() const { return m_executed.size(); }

    // Build a debug string that combines trace state with plan metadata
    // (one line per node). Used by the [render.debug] frame-plan log.
    std::string debugDump(const RendererFramePlan& plan) const;

private:
    std::vector<bool> m_executed;
};

} // namespace AnimationAPP
