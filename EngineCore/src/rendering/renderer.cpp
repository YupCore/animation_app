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
          &m_layerCompositePass, &m_effectPass),
      m_frameCacheInvalidator(
          &m_frameCache,
          &m_projectSession.m_projectDocument) {}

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

ProjectDocument& Renderer::transformProjectDocument()
{
    return m_projectSession.m_projectDocument;
}

const ProjectDocument& Renderer::transformProjectDocument() const
{
    return m_projectSession.m_projectDocument;
}

RasterLayerRuntimeTable& Renderer::transformRasterLayerRuntimes()
{
    return m_projectSession.m_rasterLayerRuntimes;
}

CompositionRenderer& Renderer::transformCompositionRenderer()
{
    return m_compositionRenderer;
}

ThumbnailRenderer& Renderer::transformThumbnailRenderer()
{
    return m_thumbnailRenderer;
}

LayerCompositePass& Renderer::transformLayerCompositePass()
{
    return m_layerCompositePass;
}

ViewportCameraController& Renderer::transformCameraController()
{
    return m_cameraController;
}

const ViewportCameraController& Renderer::transformCameraController() const
{
    return m_cameraController;
}

ViewportOverlay& Renderer::transformViewportOverlay()
{
    return m_viewportOverlay;
}

RendererBrushInput& Renderer::transformBrushInput()
{
    return m_brushInput;
}

RendererBrushInputHost& Renderer::transformBrushInputHost()
{
    return *this;
}

bool Renderer::transformOutputValid() const
{
    return m_presentation.outputValid();
}

int Renderer::transformOutputWidth() const
{
    return presentationOutputWidth();
}

int Renderer::transformOutputHeight() const
{
    return presentationOutputHeight();
}

Framebuffer& Renderer::transformOutputFramebuffer()
{
    return m_presentation.outputFramebuffer();
}

FrameCacheInvalidator& Renderer::transformFrameCacheInvalidator()
{
    return m_frameCacheInvalidator;
}

void Renderer::transformRequestFrame()
{
    requestFrame();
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
    m_frameCacheInvalidator.invalidateCompositionAndParents(composition_id);
}

void Renderer::invalidateLayerAndParents(
    std::uint32_t composition_id,
    std::uint32_t layer_id)
{
    m_frameCacheInvalidator.invalidateLayerAndParents(composition_id, layer_id);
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
    return m_transformOverlayController.renderOverlayFrame(*this);
}

} // namespace AnimationAPP
