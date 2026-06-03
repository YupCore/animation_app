#pragma once

#include "project/project_document.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

class FrameCache;

class FrameCacheInvalidator {
public:
    FrameCacheInvalidator() = default;
    FrameCacheInvalidator(FrameCache* frame_cache, const ProjectDocument* document);

    void bind(FrameCache* frame_cache, const ProjectDocument* document);

    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void invalidateLayerAndParents(std::uint32_t composition_id, std::uint32_t layer_id);

    // Mark the reverse-dependency map dirty. Call this when a composition
    // is created, deleted, or when a composition layer's source_composition_id
    // changes. The map is rebuilt on the next invalidation call.
    void markDependentsDirty() { m_dependents_dirty = true; }

private:
    // Reverse-dependency map: dependents[child_index] is the list of parent
    // composition indices in m_document->compositions that reference this
    // composition via a composition layer. Cached on first use and rebuilt
    // whenever m_dependents_dirty is set, so a structural edit simply marks
    // the map dirty instead of paying an O(N) update per edit. The parent
    // walk then becomes O(dependents) instead of O(N * L * log N).
    void rebuildDependentsIfDirty();
    std::size_t findCompositionIndex(std::uint32_t composition_id) const;
    bool m_dependents_dirty = true;
    std::vector<std::vector<std::uint32_t>> m_dependents;

    FrameCache* m_frame_cache = nullptr;
    const ProjectDocument* m_document = nullptr;
};

} // namespace AnimationAPP

