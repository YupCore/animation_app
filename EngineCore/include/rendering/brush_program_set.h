#pragma once

#include "brush_engine/brush.h"
#include "rendering/gl/shader.h"

#include <array>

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

struct BrushShaderUniformLocations {
    GLint u_projection = -1;
    GLint u_canvas_texel_size = -1;
    GLint u_scratch_stores_color = -1;
    GLint u_use_texture = -1;
    GLint u_use_texture_array = -1;
    GLint u_layer_count = -1;
    GLint u_masking_enabled = -1;
    GLint u_mask_use_texture = -1;
    GLint u_mask_use_texture_array = -1;
    GLint u_mask_layer_count = -1;
    GLint u_mask_composite_op = -1;
};

struct CompositeUniformLocations {
    GLint u_canvas = -1;
    GLint u_scratch = -1;
    GLint u_noise_map = -1;
    GLint u_scratch_stores_color = -1;
};

struct FilterApplyUniformLocations {
    GLint u_canvas = -1;
    GLint u_filter_result = -1;
    GLint u_filter_mask = -1;
};

struct SourceOverUniformLocations {
    GLint u_source = -1;
    GLint u_destination = -1;
};

struct SmudgeStateUniformLocations {
    GLint u_previous_smudge_state = -1;
    GLint u_previous_smudge_state_valid = -1;
    GLint u_canvas_state = -1;
    GLint u_canvas_texel_size = -1;
    GLint u_stamp_center = -1;
    GLint u_stamp_size = -1;
    GLint u_smudge_length = -1;
    GLint u_smudge_radius = -1;
    GLint u_smudge_transparency = -1;
    GLint u_bucket_index = -1;
};

struct BrushProgramSelection {
    Shader* shader = nullptr;
    const BrushShaderUniformLocations* uniforms = nullptr;
    BrushShaderVariant variant = BrushShaderVariant::Coverage;
};

struct BrushProgramSet {
    static constexpr int kBrushShaderVariantCount =
        static_cast<int>(BrushShaderVariant::Count);

    std::array<Shader, kBrushShaderVariantCount> brush_shaders;
    std::array<BrushShaderUniformLocations, kBrushShaderVariantCount> brush_uniforms;
    Shader composite_shader;
    CompositeUniformLocations composite_uniforms;
    Shader filter_apply_shader;
    FilterApplyUniformLocations filter_apply_uniforms;
    Shader source_over_shader;
    SourceOverUniformLocations source_over_uniforms;
    Shader smudge_state_shader;
    SmudgeStateUniformLocations smudge_state_uniforms;

    bool initialize();
    bool recreate();
    void shutdown();
    BrushProgramSelection currentBrushProgram(
        const BrushSettings& settings,
        bool scratch_stores_color) const;
    BrushProgramSelection softMaskSegmentProgram() const;
    const CompositeUniformLocations& compositeUniforms() const;
    const FilterApplyUniformLocations& filterApplyUniforms() const;
    const SourceOverUniformLocations& sourceOverUniforms() const;
    const SmudgeStateUniformLocations& smudgeStateUniforms() const;
    void bindBrushShaderStaticUniforms(Shader& shader);

private:
    static BrushShaderVariant selectBrushVariant(
        const BrushSettings& settings,
        bool scratch_stores_color);
};

} // namespace AnimationAPP
