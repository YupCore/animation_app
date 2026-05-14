#pragma once

#include "brush_engine/brush.h"
#include "rendering/gl/shader.h"

#include <array>
#include <memory>

namespace AnimationAPP {

enum class BrushShaderVariant : int {
    Coverage = 0,
    Color,
    ColorMix,
    SmudgeSmear,
    SmudgeDull,
    SmudgeBlender,
    SmudgeKritaSmear,
    SmudgeKritaDull,
    SmudgeMyPaintClassic,
    Blur,
    SoftMaskSegment,
    Count,
};

struct BrushProgramSet {
    static constexpr int kBrushShaderVariantCount =
        static_cast<int>(BrushShaderVariant::Count);

    std::array<std::shared_ptr<Shader>, kBrushShaderVariantCount> brush_shaders;
    std::shared_ptr<Shader> composite_shader;
    std::shared_ptr<Shader> smudge_state_shader;

    bool initialize();
    bool recreate();
    void shutdown();
    Shader* currentBrushShader(
        const BrushSettings& settings,
        bool scratch_stores_color) const;
    void bindBrushShaderStaticUniforms(Shader& shader);
};

} // namespace AnimationAPP
