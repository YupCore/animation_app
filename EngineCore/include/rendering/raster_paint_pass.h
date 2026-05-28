#pragma once

#include "brush_engine/brush.h"
#include "brush_engine/brush_runtime_resources.h"
#include "rendering/brush_program_set.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/mesh.h"
#include "rendering/gl/texture.h"
#include "rendering/gl/typed_uniform_buffer.h"
#include "rendering/raster_paint_targets.h"

#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

struct BrushDrawCache {
    Shader* last_brush_draw_shader = nullptr;
    int cached_brush_width = -1;
    int cached_brush_height = -1;
    int cached_use_texture = -1;
    int cached_use_texture_array = -1;
    int cached_layer_count = -1;
    int cached_tip_color_mode = -1;
    int cached_brush_tip_channels = -1;
    int cached_masking_enabled = -1;
    int cached_mask_use_texture = -1;
    int cached_mask_use_texture_array = -1;
    int cached_mask_layer_count = -1;
    int cached_mask_composite_op = -1;

    void invalidate();
};

class RasterPaintPass {
public:
    bool initialize(
        BrushProgramSet* programs,
        RasterPaintTargets* targets,
        BrushDrawCache* draw_cache,
        TypedUniformBuffer<BrushSettingsLayout>* brush_settings_ubo,
        const BrushRuntimeResources* brush_runtime_resources,
        Texture2D* noise_map,
        Mesh* quad_mesh,
        Mesh* color_quad_mesh,
        Mesh* color_mix_quad_mesh,
        Mesh* blur_quad_mesh,
        Mesh* smudge_quad_mesh,
        Mesh* soft_mask_segment_mesh);
    void shutdown();
    void resetDrawCache();
    void setBrushRuntimeResources(const BrushRuntimeResources* brush_runtime_resources);

    // Contract: brush stamp draw into current scratch target. Sets framebuffer
    // sRGB off and additive coverage/color blending before drawing; brush, mask,
    // canvas, and smudge samplers use the fixed units in gl/pass_state.h.
    void renderBrushInstances(
        const uint32_t* words,
        std::size_t word_count,
        int instance_count,
        const glm::mat4& projection,
        const BrushSettings& settings);

    // Contract: soft mask segment draw into scratch target with framebuffer sRGB
    // off and GL_MAX additive blend. Restores normal brush additive state after.
    void renderSoftMaskSegments(
        const uint32_t* words,
        std::size_t word_count,
        int instance_count,
        const glm::mat4& projection,
        const BrushSettings& settings);

    // Contract: overwrites work destination from clean source plus scratch using
    // straight linear RGBA and optional top-left scissor rect.
    void compositeToCanvas(
        int sc_x,
        int sc_y,
        int sc_w,
        int sc_h,
        const BrushSettings& settings);

    // Contract: overwrites canvas_sample from underlay plus current active
    // layer live pixels. The underlay may be null, which means transparent.
    void composeCanvasSample(const Framebuffer* underlay);
    void composeCanvasSampleRect(
        const Framebuffer* underlay,
        int sc_x,
        int sc_y,
        int sc_w,
        int sc_h,
        int source_x = -1,
        int source_y = -1);

    // Contract: copies the preserved work rect into live_next, then applies the
    // explicit filter result/mask only inside the apply rect.
    void applyFilterScratchToLive(
        int copy_x,
        int copy_y,
        int copy_w,
        int copy_h,
        int sc_x,
        int sc_y,
        int sc_w,
        int sc_h,
        const BrushSettings& settings);

    // Contract: clears transparent scratch pixels in full target or optional
    // top-left scissor rect.
    void clearScratchRect(int sc_x, int sc_y, int sc_w, int sc_h);
    void clearFilterScratchRect(int sc_x, int sc_y, int sc_w, int sc_h);

private:
    BrushProgramSet* m_programs = nullptr;
    RasterPaintTargets* m_targets = nullptr;
    BrushDrawCache* m_draw_cache = nullptr;
    TypedUniformBuffer<BrushSettingsLayout>* m_brush_settings_ubo = nullptr;
    const BrushRuntimeResources* m_brush_runtime_resources = nullptr;
    Texture2D* m_noise_map = nullptr;
    Mesh* m_quad_mesh = nullptr;
    Mesh* m_color_quad_mesh = nullptr;
    Mesh* m_color_mix_quad_mesh = nullptr;
    Mesh* m_blur_quad_mesh = nullptr;
    Mesh* m_smudge_quad_mesh = nullptr;
    Mesh* m_soft_mask_segment_mesh = nullptr;
    FullscreenTriangle m_fullscreen_triangle;

    bool hasRequiredState() const;
    static void setupBrushBlendState();
};

} // namespace AnimationAPP
