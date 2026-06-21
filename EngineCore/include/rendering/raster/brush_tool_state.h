#pragma once

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"

namespace AnimationAPP {

struct BrushProgramSet;
template <typename T>
class UniformBuffer;
class Mesh;

class BrushToolState {
public:
    BrushToolState();

    const BrushSettings& settings() const { return m_settings; }
    const BrushRuntimeResources& resources() const { return m_resources; }
    BrushRuntimeResources& resources() { return m_resources; }

    bool setBakeContext(
        BrushProgramSet* programs,
        UniformBuffer<BrushSettingsLayout>* brush_settings_ubo,
        Mesh* quad_mesh);
    void clearBakeContext(BrushProgramSet* programs);
    int applySettings(const BrushSettings& settings);
    bool reloadResources();
    void releaseGpuResourcesForContextLoss();

private:
    bool ensureDerivedGpuResources();
    bool loadNoiseMap();
    bool rebuildBrushTipOutlineCache();
    bool bakeBrushTipCoverageLayer(
        int width,
        int height,
        float layer_index,
        std::vector<std::uint8_t>* out_coverage);

    BrushSettings m_settings;
    BrushRuntimeResources m_resources;
    BrushProgramSet* m_programs = nullptr;
    UniformBuffer<BrushSettingsLayout>* m_brushSettingsUbo = nullptr;
    Mesh* m_quadMesh = nullptr;
};

} // namespace AnimationAPP
