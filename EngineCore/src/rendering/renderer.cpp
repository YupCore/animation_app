#include "rendering/renderer.h"

#include "platform/log.h"
#include "platform/time.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace AnimationAPP
{

Renderer::Renderer()
    : m_compositionRenderer(
          &m_layerCompositePass, &m_onionSkinPass, &m_effectPass) {}

Renderer::~Renderer()
{
    shutdown();
}

RenderFrameResult Renderer::renderFrame(bool force_present)
{
    if (!m_projectSession.m_hasActiveProject) {
        return RenderFrameResult::kUnchanged;
    }
    PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    if (active_canvas && !active_canvas->isValid()) {
        ENGINE_LOG_ERROR("Renderer::render - active canvas unavailable");
        return RenderFrameResult::kFailed;
    }
    if (render_debug_enabled()) {
        const Composition* active_composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        ENGINE_LOG(
            "[render.debug] Renderer::render begin output=%dx%d render_fbo=%u render_valid=%d "
            "active_comp=%u active_layer=%u runtime_bindings=%zu runtime_states=%zu "
            "renderer_drawing=%d pen_down=%d content_dirty=%d camera_dirty=%d canvas=%dx%d canvas_drawing=%d display_tex=%u",
            m_viewportWidth,
            m_viewportHeight,
            m_presentation.outputFramebuffer().getID(),
            m_presentation.outputValid() ? 1 : 0,
            m_projectSession.m_projectDocument.active_composition_id,
            active_composition ? active_composition->active_layer_id : 0u,
            m_projectSession.m_rasterLayerRuntimes.bindingCount(),
            m_projectSession.m_rasterLayerRuntimes.stateCount(),
            m_brushInput.isDrawing() ? 1 : 0,
            m_brushInput.penDown() ? 1 : 0,
            m_contentDirty ? 1 : 0,
            m_cameraController.dirty() ? 1 : 0,
            active_canvas ? active_canvas->getLayerWidth() : 0,
            active_canvas ? active_canvas->getLayerHeight() : 0,
            active_canvas && active_canvas->isDrawing() ? 1 : 0,
            active_canvas ? active_canvas->getDisplayTextureID() : 0u);
        render_debug_log_gl_errors("Renderer::render begin");
    }

    m_lastFrameTime = Time::now();
    m_frameTimerStarted = true;

    PaintLayerUpdateResult paint_update;
    if (active_canvas) {
        paint_update = active_canvas->update();
        if (paint_update.painted &&
            !paint_update.stroke_active &&
            !active_canvas->usesBoundedWorkspace()) {
            if (RasterLayerRuntimeState* active_state =
                    m_projectSession.m_rasterLayerRuntimes.activeState(
                        m_projectSession.m_projectDocument)) {
                if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                    ENGINE_LOG_ERROR(
                        "Renderer::render - failed to flush paint runtime to tiled runtime");
                    return RenderFrameResult::kFailed;
                }
            }
        }
    }
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("Renderer::render after PaintLayerRuntime::update");
        if (active_canvas) {
            render_debug_log_texture_summary(
                "active canvas after update",
                active_canvas->getDisplayTextureID(),
                active_canvas->getWorkspaceWidth(),
                active_canvas->getWorkspaceHeight());
        }
    }

    const DirtyState dirty_state = collectDirtyState(
        force_present,
        paint_update.painted);
    const bool should_present =
        dirty_state.content_dirty ||
        dirty_state.camera_dirty ||
        dirty_state.overlay_dirty;
    if (!should_present) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::render skipped present no output change "
                "force=%d content_dirty=%d camera_dirty=%d stroke_input_dirty=%d paint_painted=%d",
                force_present ? 1 : 0,
                m_contentDirty ? 1 : 0,
                m_cameraController.dirty() ? 1 : 0,
                m_brushInput.inputStrokeDirty() ? 1 : 0,
                paint_update.painted ? 1 : 0);
        }
        clearDirtyState();
        Framebuffer::bindDefault();
        return RenderFrameResult::kUnchanged;
    }

    if (!dirty_state.content_dirty &&
        !dirty_state.camera_dirty &&
        dirty_state.overlay_dirty) {
        const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
        if (composition_output && composition_output->isValid()) {
            const PresentOutputRect present_rect = resolvePresentOutputRect();
            if (!m_presentation.presentComposition(*composition_output, &present_rect)) {
                ENGINE_LOG_ERROR(
                    "Renderer::render - failed to refresh composition underlay for overlay");
                Framebuffer::bindDefault();
                return RenderFrameResult::kFailed;
            }
        }
        if (!renderViewportOverlayFrame()) {
            ENGINE_LOG_ERROR("Renderer::render - failed to render viewport overlay");
            Framebuffer::bindDefault();
            return RenderFrameResult::kFailed;
        }
        clearDirtyState();
        Framebuffer::bindDefault();
        render_debug_log_gl_errors("Renderer::render overlay-only-publish end");
        return RenderFrameResult::kOverlayOnlyPublished;
    }

    if (!renderActiveCompositionFrame()) {
        ENGINE_LOG_ERROR("Renderer::render - failed to render active composition");
        Framebuffer::bindDefault();
        return RenderFrameResult::kFailed;
    }
    clearDirtyState();

    Framebuffer::bindDefault();
    render_debug_log_gl_errors("Renderer::render end");
    if (!dirty_state.content_dirty && dirty_state.camera_dirty) {
        return RenderFrameResult::kCameraOnlyPublished;
    }
    return RenderFrameResult::kPublished;
}

bool Renderer::hasActiveProject() const
{
    return m_projectSession.m_hasActiveProject;
}

std::uint32_t Renderer::activeCompositionId() const
{
    return m_projectSession.m_projectDocument.active_composition_id;
}

std::int64_t Renderer::activeFrameIndex() const
{
    const Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    return composition ? composition->active_frame.frame_index : 0;
}

Renderer::DirtyState Renderer::collectDirtyState(
    bool force_present,
    bool paint_content_dirty) const
{
    DirtyState dirty_state;
    dirty_state.content_dirty =
        force_present ||
        m_contentDirty ||
        paint_content_dirty;
    dirty_state.camera_dirty = m_cameraController.dirty();
    dirty_state.overlay_dirty = m_brushInput.overlayDirty();
    return dirty_state;
}

void Renderer::clearDirtyState()
{
    m_contentDirty = false;
    m_cameraController.clearDirty();
    m_brushInput.clearDirtyState();
}

bool Renderer::needsContinuousRendering() const
{
    if (!m_projectSession.m_hasActiveProject) {
        return false;
    }
    const PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    return m_contentDirty ||
           m_cameraController.dirty() ||
           m_brushInput.inputStrokeDirty() ||
           m_brushInput.overlayDirty() ||
           (active_canvas && active_canvas->needsContinuousRendering());
}

void Renderer::requestFrame()
{
    m_contentDirty = true;
}

void Renderer::invalidateActiveCompositionFrameCache()
{
    Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    if (!composition) {
        m_frameCache.invalidateAll();
        return;
    }
    m_frameCache.invalidateComposition(composition->id);
}

void Renderer::invalidateCompositionAndParents(std::uint32_t composition_id)
{
    m_frameCache.invalidateComposition(composition_id);

    std::vector<std::uint32_t> invalidated;
    invalidated.push_back(composition_id);
    for (std::size_t read_index = 0u; read_index < invalidated.size(); ++read_index) {
        const std::uint32_t child_id = invalidated[read_index];
        for (const Composition& composition : m_projectSession.m_projectDocument.compositions) {
            const bool already_invalidated =
                std::find(
                    invalidated.begin(),
                    invalidated.end(),
                    composition.id) != invalidated.end();
            if (already_invalidated) {
                continue;
            }
            bool references_child = false;
            for (const Layer& layer : composition.layers) {
                const CompositionLayerContent* content = composition_content(layer);
                if (content && content->source_composition_id == child_id) {
                    references_child = true;
                    break;
                }
            }
            if (!references_child) {
                continue;
            }
            m_frameCache.invalidateComposition(composition.id);
            invalidated.push_back(composition.id);
        }
    }
}

bool Renderer::renderActiveCompositionFrame()
{
    if (!m_presentation.outputValid()) {
        return false;
    }

    Framebuffer& output_framebuffer = m_presentation.outputFramebuffer();
    const Composition* active_composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    if (!active_composition) {
        return false;
    }

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] Renderer::renderActiveCompositionFrame output_fbo=%u output_size=%dx%d active_comp=%u active_layer=%u",
            output_framebuffer.getID(),
            output_framebuffer.getWidth(),
            output_framebuffer.getHeight(),
            m_projectSession.m_projectDocument.active_composition_id,
            active_composition ? active_composition->active_layer_id : 0u);
    }

    m_frameCache.beginFrameTick();
    const RasterLayerRuntimeLookup lookup = m_projectSession.m_rasterLayerRuntimes.lookup();
    const FrameTime render_frame = active_composition->active_frame;
    const PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    const bool bypass_cache_for_live_edit =
        active_canvas &&
        (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());

    if (bypass_cache_for_live_edit) {
        if (!m_compositionRenderer.renderComposition(
                m_projectSession.m_projectDocument,
                m_projectSession.m_projectDocument.active_composition_id,
                render_frame,
                lookup)) {
            ENGINE_LOG_ERROR(
                "Renderer::renderActiveCompositionFrame - live composition render failed");
            return false;
        }
    } else {
        CompositionRenderRequest request;
        request.document = &m_projectSession.m_projectDocument;
        request.composition_id = m_projectSession.m_projectDocument.active_composition_id;
        request.frame = render_frame;
        request.runtime_lookup = &lookup;
        request.quality_tier = 0u;
        if (!m_compositionRenderer.renderWithCache(&m_frameCache, request)) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - composition render failed");
            return false;
        }
    }

    const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
    if (!composition_output) {
        ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - composition output missing");
        return false;
    }

    if (render_debug_enabled()) {
        const Texture2D* composition_texture = composition_output->getColorTexture();
        render_debug_log_texture_summary(
            "composition output before present",
            composition_texture ? composition_texture->getID() : 0u,
            composition_output->getWidth(),
            composition_output->getHeight());
    }

    const PresentOutputRect present_rect = resolvePresentOutputRect();
    if (!m_presentation.presentComposition(*composition_output, &present_rect)) {
        ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - present pass failed");
        return false;
    }
    if (!renderViewportOverlayFrame()) {
        ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - overlay render failed");
        return false;
    }
    if (render_debug_enabled()) {
        const Texture2D* render_texture = output_framebuffer.getColorTexture();
        render_debug_log_texture_summary(
            "renderer output after present",
            render_texture ? render_texture->getID() : 0u,
            output_framebuffer.getWidth(),
            output_framebuffer.getHeight());
        render_debug_log_gl_errors("Renderer::renderActiveCompositionFrame");
    }
    return true;
}

bool Renderer::renderViewportOverlayFrame()
{
    if (!m_presentation.outputValid()) {
        return false;
    }

    BrushTipPreview brush_preview;
    if (m_brushInput.buildActiveBrushTipPreview(*this, &brush_preview)) {
        m_viewportOverlay.setBrushTipPreview(brush_preview);
    } else {
        m_viewportOverlay.clearBrushTipPreview();
    }

    TransformOverlayRectGeometry rect_geometry = {};
    rect_geometry.visible = false;
    rect_geometry.handle_size_px = 10.0f;

    const bool overlay_enabled = m_transformOverlaySettings.enabled != 0u;
    const bool overlay_rect_mode =
        m_transformOverlaySettings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    const std::uint32_t target_composition_id =
        m_transformOverlaySettings.active_composition_id != 0u
            ? m_transformOverlaySettings.active_composition_id
            : m_projectSession.m_projectDocument.active_composition_id;

    const Composition* active_composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        target_composition_id);
    const std::uint32_t target_layer_id =
        m_transformOverlaySettings.active_layer_id != 0u
            ? m_transformOverlaySettings.active_layer_id
            : (active_composition ? active_composition->active_layer_id : 0u);
    if (overlay_enabled &&
        overlay_rect_mode &&
        active_composition &&
        target_layer_id != 0u) {
        const Layer* active_layer = find_layer_by_id(
            *active_composition,
            target_layer_id);
        if (active_layer && active_layer->visible && !active_layer->locked) {
            std::uint32_t source_width = 0u;
            std::uint32_t source_height = 0u;
            if (const RasterLayer* raster = raster_content(*active_layer)) {
                source_width = raster->width;
                source_height = raster->height;
            } else if (const CompositionLayerContent* comp_layer_content =
                           composition_content(*active_layer)) {
                const Composition* source = find_composition_by_id(
                    m_projectSession.m_projectDocument,
                    comp_layer_content->source_composition_id);
                if (source) {
                    source_width = source->width;
                    source_height = source->height;
                }
            }

            if (source_width > 0u && source_height > 0u) {
                const glm::mat3 translation_to_position = [](
                    const Layer& layer) {
                    glm::mat3 mat(1.0f);
                    mat[2][0] = layer.transform.position[0];
                    mat[2][1] = layer.transform.position[1];
                    return mat;
                }(*active_layer);
                const glm::mat3 translation_to_center = [&]() {
                    glm::mat3 mat(1.0f);
                    mat[2][0] =
                        (static_cast<float>(active_composition->width) -
                         static_cast<float>(source_width)) *
                        0.5f;
                    mat[2][1] =
                        (static_cast<float>(active_composition->height) -
                         static_cast<float>(source_height)) *
                        0.5f;
                    return mat;
                }();
                const glm::mat3 translation_to_anchor = [](
                    const Layer& layer) {
                    glm::mat3 mat(1.0f);
                    mat[2][0] = layer.transform.anchor[0];
                    mat[2][1] = layer.transform.anchor[1];
                    return mat;
                }(*active_layer);
                const float c = std::cos(active_layer->transform.rotation_radians);
                const float s = std::sin(active_layer->transform.rotation_radians);
                glm::mat3 rotation(1.0f);
                rotation[0][0] = c;
                rotation[1][0] = -s;
                rotation[0][1] = s;
                rotation[1][1] = c;
                glm::mat3 scale(1.0f);
                scale[0][0] = active_layer->transform.scale[0];
                scale[1][1] = active_layer->transform.scale[1];
                const glm::mat3 translation_from_anchor = [](
                    const Layer& layer) {
                    glm::mat3 mat(1.0f);
                    mat[2][0] = -layer.transform.anchor[0];
                    mat[2][1] = -layer.transform.anchor[1];
                    return mat;
                }(*active_layer);

                const glm::mat3 layer_to_composition =
                    translation_to_center *
                    translation_to_position *
                    translation_to_anchor *
                    rotation *
                    scale *
                    translation_from_anchor;
                const float determinant = glm::determinant(layer_to_composition);
                if (std::abs(determinant) >
                    std::numeric_limits<float>::epsilon()) {
                    const glm::vec3 top_left =
                        layer_to_composition * glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec3 top_right =
                        layer_to_composition *
                        glm::vec3(static_cast<float>(source_width), 0.0f, 1.0f);
                    const glm::vec3 bottom_right =
                        layer_to_composition *
                        glm::vec3(
                            static_cast<float>(source_width),
                            static_cast<float>(source_height),
                            1.0f);
                    const glm::vec3 bottom_left =
                        layer_to_composition *
                        glm::vec3(0.0f, static_cast<float>(source_height), 1.0f);
                    const glm::vec3 pivot =
                        layer_to_composition *
                        glm::vec3(
                            active_layer->transform.anchor[0],
                            active_layer->transform.anchor[1],
                            1.0f);
                    const glm::vec3 center =
                        layer_to_composition *
                        glm::vec3(
                            0.5f * static_cast<float>(source_width),
                            0.5f * static_cast<float>(source_height),
                            1.0f);

                    float output_x = 0.0f;
                    float output_y = 0.0f;
                    const int output_width = presentationOutputWidth();
                    const int output_height = presentationOutputHeight();
                    const auto map_point = [&](const glm::vec3& composition_point,
                                               float* out_x,
                                               float* out_y) {
                        return m_cameraController.mapCompositionToOutput(
                            composition_point.x,
                            composition_point.y,
                            active_composition->width,
                            active_composition->height,
                            output_width,
                            output_height,
                            out_x,
                            out_y);
                    };
                    if (map_point(top_left, &output_x, &output_y)) {
                        rect_geometry.corners_xy[0] = output_x;
                        rect_geometry.corners_xy[1] = output_y;
                        if (map_point(top_right, &output_x, &output_y)) {
                            rect_geometry.corners_xy[2] = output_x;
                            rect_geometry.corners_xy[3] = output_y;
                            if (map_point(bottom_right, &output_x, &output_y)) {
                                rect_geometry.corners_xy[4] = output_x;
                                rect_geometry.corners_xy[5] = output_y;
                                if (map_point(bottom_left, &output_x, &output_y)) {
                                    rect_geometry.corners_xy[6] = output_x;
                                    rect_geometry.corners_xy[7] = output_y;
                                    if (map_point(pivot, &output_x, &output_y)) {
                                        rect_geometry.pivot_x = output_x;
                                        rect_geometry.pivot_y = output_y;
                                        if (map_point(center, &output_x, &output_y)) {
                                            rect_geometry.center_x = output_x;
                                            rect_geometry.center_y = output_y;
                                            rect_geometry.visible = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    m_viewportOverlay.setTransformRectGeometry(rect_geometry);
    m_viewportOverlay.render(m_presentation.outputFramebuffer(), nullptr);
    return true;
}

} // namespace AnimationAPP
