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
    if (sample_canvas && m_targets->work_dest && m_targets->work_dest->getColorTexture()) {
        m_targets->work_dest->getColorTexture()->bind(gl_pass::kCanvasStateTextureUnit);
    }

    if (settings.type == BrushType::Smudge &&
        settings.smudge.mode == SmudgeMode::MyPaintClassic &&
        m_targets->ensureSmudgeStateTargets() && m_targets->smudge_state_read &&
        m_targets->smudge_state_read->getColorTexture()) {
        m_targets->smudge_state_read->getColorTexture()->bind(
            gl_pass::kSmudgeStateTextureUnit);
    }

    const bool use_texture_array =
        m_brush_runtime_resources->brushTextureArray != nullptr &&
        m_brush_runtime_resources->brushTextureArray->isValid();
    const bool use_texture =
        !use_texture_array && settings.type == BrushType::Texture &&
        m_brush_runtime_resources->brushTexture != nullptr;

    if (use_texture_array) {
        auto* tex_array = m_brush_runtime_resources->brushTextureArray.get();
        tex_array->bind(gl_pass::kScratchTextureUnit);
        const int layer_count = tex_array->getLayerCount();
        if (shader_changed || m_draw_cache->cached_layer_count != layer_count) {
            glUniform1i(uniforms->u_layer_count, layer_count);
            m_draw_cache->cached_layer_count = layer_count;
        }
        if (shader_changed || m_draw_cache->cached_use_texture_array != 1) {
            glUniform1i(uniforms->u_use_texture_array, 1);
            m_draw_cache->cached_use_texture_array = 1;
        }
        if (shader_changed || m_draw_cache->cached_use_texture != 0) {
            glUniform1i(uniforms->u_use_texture, 0);
            m_draw_cache->cached_use_texture = 0;
        }
    } else if (use_texture) {
        Texture2D* tex = m_brush_runtime_resources->brushTexture.get();
        if (tex) {
            tex->bind(gl_pass::kBrushTextureUnit);
            if (shader_changed || m_draw_cache->cached_use_texture != 1) {
                glUniform1i(uniforms->u_use_texture, 1);
                m_draw_cache->cached_use_texture = 1;
            }
            if (shader_changed || m_draw_cache->cached_use_texture_array != 0) {
                glUniform1i(uniforms->u_use_texture_array, 0);
                m_draw_cache->cached_use_texture_array = 0;
            }
            if (shader_changed || m_draw_cache->cached_layer_count != 0) {
                glUniform1i(uniforms->u_layer_count, 0);
                m_draw_cache->cached_layer_count = 0;
            }
        }
    } else {
        if (shader_changed || m_draw_cache->cached_use_texture != 0) {
            glUniform1i(uniforms->u_use_texture, 0);
            m_draw_cache->cached_use_texture = 0;
        }
        if (shader_changed || m_draw_cache->cached_use_texture_array != 0) {
            glUniform1i(uniforms->u_use_texture_array, 0);
            m_draw_cache->cached_use_texture_array = 0;
        }
        if (shader_changed || m_draw_cache->cached_layer_count != 0) {
            glUniform1i(uniforms->u_layer_count, 0);
            m_draw_cache->cached_layer_count = 0;
        }
    }

    const bool masking_enabled = settings.maskingBrush.enabled;
    const int masking_enabled_int = masking_enabled ? 1 : 0;
    if (shader_changed ||
        m_draw_cache->cached_masking_enabled != masking_enabled_int) {
        glUniform1i(uniforms->u_masking_enabled, masking_enabled_int);
        m_draw_cache->cached_masking_enabled = masking_enabled_int;
    }

    if (masking_enabled) {
        const bool use_mask_texture_array =
            m_brush_runtime_resources->maskTextureArray != nullptr &&
            m_brush_runtime_resources->maskTextureArray->isValid();
        const bool use_mask_texture =
            !use_mask_texture_array &&
            m_brush_runtime_resources->maskTexture != nullptr;

        if (use_mask_texture_array) {
            auto* mask_tex_array = m_brush_runtime_resources->maskTextureArray.get();
            mask_tex_array->bind(gl_pass::kMaskTextureArrayUnit);
            const int mask_layer_count = mask_tex_array->getLayerCount();
            if (shader_changed ||
                m_draw_cache->cached_mask_layer_count != mask_layer_count) {
                glUniform1i(uniforms->u_mask_layer_count, mask_layer_count);
                m_draw_cache->cached_mask_layer_count = mask_layer_count;
            }
            if (shader_changed ||
                m_draw_cache->cached_mask_use_texture_array != 1) {
                glUniform1i(uniforms->u_mask_use_texture_array, 1);
                m_draw_cache->cached_mask_use_texture_array = 1;
            }
            if (shader_changed || m_draw_cache->cached_mask_use_texture != 0) {
                glUniform1i(uniforms->u_mask_use_texture, 0);
                m_draw_cache->cached_mask_use_texture = 0;
            }
        } else if (use_mask_texture) {
            Texture2D* mask_tex = m_brush_runtime_resources->maskTexture.get();
            if (mask_tex) {
                mask_tex->bind(gl_pass::kMaskTextureUnit);
                if (shader_changed || m_draw_cache->cached_mask_use_texture != 1) {
                    glUniform1i(uniforms->u_mask_use_texture, 1);
                    m_draw_cache->cached_mask_use_texture = 1;
                }
                if (shader_changed ||
                    m_draw_cache->cached_mask_use_texture_array != 0) {
                    glUniform1i(uniforms->u_mask_use_texture_array, 0);
                    m_draw_cache->cached_mask_use_texture_array = 0;
                }
                if (shader_changed || m_draw_cache->cached_mask_layer_count != 0) {
                    glUniform1i(uniforms->u_mask_layer_count, 0);
                    m_draw_cache->cached_mask_layer_count = 0;
                }
            }
        } else {
            if (shader_changed || m_draw_cache->cached_mask_use_texture != 0) {
                glUniform1i(uniforms->u_mask_use_texture, 0);
                m_draw_cache->cached_mask_use_texture = 0;
            }
            if (shader_changed ||
                m_draw_cache->cached_mask_use_texture_array != 0) {
                glUniform1i(uniforms->u_mask_use_texture_array, 0);
                m_draw_cache->cached_mask_use_texture_array = 0;
            }
            if (shader_changed || m_draw_cache->cached_mask_layer_count != 0) {
                glUniform1i(uniforms->u_mask_layer_count, 0);
                m_draw_cache->cached_mask_layer_count = 0;
            }
        }

        const int mask_composite_op =
            static_cast<int>(settings.maskingBrush.compositeOp);
        if (shader_changed ||
            m_draw_cache->cached_mask_composite_op != mask_composite_op) {
            glUniform1i(uniforms->u_mask_composite_op, mask_composite_op);
            m_draw_cache->cached_mask_composite_op = mask_composite_op;
        }
    } else {
        if (shader_changed || m_draw_cache->cached_mask_use_texture != 0) {
            glUniform1i(uniforms->u_mask_use_texture, 0);
            m_draw_cache->cached_mask_use_texture = 0;
        }
        if (shader_changed || m_draw_cache->cached_mask_use_texture_array != 0) {
            glUniform1i(uniforms->u_mask_use_texture_array, 0);
            m_draw_cache->cached_mask_use_texture_array = 0;
        }
        if (shader_changed || m_draw_cache->cached_mask_layer_count != 0) {
            glUniform1i(uniforms->u_mask_layer_count, 0);
            m_draw_cache->cached_mask_layer_count = 0;
        }
    }

    Mesh* mesh = m_targets->scratch_stores_color ? m_color_quad_mesh : m_quad_mesh;
    if (mesh) {
        mesh->updateInstanceData(words, word_count * sizeof(uint32_t));
        mesh->drawInstanced(GL_TRIANGLE_STRIP, 4, instance_count);
    }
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

    m_targets->scratch->getColorTexture()->bind(gl_pass::kScratchTextureUnit);

    m_fullscreen_triangle.draw();

    if (sc_w > 0 && sc_h > 0) {
        gl_pass::disableScissor();
    }

    glUniform1i(m_programs->compositeUniforms().u_output_scratch_only, 0);
    glBindVertexArray(0);
    glDisable(GL_FRAMEBUFFER_SRGB);
    setupBrushBlendState();
}

void RasterPaintPass::clearScratchRect(int sc_x, int sc_y, int sc_w, int sc_h) {
    if (!m_targets || !m_targets->scratch || !m_targets->scratch->isValid()) {
        return;
    }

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

    m_targets->work_dest->getColorTexture()->bind(gl_pass::kCanvasStateTextureUnit);
    m_targets->smudge_state_read->getColorTexture()->bind(
        gl_pass::kSmudgeStateTextureUnit);

    m_fullscreen_triangle.draw();

    setupBrushBlendState();
    m_targets->swapSmudgePingPong();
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
