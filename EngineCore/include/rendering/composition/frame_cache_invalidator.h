#pragma once

#include "project/project_document.h"

#include <cstdint>
#include <vector>

namespace AnimationAPP {

class FrameCache;

class FrameCacheInvalidator {
public:
    using RollingSlotInvalidator = void (*)(void*);

    FrameCacheInvalidator() = default;
    FrameCacheInvalidator(FrameCache* frame_cache, const ProjectDocument* document);

    void bind(FrameCache* frame_cache, const ProjectDocument* document);

    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void invalidateLayerAndParents(std::uint32_t composition_id, std::uint32_t layer_id);

    // Mark the reverse-dependency map dirty. Call this when a composition
    // is created, deleted, or when a composition layer's source_composition_id
    // changes. The map is rebuilt on the next invalidation call.
    void markDependentsDirty() { m_dependents_dirty = true; }

    // Optional callback fired after every invalidation so owners of an
    // out-of-band cache (like CompositionRenderer's rolling preview slot)
    // can mark their own state dirty without depending on the FrameCache
    // directly. The callback runs on the same thread that issued the
    // invalidation; keep it cheap and side-effect free beyond the dirty
    // mark.
    void setRollingSlotInvalidator(
        RollingSlotInvalidator invalidator,
        void* user_data) {
        m_rolling_slot_invalidator = invalidator;
        m_rolling_slot_user_data = user_data;
    }

private:
    void notifyRollingSlotInvalidated();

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
    RollingSlotInvalidator m_rolling_slot_invalidator = nullptr;
    void* m_rolling_slot_user_data = nullptr;
};

} // namespace AnimationAPP

