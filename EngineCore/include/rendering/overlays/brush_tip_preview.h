#pragma once

#include "core/gl_includes.h"

#include <glm.hpp>

namespace AnimationAPP {

struct BrushTipPreview {
    bool visible = false;
    glm::vec2 layer_position = glm::vec2(0.0f);
    glm::vec2 output_position = glm::vec2(0.0f);
    float output_size = 1.0f;
    float aspect = 1.0f;
    float rotation = 0.0f;
    float layer_index = 0.0f;
    glm::vec2 underlay_scale = glm::vec2(1.0f);
    glm::vec2 underlay_offset = glm::vec2(0.0f);
    GLuint outline_texture = 0u;
    GLuint outline_texture_array = 0u;
    int tip_width = 0;
    int tip_height = 0;
    int tip_layers = 0;
};

} // namespace AnimationAPP
