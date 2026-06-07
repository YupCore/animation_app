#include "rendering/raster/paint_layer_pixel_io.h"

namespace AnimationAPP {

namespace {

std::uint64_t g_paintLayerGpuReadbackCount = 0u;

} // namespace

void debugPaintLayerGpuReadbackCountReset()
{
    g_paintLayerGpuReadbackCount = 0u;
}

std::uint64_t debugPaintLayerGpuReadbackCount()
{
    return g_paintLayerGpuReadbackCount;
}

} // namespace AnimationAPP
