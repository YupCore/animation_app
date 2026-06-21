#include "rendering/raster/brush_program_set.h"

#include "brush_engine/stamp_packing.h"
#include "common/brush_settings_utils.h"
#include "common/log.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"

#include <string>

namespace AnimationAPP {

namespace {

void reset_uniform_locations(BrushShaderUniformLocations* uniforms) {
    if (!uniforms) {
        return;
    }
    *uniforms = BrushShaderUniformLocations{};
}

bool cache_brush_uniforms(
    Shader& shader,
    BrushShaderUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    reset_uniform_locations(uniforms);
    uniforms->u_projection = shader.getUniformLocation("uProjection");
    uniforms->u_canvas_texel_size = shader.getUniformLocation("uCanvasTexelSize");
    uniforms->u_instance_translation = shader.getUniformLocation("uInstanceTranslation");
    uniforms->u_realtime_preview_fast =
        shader.getUniformLocation("uRealtimePreviewFast");
    uniforms->u_use_texture = shader.getUniformLocation("uUseTexture");
    uniforms->u_use_texture_array = shader.getUniformLocation("uUseTextureArray");
    uniforms->u_layer_count = shader.getUniformLocation("uLayerCount");
    uniforms->u_tip_color_mode = shader.getUniformLocation("uTipColorMode");
    uniforms->u_brush_tip_channels = shader.getUniformLocation("uBrushTipChannels");
    uniforms->u_masking_enabled = shader.getUniformLocation("uMaskingEnabled");
    uniforms->u_mask_use_texture = shader.getUniformLocation("uMaskUseTexture");
    uniforms->u_mask_use_texture_array =
        shader.getUniformLocation("uMaskUseTextureArray");
    uniforms->u_mask_layer_count = shader.getUniformLocation("uMaskLayerCount");
    uniforms->u_mask_composite_op = shader.getUniformLocation("uMaskCompositeOp");
    uniforms->u_canvas_state_premul_linear =
        shader.getUniformLocation("uCanvasStatePremulLinear");
    return true;
}

bool cache_composite_uniforms(
    Shader& shader,
    CompositeUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = CompositeUniformLocations{};
    uniforms->u_canvas = shader.getUniformLocation("uCanvas");
    uniforms->u_scratch = shader.getUniformLocation("uScratch");
    uniforms->u_noise_map = shader.getUniformLocation("uNoiseMap");
    uniforms->u_scratch_stores_color =
        shader.getUniformLocation("uScratchStoresColor");
    return true;
}

bool cache_filter_apply_uniforms(
    Shader& shader,
    FilterApplyUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = FilterApplyUniformLocations{};
    uniforms->u_canvas = shader.getUniformLocation("uCanvas");
    uniforms->u_filter_result = shader.getUniformLocation("uFilterResult");
    uniforms->u_filter_mask = shader.getUniformLocation("uFilterMask");
    return true;
}

bool cache_source_over_uniforms(
    Shader& shader,
    SourceOverUniformLocations* uniforms) {
    if (!uniforms) {
        return false;
    }
    *uniforms = SourceOverUniformLocations{};
    uniforms->u_source = shader.getUniformLocation("uSource");
    uniforms->u_destination = shader.getUniformLocation("uDestination");
    uniforms->u_dest_rect = shader.getUniformLocation("uDestRect");
    uniforms->u_source_origin = shader.getUniformLocation("uSourceOrigin");
    uniforms->u_canvas_size = shader.getUniformLocation("uCanvasSize");
    uniforms->u_source_size = shader.getUniformLocation("uSourceSize");
    uniforms->u_use_source_rect_mapping =
        shader.getUniformLocation("uUseSourceRectMapping");
    uniforms->u_has_destination = shader.getUniformLocation("uHasDestination");
    uniforms->u_output_premul = shader.getUniformLocation("uOutputPremul");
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
    defines += "\n#define BRUSH_SOFT_SEGMENT ";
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
    render_debug_log_gl_errors("BrushProgramSet::load_brush_shader_variant after static uniforms");
    cache_brush_uniforms(shader, &brush_uniforms[variant_index]);
    render_debug_log_gl_errors("BrushProgramSet::load_brush_shader_variant after cache uniforms");
    return true;
}

} // namespace

bool BrushProgramSet::createInstanceMeshes() {
    quad_mesh = std::make_unique<Mesh>();
    quad_mesh->setName("BrushMesh");
    color_quad_mesh = std::make_unique<Mesh>();
    color_quad_mesh->setName("BrushColorMesh");
    color_mix_quad_mesh = std::make_unique<Mesh>();
    color_mix_quad_mesh->setName("BrushColorMixMesh");
    blur_quad_mesh = std::make_unique<Mesh>();
    blur_quad_mesh->setName("BrushBlurMesh");
    smudge_quad_mesh = std::make_unique<Mesh>();
    smudge_quad_mesh->setName("BrushSmudgeMesh");
    soft_mask_segment_mesh = std::make_unique<Mesh>();
    soft_mask_segment_mesh->setName("SoftMaskSegmentMesh");

    constexpr std::size_t coverage_stride =
        packed_stamp::kCoverageStampWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> coverage_attribs{
        {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride, (void*)0, 1},
        {1, 1, GL_FLOAT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageSizeWord * sizeof(std::uint32_t)), 1},
        {2, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageRotationPackedWord * sizeof(std::uint32_t)), 1},
        {3, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageOpacityFlowWord * sizeof(std::uint32_t)), 1},
        {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageAspectMaskScaleWord * sizeof(std::uint32_t)), 1},
        {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageFlagsWord * sizeof(std::uint32_t)), 1},
        {6, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageMaterialHardnessSoftnessWord * sizeof(std::uint32_t)), 1},
        {7, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageMaterialSharpnessMaskRatioWord * sizeof(std::uint32_t)), 1},
        {8, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageMaskOpacityFlowWord * sizeof(std::uint32_t)), 1},
        {9, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageMaskScatterWord * sizeof(std::uint32_t)), 1},
        {10, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)coverage_stride,
         (void*)(packed_stamp::kCoverageMaskMirrorFlagsWord * sizeof(std::uint32_t)), 1},
    };

    constexpr std::size_t soft_segment_stride =
        packed_stamp::kSoftSegmentWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> soft_segment_attribs{
        {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)soft_segment_stride, (void*)0, 1},
        {1, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)soft_segment_stride,
         (void*)(packed_stamp::kSegmentEndPositionWord * sizeof(std::uint32_t)), 1},
        {2, 1, GL_FLOAT, GL_FALSE, (GLsizei)soft_segment_stride,
         (void*)(packed_stamp::kSegmentStartSizeWord * sizeof(std::uint32_t)), 1},
        {3, 1, GL_FLOAT, GL_FALSE, (GLsizei)soft_segment_stride,
         (void*)(packed_stamp::kSegmentEndSizeWord * sizeof(std::uint32_t)), 1},
        {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)soft_segment_stride,
         (void*)(packed_stamp::kSegmentStartOpacityFlowWord * sizeof(std::uint32_t)), 1},
        {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)soft_segment_stride,
         (void*)(packed_stamp::kSegmentEndOpacityFlowWord * sizeof(std::uint32_t)), 1},
    };

    auto make_common_attribs = [](std::size_t stride) {
        return std::vector<VertexAttribute>{
            {0, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride, (void*)0, 1},
            {1, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kSizeWord * sizeof(std::uint32_t)), 1},
            {2, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kRotationPackedWord * sizeof(std::uint32_t)), 1},
            {3, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kOpacityFlowWord * sizeof(std::uint32_t)), 1},
            {4, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kAspectMaskScaleWord * sizeof(std::uint32_t)), 1},
            {5, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kFlagsWord * sizeof(std::uint32_t)), 1},
            {6, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kMaterialHardnessSoftnessWord * sizeof(std::uint32_t)), 1},
            {7, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kMaterialSharpnessMaskRatioWord * sizeof(std::uint32_t)), 1},
            {8, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kMaskOpacityFlowWord * sizeof(std::uint32_t)), 1},
            {9, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kMaskScatterWord * sizeof(std::uint32_t)), 1},
            {10, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(packed_stamp::kMaskMirrorFlagsWord * sizeof(std::uint32_t)), 1},
        };
    };

    const auto append_uint_attrib = [](std::vector<VertexAttribute>& attribs,
                                       std::size_t stride,
                                       GLuint location,
                                       std::size_t word) {
        attribs.push_back(
            {location, 1, GL_UNSIGNED_INT, GL_FALSE, (GLsizei)stride,
             (void*)(word * sizeof(std::uint32_t)), 1});
    };

    constexpr std::size_t color_stride =
        packed_stamp::kColorStampWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> color_attribs = make_common_attribs(color_stride);
    append_uint_attrib(color_attribs, color_stride, 11, packed_stamp::kPaintColorWord);

    constexpr std::size_t color_mix_stride =
        packed_stamp::kColorMixStampWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> color_mix_attribs = make_common_attribs(color_mix_stride);
    append_uint_attrib(
        color_mix_attribs, color_mix_stride, 11, packed_stamp::kPaintColorWord);
    append_uint_attrib(
        color_mix_attribs, color_mix_stride, 12, packed_stamp::kMixDarkenWord);

    constexpr std::size_t blur_stride =
        packed_stamp::kBlurStampWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> blur_attribs = make_common_attribs(blur_stride);
    append_uint_attrib(
        blur_attribs, blur_stride, 11, packed_stamp::kBlurStrengthRadiusWord);

    constexpr std::size_t smudge_stride =
        packed_stamp::kSmudgeStampWordCount * sizeof(std::uint32_t);
    std::vector<VertexAttribute> smudge_attribs = make_common_attribs(smudge_stride);
    append_uint_attrib(smudge_attribs, smudge_stride, 11, packed_stamp::kPaintColorWord);
    append_uint_attrib(
        smudge_attribs, smudge_stride, 12, packed_stamp::kSmudgePickupLengthWord);
    append_uint_attrib(
        smudge_attribs, smudge_stride, 13, packed_stamp::kSmudgeRadiusBlendWord);
    append_uint_attrib(
        smudge_attribs, smudge_stride, 14, packed_stamp::kStrokeDirectionWord);
    append_uint_attrib(
        smudge_attribs, smudge_stride, 15, packed_stamp::kPreviousDabOffsetWord);

    quad_mesh->setInstanceData(nullptr, 0, coverage_attribs, GL_STREAM_DRAW);
    color_quad_mesh->setInstanceData(nullptr, 0, color_attribs, GL_STREAM_DRAW);
    color_mix_quad_mesh->setInstanceData(nullptr, 0, color_mix_attribs, GL_STREAM_DRAW);
    blur_quad_mesh->setInstanceData(nullptr, 0, blur_attribs, GL_STREAM_DRAW);
    smudge_quad_mesh->setInstanceData(nullptr, 0, smudge_attribs, GL_STREAM_DRAW);
    soft_mask_segment_mesh->setInstanceData(
        nullptr, 0, soft_segment_attribs, GL_STREAM_DRAW);
    return quad_mesh->isValid() &&
           color_quad_mesh->isValid() &&
           color_mix_quad_mesh->isValid() &&
           blur_quad_mesh->isValid() &&
           smudge_quad_mesh->isValid() &&
           soft_mask_segment_mesh->isValid();
}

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

    composite_shader.bindUniformBlock("bufferBrushSettings", 0, "BrushProgramSet::initialize composite");

    {
        const ScopedProgram program_scope(composite_shader.getID());
        composite_shader.bindSamplerUnit("uCanvas", 0);
        composite_shader.bindSamplerUnit("uScratch", 1);
        composite_shader.bindSamplerUnit("uNoiseMap", 2);
    }
    render_debug_log_gl_errors("BrushProgramSet::initialize after composite sampler uniforms");

    if (!filter_apply_shader.loadFromSource(composite_vert_src, filter_apply_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile filter apply shader");
        return false;
    }
    cache_filter_apply_uniforms(filter_apply_shader, &filter_apply_uniforms);
    {
        const ScopedProgram program_scope(filter_apply_shader.getID());
        filter_apply_shader.bindSamplerUnit("uCanvas", 0);
        filter_apply_shader.bindSamplerUnit("uFilterResult", 1);
        filter_apply_shader.bindSamplerUnit("uFilterMask", 2);
    }
    render_debug_log_gl_errors("BrushProgramSet::initialize after filter sampler uniforms");

    if (!source_over_shader.loadFromSource(composite_vert_src, source_over_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile source-over shader");
        return false;
    }
    cache_source_over_uniforms(source_over_shader, &source_over_uniforms);
    {
        const ScopedProgram program_scope(source_over_shader.getID());
        source_over_shader.bindSamplerUnit("uSource", 1);
        source_over_shader.bindSamplerUnit("uDestination", 0);
        source_over_shader.setInt("uUseSourceRectMapping", 0);
        source_over_shader.setInt("uHasDestination", 0);
        source_over_shader.setInt("uOutputPremul", 0);
    }
    render_debug_log_gl_errors("BrushProgramSet::initialize after source-over uniforms");

    return createInstanceMeshes();
}

bool BrushProgramSet::recreate() {
    shutdown();
    return initialize();
}

bool BrushProgramSet::reloadShaders() {
    ENGINE_LOG("BrushProgramSet::reloadShaders - reloading all shaders from disk");
    return recreate();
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
    quad_mesh.reset();
    color_quad_mesh.reset();
    color_mix_quad_mesh.reset();
    blur_quad_mesh.reset();
    smudge_quad_mesh.reset();
    soft_mask_segment_mesh.reset();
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
    shader.bindUniformBlock("bufferBrushSettings", 0, "BrushProgramSet::bindBrushShaderStaticUniforms");
    render_debug_log_gl_errors("BrushProgramSet::bindBrushShaderStaticUniforms after uniform block");

    const ScopedProgram program_scope(shader.getID());
    shader.bindSamplerUnit("uBrushTip", 0);
    shader.bindSamplerUnit("uBrushTipArray", 1);
    shader.bindSamplerUnit("uMaskBrushTip", 2);
    shader.bindSamplerUnit("uMaskBrushTipArray", 3);
    shader.bindSamplerUnit("uCanvasState", 6);
    render_debug_log_gl_errors("BrushProgramSet::bindBrushShaderStaticUniforms after samplers");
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
    if (brush_samples_canvas_color(settings)) {
        return BrushShaderVariant::ColorMix;
    }
    if (scratch_stores_color) {
        return BrushShaderVariant::Color;
    }
    return BrushShaderVariant::Coverage;
}

} // namespace AnimationAPP
