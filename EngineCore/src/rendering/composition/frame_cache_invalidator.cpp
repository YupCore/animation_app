#include "rendering/composition/frame_cache_invalidator.h"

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
}

void FrameCacheInvalidator::invalidateCompositionAndParents(
    const std::uint32_t composition_id) {
    if (!m_frame_cache || !m_document) {
        return;
    }
    m_frame_cache->invalidateComposition(composition_id);

    std::vector<std::uint32_t> invalidated;
    invalidated.push_back(composition_id);
    for (std::size_t read_index = 0u; read_index < invalidated.size(); ++read_index) {
        const std::uint32_t child_id = invalidated[read_index];
        for (const Composition& composition : m_document->compositions) {
            const bool already_invalidated =
                std::find(
                    invalidated.begin(),
                    invalidated.end(),
                    composition.id) != invalidated.end();
            if (already_invalidated) {
                continue;
            }
            bool references_child = false;
            for (const Layer& layer : composition.layers) {
                const CompositionLayerContent* content = composition_content(layer);
                if (content && content->source_composition_id == child_id) {
                    references_child = true;
                    break;
                }
            }
            if (!references_child) {
                continue;
            }
            m_frame_cache->invalidateComposition(composition.id);
            invalidated.push_back(composition.id);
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
    std::vector<std::uint32_t> invalidated;
    invalidated.push_back(composition_id);
    for (std::size_t read_index = 0u; read_index < invalidated.size(); ++read_index) {
        const std::uint32_t child_id = invalidated[read_index];
        for (const Composition& composition : m_document->compositions) {
            if (composition.id == composition_id) {
                continue;
            }
            const bool already_invalidated =
                std::find(
                    invalidated.begin(),
                    invalidated.end(),
                    composition.id) != invalidated.end();
            if (already_invalidated) {
                continue;
            }
            bool references_child = false;
            for (const Layer& layer : composition.layers) {
                const CompositionLayerContent* content = composition_content(layer);
                if (content && content->source_composition_id == child_id) {
                    references_child = true;
                    break;
                }
            }
            if (!references_child) {
                continue;
            }
            m_frame_cache->invalidateComposition(composition.id);
            invalidated.push_back(composition.id);
        }
    }
}

} // namespace AnimationAPP

