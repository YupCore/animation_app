#pragma once

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"

namespace AnimationAPP {

struct BrushProgramSet;
template <typename T>
class UniformBuffer;
class Mesh;

struct BrushBakeContext {
    BrushProgramSet* programs = nullptr;
    UniformBuffer<BrushSettingsLayout>* brush_settings_ubo = nullptr;
    Mesh* quad_mesh = nullptr;

    [[nodiscard]] bool isValid() const;
};

class BrushToolState {
public:
    BrushToolState();

    const BrushSettings& settings() const { return m_settings; }
    const BrushRuntimeResources& resources() const { return m_resources; }
    BrushRuntimeResources& resources() { return m_resources; }

    bool prepareDerivedGpuResources(const BrushBakeContext* bake_context);
    int applySettings(const BrushSettings& settings);
    bool reloadResources();
    void releaseGpuResourcesForContextLoss();

private:
    bool ensureDerivedGpuResources(const BrushBakeContext* bake_context);
    bool loadNoiseMap();
    bool rebuildBrushTipOutlineCache(const BrushBakeContext* bake_context);
    bool bakeBrushTipCoverageLayer(
        const BrushBakeContext& bake_context,
        int width,
        int height,
        float layer_index,
        std::vector<std::uint8_t>* out_coverage);

    BrushSettings m_settings;
    BrushRuntimeResources m_resources;
};

} // namespace AnimationAPP
