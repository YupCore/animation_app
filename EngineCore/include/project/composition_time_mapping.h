#pragma once

#include "project/composition.h"
#include "project/layer.h"

namespace AnimationAPP {

inline bool map_composition_layer_frame_time(
    const Composition& parent_composition,
    const Layer& composition_layer,
    const Composition& child_composition,
    FrameTime parent_frame,
    FrameTime* out_child_frame) {
  if (!out_child_frame ||
      composition_layer.kind != LayerKind::Composition ||
      !composition_layer.frame_range.contains(parent_frame)) {
    return false;
  }
  const double parent_seconds = parent_frame.to_seconds(
      parent_composition.fps_num,
      parent_composition.fps_den);
  const double layer_start_seconds =
      FrameTime{composition_layer.frame_range.start_frame}.to_seconds(
          parent_composition.fps_num,
          parent_composition.fps_den);
  *out_child_frame = FrameTime::from_seconds(
      parent_seconds - layer_start_seconds,
      child_composition.fps_num,
      child_composition.fps_den);
  return true;
}

} // namespace AnimationAPP
