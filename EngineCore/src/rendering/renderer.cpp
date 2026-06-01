#include "rendering/renderer.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "platform/time.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace AnimationAPP
{
namespace {

constexpr std::uint32_t kTransformBoundsSourceRaster = 1u;
constexpr std::uint32_t kTransformBoundsSourceComposition = 2u;

void write_source_metadata(
    const Framebuffer* framebuffer,
    RendererFrameNode* node) {
    if (!node || !framebuffer || !framebuffer->isValid()) {
        return;
    }
    node->source_fbo_id = framebuffer->getID();
    node->source_width = static_cast<std::uint32_t>(framebuffer->getWidth());
    node->source_height = static_cast<std::uint32_t>(framebuffer->getHeight());
    const Texture* source_texture = framebuffer->getColorTexture();
    node->source_texture_id = source_texture ? source_texture->getID() : 0u;
}

void write_target_metadata(
    const Framebuffer* framebuffer,
    RendererFrameNode* node) {
    if (!node || !framebuffer || !framebuffer->isValid()) {
        return;
    }
    node->target_fbo_id = framebuffer->getID();
    node->target_width = static_cast<std::uint32_t>(framebuffer->getWidth());
    node->target_height = static_cast<std::uint32_t>(framebuffer->getHeight());
}

RendererFrameNode* find_frame_node(
    RendererFramePlan* plan,
    RendererFrameNodeKind kind) {
    if (!plan) {
        return nullptr;
    }
    std::vector<RendererFrameNode>& nodes = plan->mutableNodes();
    for (RendererFrameNode& node : nodes) {
        if (node.kind == kind) {
            return &node;
        }
    }
    return nullptr;
}

} // namespace

Renderer::Renderer()
    : m_compositionRenderer(
          &m_layerCompositePass, &m_effectPass) {}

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
            contentDirty() ? 1 : 0,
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
        active_canvas,
        force_present,
        paint_update.painted);
    if (!dirty_state.needsPresentation()) {
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::render skipped present no output change "
                "force=%d content_dirty=%d camera_dirty=%d stroke_input_dirty=%d "
                "overlay_dirty=%d runtime_continuous=%d paint_painted=%d",
                force_present ? 1 : 0,
                dirty_state.content_dirty ? 1 : 0,
                dirty_state.camera_dirty ? 1 : 0,
                dirty_state.stroke_input_dirty ? 1 : 0,
                dirty_state.overlay_dirty ? 1 : 0,
                dirty_state.runtime_continuous ? 1 : 0,
                paint_update.painted ? 1 : 0);
        }
        clearDirtyState(dirty_state);
        GlHelpers::bindDefaultFramebuffer();
        return RenderFrameResult::kUnchanged;
    }

    if (dirty_state.canPublishOverlayOnly()) {
        const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
        if (composition_output) {
            if (!presentCompositionWithOverlay(composition_output)) {
                ENGINE_LOG_ERROR(
                    "Renderer::render - failed to refresh composition underlay + overlay");
                GlHelpers::bindDefaultFramebuffer();
                return RenderFrameResult::kFailed;
            }
            clearDirtyState(dirty_state);
            GlHelpers::bindDefaultFramebuffer();
            render_debug_log_gl_errors("Renderer::render overlay-only-publish end");
            return RenderFrameResult::kOverlayOnlyPublished;
        }
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::render overlay-only fallback needs fresh composition underlay");
        }
    }

    if (!renderActiveCompositionFrame()) {
        ENGINE_LOG_ERROR("Renderer::render - failed to render active composition");
        GlHelpers::bindDefaultFramebuffer();
        return RenderFrameResult::kFailed;
    }
    clearDirtyState(dirty_state);

    GlHelpers::bindDefaultFramebuffer();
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

bool Renderer::contentDirty() const
{
    return m_contentDirty;
}

void Renderer::markContentDirty()
{
    m_contentDirty = true;
}

void Renderer::clearContentDirty()
{
    m_contentDirty = false;
}

Renderer::DirtyState Renderer::collectDirtyState(
    const PaintLayerRuntime* active_canvas,
    bool force_present,
    bool paint_content_dirty) const
{
    DirtyState dirty_state;
    dirty_state.content_dirty =
        force_present ||
        contentDirty() ||
        paint_content_dirty;
    dirty_state.camera_dirty = m_cameraController.dirty();
    dirty_state.stroke_input_dirty = m_brushInput.inputStrokeDirty();
    dirty_state.overlay_dirty = m_brushInput.overlayDirty();
    dirty_state.runtime_continuous =
        active_canvas && active_canvas->needsContinuousRendering();
    return dirty_state;
}

void Renderer::clearDirtyState(const DirtyState& dirty_state)
{
    if (dirty_state.content_dirty) {
        clearContentDirty();
    }
    if (dirty_state.camera_dirty) {
        m_cameraController.clearDirty();
    }
    if (dirty_state.stroke_input_dirty || dirty_state.overlay_dirty) {
        m_brushInput.clearDirtyState();
    }
}

bool Renderer::needsContinuousRendering() const
{
    if (!m_projectSession.m_hasActiveProject) {
        return false;
    }
    const PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    return collectDirtyState(active_canvas, false, false).needsRenderTick();
}

bool Renderer::presentOutputToCurrentSurface(
    int surface_width,
    int surface_height)
{
    return m_presentation.presentOutputToCurrentSurface(
        surface_width,
        surface_height);
}

void Renderer::setTransparencyBackground(
    TransparencyBackgroundMode mode,
    float r,
    float g,
    float b)
{
    m_presentation.setTransparencyBackground(mode, r, g, b);
    requestFrame();
}

void Renderer::requestFrame()
{
    markContentDirty();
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

void Renderer::invalidateLayerAndParents(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    if (layer_id != 0u) {
        m_frameCache.invalidateLayer(composition_id, layer_id);
    }
    std::vector<std::uint32_t> invalidated;
    invalidated.push_back(composition_id);
    for (std::size_t read_index = 0u; read_index < invalidated.size(); ++read_index) {
        const std::uint32_t child_id = invalidated[read_index];
        for (const Composition& composition : m_projectSession.m_projectDocument.compositions) {
            if (composition.id == composition_id) {
                continue;
            }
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
        const Texture* composition_texture = composition_output->getColorTexture();
        render_debug_log_texture_summary(
            "composition output before present",
            composition_texture ? composition_texture->getID() : 0u,
            composition_output->getWidth(),
            composition_output->getHeight());
    }

    if (!presentCompositionWithOverlay(composition_output)) {
        ENGINE_LOG_ERROR(
            "Renderer::renderActiveCompositionFrame - present/overlay pass failed");
        return false;
    }
    if (render_debug_enabled()) {
        const Texture* render_texture = output_framebuffer.getColorTexture();
        render_debug_log_texture_summary(
            "renderer output after present",
            render_texture ? render_texture->getID() : 0u,
            output_framebuffer.getWidth(),
            output_framebuffer.getHeight());
        render_debug_log_gl_errors("Renderer::renderActiveCompositionFrame");
    }
    return true;
}

bool Renderer::executeRendererFramePlan(
    RendererFramePlan* plan,
    const Framebuffer* composition_output,
    const PresentOutputRect* present_rect,
    void* readback_dst,
    int readback_stride)
{
    if (!plan) {
        return false;
    }

    std::vector<RendererFrameNode>& nodes = plan->mutableNodes();
    for (RendererFrameNode& node : nodes) {
        if (node.executed) {
            continue;
        }
        switch (node.kind) {
        case RendererFrameNodeKind::PresentComposition:
            if (!composition_output || !composition_output->isValid()) {
                return false;
            }
            if (!m_presentation.presentComposition(*composition_output, present_rect)) {
                return false;
            }
            break;
        case RendererFrameNodeKind::RenderOverlay:
            if (!renderViewportOverlayFrame()) {
                return false;
            }
            break;
        case RendererFrameNodeKind::ReadbackOutput:
            if (!readback_dst) {
                continue;
            }
            if (!m_presentation.readPixels(readback_dst, readback_stride)) {
                return false;
            }
            break;
        }
        node.executed = true;
    }
    return true;
}

bool Renderer::presentCompositionWithOverlay(const Framebuffer* composition_output)
{
    const Composition* active_composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    const FrameTime active_frame =
        active_composition ? active_composition->active_frame : FrameTime{};
    RendererFramePlan outer_plan;
    outer_plan.clear(RendererFramePlanInfo{
        m_projectSession.m_projectDocument.active_composition_id,
        active_frame.frame_index,
        static_cast<std::uint32_t>(std::max(0, m_presentation.outputWidth())),
        static_cast<std::uint32_t>(std::max(0, m_presentation.outputHeight())),
    });

    PresentOutputRect present_rect = {};
    const bool has_present = composition_output && composition_output->isValid();
    if (has_present) {
        RendererFrameNode& present_node =
            outer_plan.append(RendererFrameNodeKind::PresentComposition);
        present_node.composition_id = m_projectSession.m_projectDocument.active_composition_id;
        write_source_metadata(composition_output, &present_node);
        write_target_metadata(&m_presentation.outputFramebuffer(), &present_node);
        present_rect = resolvePresentOutputRect();
    }

    RendererFrameNode& overlay_node =
        outer_plan.append(RendererFrameNodeKind::RenderOverlay);
    overlay_node.composition_id = m_projectSession.m_projectDocument.active_composition_id;
    write_target_metadata(&m_presentation.outputFramebuffer(), &overlay_node);

    RendererFrameNode& readback_node =
        outer_plan.append(RendererFrameNodeKind::ReadbackOutput);
    readback_node.composition_id = m_projectSession.m_projectDocument.active_composition_id;
    write_source_metadata(&m_presentation.outputFramebuffer(), &readback_node);
    write_target_metadata(&m_presentation.outputFramebuffer(), &readback_node);

    if (!executeRendererFramePlan(
            &outer_plan,
            composition_output,
            has_present ? &present_rect : nullptr,
            nullptr,
            0)) {
        return false;
    }

    m_lastFramePlan = outer_plan;
    if (render_debug_enabled()) {
        const std::string frame_plan_dump = m_lastFramePlan.debugDump();
        ENGINE_LOG("[render.debug] executed %s", frame_plan_dump.c_str());
    }
    return true;
}

bool Renderer::readbackOutputPixelsWithPlan(void* dst, int stride)
{
    if (!dst || !m_presentation.outputValid()) {
        return false;
    }

    RendererFrameNode* readback_node =
        find_frame_node(&m_lastFramePlan, RendererFrameNodeKind::ReadbackOutput);
    if (!readback_node) {
        const Composition* active_composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        const FrameTime active_frame =
            active_composition ? active_composition->active_frame : FrameTime{};
        m_lastFramePlan.clear(RendererFramePlanInfo{
            m_projectSession.m_projectDocument.active_composition_id,
            active_frame.frame_index,
            static_cast<std::uint32_t>(std::max(0, m_presentation.outputWidth())),
            static_cast<std::uint32_t>(std::max(0, m_presentation.outputHeight())),
        });
        RendererFrameNode& fallback_readback =
            m_lastFramePlan.append(RendererFrameNodeKind::ReadbackOutput);
        fallback_readback.composition_id =
            m_projectSession.m_projectDocument.active_composition_id;
        readback_node = &fallback_readback;
    }

    readback_node->readback_stride = stride;
    readback_node->executed = false;
    write_source_metadata(&m_presentation.outputFramebuffer(), readback_node);
    write_target_metadata(&m_presentation.outputFramebuffer(), readback_node);

    if (!executeRendererFramePlan(
            &m_lastFramePlan,
            nullptr,
            nullptr,
            dst,
            stride)) {
        return false;
    }

    if (render_debug_enabled()) {
        const std::string frame_plan_dump = m_lastFramePlan.debugDump();
        ENGINE_LOG("[render.debug] executed %s", frame_plan_dump.c_str());
    }
    return true;
}

bool Renderer::renderViewportOverlayFrame()
{
    if (!m_presentation.outputValid()) {
        return false;
    }

    const bool overlay_enabled = m_transformOverlaySettings.enabled != 0u;

    BrushTipPreview brush_preview;
    if (!overlay_enabled &&
        m_brushInput.buildActiveBrushTipPreview(*this, &brush_preview)) {
        m_viewportOverlay.setBrushTipPreview(brush_preview);
    } else {
        m_viewportOverlay.clearBrushTipPreview();
    }

    TransformOverlayRectGeometry rect_geometry = {};
    rect_geometry.visible = false;
    rect_geometry.handle_size_px = 10.0f;
    TransformOverlayGizmoGeometry gizmo_geometry = {};
    gizmo_geometry.visible = false;

    const bool overlay_rect_mode =
        m_transformOverlaySettings.mode ==
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_MODE_RECT);
    if (overlay_enabled) {
        Composition* active_composition = nullptr;
        Layer* active_layer = nullptr;
        std::uint32_t source_width = 0u;
        std::uint32_t source_height = 0u;
        RasterIntRect source_bounds{0, 0, 0, 0};
        if (resolveActiveTransformLayer(
                &active_composition,
                &active_layer,
                &source_width,
                &source_height,
                &source_bounds)) {
            glm::mat3 layer_to_composition(1.0f);
            if (buildLayerToCompositionMatrixForSource(
                    *active_layer,
                    *active_composition,
                    source_width,
                    source_height,
                    &layer_to_composition)) {
                glm::mat3 composition_to_output(1.0f);
                glm::mat3 output_to_composition(1.0f);
                if (buildCompositionOutputMatrix(
                        *active_composition,
                        &composition_to_output,
                        &output_to_composition)) {
                    const auto map_point = [&](const glm::vec3& composition_point,
                                               float* out_x,
                                               float* out_y) -> bool {
                        const glm::vec3 output_point =
                            composition_to_output * composition_point;
                        if (!std::isfinite(output_point.x) ||
                            !std::isfinite(output_point.y)) {
                            return false;
                        }
                        *out_x = output_point.x;
                        *out_y = output_point.y;
                        return true;
                    };

                    {
                        const float min_x =
                            static_cast<float>(source_bounds.x);
                        const float min_y =
                            static_cast<float>(source_bounds.y);
                        const float max_x =
                            static_cast<float>(source_bounds.x + source_bounds.width);
                        const float max_y =
                            static_cast<float>(source_bounds.y + source_bounds.height);

                        const glm::vec3 top_left =
                            layer_to_composition * glm::vec3(min_x, min_y, 1.0f);
                        const glm::vec3 top_right =
                            layer_to_composition * glm::vec3(max_x, min_y, 1.0f);
                        const glm::vec3 bottom_right =
                            layer_to_composition * glm::vec3(max_x, max_y, 1.0f);
                        const glm::vec3 bottom_left =
                            layer_to_composition * glm::vec3(min_x, max_y, 1.0f);
                        const glm::vec3 pivot =
                            layer_to_composition *
                            glm::vec3(
                                active_layer->transform.anchor[0],
                                active_layer->transform.anchor[1],
                                1.0f);
                        const glm::vec3 center =
                            layer_to_composition *
                            glm::vec3(
                                0.5f * (min_x + max_x),
                                0.5f * (min_y + max_y),
                                1.0f);
                        float output_x = 0.0f;
                        float output_y = 0.0f;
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
                    if (!overlay_rect_mode) {
                        const glm::mat3 layer_to_output =
                            composition_to_output * layer_to_composition;
                        const glm::vec3 pivot_to_output =
                            layer_to_output *
                            glm::vec3(
                                active_layer->transform.anchor[0],
                                active_layer->transform.anchor[1],
                                1.0f);
                        gizmo_geometry.visible = true;
                        gizmo_geometry.model = {
                            layer_to_output[0][0], layer_to_output[0][1], 0.0f, 0.0f,
                            layer_to_output[1][0], layer_to_output[1][1], 0.0f, 0.0f,
                            0.0f,                 0.0f,                 1.0f, 0.0f,
                            pivot_to_output.x,     pivot_to_output.y,     0.0f, 1.0f,
                        };
                        const float output_width =
                            static_cast<float>(presentationOutputWidth());
                        const float output_height =
                            static_cast<float>(presentationOutputHeight());
                        if (output_width > 0.0f && output_height > 0.0f) {
                            gizmo_geometry.projection = {
                                2.0f / output_width, 0.0f, 0.0f, 0.0f,
                                0.0f, -2.0f / output_height, 0.0f, 0.0f,
                                0.0f, 0.0f, -1.0f, 0.0f,
                                -1.0f, 1.0f, 0.0f, 1.0f,
                            };
                        }
                        gizmo_geometry.local_space =
                            m_transformOverlaySettings.space ==
                                static_cast<std::uint32_t>(
                                    ENGINE_TRANSFORM_OVERLAY_SPACE_LOCAL);
                        gizmo_geometry.snap_enabled =
                            m_transformOverlaySettings.snap_enabled != 0u;
                        gizmo_geometry.translate_snap =
                            std::max(0.0f, m_transformOverlaySettings.translate_snap);
                        gizmo_geometry.rotate_snap_degrees =
                            std::max(0.0f, m_transformOverlaySettings.rotate_snap_degrees);
                        gizmo_geometry.scale_snap =
                            std::max(0.0f, m_transformOverlaySettings.scale_snap);
                    }
                }
            }
        }
    }
    m_viewportOverlay.setTransformRectGeometry(rect_geometry);
    m_viewportOverlay.setTransformGizmoGeometry(gizmo_geometry);
    m_viewportOverlay.render(m_presentation.outputFramebuffer(), nullptr);
    const TransformOverlayGizmoInteraction gizmo_interaction =
        m_viewportOverlay.consumeTransformGizmoInteraction();
    if (!handleTransformGizmoInteraction(gizmo_interaction)) {
        return false;
    }
    return true;
}

bool Renderer::resolveTransformOverlaySourceBounds(
    const Composition& composition,
    const Layer& layer,
    std::uint32_t source_width,
    std::uint32_t source_height,
    RasterIntRect* out_source_bounds)
{
    if (!out_source_bounds || source_width == 0u || source_height == 0u) {
        return false;
    }

    const RasterIntRect source_bounds = {
        0,
        0,
        static_cast<int>(source_width),
        static_cast<int>(source_height),
    };
    *out_source_bounds = source_bounds;
    if (m_transformOverlaySettings.bounds_policy !=
        static_cast<std::uint32_t>(ENGINE_TRANSFORM_OVERLAY_BOUNDS_CONTENT)) {
        return true;
    }

    TransformContentBoundsCacheKey key = {};
    key.layer_identity = reinterpret_cast<std::uintptr_t>(&layer);
    key.composition_id = composition.id;
    key.layer_id = layer.id;
    key.source_width = source_width;
    key.source_height = source_height;
    key.source_frame_index = composition.active_frame.frame_index;
    key.layer_content_revision = layer.content_revision;
    key.layer_effect_revision = layer.effect_stack.revision;
    key.layer_mask_revision = layer.mask_stack_revision;
    const auto cache_resolved_bounds = [&](const RasterIntRect& bounds,
                                           bool has_content_pixels) {
        m_transformContentBoundsCache.valid = true;
        m_transformContentBoundsCache.key = key;
        m_transformContentBoundsCache.bounds = bounds;
        m_transformContentBoundsCache.has_content_pixels = has_content_pixels;
    };

    const Framebuffer* source_framebuffer = nullptr;
    if (const RasterLayer* raster = raster_content(layer)) {
        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_raster_drawing_for_frame(
                *raster,
                composition.active_frame,
                &drawing_id) ||
            drawing_id == kInvalidDrawingId) {
            return true;
        }
        const RasterLayerRuntimeState* source_state =
            m_projectSession.m_rasterLayerRuntimes.findByDrawingId(drawing_id);
        if (!source_state) {
            return true;
        }
        key.source_kind = kTransformBoundsSourceRaster;
        key.source_id = drawing_id;
        key.source_revision =
            source_state->tiled_runtime
                ? source_state->tiled_runtime->revision()
                : 0u;
        if (m_transformContentBoundsCache.valid &&
            m_transformContentBoundsCache.key.layer_identity ==
                key.layer_identity &&
            m_transformContentBoundsCache.key.composition_id ==
                key.composition_id &&
            m_transformContentBoundsCache.key.layer_id ==
                key.layer_id &&
            m_transformContentBoundsCache.key.source_width ==
                key.source_width &&
            m_transformContentBoundsCache.key.source_height ==
                key.source_height &&
            m_transformContentBoundsCache.key.source_kind ==
                key.source_kind &&
            m_transformContentBoundsCache.key.source_id ==
                key.source_id &&
            m_transformContentBoundsCache.key.source_frame_index ==
                key.source_frame_index &&
            m_transformContentBoundsCache.key.source_revision ==
                key.source_revision &&
            m_transformContentBoundsCache.key.layer_content_revision ==
                key.layer_content_revision &&
            m_transformContentBoundsCache.key.layer_effect_revision ==
                key.layer_effect_revision &&
            m_transformContentBoundsCache.key.layer_mask_revision ==
                key.layer_mask_revision) {
            *out_source_bounds = m_transformContentBoundsCache.bounds;
            return true;
        }
        source_framebuffer = m_thumbnailRenderer.renderRasterPayloadSource(
            *source_state,
            &m_layerCompositePass);
    } else if (const CompositionLayerContent* content = composition_content(layer)) {
        const Composition* source = find_composition_by_id(
            m_projectSession.m_projectDocument,
            content->source_composition_id);
        if (!source || source->width == 0u || source->height == 0u) {
            return true;
        }
        FrameTime source_frame;
        source_frame.frame_index = std::clamp<std::int64_t>(
            composition.active_frame.frame_index,
            0,
            std::max<std::int64_t>(
                0,
                static_cast<std::int64_t>(source->duration_frames) - 1));

        key.source_kind = kTransformBoundsSourceComposition;
        key.source_id = source->id;
        key.source_frame_index = source_frame.frame_index;
        key.source_revision = source->render_revision;
        if (m_transformContentBoundsCache.valid &&
            m_transformContentBoundsCache.key.layer_identity ==
                key.layer_identity &&
            m_transformContentBoundsCache.key.composition_id ==
                key.composition_id &&
            m_transformContentBoundsCache.key.layer_id ==
                key.layer_id &&
            m_transformContentBoundsCache.key.source_width ==
                key.source_width &&
            m_transformContentBoundsCache.key.source_height ==
                key.source_height &&
            m_transformContentBoundsCache.key.source_kind ==
                key.source_kind &&
            m_transformContentBoundsCache.key.source_id ==
                key.source_id &&
            m_transformContentBoundsCache.key.source_frame_index ==
                key.source_frame_index &&
            m_transformContentBoundsCache.key.source_revision ==
                key.source_revision &&
            m_transformContentBoundsCache.key.layer_content_revision ==
                key.layer_content_revision &&
            m_transformContentBoundsCache.key.layer_effect_revision ==
                key.layer_effect_revision &&
            m_transformContentBoundsCache.key.layer_mask_revision ==
                key.layer_mask_revision) {
            *out_source_bounds = m_transformContentBoundsCache.bounds;
            return true;
        }
        const RasterLayerRuntimeLookup lookup =
            m_projectSession.m_rasterLayerRuntimes.lookup();
        if (!m_compositionRenderer.renderComposition(
                m_projectSession.m_projectDocument,
                source->id,
                source_frame,
                lookup)) {
            cache_resolved_bounds(source_bounds, false);
            return true;
        }
        source_framebuffer = m_compositionRenderer.currentOutput();
    } else {
        return true;
    }

    if (!source_framebuffer ||
        !source_framebuffer->isValid()) {
        ENGINE_LOG(
            "Renderer::resolveTransformOverlaySourceBounds - source framebuffer unavailable for layer %u; using source bounds fallback",
            layer.id);
        cache_resolved_bounds(source_bounds, false);
        return true;
    }

    AlphaBoundsRect content_bounds;
    if (!m_transformBoundsReducer.findAlphaBounds(*source_framebuffer, &content_bounds)) {
        ENGINE_LOG(
            "Renderer::resolveTransformOverlaySourceBounds - alpha bounds reduction failed for layer %u; using source bounds fallback",
            layer.id);
        cache_resolved_bounds(source_bounds, false);
        return true;
    }

    RasterIntRect resolved_bounds = source_bounds;
    if (content_bounds.has_pixels) {
        const int min_x = std::clamp(content_bounds.min_x, 0, source_bounds.width);
        const int max_x = std::clamp(content_bounds.max_x_exclusive, 0, source_bounds.width);
        const int gl_min_y = std::clamp(content_bounds.min_y, 0, source_bounds.height);
        const int gl_max_y =
            std::clamp(content_bounds.max_y_exclusive, 0, source_bounds.height);
        const int min_y = source_bounds.height - gl_max_y;
        const int max_y = source_bounds.height - gl_min_y;
        resolved_bounds.x = min_x;
        resolved_bounds.y = min_y;
        resolved_bounds.width = std::max(1, max_x - min_x);
        resolved_bounds.height = std::max(1, max_y - min_y);
    } else {
        ENGINE_LOG(
            "Renderer::resolveTransformOverlaySourceBounds - empty alpha content for layer %u; using source bounds fallback",
            layer.id);
    }

    cache_resolved_bounds(resolved_bounds, content_bounds.has_pixels);
    *out_source_bounds = resolved_bounds;
    return true;
}

} // namespace AnimationAPP
