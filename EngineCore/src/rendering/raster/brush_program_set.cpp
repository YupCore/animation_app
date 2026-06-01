#include "rendering/raster/brush_program_set.h"

#include "platform/log.h"
#include "utils/utilities.h"

#include <string>

namespace AnimationAPP {

namespace {

bool samples_canvas_color(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           settings.type == BrushType::Liquify ||
           (!uses_source_image_tip_color(settings) && !settings.colorMix.isDefault());
}

void reset_uniform_locations(BrushShaderUniformLocations* uniforms) {
    if (!uniforms) {
        return;
    }
    *uniforms = BrushShaderUniformLocations{};
}

bool cache_brush_uniforms(
    const Shader& shader,
    BrushShaderUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    reset_uniform_locations(uniforms);
    const GLuint program = shader.getID();
    uniforms->u_projection = glGetUniformLocation(program, "uProjection");
    uniforms->u_canvas_texel_size = glGetUniformLocation(program, "uCanvasTexelSize");
    uniforms->u_instance_translation = glGetUniformLocation(program, "uInstanceTranslation");
    uniforms->u_realtime_preview_fast =
        glGetUniformLocation(program, "uRealtimePreviewFast");
    uniforms->u_use_texture = glGetUniformLocation(program, "uUseTexture");
    uniforms->u_use_texture_array = glGetUniformLocation(program, "uUseTextureArray");
    uniforms->u_layer_count = glGetUniformLocation(program, "uLayerCount");
    uniforms->u_tip_color_mode = glGetUniformLocation(program, "uTipColorMode");
    uniforms->u_brush_tip_channels = glGetUniformLocation(program, "uBrushTipChannels");
    uniforms->u_masking_enabled = glGetUniformLocation(program, "uMaskingEnabled");
    uniforms->u_mask_use_texture = glGetUniformLocation(program, "uMaskUseTexture");
    uniforms->u_mask_use_texture_array =
        glGetUniformLocation(program, "uMaskUseTextureArray");
    uniforms->u_mask_layer_count = glGetUniformLocation(program, "uMaskLayerCount");
    uniforms->u_mask_composite_op = glGetUniformLocation(program, "uMaskCompositeOp");
    uniforms->u_canvas_state_premul_linear =
        glGetUniformLocation(program, "uCanvasStatePremulLinear");
    return true;
}

bool cache_composite_uniforms(
    const Shader& shader,
    CompositeUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = CompositeUniformLocations{};
    const GLuint program = shader.getID();
    uniforms->u_canvas = glGetUniformLocation(program, "uCanvas");
    uniforms->u_scratch = glGetUniformLocation(program, "uScratch");
    uniforms->u_noise_map = glGetUniformLocation(program, "uNoiseMap");
    uniforms->u_scratch_stores_color =
        glGetUniformLocation(program, "uScratchStoresColor");
    return true;
}

bool cache_filter_apply_uniforms(
    const Shader& shader,
    FilterApplyUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = FilterApplyUniformLocations{};
    const GLuint program = shader.getID();
    uniforms->u_canvas = glGetUniformLocation(program, "uCanvas");
    uniforms->u_filter_result = glGetUniformLocation(program, "uFilterResult");
    uniforms->u_filter_mask = glGetUniformLocation(program, "uFilterMask");
    return true;
}

bool cache_source_over_uniforms(
    const Shader& shader,
    SourceOverUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = SourceOverUniformLocations{};
    const GLuint program = shader.getID();
    uniforms->u_source = glGetUniformLocation(program, "uSource");
    uniforms->u_destination = glGetUniformLocation(program, "uDestination");
    uniforms->u_dest_rect = glGetUniformLocation(program, "uDestRect");
    uniforms->u_source_origin = glGetUniformLocation(program, "uSourceOrigin");
    uniforms->u_canvas_size = glGetUniformLocation(program, "uCanvasSize");
    uniforms->u_source_size = glGetUniformLocation(program, "uSourceSize");
    uniforms->u_use_source_rect_mapping =
        glGetUniformLocation(program, "uUseSourceRectMapping");
    uniforms->u_has_destination = glGetUniformLocation(program, "uHasDestination");
    uniforms->u_output_premul = glGetUniformLocation(program, "uOutputPremul");
    return true;
}

bool load_brush_shader_variant(
    std::array<Shader, BrushProgramSet::kBrushShaderVariantCount>& brush_shaders,
    std::array<BrushShaderUniformLocations, BrushProgramSet::kBrushShaderVariantCount>&
        brush_uniforms,
    BrushShaderVariant variant,
    const std::string& vertex_source,
    const std::string& fragment_source,
    BrushProgramSet& program_set) {
    const int variant_index = static_cast<int>(variant);
    if (variant_index < 0 || variant_index >= BrushProgramSet::kBrushShaderVariantCount) {
        return false;
    }

    int output_color = 0;
    int samples_canvas = 0;
    int output_filter = 0;
    int tool = 0;
    int smudge_mode = 0;
    int has_paint_color = 0;
    int has_mix_darken = 0;
    int has_blur_params = 0;
    int has_smudge_params = 0;
    const char* name = "BrushCoverage";

    switch (variant) {
    case BrushShaderVariant::Coverage:
        name = "BrushCoverage";
        break;
    case BrushShaderVariant::Color:
        name = "BrushColor";
        output_color = 1;
        has_paint_color = 1;
        break;
    case BrushShaderVariant::ColorMix:
        name = "BrushColorMix";
        output_color = 1;
        samples_canvas = 1;
        has_paint_color = 1;
        has_mix_darken = 1;
        break;
    case BrushShaderVariant::SmudgeSmear:
        name = "BrushSmudgeSmear";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 0;
        has_paint_color = 1;
        has_smudge_params = 1;
        break;
    case BrushShaderVariant::SmudgeBlender:
        name = "BrushSmudgeBlender";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 2;
        has_paint_color = 1;
        has_smudge_params = 1;
        break;
    case BrushShaderVariant::SmudgeKritaSmear:
        name = "BrushSmudgeKritaSmear";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 3;
        has_paint_color = 1;
        has_smudge_params = 1;
        break;
    case BrushShaderVariant::SmudgeKritaDull:
        name = "BrushSmudgeKritaDull";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 4;
        has_paint_color = 1;
        has_smudge_params = 1;
        break;
    case BrushShaderVariant::Blur:
        name = "BrushBlur";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 2;
        has_blur_params = 1;
        break;
    case BrushShaderVariant::Liquify:
        name = "BrushLiquify";
        output_color = 1;
        output_filter = 1;
        samples_canvas = 1;
        tool = 3;
        has_smudge_params = 1;
        break;
    case BrushShaderVariant::SoftMaskSegment:
        name = "BrushSoftMaskSegment";
        break;
    case BrushShaderVariant::Count:
        return false;
    }

    const std::size_t fragment_version_end = fragment_source.find('\n');
    const std::size_t vertex_version_end = vertex_source.find('\n');
    if (fragment_version_end == std::string::npos ||
        vertex_version_end == std::string::npos) {
        return false;
    }

    std::string defines;
    defines.reserve(256);
    defines += "#define BRUSH_OUTPUT_COLOR ";
    defines += std::to_string(output_color);
    defines += "\n#define BRUSH_OUTPUT_FILTER ";
    defines += std::to_string(output_filter);
    defines += "\n#define BRUSH_SAMPLES_CANVAS ";
    defines += std::to_string(samples_canvas);
    defines += "\n#define BRUSH_TOOL ";
    defines += std::to_string(tool);
    defines += "\n#define BRUSH_SMUDGE_MODE ";
    defines += std::to_string(smudge_mode);
    defines += "\n#define BRUSH_CANVAS_LINEAR 1\n";
    defines += "#define BRUSH_SOFT_SEGMENT ";
    defines += variant == BrushShaderVariant::SoftMaskSegment ? "1\n" : "0\n";
    defines += "#define BRUSH_STAMP_HAS_PAINT_COLOR ";
    defines += std::to_string(has_paint_color);
    defines += "\n#define BRUSH_STAMP_HAS_MIX_DARKEN ";
    defines += std::to_string(has_mix_darken);
    defines += "\n#define BRUSH_STAMP_HAS_BLUR_PARAMS ";
    defines += std::to_string(has_blur_params);
    defines += "\n#define BRUSH_STAMP_HAS_SMUDGE_PARAMS ";
    defines += std::to_string(has_smudge_params);
    defines += "\n";

    std::string variant_vertex_source;
    variant_vertex_source.reserve(vertex_source.size() + defines.size());
    variant_vertex_source.append(vertex_source, 0, vertex_version_end + 1);
    variant_vertex_source += defines;
    variant_vertex_source.append(vertex_source, vertex_version_end + 1, std::string::npos);

    std::string variant_fragment_source;
    variant_fragment_source.reserve(fragment_source.size() + defines.size());
    variant_fragment_source.append(fragment_source, 0, fragment_version_end + 1);
    variant_fragment_source += defines;
    variant_fragment_source.append(
        fragment_source,
        fragment_version_end + 1,
        std::string::npos);

    Shader& shader = brush_shaders[variant_index];
    shader.destroy();
    shader.setName(name);
    shader.setSourceNames(
        std::string("assets/shaders/brush.vert+") + name,
        std::string("assets/shaders/brush.frag+") + name);
    if (!shader.loadFromSource(variant_vertex_source, variant_fragment_source)) {
        return false;
    }

    program_set.bindBrushShaderStaticUniforms(shader);
    cache_brush_uniforms(shader, &brush_uniforms[variant_index]);
    return true;
}

} // namespace

bool BrushProgramSet::initialize() {
    composite_shader.destroy();
    filter_apply_shader.destroy();
    source_over_shader.destroy();

    composite_shader.setName("StrokeCompositeShader");
    composite_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/stroke_composite.frag");
    filter_apply_shader.setName("FilterApplyShader");
    filter_apply_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/filter_apply.frag");
    source_over_shader.setName("SourceOverShader");
    source_over_shader.setSourceNames(
        "assets/shaders/composite.vert",
        "assets/shaders/source_over.frag");

    std::string composite_vert_src;
    std::string brush_vert_src;
    std::string composite_frag_src;
    std::string filter_apply_frag_src;
    std::string source_over_frag_src;
    std::string brush_frag_src;

    if (!Utilities::LoadString("assets/shaders/composite.vert", composite_vert_src) ||
        !Utilities::LoadString("assets/shaders/stroke_composite.frag", composite_frag_src) ||
        !Utilities::LoadString("assets/shaders/filter_apply.frag", filter_apply_frag_src) ||
        !Utilities::LoadString("assets/shaders/source_over.frag", source_over_frag_src) ||
        !Utilities::LoadString("assets/shaders/brush.vert", brush_vert_src) ||
        !Utilities::LoadString("assets/shaders/brush.frag", brush_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to load shader source files");
        return false;
    }

    for (int i = 0; i < kBrushShaderVariantCount; ++i) {
        brush_shaders[i].destroy();
        reset_uniform_locations(&brush_uniforms[i]);
    }

    for (int i = 0; i < kBrushShaderVariantCount; ++i) {
        if (!load_brush_shader_variant(
                brush_shaders,
                brush_uniforms,
                static_cast<BrushShaderVariant>(i),
                brush_vert_src,
                brush_frag_src,
                *this)) {
            ENGINE_LOG("BrushProgramSet::initialize - Failed to compile brush shader variant %d", i);
            return false;
        }
    }

    if (!composite_shader.loadFromSource(composite_vert_src, composite_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile stroke composite shader");
        return false;
    }
    cache_composite_uniforms(composite_shader, &composite_uniforms);

    GLuint composite_block_index =
        glGetUniformBlockIndex(composite_shader.getID(), "bufferBrushSettings");
    if (composite_block_index != GL_INVALID_INDEX) {
        glUniformBlockBinding(composite_shader.getID(), composite_block_index, 0);
    }

    composite_shader.use();
    if (composite_uniforms.u_canvas >= 0) {
        glUniform1i(composite_uniforms.u_canvas, 0);
    }
    if (composite_uniforms.u_scratch >= 0) {
        glUniform1i(composite_uniforms.u_scratch, 1);
    }
    if (composite_uniforms.u_noise_map >= 0) {
        glUniform1i(composite_uniforms.u_noise_map, 2);
    }

    if (!filter_apply_shader.loadFromSource(composite_vert_src, filter_apply_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile filter apply shader");
        return false;
    }
    cache_filter_apply_uniforms(filter_apply_shader, &filter_apply_uniforms);
    filter_apply_shader.use();
    if (filter_apply_uniforms.u_canvas >= 0) {
        glUniform1i(filter_apply_uniforms.u_canvas, 0);
    }
    if (filter_apply_uniforms.u_filter_result >= 0) {
        glUniform1i(filter_apply_uniforms.u_filter_result, 1);
    }
    if (filter_apply_uniforms.u_filter_mask >= 0) {
        glUniform1i(filter_apply_uniforms.u_filter_mask, 2);
    }

    if (!source_over_shader.loadFromSource(composite_vert_src, source_over_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile source-over shader");
        return false;
    }
    cache_source_over_uniforms(source_over_shader, &source_over_uniforms);
    source_over_shader.use();
    if (source_over_uniforms.u_source >= 0) {
        glUniform1i(source_over_uniforms.u_source, 1);
    }
    if (source_over_uniforms.u_destination >= 0) {
        glUniform1i(source_over_uniforms.u_destination, 0);
    }
    if (source_over_uniforms.u_use_source_rect_mapping >= 0) {
        glUniform1i(source_over_uniforms.u_use_source_rect_mapping, 0);
    }
    if (source_over_uniforms.u_has_destination >= 0) {
        glUniform1i(source_over_uniforms.u_has_destination, 0);
    }
    if (source_over_uniforms.u_output_premul >= 0) {
        glUniform1i(source_over_uniforms.u_output_premul, 0);
    }

    return true;
}

bool BrushProgramSet::recreate() {
    shutdown();
    return initialize();
}

void BrushProgramSet::shutdown() {
    for (Shader& shader : brush_shaders) {
        shader.destroy();
    }
    for (BrushShaderUniformLocations& uniforms : brush_uniforms) {
        reset_uniform_locations(&uniforms);
    }
    composite_shader.destroy();
    composite_uniforms = CompositeUniformLocations{};
    filter_apply_shader.destroy();
    filter_apply_uniforms = FilterApplyUniformLocations{};
    source_over_shader.destroy();
    source_over_uniforms = SourceOverUniformLocations{};
}

BrushProgramSelection BrushProgramSet::currentBrushProgram(
    const BrushSettings& settings,
    bool scratch_stores_color) const {
    const BrushShaderVariant variant = selectBrushVariant(settings, scratch_stores_color);
    const int index = static_cast<int>(variant);
    if (index < 0 || index >= kBrushShaderVariantCount) {
        return {};
    }
    const Shader& shader = brush_shaders[index];
    if (!shader.isValid()) {
        return {};
    }

    BrushProgramSelection selection;
    selection.shader = const_cast<Shader*>(&shader);
    selection.uniforms = &brush_uniforms[index];
    selection.variant = variant;
    return selection;
}

BrushProgramSelection BrushProgramSet::softMaskSegmentProgram() const {
    const int index = static_cast<int>(BrushShaderVariant::SoftMaskSegment);
    if (index < 0 || index >= kBrushShaderVariantCount) {
        return {};
    }
    const Shader& shader = brush_shaders[index];
    if (!shader.isValid()) {
        return {};
    }
    BrushProgramSelection selection;
    selection.shader = const_cast<Shader*>(&shader);
    selection.uniforms = &brush_uniforms[index];
    selection.variant = BrushShaderVariant::SoftMaskSegment;
    return selection;
}

const CompositeUniformLocations& BrushProgramSet::compositeUniforms() const {
    return composite_uniforms;
}

const FilterApplyUniformLocations& BrushProgramSet::filterApplyUniforms() const {
    return filter_apply_uniforms;
}

const SourceOverUniformLocations& BrushProgramSet::sourceOverUniforms() const {
    return source_over_uniforms;
}

void BrushProgramSet::bindBrushShaderStaticUniforms(Shader& shader) {
    GLuint block_index = glGetUniformBlockIndex(shader.getID(), "bufferBrushSettings");
    if (block_index != GL_INVALID_INDEX) {
        glUniformBlockBinding(shader.getID(), block_index, 0);
    }

    shader.use();
    auto set_sampler = [&](const char* name, int unit) {
        const GLint location = glGetUniformLocation(shader.getID(), name);
        if (location >= 0) {
            glUniform1i(location, unit);
        }
    };
    set_sampler("uBrushTip", 0);
    set_sampler("uBrushTipArray", 1);
    set_sampler("uMaskBrushTip", 2);
    set_sampler("uMaskBrushTipArray", 3);
    set_sampler("uCanvasState", 6);
}

BrushShaderVariant BrushProgramSet::selectBrushVariant(
    const BrushSettings& settings,
    bool scratch_stores_color) {
    if (settings.type == BrushType::Blur) {
        return BrushShaderVariant::Blur;
    }
    if (settings.type == BrushType::Liquify) {
        return BrushShaderVariant::Liquify;
    }
    if (settings.type == BrushType::Smudge) {
        switch (settings.smudge.mode) {
        case SmudgeMode::Blender:
            return BrushShaderVariant::SmudgeBlender;
        case SmudgeMode::KritaSmear:
            return BrushShaderVariant::SmudgeKritaSmear;
        case SmudgeMode::KritaDull:
            return BrushShaderVariant::SmudgeKritaDull;
        case SmudgeMode::Smear:
        default:
            return BrushShaderVariant::SmudgeSmear;
        }
    }
    if (samples_canvas_color(settings)) {
        return BrushShaderVariant::ColorMix;
    }
    if (scratch_stores_color) {
        return BrushShaderVariant::Color;
    }
    return BrushShaderVariant::Coverage;
}

} // namespace AnimationAPP
