#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace AnimationAPP {

template <typename TNode, typename TKind, typename TInfo>
class PlanList {
public:
    using node_type = TNode;
    using kind_type = TKind;
    using info_type = TInfo;

    void clear(const TInfo& info) {
        m_info = info;
        m_nodes.clear();
    }

    TNode& append(TKind kind) {
        TNode node;
        node.kind = kind;
        m_nodes.push_back(node);
        return m_nodes.back();
    }

    const TInfo& info() const { return m_info; }
    const std::vector<TNode>& nodes() const { return m_nodes; }
    std::vector<TNode>& mutableNodes() { return m_nodes; }
    std::size_t size() const { return m_nodes.size(); }

    std::string debugDump(
        const char* title,
        const char* (*kind_name)(TKind),
        void (*format_node_line)(char* out, std::size_t out_size, std::size_t index, const TNode& node)) const {
        char header[256];
        std::snprintf(
            header,
            sizeof(header),
            "%s comp=%u frame=%lld output=%ux%u nodes=%zu",
            title,
            m_info.composition_id,
            static_cast<long long>(m_info.frame_index),
            m_info.output_width,
            m_info.output_height,
            m_nodes.size());
        std::string dump(header);
        for (std::size_t i = 0u; i < m_nodes.size(); ++i) {
            char line[512];
            if (format_node_line) {
                format_node_line(line, sizeof(line), i, m_nodes[i]);
            } else {
                std::snprintf(line, sizeof(line), "\n  [%zu] kind=%s", i, kind_name(m_nodes[i].kind));
            }
            dump += line;
        }
        return dump;
    }

private:
    TInfo m_info;
    std::vector<TNode> m_nodes;
};

} // namespace AnimationAPP
