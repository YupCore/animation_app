#include "rendering/raster_paint_pass.h"

#include "platform/log.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

namespace {

bool samples_canvas_color(const BrushSettings& settings) {
    return settings.type == BrushType::Smudge ||
           settings.type == BrushType::Blur ||
           !settings.colorMix.isDefault();
}

struct BrushMaterialState {
    bool use_texture = false;
    bool use_texture_array = false;
    int layer_count = 0;
    Texture2D* brush_texture = nullptr;
    Texture2DArray* brush_texture_array = nullptr;

    bool masking_enabled = false;
    bool mask_use_texture = false;
    bool mask_use_texture_array = false;
    int mask_layer_count = 0;
    int mask_composite_op = 0;
    Texture2D* mask_texture = nullptr;
    Texture2DArray* mask_texture_array = nullptr;
};

BrushMaterialState resolve_brush_material_state(const BrushSettings& settings,
                                                const BrushRuntimeResources& runtime_resources) {
    BrushMaterialState state;

    state.brush_texture_array = runtime_resources.brushTextureArray.get();
    if (state.brush_texture_array && state.brush_texture_array->isValid()) {
        state.use_texture_array = true;
        state.layer_count = state.brush_texture_array->getLayerCount();
    } else if (settings.type == BrushType::Texture) {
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

GLuint texture_id(const Framebuffer* framebuffer) {
    const Texture2D* texture =
        framebuffer ? framebuffer->getColorTexture() : nullptr;
    return texture ? texture->getID() : 0;
}

} // namespace

void BrushDrawCache::invalidate() {
    last_brush_draw_shader = nullptr;
    cached_brush_width = -1;
    cached_brush_height = -1;
    cached_scratch_stores_color = -1;
    cached_use_texture = -1;
    cached_use_texture_array = -1;
    cached_layer_count = -1;
    cached_masking_enabled = -1;
    cached_mask_use_texture = -1;
    cached_mask_use_texture_array = -1;
    cached_mask_layer_count = -1;
    cached_mask_composite_op = -1;
}

bool RasterPaintPass::initialize(
    BrushProgramSet* programs,
    RasterPaintTargets* targets,
    BrushDrawCache* draw_cache,
    TypedUniformBuffer<BrushSettingsLayout>* brush_settings_ubo,
    const BrushRuntimeResources* brush_runtime_resources,
    Texture2D* noise_map,
    Mesh* quad_mesh,
    Mesh* color_quad_mesh,
    Mesh* soft_mask_segment_mesh) {
    m_programs = programs;
    m_targets = targets;
    m_draw_cache = draw_cache;
    m_brush_settings_ubo = brush_settings_ubo;
    m_brush_runtime_resources = brush_runtime_resources;
    m_noise_map = noise_map;
    m_quad_mesh = quad_mesh;
    m_color_quad_mesh = color_quad_mesh;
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
    m_soft_mask_segment_mesh = nullptr;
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
    render_debug_push_gl_group("RasterPaintPass::renderBrushInstances");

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

    const int scratch_stores_color = m_targets->scratch_stores_color ? 1 : 0;
    if (shader_changed ||
        m_draw_cache->cached_scratch_stores_color != scratch_stores_color) {
        glUniform1i(uniforms->u_scratch_stores_color, scratch_stores_color);
        m_draw_cache->cached_scratch_stores_color = scratch_stores_color;
    }

    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    if (render_debug_enabled()) {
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
    setupBrushBlendState();
    Framebuffer* canvas_sample_source =
        m_targets->canvas_sample ? m_targets->canvas_sample : m_targets->work_dest;
    if (sample_canvas && canvas_sample_source && canvas_sample_source->getColorTexture()) {
        canvas_sample_source->getColorTexture()->bind(gl_pass::kCanvasStateTextureUnit);
    }

    if (settings.type == BrushType::Smudge &&
        settings.smudge.mode == SmudgeMode::MyPaintClassic &&
        m_targets->ensureSmudgeStateTargets() && m_targets->smudge_state_read &&
        m_targets->smudge_state_read->getColorTexture()) {
        m_targets->smudge_state_read->getColorTexture()->bind(
            gl_pass::kSmudgeStateTextureUnit);
    }

    const BrushMaterialState material_state =
        resolve_brush_material_state(settings, *m_brush_runtime_resources);
    if (material_state.use_texture_array && material_state.brush_texture_array) {
        material_state.brush_texture_array->bind(gl_pass::kScratchTextureUnit);
    } else if (material_state.use_texture && material_state.brush_texture) {
        material_state.brush_texture->bind(gl_pass::kBrushTextureUnit);
    }
    if (material_state.mask_use_texture_array && material_state.mask_texture_array) {
        material_state.mask_texture_array->bind(gl_pass::kMaskTextureArrayUnit);
    } else if (material_state.mask_use_texture && material_state.mask_texture) {
        material_state.mask_texture->bind(gl_pass::kMaskTextureUnit);
    }

    if (render_debug_enabled()) {
        GLint draw_fbo = 0;
        GLint viewport[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        float stamp_x = 0.0f;
        float stamp_y = 0.0f;
        float stamp_size = 0.0f;
        if (words && word_count >= 3) {
            std::memcpy(&stamp_x, words, sizeof(float));
            std::memcpy(&stamp_y, words + 1, sizeof(float));
            std::memcpy(&stamp_size, words + 2, sizeof(float));
        }
        const GLuint scratch_tex = texture_id(m_targets->scratch);
        const GLuint canvas_tex = texture_id(canvas_sample_source);
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::renderBrushInstances brush='%s' type=%d smudge_mode=%d "
            "instances=%d words=%zu shader=%u draw_fbo=%d viewport=(%d,%d %dx%d) "
            "scratch_fbo=%u scratch_tex=%u scratch_color=%d canvas_source_fbo=%u canvas_source_tex=%u "
            "work_dest_tex=%u canvas_sample_tex=%u smudge_read_tex=%u stamp=(%.2f,%.2f size=%.2f)",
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
            texture_id(m_targets->smudge_state_read),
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

    Mesh* mesh = m_targets->scratch_stores_color ? m_color_quad_mesh : m_quad_mesh;
    if (mesh) {
        mesh->updateInstanceData(words, word_count * sizeof(uint32_t));
        mesh->drawInstanced(GL_TRIANGLE_STRIP, 4, instance_count);
    }
    render_debug_pop_gl_group();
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
    render_debug_push_gl_group("RasterPaintPass::renderSoftMaskSegments");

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
    gl_pass::setMaxBlendState();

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
    render_debug_pop_gl_group();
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
    render_debug_push_gl_group("RasterPaintPass::compositeToCanvas");

    m_targets->work_dest->bind();
    gl_pass::setOverwriteState(true);

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::enableTopLeftScissor(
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
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_alpha_is_stroke_alpha, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);

    m_targets->clean_source->getColorTexture()->bind(gl_pass::kSourceTextureUnit);
    m_targets->scratch->getColorTexture()->bind(gl_pass::kScratchTextureUnit);
    if (m_noise_map && m_noise_map->isValid()) {
        m_noise_map->bind(gl_pass::kNoiseTextureUnit);
    }

    m_fullscreen_triangle.draw();

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::disableScissor();
    }

    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    render_debug_pop_gl_group();
}

void RasterPaintPass::compositeScratchOverLive(
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h,
    const BrushSettings& settings) {
    (void)settings;
    if (!hasRequiredState() || !m_targets->work_dest || !m_targets->scratch ||
        !m_programs->composite_shader.isValid()) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::compositeScratchOverLive");

    m_targets->work_dest->bind();
    glEnable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    gl_pass::setPremultipliedAlphaOverBlendState();

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
    }

    m_brush_settings_ubo->bindBase(0);
    m_programs->composite_shader.use();
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_color, 1);
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 1);
    glUniform1i(m_programs->compositeUniforms().u_scratch_alpha_is_stroke_alpha, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);

    m_targets->scratch->getColorTexture()->bind(gl_pass::kScratchTextureUnit);

    m_fullscreen_triangle.draw();

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::disableScissor();
    }

    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);
    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    render_debug_pop_gl_group();
}

void RasterPaintPass::composeCanvasSample(const Framebuffer* underlay) {
    if (!hasRequiredState() || !m_targets->canvas_sample || !m_targets->work_dest ||
        !m_programs->composite_shader.isValid()) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::composeCanvasSample");

    m_targets->canvas_sample->bind(false, GL_DRAW_FRAMEBUFFER);
    gl_pass::setOverwriteState(false);
    if (underlay && underlay->isValid()) {
        underlay->bind(false, GL_READ_FRAMEBUFFER);
        m_targets->canvas_sample->bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            0,
            0,
            underlay->getWidth(),
            underlay->getHeight(),
            0,
            0,
            m_targets->width,
            m_targets->height,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
    } else {
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    m_targets->canvas_sample->bind(true);
    gl_pass::setAlphaOverBlendState();

    m_programs->composite_shader.use();
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_color, 1);
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 1);
    glUniform1i(m_programs->compositeUniforms().u_scratch_alpha_is_stroke_alpha, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);
    m_targets->work_dest->getColorTexture()->bind(gl_pass::kScratchTextureUnit);

    m_fullscreen_triangle.draw();

    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);
    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    render_debug_pop_gl_group();
}

void RasterPaintPass::composeCanvasSampleRect(
    const Framebuffer* underlay,
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h) {
    if (sc_w <= 0 || sc_h <= 0) {
        return;
    }
    if (!hasRequiredState() || !m_targets->canvas_sample || !m_targets->work_dest ||
        !m_programs->composite_shader.isValid()) {
        return;
    }
    sc_x = std::clamp(sc_x, 0, m_targets->width);
    sc_y = std::clamp(sc_y, 0, m_targets->height);
    sc_w = std::min(sc_w, m_targets->width - sc_x);
    sc_h = std::min(sc_h, m_targets->height - sc_y);
    if (sc_w <= 0 || sc_h <= 0) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::composeCanvasSampleRect");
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

    const int gl_y0 = m_targets->height - (sc_y + sc_h);
    const int gl_y1 = m_targets->height - sc_y;

    m_targets->canvas_sample->bind(false, GL_DRAW_FRAMEBUFFER);
    gl_pass::setOverwriteState(false);
    if (underlay && underlay->isValid()) {
        underlay->bind(false, GL_READ_FRAMEBUFFER);
        m_targets->canvas_sample->bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            sc_x,
            gl_y0,
            sc_x + sc_w,
            gl_y1,
            sc_x,
            gl_y0,
            sc_x + sc_w,
            gl_y1,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
    } else {
        gl_pass::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        gl_pass::disableScissor();
    }

    m_targets->canvas_sample->bind(true);
    gl_pass::setAlphaOverBlendState();
    gl_pass::enableTopLeftScissor(
        m_targets->height,
        sc_x,
        sc_y,
        sc_w,
        sc_h);

    m_programs->composite_shader.use();
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_color, 1);
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 1);
    glUniform1i(m_programs->compositeUniforms().u_scratch_alpha_is_stroke_alpha, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);
    m_targets->work_dest->getColorTexture()->bind(gl_pass::kScratchTextureUnit);

    m_fullscreen_triangle.draw();

    gl_pass::disableScissor();
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_stores_filter_result, 0);
    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    render_debug_pop_gl_group();
}

void RasterPaintPass::compositeScratchOverLiveStraight(
    int sc_x,
    int sc_y,
    int sc_w,
    int sc_h,
    const BrushSettings& settings) {
    (void)settings;
    if (!hasRequiredState() || !m_targets->work_dest || !m_targets->live_next ||
        !m_targets->scratch || !m_programs->composite_shader.isValid()) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::compositeScratchOverLiveStraight");
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::compositeScratchOverLiveStraight rect=(%d,%d %dx%d) "
            "work_dest_fbo=%u work_dest_tex=%u live_next_fbo=%u live_next_tex=%u scratch_fbo=%u scratch_tex=%u scratch_color=%d",
            sc_x,
            sc_y,
            sc_w,
            sc_h,
            m_targets->work_dest ? m_targets->work_dest->getID() : 0,
            texture_id(m_targets->work_dest),
            m_targets->live_next ? m_targets->live_next->getID() : 0,
            texture_id(m_targets->live_next),
            m_targets->scratch ? m_targets->scratch->getID() : 0,
            texture_id(m_targets->scratch),
            m_targets->scratch_stores_color ? 1 : 0);
    }

    gl_pass::setOverwriteState(false);
    m_targets->work_dest->bind(false, GL_READ_FRAMEBUFFER);
    m_targets->live_next->bind(false, GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        m_targets->width,
        m_targets->height,
        0,
        0,
        m_targets->width,
        m_targets->height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);

    m_targets->live_next->bind();
    gl_pass::setOverwriteState(true);

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::enableTopLeftScissor(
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
    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glUniform1i(m_programs->compositeUniforms().u_scratch_alpha_is_stroke_alpha, 1);
    glUniform1i(
        m_programs->compositeUniforms().u_scratch_stores_filter_result,
        settings.type == BrushType::Smudge || settings.type == BrushType::Blur ? 1 : 0);

    m_targets->work_dest->getColorTexture()->bind(gl_pass::kSourceTextureUnit);
    m_targets->scratch->getColorTexture()->bind(gl_pass::kScratchTextureUnit);
    if (m_noise_map && m_noise_map->isValid()) {
        m_noise_map->bind(gl_pass::kNoiseTextureUnit);
    }

    m_fullscreen_triangle.draw();

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::disableScissor();
    }

    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
    render_debug_pop_gl_group();
}

void RasterPaintPass::clearScratchRect(int sc_x, int sc_y, int sc_w, int sc_h) {
    if (!m_targets || !m_targets->scratch || !m_targets->scratch->isValid()) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::clearScratchRect");

    m_targets->scratch->bind(false);
    gl_pass::setOverwriteState(false);
    if (sc_w > 0 && sc_h > 0) {
        gl_pass::enableTopLeftScissor(
            m_targets->height,
            sc_x,
            sc_y,
            sc_w,
            sc_h);
    }

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::disableScissor();
    }
    render_debug_pop_gl_group();
}

void RasterPaintPass::updateMyPaintSmudgeBucket(
    const uint32_t* instance_words,
    const BrushSettings& settings) {
    (void)settings;
    if (!instance_words || !m_targets || !m_programs ||
        !m_programs->smudge_state_shader.isValid() || !m_targets->work_dest ||
        !m_targets->ensureSmudgeStateTargets() ||
        !m_targets->smudge_state_read || !m_targets->smudge_state_write) {
        return;
    }
    render_debug_push_gl_group("RasterPaintPass::updateMyPaintSmudgeBucket");

    float stamp_x = 0.0f;
    float stamp_y = 0.0f;
    float stamp_size = 0.0f;
    std::memcpy(&stamp_x, instance_words, sizeof(float));
    std::memcpy(&stamp_y, instance_words + 1, sizeof(float));
    std::memcpy(&stamp_size, instance_words + 2, sizeof(float));

    const uint32_t pickup_length = instance_words[9];
    const uint32_t radius_blend = instance_words[10];
    const uint32_t transparency_bucket = instance_words[13];
    const float smudge_length = static_cast<float>(pickup_length & 0xFFFFu) / 65535.0f;
    const float smudge_radius =
        static_cast<float>((radius_blend >> 16u) & 0xFFFFu) / 65535.0f;
    const float smudge_transparency =
        (static_cast<float>((transparency_bucket >> 16u) & 0xFFFFu) / 65535.0f) *
            2.0f -
        1.0f;
    const int smudge_bucket = std::clamp(
        static_cast<int>(std::round(
            (static_cast<float>(transparency_bucket & 0xFFFFu) / 65535.0f) * 255.0f)),
        0,
        255);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintPass::updateMyPaintSmudgeBucket stamp=(%.2f,%.2f size=%.2f) "
            "length=%.3f radius=%.3f transparency=%.3f bucket=%d canvas_source_tex=%u smudge_read_tex=%u smudge_write_tex=%u",
            stamp_x,
            stamp_y,
            stamp_size,
            smudge_length,
            smudge_radius,
            smudge_transparency,
            smudge_bucket,
            texture_id(m_targets->canvas_sample ? m_targets->canvas_sample : m_targets->work_dest),
            texture_id(m_targets->smudge_state_read),
            texture_id(m_targets->smudge_state_write));
    }

    m_targets->smudge_state_write->bind();
    gl_pass::setOverwriteState(false);

    m_programs->smudge_state_shader.use();
    const SmudgeStateUniformLocations& smudge_uniforms =
        m_programs->smudgeStateUniforms();
    glUniform2f(
        smudge_uniforms.u_canvas_texel_size,
        m_targets->width > 0 ? 1.0f / static_cast<float>(m_targets->width) : 0.0f,
        m_targets->height > 0 ? 1.0f / static_cast<float>(m_targets->height) : 0.0f);
    glUniform2f(smudge_uniforms.u_stamp_center, stamp_x, stamp_y);
    glUniform1f(smudge_uniforms.u_stamp_size, stamp_size);
    glUniform1f(smudge_uniforms.u_smudge_length, smudge_length);
    glUniform1f(smudge_uniforms.u_smudge_radius, smudge_radius);
    glUniform1f(smudge_uniforms.u_smudge_transparency, smudge_transparency);
    glUniform1i(smudge_uniforms.u_bucket_index, smudge_bucket);

    Framebuffer* canvas_sample_source =
        m_targets->canvas_sample ? m_targets->canvas_sample : m_targets->work_dest;
    canvas_sample_source->getColorTexture()->bind(gl_pass::kCanvasStateTextureUnit);
    m_targets->smudge_state_read->getColorTexture()->bind(
        gl_pass::kSmudgeStateTextureUnit);

    m_fullscreen_triangle.draw();

    setupBrushBlendState();
    m_targets->swapSmudgePingPong();
    render_debug_pop_gl_group();
}

bool RasterPaintPass::hasRequiredState() const {
    return m_programs != nullptr && m_targets != nullptr && m_draw_cache != nullptr &&
           m_brush_settings_ubo != nullptr && m_brush_runtime_resources != nullptr &&
           m_fullscreen_triangle.isValid();
}

void RasterPaintPass::setupBrushBlendState() {
    gl_pass::setAdditiveBlendState();
}

} // namespace AnimationAPP
