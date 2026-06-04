#include "rendering/composition/frame_cache_invalidator.h"

#include "project/layer.h"
#include "rendering/composition/frame_cache.h"

#include <algorithm>
#include <vector>

namespace AnimationAPP {

FrameCacheInvalidator::FrameCacheInvalidator(
    FrameCache* frame_cache,
    const ProjectDocument* document)
    : m_frame_cache(frame_cache),
      m_document(document) {}

void FrameCacheInvalidator::bind(
    FrameCache* frame_cache,
    const ProjectDocument* document) {
    m_frame_cache = frame_cache;
    m_document = document;
    m_dependents_dirty = true;
}

void FrameCacheInvalidator::notifyRollingSlotInvalidated() {
    if (!m_rolling_slot_invalidator) {
        return;
    }
    m_rolling_slot_invalidator(m_rolling_slot_user_data);
}

std::size_t FrameCacheInvalidator::findCompositionIndex(
    std::uint32_t composition_id) const {
    if (!m_document) {
        return m_document ? m_document->compositions.size() : 0u;
    }
    for (std::size_t i = 0; i < m_document->compositions.size(); ++i) {
        if (m_document->compositions[i].id == composition_id) {
            return i;
        }
    }
    return m_document->compositions.size();
}

void FrameCacheInvalidator::rebuildDependentsIfDirty() {
    if (!m_dependents_dirty || !m_document) {
        return;
    }
    m_dependents.assign(m_document->compositions.size(), {});
    for (std::size_t parent_index = 0;
         parent_index < m_document->compositions.size();
         ++parent_index) {
        const Composition& parent = m_document->compositions[parent_index];
        for (const Layer& layer : parent.layers) {
            const CompositionLayerContent* content = composition_content(layer);
            if (!content) {
                continue;
            }
            const std::size_t child_index =
                findCompositionIndex(content->source_composition_id);
            if (child_index < m_dependents.size()) {
                m_dependents[child_index].push_back(
                    static_cast<std::uint32_t>(parent_index));
            }
        }
    }
    m_dependents_dirty = false;
}

void FrameCacheInvalidator::invalidateCompositionAndParents(
    const std::uint32_t composition_id) {
    if (!m_frame_cache || !m_document) {
        return;
    }
    m_frame_cache->invalidateComposition(composition_id);
    notifyRollingSlotInvalidated();

    rebuildDependentsIfDirty();
    const std::size_t start_index = findCompositionIndex(composition_id);
    if (start_index >= m_document->compositions.size()) {
        return;
    }

    std::vector<bool> visited(m_document->compositions.size(), false);
    std::vector<std::uint32_t> frontier;
    frontier.push_back(static_cast<std::uint32_t>(start_index));
    visited[start_index] = true;
    for (std::size_t cursor = 0; cursor < frontier.size(); ++cursor) {
        const std::uint32_t child_index = frontier[cursor];
        for (const std::uint32_t parent_index : m_dependents[child_index]) {
            if (visited[parent_index]) {
                continue;
            }
            visited[parent_index] = true;
            const Composition& parent = m_document->compositions[parent_index];
            m_frame_cache->invalidateComposition(parent.id);
            notifyRollingSlotInvalidated();
            frontier.push_back(parent_index);
        }
    }
}

void FrameCacheInvalidator::invalidateLayerAndParents(
    const std::uint32_t composition_id,
    const std::uint32_t layer_id) {
    if (!m_frame_cache || !m_document) {
        return;
    }
    if (layer_id != 0u) {
        m_frame_cache->invalidateLayer(composition_id, layer_id);
    }
    notifyRollingSlotInvalidated();

    rebuildDependentsIfDirty();
    const std::size_t start_index = findCompositionIndex(composition_id);
    if (start_index >= m_document->compositions.size()) {
        return;
    }

    std::vector<bool> visited(m_document->compositions.size(), false);
    std::vector<std::uint32_t> frontier;
    frontier.push_back(static_cast<std::uint32_t>(start_index));
    visited[start_index] = true;
    for (std::size_t cursor = 0; cursor < frontier.size(); ++cursor) {
        const std::uint32_t child_index = frontier[cursor];
        for (const std::uint32_t parent_index : m_dependents[child_index]) {
            if (visited[parent_index]) {
                continue;
            }
            visited[parent_index] = true;
            const Composition& parent = m_document->compositions[parent_index];
            m_frame_cache->invalidateComposition(parent.id);
            notifyRollingSlotInvalidated();
            frontier.push_back(parent_index);
        }
    }
}

} // namespace AnimationAPP
