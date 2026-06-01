#include "rendering/raster/brush_tool_state.h"

#include "brush_engine/brush_preset_store.h"

#include <utility>

namespace AnimationAPP {

BrushToolState::BrushToolState()
    : m_settings(make_default_brush_settings())
{
}

int BrushToolState::applySettings(const BrushSettings& settings)
{
    const std::string previousBrushTipUri = m_settings.brushTipURI;
    const std::string previousMaskUri = m_settings.maskURI;
    BrushRuntimeResources nextRuntime = m_resources;

    if (settings.brushTipURI.empty()) {
        clear_main_brush_runtime_resources(nextRuntime);
    } else if (settings.brushTipURI == previousBrushTipUri &&
               (nextRuntime.brushTexture || nextRuntime.brushTextureArray)) {
        // Keep existing derived GPU resources.
    } else {
        BrushRuntimeResources candidate = nextRuntime;
        if (!load_main_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        nextRuntime = std::move(candidate);
    }

    if (settings.maskURI.empty()) {
        clear_mask_brush_runtime_resources(nextRuntime);
    } else if (settings.maskURI == previousMaskUri &&
               (nextRuntime.maskTexture || nextRuntime.maskTextureArray)) {
        nextRuntime.maskLayerSelection = settings.maskingBrush.maskLayerSelection;
    } else {
        BrushRuntimeResources candidate = nextRuntime;
        if (!load_mask_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        nextRuntime = std::move(candidate);
    }

    m_settings = settings;
    m_resources = std::move(nextRuntime);
    return 0;
}

bool BrushToolState::reloadResources()
{
    BrushRuntimeResources rebuilt;
    if (!load_main_brush_runtime_resources(m_settings, rebuilt)) {
        return false;
    }
    if (!load_mask_brush_runtime_resources(m_settings, rebuilt)) {
        return false;
    }
    m_resources = std::move(rebuilt);
    return true;
}

void BrushToolState::releaseGpuResourcesForContextLoss()
{
    clear_main_brush_runtime_resources(m_resources);
    clear_mask_brush_runtime_resources(m_resources);
}

} // namespace AnimationAPP
