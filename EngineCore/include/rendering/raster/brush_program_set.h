#pragma once

#include "brush_engine/brush.h"
#include "rendering/gl/mesh.h"
#include "rendering/gl/shader.h"

#include <array>
#include <memory>

namespace AnimationAPP {

enum class BrushShaderVariant : int {
    Coverage = 0,
    Color,
    ColorMix,
    SmudgeSmear,
    SmudgeBlender,
    SmudgeKritaSmear,
    SmudgeKritaDull,
    Blur,
    Liquify,
    SoftMaskSegment,
    Count,
};

struct BrushShaderUniformLocations {
    GLint u_projection = -1;
    GLint u_canvas_texel_size = -1;
    GLint u_instance_translation = -1;
    GLint u_realtime_preview_fast = -1;
    GLint u_use_texture = -1;
    GLint u_use_texture_array = -1;
    GLint u_layer_count = -1;
    GLint u_tip_color_mode = -1;
    GLint u_brush_tip_channels = -1;
    GLint u_masking_enabled = -1;
    GLint u_mask_use_texture = -1;
    GLint u_mask_use_texture_array = -1;
    GLint u_mask_layer_count = -1;
    GLint u_mask_composite_op = -1;
    GLint u_canvas_state_premul_linear = -1;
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
    GLint u_dest_rect = -1;
    GLint u_source_origin = -1;
    GLint u_canvas_size = -1;
    GLint u_source_size = -1;
    GLint u_use_source_rect_mapping = -1;
    GLint u_has_destination = -1;
    GLint u_output_premul = -1;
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
    std::unique_ptr<Mesh> quad_mesh;
    std::unique_ptr<Mesh> color_quad_mesh;
    std::unique_ptr<Mesh> color_mix_quad_mesh;
    std::unique_ptr<Mesh> blur_quad_mesh;
    std::unique_ptr<Mesh> smudge_quad_mesh;
    std::unique_ptr<Mesh> soft_mask_segment_mesh;

    bool initialize();
    bool recreate();
    bool reloadShaders();
    void shutdown();
    bool createInstanceMeshes();
    BrushProgramSelection currentBrushProgram(
        const BrushSettings& settings,
        bool scratch_stores_color) const;
    BrushProgramSelection softMaskSegmentProgram() const;
    const CompositeUniformLocations& compositeUniforms() const;
    const FilterApplyUniformLocations& filterApplyUniforms() const;
    const SourceOverUniformLocations& sourceOverUniforms() const;
    void bindBrushShaderStaticUniforms(Shader& shader);
    Mesh* quadMesh() const { return quad_mesh.get(); }
    Mesh* colorQuadMesh() const { return color_quad_mesh.get(); }
    Mesh* colorMixQuadMesh() const { return color_mix_quad_mesh.get(); }
    Mesh* blurQuadMesh() const { return blur_quad_mesh.get(); }
    Mesh* smudgeQuadMesh() const { return smudge_quad_mesh.get(); }
    Mesh* softMaskSegmentMesh() const { return soft_mask_segment_mesh.get(); }

private:
    static BrushShaderVariant selectBrushVariant(
        const BrushSettings& settings,
        bool scratch_stores_color);
};

} // namespace AnimationAPP
