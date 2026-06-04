#include "rendering/renderer.h"

#include "platform/log.h"
#include "rendering/frame_node_metadata.h"
#include "rendering/gl/gl_helpers.h"
#include "platform/time.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <vector>

namespace AnimationAPP
{
namespace {

RendererFrameNode* find_frame_node(
    RendererFramePlan* plan,
    RendererFrameNodeKind kind,
    std::size_t* out_index = nullptr) {
    if (!plan) {
        return nullptr;
    }
    std::vector<RendererFrameNode>& nodes = plan->mutableNodes();
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].kind == kind) {
            if (out_index) {
                *out_index = i;
            }
            return &nodes[i];
        }
    }
    return nullptr;
}

struct DirtyState {
    bool content_dirty = false;
    bool camera_dirty = false;
    bool stroke_input_dirty = false;
    bool overlay_dirty = false;
    bool runtime_continuous = false;

    bool needsRenderTick() const
    {
        return content_dirty ||
               camera_dirty ||
               stroke_input_dirty ||
               overlay_dirty ||
               runtime_continuous;
    }

    bool needsPresentation() const
    {
        return content_dirty || camera_dirty || overlay_dirty;
    }

    bool canPublishOverlayOnly() const
    {
        return !content_dirty && !camera_dirty && overlay_dirty;
    }
};

void commitDirtyFlags(
    const DirtyState& dirty_state,
    RendererBrushInput& brush_input,
    ViewportCameraController& camera_controller,
    bool& content_dirty) {
    if (dirty_state.content_dirty) {
        content_dirty = false;
    }
    if (dirty_state.camera_dirty) {
        camera_controller.clearDirty();
    }
    if (dirty_state.stroke_input_dirty || dirty_state.overlay_dirty) {
        brush_input.clearDirtyState();
    }
}

} // namespace

Renderer::Renderer(RendererProjectSession& project_session)
    : m_projectSession(project_session),
      m_compositionRenderer(
          &m_layerCompositePass, &m_effectPass),
      m_frameCacheInvalidator(
          &m_frameCache,
          &m_projectSession.m_projectDocument) {
    // The preview-pump bypass renders into a rolling FBO owned by the
    // composition renderer. Wire the cache invalidator so every edit
    // path that calls invalidateCompositionAndParents or
    // invalidateLayerAndParents also marks the rolling slot dirty, so
    // the next preview-pump render re-runs cleanly instead of serving
    // the pre-edit pixels.
    m_frameCacheInvalidator.setRollingSlotInvalidator(
        [](void* user_data) {
            static_cast<CompositionRenderer*>(user_data)
                ->invalidateRollingPreviewSlot();
        },
        &m_compositionRenderer);
}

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

    DirtyState dirty_state;
    dirty_state.content_dirty =
        force_present ||
        m_contentDirty ||
        paint_update.painted;
    dirty_state.camera_dirty = m_cameraController.dirty();
    dirty_state.stroke_input_dirty = m_brushInput.inputStrokeDirty();
    dirty_state.overlay_dirty = m_brushInput.overlayDirty();
    dirty_state.runtime_continuous =
        active_canvas && active_canvas->needsContinuousRendering();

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
        commitDirtyFlags(dirty_state, m_brushInput, m_cameraController, m_contentDirty);
        GlHelpers::bindDefaultFramebuffer();
        return RenderFrameResult::kUnchanged;
    }

    if (dirty_state.canPublishOverlayOnly()) {
        const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
        if (composition_output) {
            if (!presentCompositionWithOverlay(composition_output)) {
                ENGINE_LOG_ERROR(
                    "Renderer::render - failed to refresh composition underlay + overlay");
                commitDirtyFlags(dirty_state, m_brushInput, m_cameraController, m_contentDirty);
                GlHelpers::bindDefaultFramebuffer();
                return RenderFrameResult::kFailed;
            }
            commitDirtyFlags(dirty_state, m_brushInput, m_cameraController, m_contentDirty);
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
        commitDirtyFlags(dirty_state, m_brushInput, m_cameraController, m_contentDirty);
        GlHelpers::bindDefaultFramebuffer();
        return RenderFrameResult::kFailed;
    }
    commitDirtyFlags(dirty_state, m_brushInput, m_cameraController, m_contentDirty);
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

bool Renderer::activeCompositionTiming(EngineCompositionTiming* out_timing) const
{
    if (!out_timing) {
        return false;
    }
    const Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->fps_num == 0u || composition->fps_den == 0u) {
        return false;
    }
    out_timing->fps_numerator = composition->fps_num;
    out_timing->fps_denominator = composition->fps_den;
    constexpr std::uint64_t kMicrosecondsPerSecond = 1'000'000ull;
    out_timing->frame_interval_us =
        (kMicrosecondsPerSecond *
             static_cast<std::uint64_t>(composition->fps_den) +
         static_cast<std::uint64_t>(composition->fps_num / 2u)) /
        static_cast<std::uint64_t>(composition->fps_num);
    return out_timing->frame_interval_us > 0u;
}

TransformOverlayContext Renderer::makeTransformOverlayContext(
    RendererBrushInputDeps* brush_input_deps)
{
    (void)brush_input_deps;
    TransformOverlayContext context;
    context.renderer = this;
    context.project_document = &m_projectSession.m_projectDocument;
    context.composition_renderer = &m_compositionRenderer;
    context.frame_cache_invalidator = &m_frameCacheInvalidator;
    context.camera_controller = &m_cameraController;
    context.output_width = presentationOutputWidth();
    context.output_height = presentationOutputHeight();
    context.output_valid = m_presentation.outputValid();
    return context;
}

bool Renderer::needsContinuousRendering() const
{
    if (!m_projectSession.m_hasActiveProject) {
        return false;
    }
    const PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    DirtyState dirty_state;
    dirty_state.content_dirty = m_contentDirty;
    dirty_state.camera_dirty = m_cameraController.dirty();
    dirty_state.stroke_input_dirty = m_brushInput.inputStrokeDirty();
    dirty_state.overlay_dirty = m_brushInput.overlayDirty();
    dirty_state.runtime_continuous =
        active_canvas && active_canvas->needsContinuousRendering();
    return dirty_state.needsRenderTick();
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
        m_frameCache.noteLiveEditBypass();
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
        // Preview-pump fast path: skip the per-frame cache key build and
        // write into the renderer's rolling slot. The live-edit path
        // (above) still calls renderComposition directly so brush strokes
        // and continuous-render edits do not see the slot. Cache
        // invalidators dirty the slot when the underlying layer or
        // composition edits, so this path never serves stale pixels.
        CompositionRenderRequest request;
        request.document = &m_projectSession.m_projectDocument;
        request.composition_id = m_projectSession.m_projectDocument.active_composition_id;
        request.frame = render_frame;
        request.runtime_lookup = &lookup;
        request.quality_tier = 0u;
        request.preview_pump_bypass = true;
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
    RendererFrameTrace* trace,
    const Framebuffer* composition_output,
    const PresentOutputRect* present_rect,
    void* readback_dst,
    int readback_stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata)
{
    if (!plan) {
        return false;
    }

    std::vector<RendererFrameNode>& nodes = plan->mutableNodes();
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        RendererFrameNode& node = nodes[i];
        if (trace && trace->wasExecuted(i)) {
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
            const bool readback_ok = out_published_metadata
                ? m_presentation.readPixelsAsync(
                    readback_dst,
                    readback_stride,
                    queued_metadata,
                    out_published_metadata)
                : m_presentation.readPixels(readback_dst, readback_stride);
            if (!readback_ok) {
                return false;
            }
            break;
        }
        if (trace) {
            trace->markExecuted(i);
        }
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
        writeSourceMetadata(composition_output, &present_node.fb_metadata);
        writeTargetMetadata(&m_presentation.outputFramebuffer(), &present_node.fb_metadata);
        present_rect = resolvePresentOutputRect();
    }

    RendererFrameNode& overlay_node =
        outer_plan.append(RendererFrameNodeKind::RenderOverlay);
    overlay_node.composition_id = m_projectSession.m_projectDocument.active_composition_id;
    writeTargetMetadata(&m_presentation.outputFramebuffer(), &overlay_node.fb_metadata);

    RendererFrameNode& readback_node =
        outer_plan.append(RendererFrameNodeKind::ReadbackOutput);
    readback_node.composition_id = m_projectSession.m_projectDocument.active_composition_id;
    writeSourceMetadata(&m_presentation.outputFramebuffer(), &readback_node.fb_metadata);
    writeTargetMetadata(&m_presentation.outputFramebuffer(), &readback_node.fb_metadata);

    m_lastFrameTrace.resize(outer_plan.size());
    if (!executeRendererFramePlan(
            &outer_plan,
            &m_lastFrameTrace,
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

bool Renderer::readbackOutputPixelsWithPlan(
    void* dst,
    int stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata)
{
    if (!dst || !m_presentation.outputValid()) {
        return false;
    }

    std::size_t readback_node_index = 0u;
    RendererFrameNode* readback_node =
        find_frame_node(
            &m_lastFramePlan,
            RendererFrameNodeKind::ReadbackOutput,
            &readback_node_index);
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
        m_lastFrameTrace.resize(m_lastFramePlan.size());
        RendererFrameNode& fallback_readback =
            m_lastFramePlan.append(RendererFrameNodeKind::ReadbackOutput);
        fallback_readback.composition_id =
            m_projectSession.m_projectDocument.active_composition_id;
        readback_node = &fallback_readback;
        readback_node_index = m_lastFramePlan.size() - 1u;
    }

    readback_node->readback_stride = stride;
    m_lastFrameTrace.reset(readback_node_index);
    writeSourceMetadata(&m_presentation.outputFramebuffer(), &readback_node->fb_metadata);
    writeTargetMetadata(&m_presentation.outputFramebuffer(), &readback_node->fb_metadata);

    if (!executeRendererFramePlan(
            &m_lastFramePlan,
            &m_lastFrameTrace,
            nullptr,
            nullptr,
            dst,
            stride,
            queued_metadata,
            out_published_metadata)) {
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
    RendererBrushInputDeps brush_input_deps = makeBrushInputDeps();
    TransformOverlayContext overlay_context =
        makeTransformOverlayContext(&brush_input_deps);
    return m_transformOverlayController.renderOverlayFrame(overlay_context);
}

bool Renderer::reloadAllShaders()
{
    ENGINE_LOG("Renderer::reloadAllShaders - reloading all shaders from disk");
    bool ok = true;

    if (!m_effectPass.reloadShaders()) {
        ENGINE_LOG_ERROR("Renderer::reloadAllShaders - EffectPass reload failed");
        ok = false;
    }
    if (!m_presentation.reloadPassShaders()) {
        ENGINE_LOG_ERROR("Renderer::reloadAllShaders - PresentPass reload failed");
        ok = false;
    }
    if (!m_layerCompositePass.reloadShaders()) {
        ENGINE_LOG_ERROR("Renderer::reloadAllShaders - LayerCompositePass reload failed");
        ok = false;
    }
    if (!m_thumbnailRenderer.reloadShaders()) {
        ENGINE_LOG_ERROR("Renderer::reloadAllShaders - ThumbnailRenderer reload failed");
        ok = false;
    }
    m_compositionRenderer.reloadMediaShaders();

    const RasterLayerRuntimeLookup lookup =
        m_projectSession.m_rasterLayerRuntimes.lookup();
    if (lookup.runtime_states) {
        for (const RasterLayerRuntimeState& state : *lookup.runtime_states) {
            if (state.paint_workspace) {
                const_cast<PaintLayerRuntime&>(*state.paint_workspace)
                    .brushPrograms()
                    .reloadShaders();
            }
        }
    }

    if (ok) {
        ENGINE_LOG("Renderer::reloadAllShaders - all shaders reloaded successfully");
    }
    return ok;
}

} // namespace AnimationAPP
