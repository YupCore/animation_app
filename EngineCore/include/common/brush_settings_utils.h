#pragma once

#include "brush_engine/brush.h"
#include "common/utilities.h"

namespace AnimationAPP {

inline bool brush_uses_color_scratch(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           settings.type == BrushType::Liquify ||
           uses_source_image_tip_color(settings) ||
           !settings.colorDynamics.isDefault() ||
           (!uses_source_image_tip_color(settings) && !settings.colorMix.isDefault());
}

inline bool brush_samples_layer_color(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           settings.type == BrushType::Liquify ||
           (!uses_source_image_tip_color(settings) && !settings.colorMix.isDefault());
}

// Fill is a one-shot click operation; it never enters the stroke pipeline
// and never samples layer color, so guard all stroke-specific paths against it.

inline bool brush_samples_canvas_color(const BrushSettings& settings) {
    return brush_samples_layer_color(settings);
}

inline bool brush_uses_swept_soft_mask(
    const BrushSettings& settings,
    bool scratch_stores_color,
    bool has_brush_texture) {
    return settings.accumulationMode == AccumulationMode::SweptSoftMask &&
           !scratch_stores_color &&
           settings.type == BrushType::Standard &&
           settings.dabShape == DabShape::Ellipse &&
           !settings.maskingBrush.enabled &&
           !has_brush_texture &&
           settings.colorDynamics.isDefault() &&
           settings.colorMix.isDefault();
}

} // namespace AnimationAPP
