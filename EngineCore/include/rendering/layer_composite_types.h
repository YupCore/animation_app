#pragma once

#include "rendering/raster/raster_tile.h"

#include <cstdint>

#include <glm.hpp>

namespace AnimationAPP {

struct LayerCompositeState {
    glm::mat3 composition_to_layer = glm::mat3(1.0f);
    float opacity = 1.0f;
    std::uint32_t source_width = 0u;
    std::uint32_t source_height = 0u;
    glm::vec2 source_origin = glm::vec2(0.0f);
    std::uint32_t source_texture_width = 0u;
    std::uint32_t source_texture_height = 0u;
    RasterIntRect source_clip_rect;
    std::uint32_t layer_id = 0u;
};

enum class LayerCompositeTintMode : int {
    LinearColor = -1,
    Color = 0,
    HalfColor = 1,
    Monochrome = 2,
};

} // namespace AnimationAPP
