#include "rendering/raster/brush_tool_state.h"

#include "brush_engine/brush_preset_store.h"
#include "brush_engine/stamp_packing.h"
#include "io/media/media_importer.h"
#include "common/log.h"
#include "gpu/framebuffer.h"
#include "rendering/raster/brush_program_set.h"
#include "gpu/gl_helpers.h"
#include "gpu/uniform_buffer.h"
#include "rendering/render_debug.h"
#include "common/utilities.h"

#include <algorithm>
#include <cstring>
#include <gtc/matrix_transform.hpp>
#include <gtc/type_ptr.hpp>
#include <queue>
#include <utility>

namespace AnimationAPP {

namespace {

void coverage_to_outline(
    const std::uint8_t* coverage,
    int width,
    int height,
    std::vector<std::uint8_t>& outline) {
    outline.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0u);
    if (!coverage || width <= 0 || height <= 0) {
        return;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::vector<std::uint8_t> inside(pixel_count, 0u);
    std::vector<std::uint8_t> outside(pixel_count, 0u);
    std::queue<int> pending;

    for (std::size_t i = 0; i < pixel_count; ++i) {
        inside[i] = coverage[i] > 8u ? 1u : 0u;
    }

    const auto enqueue_outside = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        const int index = y * width + x;
        if (inside[static_cast<std::size_t>(index)] ||
            outside[static_cast<std::size_t>(index)]) {
            return;
        }
        outside[static_cast<std::size_t>(index)] = 1u;
        pending.push(index);
    };

    for (int x = 0; x < width; ++x) {
        enqueue_outside(x, 0);
        enqueue_outside(x, height - 1);
    }
    for (int y = 0; y < height; ++y) {
        enqueue_outside(0, y);
        enqueue_outside(width - 1, y);
    }

    while (!pending.empty()) {
        const int index = pending.front();
        pending.pop();
        const int x = index % width;
        const int y = index / width;
        enqueue_outside(x - 1, y);
        enqueue_outside(x + 1, y);
        enqueue_outside(x, y - 1);
        enqueue_outside(x, y + 1);
    }

    const auto solid_at = [&](int x, int y) -> bool {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return false;
        }
        return outside[static_cast<std::size_t>(y * width + x)] == 0u;
    };

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            bool has_solid = false;
            bool has_empty = false;
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const bool solid = solid_at(x + ox, y + oy);
                    has_solid = has_solid || solid;
                    has_empty = has_empty || !solid;
                }
            }
            if (has_solid && has_empty) {
                outline[static_cast<std::size_t>(y * width + x)] = 255u;
            }
        }
    }
}

void clear_brush_tip_outline_cache(BrushRuntimeResources& runtime) {
    runtime.brushTipOutlineTexture.reset();
    runtime.brushTipOutlineTextureArray.reset();
}

bool create_outline_texture(
    const char* name,
    int width,
    int height,
    const std::vector<std::uint8_t>& outline,
    std::shared_ptr<Texture>& out_texture) {
    auto texture = std::make_shared<Texture>();
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = width;
    desc.height = height;
    desc.internal_format = GL_R8;
    desc.format = GL_RED;
    desc.type = GL_UNSIGNED_BYTE;
    desc.usage_intent = ResourceUsageIntent::SourceTexture;
    desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] create_outline_texture name=%s size=%dx%d bytes=%zu",
            name ? name : "<null>",
            width,
            height,
            outline.size());
        render_debug_log_gl_errors("create_outline_texture before Texture::create");
    }
    if (!texture->create(name, desc, outline.data())) {
        return false;
    }
    texture->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    out_texture = std::move(texture);
    return true;
}

bool create_outline_texture_array(
    const char* name,
    int width,
    int height,
    int layers,
    const std::vector<std::uint8_t>& outline,
    std::shared_ptr<Texture>& out_texture_array) {
    auto texture_array = std::make_shared<Texture>();
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D_ARRAY;
    desc.width = width;
    desc.height = height;
    desc.layer_count = layers;
    desc.internal_format = GL_R8;
    desc.format = GL_RED;
    desc.type = GL_UNSIGNED_BYTE;
    desc.usage_intent = ResourceUsageIntent::SourceTexture;
    desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] create_outline_texture_array name=%s size=%dx%dx%d bytes=%zu",
            name ? name : "<null>",
            width,
            height,
            layers,
            outline.size());
        render_debug_log_gl_errors("create_outline_texture_array before Texture::create");
    }
    if (!texture_array->create(name, desc, outline.data())) {
        return false;
    }
    texture_array->setParameters(GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    out_texture_array = std::move(texture_array);
    return true;
}

bool is_analytic_brush_tip_preview(
    const BrushSettings& settings,
    const BrushRuntimeResources& runtime) {
    return settings.dabShape == DabShape::Ellipse &&
           !runtime.brushTexture &&
           !runtime.brushTextureArray &&
           !runtime.maskTexture &&
           !runtime.maskTextureArray &&
           settings.density >= 0.999f &&
           settings.randomness <= 0.001f &&
           settings.hfade >= 0.999f &&
           settings.vfade >= 0.999f;
}

} // namespace

BrushToolState::BrushToolState()
    : m_settings(make_default_brush_settings()) {}

bool BrushBakeContext::isValid() const {
    return programs &&
           brush_settings_ubo &&
           quad_mesh &&
           quad_mesh->isValid();
}

bool BrushToolState::prepareDerivedGpuResources(
    const BrushBakeContext* bake_context) {
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] BrushToolState::prepareDerivedGpuResources programs=%p ubo=%p quad=%p quad_valid=%d brushTipURI=%s maskURI=%s",
            bake_context ? static_cast<void*>(bake_context->programs) : nullptr,
            bake_context ? static_cast<void*>(bake_context->brush_settings_ubo) : nullptr,
            bake_context ? static_cast<void*>(bake_context->quad_mesh) : nullptr,
            bake_context && bake_context->quad_mesh && bake_context->quad_mesh->isValid() ? 1 : 0,
            m_settings.brushTipURI.c_str(),
            m_settings.maskURI.c_str());
        render_debug_log_gl_errors("BrushToolState::prepareDerivedGpuResources begin");
    }
    if (!ensureDerivedGpuResources(bake_context)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::prepareDerivedGpuResources - failed programs=%p ubo=%p quad=%p brushTipURI=%s maskURI=%s",
            bake_context ? static_cast<void*>(bake_context->programs) : nullptr,
            bake_context ? static_cast<void*>(bake_context->brush_settings_ubo) : nullptr,
            bake_context ? static_cast<void*>(bake_context->quad_mesh) : nullptr,
            m_settings.brushTipURI.c_str(),
            m_settings.maskURI.c_str());
        return false;
    }
    return true;
}

int BrushToolState::applySettings(const BrushSettings& settings) {
    const std::string previous_brush_tip_uri = m_settings.brushTipURI;
    const std::string previous_mask_uri = m_settings.maskURI;
    BrushRuntimeResources next_runtime = m_resources;
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] BrushToolState::applySettings begin oldTip=%s newTip=%s oldMask=%s newMask=%s",
            previous_brush_tip_uri.c_str(),
            settings.brushTipURI.c_str(),
            previous_mask_uri.c_str(),
            settings.maskURI.c_str());
        render_debug_log_gl_errors("BrushToolState::applySettings begin");
    }

    if (settings.brushTipURI.empty()) {
        clear_main_brush_runtime_resources(next_runtime);
    } else if (settings.brushTipURI == previous_brush_tip_uri &&
               (next_runtime.brushTexture || next_runtime.brushTextureArray)) {
        // Keep existing derived GPU resources.
    } else {
        BrushRuntimeResources candidate = next_runtime;
        if (!load_main_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        next_runtime = std::move(candidate);
    }

    if (settings.maskURI.empty()) {
        clear_mask_brush_runtime_resources(next_runtime);
    } else if (settings.maskURI == previous_mask_uri &&
               (next_runtime.maskTexture || next_runtime.maskTextureArray)) {
        next_runtime.maskLayerSelection = settings.maskingBrush.maskLayerSelection;
    } else {
        BrushRuntimeResources candidate = next_runtime;
        if (!load_mask_brush_runtime_resources(settings, candidate)) {
            return 2;
        }
        next_runtime = std::move(candidate);
    }

    m_settings = settings;
    m_resources = std::move(next_runtime);
    return ensureDerivedGpuResources(nullptr) ? 0 : 2;
}

bool BrushToolState::reloadResources() {
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::reloadResources - begin brushTipURI=%s maskURI=%s",
            m_settings.brushTipURI.c_str(),
            m_settings.maskURI.c_str());
    }
    BrushRuntimeResources rebuilt;
    if (!load_main_brush_runtime_resources(m_settings, rebuilt)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::reloadResources - failed to load main brush resources uri=%s",
            m_settings.brushTipURI.c_str());
        return false;
    }
    if (!load_mask_brush_runtime_resources(m_settings, rebuilt)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::reloadResources - failed to load mask resources uri=%s",
            m_settings.maskURI.c_str());
        return false;
    }
    m_resources = std::move(rebuilt);
    if (!ensureDerivedGpuResources(nullptr)) {
        ENGINE_LOG_ERROR("BrushToolState::reloadResources - failed to rebuild derived resources");
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG("BrushToolState::reloadResources - success");
    }
    return true;
}

void BrushToolState::releaseGpuResourcesForContextLoss() {
    clear_main_brush_runtime_resources(m_resources);
    clear_mask_brush_runtime_resources(m_resources);
    m_resources.noiseMap.reset();
}

bool BrushToolState::ensureDerivedGpuResources(
    const BrushBakeContext* bake_context) {
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] BrushToolState::ensureDerivedGpuResources begin noise=%p tip_tex=%p tip_array=%p outline_tex=%p outline_array=%p programs=%p ubo=%p quad=%p",
            static_cast<void*>(m_resources.noiseMap.get()),
            static_cast<void*>(m_resources.brushTexture.get()),
            static_cast<void*>(m_resources.brushTextureArray.get()),
            static_cast<void*>(m_resources.brushTipOutlineTexture.get()),
            static_cast<void*>(m_resources.brushTipOutlineTextureArray.get()),
            bake_context ? static_cast<void*>(bake_context->programs) : nullptr,
            bake_context ? static_cast<void*>(bake_context->brush_settings_ubo) : nullptr,
            bake_context ? static_cast<void*>(bake_context->quad_mesh) : nullptr);
        render_debug_log_gl_errors("BrushToolState::ensureDerivedGpuResources begin");
    }
    if (!loadNoiseMap()) {
        ENGINE_LOG_ERROR("BrushToolState::ensureDerivedGpuResources - noise map load failed");
        return false;
    }
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("BrushToolState::ensureDerivedGpuResources after loadNoiseMap");
    }
    if (!rebuildBrushTipOutlineCache(bake_context)) {
        ENGINE_LOG_ERROR("BrushToolState::ensureDerivedGpuResources - brush tip outline cache rebuild failed");
        return false;
    }
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("BrushToolState::ensureDerivedGpuResources after rebuildBrushTipOutlineCache");
    }
    return true;
}

bool BrushToolState::loadNoiseMap() {
    if (m_resources.noiseMap && m_resources.noiseMap->isValid()) {
        return true;
    }

    std::vector<std::uint8_t> file_data;
    if (!Utilities::LoadFile("assets/textures/noise.png", file_data)) {
        ENGINE_LOG_ERROR("BrushToolState::loadNoiseMap - failed to read assets/textures/noise.png");
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::loadNoiseMap - read assets/textures/noise.png bytes=%zu",
            file_data.size());
    }

    ImageRgba8 decoded;
    if (!read_image_rgba8(
            file_data.data(),
            file_data.size(),
            "assets/textures/noise.png",
            &decoded)) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - failed to decode assets/textures/noise.png bytes=%zu",
            file_data.size());
        return false;
    }
    if (decoded.width <= 0 || decoded.height <= 0 ||
        decoded.pixels.size() != static_cast<std::size_t>(decoded.width) *
                                     static_cast<std::size_t>(decoded.height) * 4u) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - invalid decoded layout size=%dx%d bytes=%zu",
            decoded.width,
            decoded.height,
            decoded.pixels.size());
        return false;
    }

    // The brush shader samples noise as (r + g + b) / 3.0 and ignores alpha,
    // so the GL format choice is purely a memory-layout decision. Upload as
    // RGBA8 directly from the MediaDecoder buffer — no repack needed.
    auto noise_map = std::make_shared<Texture>();
    const bool created = noise_map->create(
        "NoiseMap",
        decoded.width,
        decoded.height,
        decoded.pixels.data(),
        GL_RGBA8,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        GpuResourceRestorePolicy::Rebuildable);
    if (!created) {
        ENGINE_LOG_ERROR(
            "BrushToolState::loadNoiseMap - failed to create GL texture size=%dx%d",
            decoded.width,
            decoded.height);
        return false;
    }

    noise_map->setParameters(GL_NEAREST, GL_NEAREST, GL_REPEAT, GL_REPEAT);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "BrushToolState::loadNoiseMap - created GL texture id=%u size=%dx%d",
            noise_map->getID(),
            decoded.width,
            decoded.height);
    }
    m_resources.noiseMap = std::move(noise_map);
    return true;
}

bool BrushToolState::bakeBrushTipCoverageLayer(
    const BrushBakeContext& bake_context,
    int width,
    int height,
    float layer_index,
    std::vector<std::uint8_t>* out_coverage) {
    if (!out_coverage || width <= 0 || height <= 0 || !bake_context.isValid()) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] bakeBrushTipCoverageLayer reject out=%p size=%dx%d ubo=%p quad=%p quad_valid=%d programs=%p",
                static_cast<void*>(out_coverage),
                width,
                height,
                static_cast<void*>(bake_context.brush_settings_ubo),
                static_cast<void*>(bake_context.quad_mesh),
                bake_context.quad_mesh && bake_context.quad_mesh->isValid() ? 1 : 0,
                static_cast<void*>(bake_context.programs));
        }
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer begin size=%dx%d layer=%.3f tip_tex=%u tip_array=%u mask_tex=%u mask_array=%u",
            width,
            height,
            layer_index,
            m_resources.brushTexture ? m_resources.brushTexture->getID() : 0u,
            m_resources.brushTextureArray ? m_resources.brushTextureArray->getID() : 0u,
            m_resources.maskTexture ? m_resources.maskTexture->getID() : 0u,
            m_resources.maskTextureArray ? m_resources.maskTextureArray->getID() : 0u);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer begin");
    }

    BrushSettings bake_settings = m_settings;
    bake_settings.maskingBrush.enabled = false;
    bake_settings.colorMix = ColorMixSettings{};
    bake_settings.type =
        (m_resources.brushTexture || m_resources.brushTextureArray)
            ? BrushType::Texture
            : BrushType::Standard;

    if (render_debug_enabled()) {
        GLint array_buffer = 0;
        GLint uniform_buffer = 0;
        GLint uniform_binding0 = 0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_buffer);
        glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &uniform_buffer);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &uniform_binding0);
        GLint ubo_size = -1;
        const GLuint ubo_id = bake_context.brush_settings_ubo
            ? bake_context.brush_settings_ubo->getID()
            : 0u;
        if (ubo_id != 0u) {
            const ScopedBufferBinding uniform_buffer(GL_UNIFORM_BUFFER, ubo_id);
            glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &ubo_size);
        }
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer before ubo update settings_type=%d bake_type=%d brush_tip_uri=%s array_buffer=%d uniform_buffer=%d uniform_binding0=%d ubo=%u is_buffer=%d ubo_size=%d expected_ubo_size=%zu",
            static_cast<int>(m_settings.type),
            static_cast<int>(bake_settings.type),
            m_settings.brushTipURI.c_str(),
            array_buffer,
            uniform_buffer,
            uniform_binding0,
            ubo_id,
            glIsBuffer(ubo_id) ? 1 : 0,
            ubo_size,
            bake_context.brush_settings_ubo
                ? bake_context.brush_settings_ubo->getDesc().size
                : 0u);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer before ubo update");
    }

    bake_context.brush_settings_ubo->update(make_brush_settings_layout(bake_settings));
    bake_context.brush_settings_ubo->bindBase(0);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after ubo update");
    }

    Framebuffer coverage_target;
    if (!coverage_target.create(
            "BrushTipCoverageBake",
            width,
            height,
            false,
            GL_R8,
            GL_RED,
            GL_UNSIGNED_BYTE,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE)) {
        return false;
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer coverage target fbo=%u tex=%u",
            coverage_target.getID(),
            coverage_target.getColorTexture() ? coverage_target.getColorTexture()->getID() : 0u);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after coverage fbo create");
    }
    GlHelpers::bindFramebuffer(coverage_target, true);
    GlHelpers::clearFramebuffer(coverage_target, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::bindFramebuffer(coverage_target, true);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after bind/clear");
    }

    const BrushProgramSelection program =
        bake_context.programs->currentBrushProgram(bake_settings, false);
    Shader* shader = program.shader;
    const BrushShaderUniformLocations* uniforms = program.uniforms;
    if (!shader || !uniforms) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] bakeBrushTipCoverageLayer missing shader/uniforms shader=%p uniforms=%p",
                static_cast<void*>(shader),
                static_cast<const void*>(uniforms));
        }
        return false;
    }

    if (render_debug_enabled()) {
        GLint current_program = 0;
        GLint uniform_binding = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &current_program);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &uniform_binding);
        GLint ubo_size = -1;
        const GLuint ubo_id = bake_context.brush_settings_ubo
            ? bake_context.brush_settings_ubo->getID()
            : 0u;
        if (ubo_id != 0u) {
            const ScopedBufferBinding uniform_buffer(GL_UNIFORM_BUFFER, ubo_id);
            glGetBufferParameteriv(GL_UNIFORM_BUFFER, GL_BUFFER_SIZE, &ubo_size);
        }
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer program variant=%d program=%u is_program=%d current_program=%d ubo=%u is_buffer=%d ubo_size=%d ubo_binding0=%d expected_ubo_size=%zu",
            static_cast<int>(program.variant),
            shader->getID(),
            glIsProgram(shader->getID()) ? 1 : 0,
            current_program,
            ubo_id,
            glIsBuffer(ubo_id) ? 1 : 0,
            ubo_size,
            uniform_binding,
            bake_context.brush_settings_ubo
                ? bake_context.brush_settings_ubo->getDesc().size
                : 0u);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer before shader use");
    }

    const ScopedProgram shader_program(shader->getID());
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after shader use");
    }
    const glm::mat4 projection = glm::ortho(
        0.0f,
        static_cast<float>(width),
        static_cast<float>(height),
        0.0f,
        -1.0f,
        1.0f);
    shader->setMat4(uniforms->u_projection, glm::value_ptr(projection));
    shader->setVec2(
        uniforms->u_canvas_texel_size,
        width > 0 ? 1.0f / static_cast<float>(width) : 0.0f,
        height > 0 ? 1.0f / static_cast<float>(height) : 0.0f);
    shader->setVec2(uniforms->u_instance_translation, 0.0f, 0.0f);

    const bool use_texture_array =
        m_resources.brushTextureArray && m_resources.brushTextureArray->isValid();
    const bool use_texture =
        !use_texture_array && m_resources.brushTexture && m_resources.brushTexture->isValid();
    shader->setInt(uniforms->u_use_texture, use_texture ? 1 : 0);
    shader->setInt(uniforms->u_use_texture_array, use_texture_array ? 1 : 0);
    shader->setInt(
        uniforms->u_layer_count,
        use_texture_array ? m_resources.brushTextureArray->getLayerCount() : 0);

    const int brush_tip_channels =
        use_texture_array && m_resources.brushTextureArray
            ? m_resources.brushTextureArray->getChannelCount()
            : (use_texture && m_resources.brushTexture
                ? m_resources.brushTexture->getChannelCount()
                : 0);
    const bool bake_uses_alpha_coverage = brush_tip_channels >= 4;
    shader->setInt(
        uniforms->u_tip_color_mode,
        (bake_uses_alpha_coverage || uses_source_image_tip_color(bake_settings)) ? 1 : 0);
    shader->setInt(uniforms->u_brush_tip_channels, brush_tip_channels);
    shader->setInt(uniforms->u_masking_enabled, 0);
    shader->setInt(uniforms->u_mask_use_texture, 0);
    shader->setInt(uniforms->u_mask_use_texture_array, 0);
    shader->setInt(uniforms->u_mask_layer_count, 0);
    shader->setInt(uniforms->u_mask_composite_op, 0);

    if (use_texture_array) {
        m_resources.brushTextureArray->bind(GlHelpers::kScratchTextureUnit);
    } else if (use_texture) {
        m_resources.brushTexture->bind(GlHelpers::kBrushTextureUnit);
    }
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer texture bind use_texture=%d use_array=%d channels=%d alpha_coverage=%d layer_count=%d",
            use_texture ? 1 : 0,
            use_texture_array ? 1 : 0,
            brush_tip_channels,
            bake_uses_alpha_coverage ? 1 : 0,
            use_texture_array && m_resources.brushTextureArray
                ? m_resources.brushTextureArray->getLayerCount()
                : 0);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after uniforms/texture bind");
    }

    const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);

    std::vector<std::uint32_t> stamp;
    stamp.reserve(packed_stamp::kCoverageStampWordCount);
    append_packed_coverage_stamp(
        stamp,
        glm::vec2(static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f),
        static_cast<float>(width),
        0.0f,
        0.0f,
        1.0f,
        1.0f,
        height > 0 ? static_cast<float>(height) / static_cast<float>(width) : 1.0f,
        1.0f,
        layer_index,
        0.0f,
        0.0f,
        0.0f,
        std::clamp(bake_settings.hardness.baseValue, 0.0f, 1.0f),
        std::clamp(bake_settings.softness.baseValue, 0.0f, 1.0f),
        std::clamp(bake_settings.sharpness.baseValue, 0.0f, 32.0f),
        1.0f,
        1.0f,
        1.0f,
        glm::vec2(0.0f),
        0.0f,
        0.0f,
        0u);

    bake_context.quad_mesh->updateInstanceData(stamp.data(), stamp.size() * sizeof(std::uint32_t));
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after updateInstanceData");
    }
    bake_context.quad_mesh->drawInstanced(GL_TRIANGLE_STRIP, 4, 1);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after drawInstanced");
    }

    Texture* coverage_texture = coverage_target.getColorTexture();
    *out_coverage =
        coverage_texture ? coverage_texture->read() : std::vector<std::uint8_t>{};
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] bakeBrushTipCoverageLayer read coverage bytes=%zu tex=%u",
            out_coverage->size(),
            coverage_texture ? coverage_texture->getID() : 0u);
        render_debug_log_gl_errors("bakeBrushTipCoverageLayer after coverage read");
    }
    GlHelpers::bindDefaultFramebuffer();
    return !out_coverage->empty();
}

bool BrushToolState::rebuildBrushTipOutlineCache(
    const BrushBakeContext* bake_context) {
    clear_brush_tip_outline_cache(m_resources);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] rebuildBrushTipOutlineCache begin analytic=%d tip_tex=%u tip_array=%u",
            is_analytic_brush_tip_preview(m_settings, m_resources) ? 1 : 0,
            m_resources.brushTexture ? m_resources.brushTexture->getID() : 0u,
            m_resources.brushTextureArray ? m_resources.brushTextureArray->getID() : 0u);
        render_debug_log_gl_errors("rebuildBrushTipOutlineCache begin");
    }
    if (is_analytic_brush_tip_preview(m_settings, m_resources)) {
        return true;
    }
    if (!bake_context || !bake_context->isValid()) {
        return true;
    }

    int width = 128;
    int height = 128;
    int layers = 1;
    if (m_resources.brushTextureArray && m_resources.brushTextureArray->isValid()) {
        width = m_resources.brushTextureArray->getWidth();
        height = m_resources.brushTextureArray->getHeight();
        layers = m_resources.brushTextureArray->getLayerCount();
    } else if (m_resources.brushTexture && m_resources.brushTexture->isValid()) {
        width = m_resources.brushTexture->getWidth();
        height = m_resources.brushTexture->getHeight();
    }

    const std::size_t layer_pixels =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (width <= 0 || height <= 0 || layers <= 0 || layer_pixels == 0u) {
        return false;
    }

    if (layers > 1) {
        std::vector<std::uint8_t> all_outlines(
            layer_pixels * static_cast<std::size_t>(layers));
        std::vector<std::uint8_t> coverage;
        std::vector<std::uint8_t> outline;
        for (int layer = 0; layer < layers; ++layer) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] rebuildBrushTipOutlineCache bake layer=%d/%d size=%dx%d",
                    layer,
                    layers,
                    width,
                    height);
            }
            if (!bakeBrushTipCoverageLayer(
                    *bake_context,
                    width,
                    height,
                    static_cast<float>(layer),
                    &coverage)) {
                return false;
            }
            coverage_to_outline(coverage.data(), width, height, outline);
            std::copy(
                outline.begin(),
                outline.end(),
                all_outlines.begin() + layer_pixels * static_cast<std::size_t>(layer));
        }
        return create_outline_texture_array(
            "BrushTipOutlineArray",
            width,
            height,
            layers,
            all_outlines,
            m_resources.brushTipOutlineTextureArray);
    }

    std::vector<std::uint8_t> coverage;
    if (!bakeBrushTipCoverageLayer(*bake_context, width, height, 0.0f, &coverage)) {
        return false;
    }
    std::vector<std::uint8_t> outline;
    coverage_to_outline(coverage.data(), width, height, outline);
    return create_outline_texture(
        m_resources.brushTexture ? "BrushTipOutline" : "BrushTipProceduralOutline",
        width,
        height,
        outline,
        m_resources.brushTipOutlineTexture);
}

} // namespace AnimationAPP
