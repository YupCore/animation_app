#pragma once

#include "project/project_document.h"

#include <cstdint>

namespace AnimationAPP {

class FrameCache;

class FrameCacheInvalidator {
public:
    FrameCacheInvalidator() = default;
    FrameCacheInvalidator(FrameCache* frame_cache, const ProjectDocument* document);

    void bind(FrameCache* frame_cache, const ProjectDocument* document);

    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void invalidateLayerAndParents(std::uint32_t composition_id, std::uint32_t layer_id);

private:
    FrameCache* m_frame_cache = nullptr;
    const ProjectDocument* m_document = nullptr;
};

} // namespace AnimationAPP

