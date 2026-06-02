#pragma once

#include "brush_engine/brush.h"
#include "rendering/gl/texture.h"

#include <memory>
#include <string>
#include <vector>

namespace AnimationAPP {

struct BrushTextureLayout {
    int width = 0;
    int height = 0;
    int layers = 0;
};

struct BrushRuntimeResources {
    // Derived GPU resources. Rebuild from BrushSettings URIs on context restore.
    std::shared_ptr<Texture> brushTexture;
    std::shared_ptr<Texture> brushTextureArray;
    std::shared_ptr<Texture> brushTipOutlineTexture;
    std::shared_ptr<Texture> brushTipOutlineTextureArray;
    std::shared_ptr<Texture> noiseMap;
    LayerSelectionMode layerSelection = LayerSelectionMode::Random;
    int stampCounter = 0;
    std::vector<GIHDimensionInfo> gihDimensions;
    std::vector<int> dimensionCounters;
    BrushTextureLayout textureLayout;

    std::shared_ptr<Texture> maskTexture;
    std::shared_ptr<Texture> maskTextureArray;
    LayerSelectionMode maskLayerSelection = LayerSelectionMode::Random;
};

std::shared_ptr<Texture> load_brush_texture_2d(const std::string& resolved_path);
void clear_main_brush_runtime_resources(BrushRuntimeResources& runtime);
void clear_mask_brush_runtime_resources(BrushRuntimeResources& runtime);
bool load_main_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime);
bool load_mask_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime);

} // namespace AnimationAPP

