#include "rendering/brush_program_set.h"

#include "platform/log.h"
#include "utils/utilities.h"

#include <string>

namespace AnimationAPP {

namespace {

bool samples_canvas_color(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           !settings.colorMix.isDefault();
}

bool load_brush_shader_variant(
    std::array<std::shared_ptr<Shader>, BrushProgramSet::kBrushShaderVariantCount>&
        brush_shaders,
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
    int tool = 0;
    int smudge_mode = 0;
    const char* name = "BrushCoverage";

    switch (variant) {
    case BrushShaderVariant::Coverage:
        name = "BrushCoverage";
        break;
    case BrushShaderVariant::Color:
        name = "BrushColor";
        output_color = 1;
        break;
    case BrushShaderVariant::ColorMix:
        name = "BrushColorMix";
        output_color = 1;
        samples_canvas = 1;
        break;
    case BrushShaderVariant::SmudgeSmear:
        name = "BrushSmudgeSmear";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 0;
        break;
    case BrushShaderVariant::SmudgeDull:
        name = "BrushSmudgeDull";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 1;
        break;
    case BrushShaderVariant::SmudgeBlender:
        name = "BrushSmudgeBlender";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 2;
        break;
    case BrushShaderVariant::SmudgeKritaSmear:
        name = "BrushSmudgeKritaSmear";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 3;
        break;
    case BrushShaderVariant::SmudgeKritaDull:
        name = "BrushSmudgeKritaDull";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 4;
        break;
    case BrushShaderVariant::SmudgeMyPaintClassic:
        name = "BrushSmudgeMyPaintClassic";
        output_color = 1;
        samples_canvas = 1;
        tool = 1;
        smudge_mode = 5;
        break;
    case BrushShaderVariant::Blur:
        name = "BrushBlur";
        output_color = 1;
        samples_canvas = 1;
        tool = 2;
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
    defines += "#define BRUSH_STATIC 1\n";
    defines += "#define BRUSH_OUTPUT_COLOR ";
    defines += std::to_string(output_color);
    defines += "\n#define BRUSH_SAMPLES_CANVAS ";
    defines += std::to_string(samples_canvas);
    defines += "\n#define BRUSH_TOOL ";
    defines += std::to_string(tool);
    defines += "\n#define BRUSH_SMUDGE_MODE ";
    defines += std::to_string(smudge_mode);
    defines += "\n#define BRUSH_CANVAS_LINEAR 1\n";
    defines += "#define BRUSH_SOFT_SEGMENT ";
    defines += variant == BrushShaderVariant::SoftMaskSegment ? "1\n" : "0\n";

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

    auto shader = std::make_shared<Shader>();
    shader->setName(name);
    if (!shader->loadFromSource(variant_vertex_source, variant_fragment_source)) {
        return false;
    }

    program_set.bindBrushShaderStaticUniforms(*shader);
    brush_shaders[variant_index] = std::move(shader);
    return true;
}

} // namespace

bool BrushProgramSet::initialize() {
    composite_shader = std::make_shared<Shader>();
    smudge_state_shader = std::make_shared<Shader>();

    composite_shader->setName("CompositeShader");
    smudge_state_shader->setName("SmudgeStateShader");

    std::string composite_vert_src;
    std::string brush_vert_src;
    std::string composite_frag_src;
    std::string brush_frag_src;
    std::string smudge_state_frag_src;

    if (!Utilities::LoadString("assets/shaders/composite.vert", composite_vert_src) ||
        !Utilities::LoadString("assets/shaders/composite.frag", composite_frag_src) ||
        !Utilities::LoadString("assets/shaders/brush.vert", brush_vert_src) ||
        !Utilities::LoadString("assets/shaders/brush.frag", brush_frag_src) ||
        !Utilities::LoadString("assets/shaders/smudge_state.frag", smudge_state_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to load shader source files");
        return false;
    }

    for (auto& shader : brush_shaders) {
        shader.reset();
    }

    for (int i = 0; i < kBrushShaderVariantCount; ++i) {
        if (!load_brush_shader_variant(
                brush_shaders,
                static_cast<BrushShaderVariant>(i),
                brush_vert_src,
                brush_frag_src,
                *this)) {
            ENGINE_LOG("BrushProgramSet::initialize - Failed to compile brush shader variant %d", i);
            return false;
        }
    }

    if (!composite_shader->loadFromSource(composite_vert_src, composite_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile composite shader");
        return false;
    }

    if (!smudge_state_shader->loadFromSource(composite_vert_src, smudge_state_frag_src)) {
        ENGINE_LOG("BrushProgramSet::initialize - Failed to compile smudge-state shader");
        return false;
    }

    GLuint composite_block_index =
        glGetUniformBlockIndex(composite_shader->getID(), "bufferBrushSettings");
    if (composite_block_index != GL_INVALID_INDEX) {
        glUniformBlockBinding(composite_shader->getID(), composite_block_index, 0);
    }

    composite_shader->use();
    composite_shader->setInt("uCanvas", 0);
    composite_shader->setInt("uScratch", 1);
    composite_shader->setInt("uNoiseMap", 2);
    composite_shader->setInt("uOutputScratchOnly", 0);

    smudge_state_shader->use();
    smudge_state_shader->setInt("uPreviousSmudgeState", 7);
    smudge_state_shader->setInt("uCanvasState", 6);

    return true;
}

bool BrushProgramSet::recreate() {
    shutdown();
    return initialize();
}

void BrushProgramSet::shutdown() {
    for (auto& shader : brush_shaders) {
        shader.reset();
    }
    composite_shader.reset();
    smudge_state_shader.reset();
}

Shader* BrushProgramSet::currentBrushShader(
    const BrushSettings& settings,
    bool scratch_stores_color) const {
    BrushShaderVariant variant = BrushShaderVariant::Coverage;
    if (settings.type == BrushType::Blur) {
        variant = BrushShaderVariant::Blur;
    } else if (settings.type == BrushType::Smudge) {
        switch (settings.smudge.mode) {
        case SmudgeMode::Dull:
            variant = BrushShaderVariant::SmudgeDull;
            break;
        case SmudgeMode::Blender:
            variant = BrushShaderVariant::SmudgeBlender;
            break;
        case SmudgeMode::KritaSmear:
            variant = BrushShaderVariant::SmudgeKritaSmear;
            break;
        case SmudgeMode::KritaDull:
            variant = BrushShaderVariant::SmudgeKritaDull;
            break;
        case SmudgeMode::MyPaintClassic:
            variant = BrushShaderVariant::SmudgeMyPaintClassic;
            break;
        case SmudgeMode::Smear:
        default:
            variant = BrushShaderVariant::SmudgeSmear;
            break;
        }
    } else if (samples_canvas_color(settings)) {
        variant = BrushShaderVariant::ColorMix;
    } else if (scratch_stores_color) {
        variant = BrushShaderVariant::Color;
    }

    const int index = static_cast<int>(variant);
    return brush_shaders[index].get();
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
    set_sampler("uSmudgeState", 7);
}

} // namespace AnimationAPP
