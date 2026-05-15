#include "io/paint_layer_runtime_io.h"

#include "io/png_io.h"
#include "platform/log.h"
#include "rendering/paint_layer_runtime.h"

namespace AnimationAPP {

bool save_paint_layer_runtime_png(
    const PaintLayerRuntime& runtime,
    const std::string& path) {
    ImageRgba8 image;
    image.width = runtime.getWidth();
    image.height = runtime.getHeight();
    if (!runtime.exportSrgbRgba8(&image.pixels)) {
        ENGINE_LOG("save_paint_layer_runtime_png - failed to export RGBA8 pixels");
        return false;
    }
    if (!write_png_rgba8(image, path.c_str())) {
        ENGINE_LOG("save_paint_layer_runtime_png - failed to write image: %s", path.c_str());
        return false;
    }
    return true;
}

bool load_paint_layer_runtime_png(
    PaintLayerRuntime& runtime,
    const std::string& path) {
    ImageRgba8 image;
    if (!read_png_rgba8(path.c_str(), &image)) {
        ENGINE_LOG("load_paint_layer_runtime_png - failed to read image: %s", path.c_str());
        return false;
    }
    if (!runtime.importSrgbRgba8(
            image.pixels.data(),
            image.width,
            image.height,
            true)) {
        ENGINE_LOG("load_paint_layer_runtime_png - failed to upload image: %s", path.c_str());
        return false;
    }
    return true;
}

} // namespace AnimationAPP
