#pragma once

#include "rendering/paint_layer_runtime.h"

namespace AnimationAPP {

// Temporary compatibility name for older tests and call sites. New code should
// use PaintLayerRuntime so editable paint payloads are not confused with the
// composition/output canvas.
using Canvas = PaintLayerRuntime;

} // namespace AnimationAPP
