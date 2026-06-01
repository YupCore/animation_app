#pragma once

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"

namespace AnimationAPP {

class BrushToolState {
public:
    BrushToolState();

    const BrushSettings& settings() const { return m_settings; }
    const BrushRuntimeResources& resources() const { return m_resources; }
    BrushRuntimeResources& resources() { return m_resources; }

    int applySettings(const BrushSettings& settings);
    bool reloadResources();
    void releaseGpuResourcesForContextLoss();

private:
    BrushSettings m_settings;
    BrushRuntimeResources m_resources;
};

} // namespace AnimationAPP
