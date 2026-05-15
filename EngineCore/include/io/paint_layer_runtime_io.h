#pragma once

#include <string>

namespace AnimationAPP {

class PaintLayerRuntime;

bool save_paint_layer_runtime_png(
    const PaintLayerRuntime& runtime,
    const std::string& path);

bool load_paint_layer_runtime_png(
    PaintLayerRuntime& runtime,
    const std::string& path);

} // namespace AnimationAPP
