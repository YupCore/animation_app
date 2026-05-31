#include "rendering/raster_paint_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_render_device.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

namespace {

bool samples_canvas_color(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           settings.type == BrushType::Liquify ||
           (!uses_source_image_tip_color(settings) && !settings.colorMix.isDefault());
}

struct BrushMaterialState {
    bool use_texture = false;
    bool use_texture_array = false;
    int layer_count = 0;
    Texture* brush_texture = nullptr;
    Texture* brush_texture_array = nullptr;

    bool masking_enabled = false;
    bool mask_use_texture = false;
    bool mask_use_texture_array = false;
    int mask_layer_count = 0;
    int mask_composite_op = 0;
    Texture* mask_texture = nullptr;
    Texture* mask_texture_array = nullptr;
};

BrushMaterialState resolve_brush_material_state(const BrushSettings& settings,
                                                const BrushRuntimeResources& runtime_resources) {
    BrushMaterialState state;

    state.brush_texture_array = runtime_resources.brushTextureArray.get();
    if (state.brush_texture_array && state.brush_texture_array->isValid()) {
        state.use_texture_array = true;
        state.layer_count = state.brush_texture_array->getLayerCount();
    } else if (settings.type == BrushType::Texture ||
               settings.type == BrushType::Eraser) {
        state.brush_texture = runtime_resources.brushTexture.get();
        state.use_texture = state.brush_texture != nullptr;
    }

    state.masking_enabled = settings.maskingBrush.enabled;
    state.mask_composite_op = static_cast<int>(settings.maskingBrush.compositeOp);
    if (!state.masking_enabled) {
        return state;
    }

    state.mask_texture_array = runtime_resources.maskTextureArray.get();
    if (state.mask_texture_array && state.mask_texture_array->isValid()) {
        state.mask_use_texture_array = true;
        state.mask_layer_count = state.mask_texture_array->getLayerCount();
    } else {
        state.mask_texture = runtime_resources.maskTexture.get();
        state.mask_use_texture = state.mask_texture != nullptr;
    }
    return state;
}

void set_cached_uniform_i(GLint location, int value, int* cached_value, bool force) {
    if (location < 0 || !cached_value) {
        return;
    }
    if (force || *cached_value != value) {
        glUniform1i(location, value);
        *cached_value = value;
    }
}

void set_cached_uniform_vec2(
    GLint location,
    const glm::vec2& value,
    float* cached_x,
    float* cached_y,
    bool force) {
    if (location < 0 || !cached_x || !cached_y) {
        return;
    }
    if (force ||
        std::abs(*cached_x - value.x) > 0.001f ||
        std::abs(*cached_y - value.y) > 0.001f) {
        glUniform2f(location, value.x, value.y);
        *cached_x = value.x;
        *cached_y = value.y;
    }
}

GLuint texture_id(const Framebuffer* framebuffer) {
    const Texture* texture =
        framebuffer ? framebuffer->getColorTexture() : nullptr;
    return texture ? texture->getID() : 0;
}

GLuint texture_id(const Framebuffer* framebuffer, int attachment) {
    const Texture* texture = framebuffer ? framebuffer->getColorTexture(attachment) : nullptr;
    return texture ? texture->getID() : 0;
}

} // namespace

void BrushDrawCache::invalidate() {
    last_brush_draw_shader = nullptr;
    cached_brush_width = -1;
    cached_brush_height = -1;
    cached_use_texture = -1;
    cached_use_texture_array = -1;
    cached_layer_count = -1;
    cached_tip_color_mode = -1;
    cached_brush_tip_channels = -1;
    cached_masking_enabled = -1;
    cached_mask_use_texture = -1;
    cached_mask_use_texture_array = -1;
    cached_mask_layer_count = -1;
    cached_mask_composite_op = -1;
    cached_canvas_state_premul_linear = -1;
    cached_instance_translation_x = std::numeric_limits<float>::infinity();
    cached_instance_translation_y = std::numeric_limits<float>::infinity();
}

void RasterPaintPass::setBrushRuntimeResources(
    const BrushRuntimeResources* brush_runtime_resources) {
    m_brush_runtime_resources = brush_runtime_resources;
    if (m_draw_cache) {
        m_draw_cache->invalidate();
    }
}

void RasterPaintPass::setSourceDrivenRealtimeQuality(float quality) {
    m_source_driven_realtime_quality = std::clamp(quality, 0.0f, 1.0f);
}

void RasterPaintPass::setInstanceTranslation(const glm::vec2& translation) {
    m_instance_translation = translation;
}

bool RasterPaintPass::initialize(
    BrushProgramSet* programs,
    RasterPaintTargets* targets,
    BrushDrawCache* draw_cache,
    UniformBuffer<BrushSettingsLayout>* brush_settings_ubo,
    const BrushRuntimeResources* brush_runtime_resources,
    Texture* noise_map,
    Mesh* quad_mesh,
    Mesh* color_quad_mesh,
    Mesh* color_mix_quad_mesh,
    Mesh* blur_quad_mesh,
    Mesh* smudge_quad_mesh,
    Mesh* soft_mask_segment_mesh) {
    m_programs = programs;
    m_targets = targets;
    m_draw_cache = draw_cache;
    m_brush_settings_ubo = brush_settings_ubo;
    m_brush_runtime_resources = brush_runtime_resources;
    m_noise_map = noise_map;
    m_quad_mesh = quad_mesh;
    m_color_quad_mesh = color_quad_mesh;
    m_color_mix_quad_mesh = color_mix_quad_mesh;
    m_blur_quad_mesh = blur_quad_mesh;
    m_smudge_quad_mesh = smudge_quad_mesh;
    m_soft_mask_segment_mesh = soft_mask_segment_mesh;

    if (!m_fullscreen_triangle.initialize() || !hasRequiredState()) {
        shutdown();
        return false;
    }

    m_draw_cache->invalidate();
    return true;
}

void RasterPaintPass::shutdown() {
    m_programs = nullptr;
    m_targets = nullptr;
    m_draw_cache = nullptr;
    m_brush_settings_ubo = nullptr;
    m_brush_runtime_resources = nullptr;
    m_noise_map = nullptr;
    m_quad_mesh = nullptr;
    m_color_quad_mesh = nullptr;
    m_color_mix_quad_mesh = nullptr;
    m_blur_quad_mesh = nullptr;
    m_smudge_quad_mesh = nullptr;
    m_soft_mask_segment_mesh = nullptr;
    m_source_driven_realtime_quality = 0.0f;
    m_fullscreen_triangle.shutdown();
}

void RasterPaintPass::resetDrawCache() {
    if (m_draw_cache) {
        m_draw_cache->invalidate();
    }
}

void RasterPaintPass::renderBrushInstances(
    const uint32_t* words,
    std::size_t word_count,
    int instance_count,
    const glm::mat4& projection,
    const BrushSettings& settings) {
    if (!hasRequiredState()) {
        return;
    }

    m_brush_settings_ubo->bindBase(0);
    const bool sample_canvas = samples_canvas_color(settings);

    const BrushProgramSelection program_selection =
        m_programs->currentBrushProgram(settings, m_targets->scratch_stores_color);
    Shader* brush_shader = program_selection.shader;
    const BrushShaderUniformLocations* uniforms = program_selection.uniforms;
    if (!brush_shader || !uniforms) {
        ENGINE_LOG("RasterPaintPass::renderBrushInstances - Missing brush shader variant");
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::renderBrushInstances");

    const bool shader_changed = brush_shader != m_draw_cache->last_brush_draw_shader;
    if (shader_changed) {
        m_draw_cache->last_brush_draw_shader = brush_shader;
    }

    brush_shader->use();
    if (shader_changed || m_draw_cache->cached_brush_width != m_targets->width ||
        m_draw_cache->cached_brush_height != m_targets->height) {
        glUniformMatrix4fv(
            uniforms->u_projection,
            1,
            GL_FALSE,
            glm::value_ptr(projection));
        glUniform2f(
            uniforms->u_canvas_texel_size,
            m_targets->width > 0 ? 1.0f / static_cast<float>(m_targets->width) : 0.0f,
            m_targets->height > 0 ? 1.0f / static_cast<float>(m_targets->height) : 0.0f);
        m_draw_cache->cached_brush_width = m_targets->width;
        m_draw_cache->cached_brush_height = m_targets->height;
    }

    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    const bool writes_filter_result =
        settings.type == BrushType::Smudge ||
        settings.type == BrushType::Blur ||
        settings.type == BrushType::Liquify;
    if (!writes_filter_result && render_debug_enabled()) {
        const GLboolean blend_enabled = glIsEnabled(GL_BLEND);
        GLint blend_src_rgb = 0;
        GLint blend_dst_rgb = 0;
        GLint blend_src_alpha = 0;
        GLint blend_dst_alpha = 0;
        GLint blend_equation_rgb = 0;
        GLint blend_equation_alpha = 0;
        glGetIntegerv(GL_BLEND_SRC_RGB, &blend_src_rgb);
        glGetIntegerv(GL_BLEND_DST_RGB, &blend_dst_rgb);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_src_alpha);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_dst_alpha);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &blend_equation_rgb);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blend_equation_alpha);
        if (blend_enabled != GL_TRUE ||
            blend_src_rgb != GL_ONE ||
            blend_dst_rgb != GL_ONE ||
            blend_src_alpha != GL_ONE ||
            blend_dst_alpha != GL_ONE ||
            blend_equation_rgb != GL_FUNC_ADD ||
            blend_equation_alpha != GL_FUNC_ADD) {
            ENGINE_LOG(
                "[render.debug] RasterPaintPass::renderBrushInstances resetting scratch blend "
                "enabled=%d src_rgb=0x%x dst_rgb=0x%x src_a=0x%x dst_a=0x%x eq_rgb=0x%x eq_a=0x%x",
                blend_enabled == GL_TRUE ? 1 : 0,
                blend_src_rgb,
                blend_dst_rgb,
                blend_src_alpha,
                blend_dst_alpha,
                blend_equation_rgb,
                blend_equation_alpha);
        }
    }
    if (writes_filter_result) {
        GlRenderDevice::setOverwriteState(false);
    } else {
        setupBrushBlendState();
    }
    const bool source_driven_filter =
        settings.type == BrushType::Smudge ||
        settings.type == BrushType::Blur ||
        settings.type == BrushType::Liquify;
    const bool uses_canvas_sample_source =
        settings.type == BrushType::Smudge || settings.type == BrushType::Blur;
    Framebuffer* canvas_sample_source =
        uses_canvas_sample_source && m_targets->canvas_sample
            ? m_targets->canvas_sample
            : m_targets->work_dest;
    if (sample_canvas && canvas_sample_source && canvas_sample_source->getColorTexture()) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kCanvasStateTextureUnit,
            canvas_sample_source->getColorTexture()->getID());
    }

    const BrushMaterialState material_state =
        resolve_brush_material_state(settings, *m_brush_runtime_resources);
    if (material_state.use_texture_array && material_state.brush_texture_array) {
        GlRenderDevice::bindTextureArray(
            GlRenderDevice::kScratchTextureUnit,
            material_state.brush_texture_array->getID());
    } else if (material_state.use_texture && material_state.brush_texture) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kBrushTextureUnit,
            material_state.brush_texture->getID());
    }
    if (material_state.mask_use_texture_array && material_state.mask_texture_array) {
        GlRenderDevice::bindTextureArray(
            GlRenderDevice::kMaskTextureArrayUnit,
            material_state.mask_texture_array->getID());
    } else if (material_state.mask_use_texture && material_state.mask_texture) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kMaskTextureUnit,
            material_state.mask_texture->getID());
    }

    if (render_debug_enabled()) {
        GLint draw_fbo = 0;
        GLint viewport[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        float stamp_x = 0.0f;
        float stamp_y = 0.0f;
        float stamp_size = 0.0f;
        if (words && word_count >= 2) {
            const glm::vec2 stamp_pos = Utilities::unpackFixed13_3s(words[0]);
            stamp_x = stamp_pos.x;
            stamp_y = stamp_pos.y;
            std::memcpy(&stamp_size, words + 1, sizeof(float));
        }
        const GLuint scratch_tex = texture_id(m_targets->scratch);
        const GLuint canvas_tex = texture_id(canvas_sample_source);
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::renderBrushInstances brush='%s' type=%d smudge_mode=%d "
            "instances=%d words=%zu shader=%u draw_fbo=%d viewport=(%d,%d %dx%d) "
            "scratch_fbo=%u scratch_tex=%u scratch_color=%d canvas_source_fbo=%u canvas_source_tex=%u "
            "work_dest_tex=%u canvas_sample_tex=%u stamp=(%.2f,%.2f size=%.2f)",
            settings.name.c_str(),
            static_cast<int>(settings.type),
            static_cast<int>(settings.smudge.mode),
            instance_count,
            word_count,
            brush_shader->getID(),
            draw_fbo,
            viewport[0],
            viewport[1],
            viewport[2],
            viewport[3],
            m_targets->scratch ? m_targets->scratch->getID() : 0,
            scratch_tex,
            m_targets->scratch_stores_color ? 1 : 0,
            canvas_sample_source ? canvas_sample_source->getID() : 0,
            canvas_tex,
            texture_id(m_targets->work_dest),
            texture_id(m_targets->canvas_sample),
            stamp_x,
            stamp_y,
            stamp_size);
        if (sample_canvas && scratch_tex != 0 && canvas_tex == scratch_tex) {
            ENGINE_LOG_ERROR(
                "[render.debug] RasterPaintPass::renderBrushInstances sampling from scratch draw texture");
        }
    }

    set_cached_uniform_i(uniforms->u_use_texture,
                         material_state.use_texture ? 1 : 0,
                         &m_draw_cache->cached_use_texture,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_use_texture_array,
                         material_state.use_texture_array ? 1 : 0,
                         &m_draw_cache->cached_use_texture_array,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_layer_count,
                         material_state.use_texture_array ? material_state.layer_count : 0,
                         &m_draw_cache->cached_layer_count,
                         shader_changed);
    const int brush_tip_channels = material_state.use_texture_array &&
                                           material_state.brush_texture_array
                                       ? material_state.brush_texture_array->getChannelCount()
                                       : material_state.use_texture && material_state.brush_texture
                                           ? material_state.brush_texture->getChannelCount()
                                           : 0;
    set_cached_uniform_i(uniforms->u_tip_color_mode,
                         uses_source_image_tip_color(settings) ? 1 : 0,
                         &m_draw_cache->cached_tip_color_mode,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_brush_tip_channels,
                         brush_tip_channels,
                         &m_draw_cache->cached_brush_tip_channels,
                         shader_changed);

    set_cached_uniform_i(uniforms->u_masking_enabled,
                         material_state.masking_enabled ? 1 : 0,
                         &m_draw_cache->cached_masking_enabled,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_mask_use_texture,
                         material_state.mask_use_texture ? 1 : 0,
                         &m_draw_cache->cached_mask_use_texture,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_mask_use_texture_array,
                         material_state.mask_use_texture_array ? 1 : 0,
                         &m_draw_cache->cached_mask_use_texture_array,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_mask_layer_count,
                         material_state.mask_use_texture_array
                             ? material_state.mask_layer_count
                             : 0,
                         &m_draw_cache->cached_mask_layer_count,
                         shader_changed);
    set_cached_uniform_i(uniforms->u_mask_composite_op,
                         material_state.mask_composite_op,
                         &m_draw_cache->cached_mask_composite_op,
                         shader_changed);
    const int canvas_state_premul_linear = uses_canvas_sample_source ? 1 : 0;
    set_cached_uniform_i(uniforms->u_canvas_state_premul_linear,
                         canvas_state_premul_linear,
                         &m_draw_cache->cached_canvas_state_premul_linear,
                         shader_changed);
    set_cached_uniform_vec2(
        uniforms->u_instance_translation,
        m_instance_translation,
        &m_draw_cache->cached_instance_translation_x,
        &m_draw_cache->cached_instance_translation_y,
        shader_changed);
    if (uniforms->u_realtime_preview_fast >= 0) {
        const float preview_quality =
            source_driven_filter ? m_source_driven_realtime_quality : 0.0f;
        glUniform1f(uniforms->u_realtime_preview_fast, preview_quality);
    }

    Mesh* mesh = m_quad_mesh;
    switch (program_selection.variant) {
    case BrushShaderVariant::Color:
        mesh = m_color_quad_mesh;
        break;
    case BrushShaderVariant::ColorMix:
        mesh = m_color_mix_quad_mesh;
        break;
    case BrushShaderVariant::Blur:
        mesh = m_blur_quad_mesh;
        break;
    case BrushShaderVariant::Liquify:
        mesh = m_smudge_quad_mesh;
        break;
    case BrushShaderVariant::SmudgeSmear:
    case BrushShaderVariant::SmudgeBlender:
    case BrushShaderVariant::SmudgeKritaSmear:
    case BrushShaderVariant::SmudgeKritaDull:
        mesh = m_smudge_quad_mesh;
        break;
    case BrushShaderVariant::Coverage:
    case BrushShaderVariant::SoftMaskSegment:
    case BrushShaderVariant::Count:
        mesh = m_quad_mesh;
        break;
    }
    if (mesh) {
        mesh->updateInstanceData(words, word_count * sizeof(uint32_t));
        mesh->drawInstanced(GL_TRIANGLE_STRIP, 4, instance_count);
    }
    setupBrushBlendState();
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::renderSoftMaskSegments(
    const uint32_t* words,
    std::size_t word_count,
    int instance_count,
    const glm::mat4& projection,
    const BrushSettings& settings) {
    (void)settings;
    if (!hasRequiredState()) {
        return;
    }

    m_brush_settings_ubo->bindBase(0);
    const BrushProgramSelection program_selection = m_programs->softMaskSegmentProgram();
    Shader* brush_shader = program_selection.shader;
    const BrushShaderUniformLocations* uniforms = program_selection.uniforms;
    if (!brush_shader || !uniforms) {
        ENGINE_LOG("RasterPaintPass::renderSoftMaskSegments - Missing soft-mask shader variant");
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::renderSoftMaskSegments");

    const bool shader_changed = brush_shader != m_draw_cache->last_brush_draw_shader;
    if (shader_changed) {
        m_draw_cache->last_brush_draw_shader = brush_shader;
    }

    brush_shader->use();
    if (shader_changed || m_draw_cache->cached_brush_width != m_targets->width ||
        m_draw_cache->cached_brush_height != m_targets->height) {
        glUniformMatrix4fv(
            uniforms->u_projection,
            1,
            GL_FALSE,
            glm::value_ptr(projection));
        glUniform2f(
            uniforms->u_canvas_texel_size,
            m_targets->width > 0 ? 1.0f / static_cast<float>(m_targets->width) : 0.0f,
            m_targets->height > 0 ? 1.0f / static_cast<float>(m_targets->height) : 0.0f);
        m_draw_cache->cached_brush_width = m_targets->width;
        m_draw_cache->cached_brush_height = m_targets->height;
    }
    set_cached_uniform_vec2(
        uniforms->u_instance_translation,
        m_instance_translation,
        &m_draw_cache->cached_instance_translation_x,
        &m_draw_cache->cached_instance_translation_y,
        shader_changed);

    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    GlRenderDevice::setMaxBlendState();

    if (m_soft_mask_segment_mesh) {
        m_soft_mask_segment_mesh->updateInstanceData(
            words,
            word_count * sizeof(uint32_t));
        m_soft_mask_segment_mesh->drawInstanced(
            GL_TRIANGLE_STRIP,
            4,
            instance_count);
    }

    setupBrushBlendState();
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::compositeToCanvas(
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h,
    const BrushSettings& settings) {
    (void)settings;
    if (!hasRequiredState() || !m_targets->work_dest || !m_targets->clean_source ||
        !m_targets->scratch || !m_programs->composite_shader.isValid()) {
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::compositeToCanvas");

    GlRenderDevice::bindFramebuffer(*m_targets->work_dest);
    GlRenderDevice::setOverwriteState(false);

    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
    }

    m_brush_settings_ubo->bindBase(0);

    m_programs->composite_shader.use();
    glUniform1i(
        m_programs->compositeUniforms().u_scratch_stores_color,
        m_targets->scratch_stores_color ? 1 : 0);

    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kSourceTextureUnit,
        m_targets->clean_source->getColorTexture()->getID());
    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kScratchTextureUnit,
        m_targets->scratch->getColorTexture()->getID());
    if (m_noise_map && m_noise_map->isValid()) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kNoiseTextureUnit, m_noise_map->getID());
    }

    m_fullscreen_triangle.draw();

    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::disableScissor();
    }

    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::composeCanvasSampleRect(
    const Framebuffer* underlay,
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h,
    int source_x,
    int source_y) {
    if (sc_w <= 0 || sc_h <= 0) {
        return;
    }
    if (source_x < 0) {
        source_x = sc_x;
    }
    if (source_y < 0) {
        source_y = sc_y;
    }
    if (!hasRequiredState() || !m_targets->canvas_sample || !m_targets->work_dest ||
        !m_programs->source_over_shader.isValid()) {
        return;
    }
    sc_x = std::clamp(sc_x, 0, m_targets->width);
    sc_y = std::clamp(sc_y, 0, m_targets->height);
    sc_w = std::min(sc_w, m_targets->width - sc_x);
    sc_h = std::min(sc_h, m_targets->height - sc_y);
    if (sc_w <= 0 || sc_h <= 0) {
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::composeCanvasSampleRect");
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::composeCanvasSampleRect rect=(%d,%d %dx%d) "
            "underlay_fbo=%u underlay_tex=%u work_dest_fbo=%u work_dest_tex=%u canvas_sample_fbo=%u canvas_sample_tex=%u",
            sc_x,
            sc_y,
            sc_w,
            sc_h,
            underlay ? underlay->getID() : 0,
            texture_id(underlay),
            m_targets->work_dest ? m_targets->work_dest->getID() : 0,
            texture_id(m_targets->work_dest),
            m_targets->canvas_sample ? m_targets->canvas_sample->getID() : 0,
            texture_id(m_targets->canvas_sample));
    }

    GlRenderDevice::bindFramebuffer(*m_targets->canvas_sample, true);
    glDisable(GL_FRAMEBUFFER_SRGB);
    GlRenderDevice::setOverwriteState(false);
    GlRenderDevice::enableTopLeftScissor(
        m_targets->height,
        sc_x,
        sc_y,
        sc_w,
        sc_h);

    m_programs->source_over_shader.use();
    const bool has_underlay = underlay && underlay->isValid() &&
        underlay->getColorTexture() != nullptr;
    const Texture* underlay_texture = has_underlay ? underlay->getColorTexture() : nullptr;
    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kSourceTextureUnit,
        underlay_texture ? underlay_texture->getID() : m_targets->work_dest->getColorTexture()->getID());
    glUniform1i(m_programs->sourceOverUniforms().u_has_destination, has_underlay ? 1 : 0);
    glUniform1i(m_programs->sourceOverUniforms().u_use_source_rect_mapping, 1);
    glUniform1i(m_programs->sourceOverUniforms().u_output_premul, 1);
    glUniform4i(
        m_programs->sourceOverUniforms().u_dest_rect,
        sc_x,
        sc_y,
        sc_w,
        sc_h);
    glUniform2i(
        m_programs->sourceOverUniforms().u_source_origin,
        source_x,
        source_y);
    glUniform2i(
        m_programs->sourceOverUniforms().u_canvas_size,
        m_targets->width,
        m_targets->height);
    if (has_underlay) {
        glUniform2i(
            m_programs->sourceOverUniforms().u_source_size,
            underlay->getWidth(),
            underlay->getHeight());
    } else {
        glUniform2i(
            m_programs->sourceOverUniforms().u_source_size,
            m_targets->width,
            m_targets->height);
    }
    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kScratchTextureUnit,
        m_targets->work_dest->getColorTexture()->getID());

    m_fullscreen_triangle.draw();

    GlRenderDevice::disableScissor();
    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::applyFilterScratchToWorkViaTemp(
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h,
    const BrushSettings& settings) {
    (void)settings;
    if (!hasRequiredState() || !m_targets->work_dest || !m_targets->live_next ||
        !m_targets->filter_scratch_storage.isValid() ||
        !m_programs->filter_apply_shader.isValid()) {
        return;
    }
    sc_x = std::clamp(sc_x, 0, m_targets->width);
    sc_y = std::clamp(sc_y, 0, m_targets->height);
    sc_w = std::min(sc_w, m_targets->width - sc_x);
    sc_h = std::min(sc_h, m_targets->height - sc_y);
    if (sc_w <= 0 || sc_h <= 0) {
        return;
    }

    GlRenderDevice::pushDebugGroup("RasterPaintPass::applyFilterScratchToWorkViaTemp");
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::applyFilterScratchToWorkViaTemp rect=(%d,%d %dx%d) "
            "work_dest_fbo=%u work_dest_tex=%u live_next_fbo=%u live_next_tex=%u scratch_fbo=%u scratch_tex=%u scratch_color=%d",
            sc_x,
            sc_y,
            sc_w,
            sc_h,
            m_targets->work_dest ? m_targets->work_dest->getID() : 0,
            texture_id(m_targets->work_dest),
            m_targets->live_next ? m_targets->live_next->getID() : 0,
            texture_id(m_targets->live_next),
            m_targets->filter_scratch_storage.getID(),
            texture_id(&m_targets->filter_scratch_storage, 0),
            m_targets->scratch_stores_color ? 1 : 0);
    }

    GlRenderDevice::setOverwriteState(false);
    GlRenderDevice::bindFramebuffer(*m_targets->live_next);
    GlRenderDevice::setOverwriteState(false);
    GlRenderDevice::enableTopLeftScissor(
        m_targets->height,
        sc_x,
        sc_y,
        sc_w,
        sc_h);

    m_programs->filter_apply_shader.use();

    GlRenderDevice::bindTexture2D(
        GlRenderDevice::kSourceTextureUnit,
        m_targets->work_dest->getColorTexture()->getID());
    if (const Texture* result = m_targets->filter_scratch_storage.getColorTexture(0)) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kScratchTextureUnit, result->getID());
    }
    if (const Texture* mask = m_targets->filter_scratch_storage.getColorTexture(1)) {
        GlRenderDevice::bindTexture2D(
            GlRenderDevice::kNoiseTextureUnit, mask->getID());
    }

    m_fullscreen_triangle.draw();

    GlRenderDevice::disableScissor();

    const GlRenderDevice::GlRect gl_rect = GlRenderDevice::topLeftRectToGlRect(
        m_targets->height,
        sc_x,
        sc_y,
        sc_w,
        sc_h);
    GlRenderDevice::bindFramebuffer(
        *m_targets->live_next, false, GL_READ_FRAMEBUFFER);
    GlRenderDevice::bindFramebuffer(
        *m_targets->work_dest, false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        gl_rect.x,
        gl_rect.y,
        gl_rect.x + gl_rect.width,
        gl_rect.y + gl_rect.height,
        gl_rect.x,
        gl_rect.y,
        gl_rect.x + gl_rect.width,
        gl_rect.y + gl_rect.height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);

    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::clearScratchRect(int sc_x, int sc_y, int sc_w, int sc_h) {
    if (!m_targets || !m_targets->scratch || !m_targets->scratch->isValid()) {
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::clearScratchRect");

    GlRenderDevice::bindFramebuffer(*m_targets->scratch, false);
    GlRenderDevice::setOverwriteState(false);
    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
    }

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::disableScissor();
    }
    GlRenderDevice::popDebugGroup();
}

void RasterPaintPass::clearFilterScratchRect(int sc_x, int sc_y, int sc_w, int sc_h) {
    if (!m_targets || !m_targets->filter_scratch_storage.isValid()) {
        return;
    }
    GlRenderDevice::pushDebugGroup("RasterPaintPass::clearFilterScratchRect");

    GlRenderDevice::bindFramebuffer(m_targets->filter_scratch_storage);
    GlRenderDevice::setOverwriteState(false);
    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
    }

    const GLfloat transparent[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const GLfloat invalid[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    glClearBufferfv(GL_COLOR, 0, transparent);
    glClearBufferfv(GL_COLOR, 1, invalid);

    if (sc_w > 0 && sc_h > 0) {
        GlRenderDevice::disableScissor();
    }
    GlRenderDevice::popDebugGroup();
}

bool RasterPaintPass::hasRequiredState() const {
    return m_programs != nullptr && m_targets != nullptr && m_draw_cache != nullptr &&
           m_brush_settings_ubo != nullptr && m_brush_runtime_resources != nullptr &&
           m_quad_mesh != nullptr && m_color_quad_mesh != nullptr &&
           m_color_mix_quad_mesh != nullptr && m_blur_quad_mesh != nullptr &&
           m_smudge_quad_mesh != nullptr && m_soft_mask_segment_mesh != nullptr &&
           m_fullscreen_triangle.isValid();
}

void RasterPaintPass::setupBrushBlendState() {
    GlRenderDevice::setAdditiveBlendState();
}

} // namespace AnimationAPP


