#pragma once

#include "brush_engine/brush.h"
#include "rendering/gl/texture.h"
#include "rendering/gl/texture_array.h"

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
    std::shared_ptr<Texture2D> brushTexture;
    std::shared_ptr<Texture2DArray> brushTextureArray;
    std::shared_ptr<Texture2D> brushTipOutlineTexture;
    std::shared_ptr<Texture2DArray> brushTipOutlineTextureArray;
    bool brushTipOutlineFromProcedural = false;
    LayerSelectionMode layerSelection = LayerSelectionMode::Random;
    int stampCounter = 0;
    std::vector<GIHDimensionInfo> gihDimensions;
    std::vector<int> dimensionCounters;
    BrushTextureLayout textureLayout;

    std::shared_ptr<Texture2D> maskTexture;
    std::shared_ptr<Texture2DArray> maskTextureArray;
    LayerSelectionMode maskLayerSelection = LayerSelectionMode::Random;
};

std::shared_ptr<Texture2D> load_brush_texture_2d(const std::string& resolved_path);
void clear_main_brush_runtime_resources(BrushRuntimeResources& runtime);
void clear_mask_brush_runtime_resources(BrushRuntimeResources& runtime);
bool load_main_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime);
bool load_mask_brush_runtime_resources(const BrushSettings& settings,
                                       BrushRuntimeResources& runtime);
bool rebuild_brush_tip_outline_resources(const BrushSettings& settings,
                                         BrushRuntimeResources& runtime);

} // namespace AnimationAPP
