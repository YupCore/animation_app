#include "rendering/composition/composition_layer_source_resolver.h"

#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace AnimationAPP {

namespace {

bool build_composition_layer_composite_state(
    const Layer& layer,
    const Composition& parent,
    const Composition& source,
    FrameTime frame,
    LayerCompositeState* out_state) {
    if (!out_state || layer.kind != LayerKind::Composition) {
        return false;
    }
    if (source.width == 0u || source.height == 0u) {
        return false;
    }

    const EvaluatedLayerProperties properties =
        evaluate_layer_properties(layer, frame);
    const LayerTransform& transform = properties.transform;
    out_state->layer_id = layer.id;
    out_state->opacity = std::clamp(properties.opacity, 0.0f, 1.0f);
    out_state->source_width = source.width;
    out_state->source_height = source.height;
    out_state->source_origin = glm::vec2(0.0f);
    out_state->source_texture_width = source.width;
    out_state->source_texture_height = source.height;

    glm::mat3 translation_to_position(1.0f);
    translation_to_position[2][0] = transform.position[0];
    translation_to_position[2][1] = transform.position[1];

    glm::mat3 translation_to_center(1.0f);
    translation_to_center[2][0] =
        (static_cast<float>(parent.width) - static_cast<float>(source.width)) * 0.5f;
    translation_to_center[2][1] =
        (static_cast<float>(parent.height) - static_cast<float>(source.height)) * 0.5f;

    glm::mat3 translation_to_anchor(1.0f);
    translation_to_anchor[2][0] = transform.anchor[0];
    translation_to_anchor[2][1] = transform.anchor[1];

    const float c = std::cos(transform.rotation_radians);
    const float s = std::sin(transform.rotation_radians);
    glm::mat3 rotation(1.0f);
    rotation[0][0] = c;
    rotation[1][0] = -s;
    rotation[0][1] = s;
    rotation[1][1] = c;

    glm::mat3 scale(1.0f);
    scale[0][0] = transform.scale[0];
    scale[1][1] = transform.scale[1];

    glm::mat3 translation_from_anchor(1.0f);
    translation_from_anchor[2][0] = -transform.anchor[0];
    translation_from_anchor[2][1] = -transform.anchor[1];

    const glm::mat3 layer_to_composition =
        translation_to_center *
        translation_to_position *
        translation_to_anchor *
        rotation *
        scale *
        translation_from_anchor;
    const float determinant = glm::determinant(layer_to_composition);
    if (std::abs(determinant) <= std::numeric_limits<float>::epsilon()) {
        return false;
    }
    out_state->composition_to_layer = glm::inverse(layer_to_composition);
    return true;
}

Framebuffer* ensure_depth_framebuffer(
    std::vector<Framebuffer>& targets,
    std::size_t depth,
    const char* label,
    const FramebufferDesc& desc) {
    if (depth >= targets.size()) {
        targets.resize(depth + 1u);
    }
    Framebuffer& target = targets[depth];
    if (!ensure_framebuffer_target(target, label, desc)) {
        return nullptr;
    }
    return &target;
}

} // namespace

bool CompositionLayerSourceResolver::resolveLayer(
    const ProjectDocument& document,
    const Composition& parent,
    const Layer& layer,
    FrameTime frame,
    CompositionLayerSourceResult* out_source) const {
    if (!out_source) {
        return false;
    }
    if (layer.kind != LayerKind::Composition) {
        return false;
    }
    if (!layer.frame_range.contains(frame)) {
        *out_source = CompositionLayerSourceResult{};
        return true;
    }

    const CompositionLayerContent* content = composition_content(layer);
    if (!content) {
        return false;
    }

    const Composition* source_composition =
        find_composition_by_id(document, content->source_composition_id);
    if (!source_composition) {
        return false;
    }

    CompositionLayerSourceResult result;
    result.layer = &layer;
    result.parent_composition_id = parent.id;
    result.source_composition = source_composition;
    if (!build_composition_layer_composite_state(
            layer,
            parent,
            *source_composition,
            frame,
            &result.composite_state)) {
        return false;
    }

    *out_source = std::move(result);
    return true;
}

Framebuffer* CompositionLayerSourceResolver::acquireRenderTarget(
    std::size_t recursion_depth,
    const Composition& source_composition) {
    return ensure_depth_framebuffer(
        m_output_by_depth,
        recursion_depth,
        "CompositionLayerOutput",
        make_composition_output_desc(
            static_cast<int>(source_composition.width),
            static_cast<int>(source_composition.height)));
}

void CompositionLayerSourceResolver::reserveDepth(std::size_t depth_count) {
    m_output_by_depth.reserve(depth_count);
}

void CompositionLayerSourceResolver::shutdown() {
    for (Framebuffer& target : m_output_by_depth) {
        target.destroy();
    }
    m_output_by_depth.clear();
}

} // namespace AnimationAPP
