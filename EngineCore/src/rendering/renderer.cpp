#include "rendering/renderer.h"
#include "brush_engine/brush_preset_store.h"
#include "io/png_io.h"
#include "io/project_runtime_payload_io.h"
#include "rendering/layer_transform_math.h"
#include "rendering/gl/pass_state.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/viewport_overlay.h"
#include "platform/log.h"
#include "platform/time.h"
#include "utils/utilities.h"
#include <glm.hpp>
#include "utils/icon_lib.h"
#include "generated/images.h"
#include <serializer.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <unordered_set>
#include <utility>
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

    bool Renderer::initializeGLFunctions()
    {
#ifdef USING_DESKTOP_GL
        if (!gladLoadGL()) {
            ENGINE_LOG_ERROR("Failed to initialize GLAD");
            return false;
        }
        ENGINE_LOG("GLAD initialized successfully");
        return true;
#else
        return true;
#endif
    }

    void Renderer::shutdown()
    {
        clearBrushStrokeHistory();
        clearNativeUndoStore();
        m_projectSession.m_rasterLayerRuntimes.shutdown();
        m_viewportOverlay.shutdown();

        IconLib::Shutdown();

        m_compositionRenderer.shutdown();
        m_frameCache.shutdown();
        m_thumbnailRenderer.shutdown();
        m_activeLayerUnderlayFBO.destroy();
        m_renderFBO.destroy();
        m_readbackBuffer = ReadbackBuffer{};
        m_effectPass.shutdown();
        m_onionSkinPass.shutdown();
        m_layerCompositePass.shutdown();
        m_presentPass.shutdown();
    }

    RenderFrameResult Renderer::renderFrame(bool force_present)
    {
        if (!m_projectSession.m_hasActiveProject) {
            return RenderFrameResult::kUnchanged;
        }
        PaintLayerRuntime* active_canvas = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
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
                m_renderFBO.getID(),
                m_renderFBO.isValid() ? 1 : 0,
                m_projectSession.m_projectDocument.active_composition_id,
                active_composition ? active_composition->active_layer_id : 0u,
                m_projectSession.m_rasterLayerRuntimes.bindingCount(),
                m_projectSession.m_rasterLayerRuntimes.stateCount(),
                m_paintEditSession.isDrawing() ? 1 : 0,
                m_paintEditSession.penDown() ? 1 : 0,
                m_contentDirty ? 1 : 0,
                m_cameraController.dirty() ? 1 : 0,
                active_canvas ? active_canvas->getLayerWidth() : 0,
                active_canvas ? active_canvas->getLayerHeight() : 0,
                active_canvas && active_canvas->isDrawing() ? 1 : 0,
                active_canvas ? active_canvas->getDisplayTextureID() : 0u);
            render_debug_log_gl_errors("Renderer::render begin");
        }

        // Delta time
        auto frameNow = Time::now();
        m_lastFrameTime     = frameNow;
        m_frameTimerStarted = true;

        // Advance canvas compositing (brush strokes → FBO ping-pong)
        PaintLayerUpdateResult paint_update;
        if (active_canvas) {
            paint_update = active_canvas->update();
            if (paint_update.painted &&
                !paint_update.stroke_active &&
                !active_canvas->usesBoundedWorkspace()) {
                if (RasterLayerRuntimeState* active_state =
                        m_projectSession.m_rasterLayerRuntimes.activeState(m_projectSession.m_projectDocument)) {
                    if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                        ENGINE_LOG_ERROR("Renderer::render - failed to flush paint runtime to tiled runtime");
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
                    m_inputStrokeDirty ? 1 : 0,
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
                const PresentOutputRect present_rect = resolvePresentOutputRect(
                    m_renderFBO.getWidth(),
                    m_renderFBO.getHeight());
                if (!m_presentPass.presentToOutput(
                        *composition_output,
                        m_renderFBO,
                        &present_rect)) {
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

        // Restore default FBO — platform plugin owns swap/present.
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

    bool Renderer::initializeOverlay()
    {
        if (!m_viewportOverlay.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initializeOverlay - failed to initialize viewport overlay");
            return false;
        }
        m_viewportOverlay.setViewport(m_viewportWidth, m_viewportHeight);
        return true;
    }

    void Renderer::onContextLost()
    {
        ENGINE_LOG("App entering background - Backing up canvas...");
        clearBrushStrokeHistory();
        clearNativeUndoStore();
        m_projectSession.m_rasterLayerRuntimes.backupAndReleaseGpuResourcesForContextLoss();

        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
        m_renderFBO.destroy();
        m_activeLayerUnderlayFBO.destroy();
        m_thumbnailRenderer.shutdown();
        m_readbackBuffer = ReadbackBuffer{};
        m_compositionRenderer.shutdown();
        ENGINE_LOG("Renderer::onContextLost - frame cache GPU targets invalidated");
        m_frameCache.shutdown();
        m_projectSession.m_brushToolState.releaseGpuResourcesForContextLoss();
        m_effectPass.shutdown();
        m_onionSkinPass.shutdown();
        m_layerCompositePass.shutdown();
        m_presentPass.shutdown();
        m_viewportOverlay.shutdown();
    }

    void Renderer::onContextRestored()
    {
        ENGINE_LOG("OpenGL Context Restored - Re-initializing");

        // Context is already rebound by the platform layer before this call.
        if (!initializeGLFunctions()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - GL function reload failed");
            return;
        }
        render_debug_initialize_gl_debug_output();
        glDisable(GL_DITHER);
        if (!initializeOverlay()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - overlay initialization failed");
            return;
        }
        IconLib::ReloadAllIcons();
        if (!m_projectSession.m_brushToolState.reloadResources()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - brush tool resources reload failed");
        }

        ENGINE_LOG("Renderer::onContextRestored - recreating paint runtime targets/resources");
        m_projectSession.m_rasterLayerRuntimes.recreateGpuResourcesForContextRestore();

        ENGINE_LOG("Renderer::onContextRestored - recreating render passes");
        if (!m_layerCompositePass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - layer composite pass recreation failed");
        }
        if (!m_onionSkinPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - onion skin pass recreation failed");
        }
        if (!m_effectPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - effect pass recreation failed");
        }
        if (!m_presentPass.recreate()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - present pass recreation failed");
        }
        if (!m_compositionRenderer.initialize()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - composition renderer initialization failed");
        }
        ENGINE_LOG("Renderer::onContextRestored - frame cache starts empty after context restore");
        if (!m_frameCache.initialize(m_frameCacheConfig)) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - frame cache initialization failed");
        }

        setViewport(0, 0, m_viewportWidth, m_viewportHeight);

        ENGINE_LOG("Context restoration complete");
    }

    void Renderer::setClearColor(float r, float g, float b, float a)
    {
        glClearColor(r, g, b, a);
    }

    void Renderer::clear()
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    void Renderer::setViewport(int x, int y, int width, int height)
    {
        if (width <= 0 || height <= 0) {
            ENGINE_LOG(
                "Renderer::setViewport - Invalid dimensions: %dx%d",
                width,
                height);
            return;
        }

        const bool size_unchanged =
            width == m_viewportWidth &&
            height == m_viewportHeight;
        if (size_unchanged && m_renderFBO.isValid()) {
            m_viewportOverlay.setViewport(width, height);
            glViewport(x, y, width, height);
            return;
        }

        m_viewportWidth = width;
        m_viewportHeight = height;
        m_viewportOverlay.setViewport(width, height);
        glViewport(x, y, width, height);
        m_overlayDirty = true;
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::setViewport output_rect=(%d,%d %dx%d) render_fbo_valid=%d",
                x,
                y,
                width,
                height,
                m_renderFBO.isValid() ? 1 : 0);
        }

        if (!size_unchanged || !m_renderFBO.isValid()) {
            m_renderFBO.destroy();
            if (!m_renderFBO.create(
                    "RendererOutputCanvas",
                    make_output_rgba8_desc(width, height))) {
                ENGINE_LOG_ERROR("Renderer::setViewport - failed to recreate canvas FBO");
            }
            m_readbackBuffer = ReadbackBuffer{};
        }
    }

    bool Renderer::setViewportCameraContext(
        const EngineViewportCameraContext& context)
    {
        return m_cameraController.setContext(context);
    }

    bool Renderer::panViewportByOutput(double output_dx, double output_dy)
    {
        const int output_width =
            m_renderFBO.isValid() ? m_renderFBO.getWidth() : m_viewportWidth;
        const int output_height =
            m_renderFBO.isValid() ? m_renderFBO.getHeight() : m_viewportHeight;
        return m_cameraController.panByOutput(
            output_dx,
            output_dy,
            output_width,
            output_height);
    }

    bool Renderer::zoomViewportAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor)
    {
        const int output_width =
            m_renderFBO.isValid() ? m_renderFBO.getWidth() : m_viewportWidth;
        const int output_height =
            m_renderFBO.isValid() ? m_renderFBO.getHeight() : m_viewportHeight;
        return m_cameraController.zoomAtOutput(
            anchor_output_x,
            anchor_output_y,
            zoom_factor,
            output_width,
            output_height);
    }

    bool Renderer::resetViewportCamera()
    {
        return m_cameraController.reset();
    }

    bool Renderer::setViewportActualSize()
    {
        return m_cameraController.setActualSize();
    }

    bool Renderer::getViewportCameraSnapshot(
        EngineViewportCameraSnapshot* out_snapshot) const
    {
        return m_cameraController.getSnapshot(out_snapshot);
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
        dirty_state.overlay_dirty = m_overlayDirty;
        return dirty_state;
    }

    void Renderer::clearDirtyState()
    {
        m_contentDirty = false;
        m_cameraController.clearDirty();
        m_inputStrokeDirty = false;
        m_overlayDirty = false;
    }

    PresentOutputRect Renderer::resolvePresentOutputRect(
        int output_width,
        int output_height) const
    {
        return m_cameraController.resolvePresentOutputRect(
            output_width,
            output_height);
    }

    bool Renderer::mapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const
    {
        const int output_width =
            m_renderFBO.isValid() ? m_renderFBO.getWidth() : m_viewportWidth;
        const int output_height =
            m_renderFBO.isValid() ? m_renderFBO.getHeight() : m_viewportHeight;
        return m_cameraController.mapOutputPointerToComposition(
            output_event,
            output_width,
            output_height,
            require_inside,
            clamp_to_bounds,
            out_composition_event);
    }

    void Renderer::readPixels(void* dst, int stride)
    {
        readFramebufferPixels(m_renderFBO, m_readbackBuffer, dst, stride);
    }

    bool Renderer::readFramebufferPixels(
        Framebuffer& framebuffer,
        ReadbackBuffer& readback,
        void* dst,
        int stride)
    {
        if (!dst || !framebuffer.isValid()) return false;

        const int w = framebuffer.getWidth();
        const int h = framebuffer.getHeight();
        if (w <= 0 || h <= 0) return false;

        const int rowBytes = (stride > 0) ? stride : w * 4;

        // Presentation/readback boundary contract: read display-oriented RGBA8
        // rows from the output FBO, use packed GL rows, then repack only when
        // the caller stride is wider than width * 4. No render pass relies on
        // this GL_READ_FRAMEBUFFER or pack-alignment state after return.
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer.getID());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);

        if (rowBytes == w * 4) {
            // Render target is already display-oriented; direct packed readback.
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        } else {
            // Non-packed stride path: one packed readback, then repack rows.
            if (!readback.ensure_size(w, h, 4)) {
                glPixelStorei(GL_PACK_ALIGNMENT, 4);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                return false;
            }
            std::uint8_t* scratch = readback.data();
            if (!scratch) {
                glPixelStorei(GL_PACK_ALIGNMENT, 4);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                return false;
            }
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, scratch);
            readback.copy_to(dst, w, h, 4, rowBytes);
        }

        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return true;
    }

    bool Renderer::needsContinuousRendering() const
    {
        if (!m_projectSession.m_hasActiveProject) {
            return false;
        }
        const PaintLayerRuntime* active_canvas = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
        return m_contentDirty ||
               m_cameraController.dirty() ||
               m_inputStrokeDirty ||
               m_overlayDirty ||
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

    void Renderer::resetEditPreviewState()
    {
        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_overlayDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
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
                    const CompositionLayerContent* content =
                        composition_content(layer);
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
        if (!m_renderFBO.isValid()) {
            return false;
        }

        const Composition* active_composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!active_composition) {
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::renderActiveCompositionFrame output_fbo=%u output_size=%dx%d active_comp=%u active_layer=%u",
                m_renderFBO.getID(),
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight(),
                m_projectSession.m_projectDocument.active_composition_id,
                active_composition ? active_composition->active_layer_id : 0u);
        }

        m_frameCache.beginFrameTick();
        const RasterLayerRuntimeLookup lookup = m_projectSession.m_rasterLayerRuntimes.lookup();
        const FrameTime render_frame = active_composition->active_frame;
        const PaintLayerRuntime* active_canvas = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
        const bool bypass_cache_for_live_edit =
            active_canvas &&
            (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());

        if (bypass_cache_for_live_edit) {
            // Live-edit frames must reflect current stroke evolution; render directly.
            if (!m_compositionRenderer.renderComposition(
                    m_projectSession.m_projectDocument,
                    m_projectSession.m_projectDocument.active_composition_id,
                    render_frame,
                    lookup)) {
                ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - live composition render failed");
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

        const PresentOutputRect present_rect = resolvePresentOutputRect(
            m_renderFBO.getWidth(),
            m_renderFBO.getHeight());
        if (!m_presentPass.presentToOutput(
                *composition_output,
                m_renderFBO,
                &present_rect)) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - present pass failed");
            return false;
        }
        if (!renderViewportOverlayFrame()) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - overlay render failed");
            return false;
        }
        if (render_debug_enabled()) {
            const Texture2D* render_texture = m_renderFBO.getColorTexture();
            render_debug_log_texture_summary(
                "renderer output after present",
                render_texture ? render_texture->getID() : 0u,
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight());
            render_debug_log_gl_errors("Renderer::renderActiveCompositionFrame");
        }
        return true;
    }

    bool Renderer::renderViewportOverlayFrame()
    {
        if (!m_renderFBO.isValid()) {
            return false;
        }

        BrushTipPreview brush_preview;
        if (buildActiveBrushTipPreview(&brush_preview)) {
            m_viewportOverlay.setBrushTipPreview(brush_preview);
        } else {
            m_viewportOverlay.clearBrushTipPreview();
        }
        m_viewportOverlay.render(m_renderFBO, nullptr);
        return true;
    }

    PaintLayerRuntime* Renderer::getActivePaintLayerRuntime()
    {
        if (!ensureActivePaintLayerRuntime()) {
            return nullptr;
        }
        return m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
    }

    bool Renderer::buildActiveBrushTipPreview(BrushTipPreview* out_preview)
    {
        if (!out_preview || !m_hasBrushPreviewEvent) {
            return false;
        }

        PaintLayerRuntime* active_runtime = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
        if (!active_runtime || !active_runtime->isValid()) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!composition || composition->width == 0u || composition->height == 0u) {
            return false;
        }

        Layer* layer = find_layer_by_id(
            *composition,
            composition->active_layer_id);
        if (!layer || layer->kind != LayerKind::Raster) {
            return false;
        }

        DrawingId active_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                m_projectSession.m_projectDocument,
                &active_drawing_id)) {
            return false;
        }

        glm::mat3 layer_to_composition(1.0f);
        if (!build_layer_to_composition_matrix(
                *layer,
                *composition,
                &layer_to_composition)) {
            return false;
        }

        PaintEditSessionContext context;
        context.viewport_width = m_viewportWidth;
        context.viewport_height = m_viewportHeight;
        context.composition_id = m_projectSession.m_projectDocument.active_composition_id;
        context.layer_id = composition->active_layer_id;
        context.now_seconds = Time::getTicksSec();

        BrushTipPreview preview;
        if (!active_runtime->buildBrushTipPreview(
                m_lastBrushPreviewEvent,
                context,
                &preview)) {
            return false;
        }

        const glm::vec3 composition_position =
            layer_to_composition * glm::vec3(preview.layer_position, 1.0f);
        if (!std::isfinite(composition_position.x) ||
            !std::isfinite(composition_position.y)) {
            return false;
        }

        int output_width = m_viewportWidth;
        int output_height = m_viewportHeight;
        if (m_renderFBO.isValid()) {
            output_width = m_renderFBO.getWidth();
            output_height = m_renderFBO.getHeight();
        }
        if (output_width <= 0 || output_height <= 0) {
            return false;
        }

        ViewportDisplayMetrics metrics;
        double output_px_per_composition_x = 0.0;
        double output_px_per_composition_y = 0.0;
        if (!m_cameraController.computeCompositionOutputMetrics(
                composition->width,
                composition->height,
                output_width,
                output_height,
                &metrics,
                &output_px_per_composition_x,
                &output_px_per_composition_y)) {
            return false;
        }

        const glm::vec2 layer_x_axis =
            glm::vec2(layer_to_composition * glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::vec2 layer_y_axis =
            glm::vec2(layer_to_composition * glm::vec3(0.0f, 1.0f, 0.0f));
        const float transformed_x_scale =
            glm::length(glm::vec2(
                static_cast<float>(layer_x_axis.x * output_px_per_composition_x),
                static_cast<float>(layer_x_axis.y * output_px_per_composition_y)));
        const float transformed_y_scale =
            glm::length(glm::vec2(
                static_cast<float>(layer_y_axis.x * output_px_per_composition_x),
                static_cast<float>(layer_y_axis.y * output_px_per_composition_y)));
        if (transformed_x_scale <= 0.0f || transformed_y_scale <= 0.0f) {
            return false;
        }

        if (!m_cameraController.mapCompositionToOutput(
                composition_position.x,
                composition_position.y,
                composition->width,
                composition->height,
                output_width,
                output_height,
                &preview.output_position.x,
                &preview.output_position.y)) {
            return false;
        }
        preview.output_size *= transformed_x_scale;
        preview.aspect *= transformed_y_scale / transformed_x_scale;
        preview.rotation += std::atan2(layer_x_axis.y, layer_x_axis.x);
        preview.underlay_scale = glm::vec2(1.0f);
        preview.underlay_offset = glm::vec2(0.0f);
        preview.visible =
            preview.output_size > 0.0f &&
            std::isfinite(preview.output_position.x) &&
            std::isfinite(preview.output_position.y);

        *out_preview = preview;
        return preview.visible;
    }































































































    bool Renderer::renderThumbnailRgba8(
        const EngineThumbnailRequest& request,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes,
        EngineThumbnailResult* out_result)
    {
        if (!m_projectSession.m_hasActiveProject ||
            !out_pixels ||
            request.struct_size != sizeof(EngineThumbnailRequest) ||
            request.version != ENGINE_THUMBNAIL_REQUEST_VERSION_1 ||
            request.output_size == 0u ||
            request.output_size > 1024u) {
            return false;
        }

        const int output_size = static_cast<int>(request.output_size);
        const Framebuffer* source_framebuffer = nullptr;
        bool crop_to_alpha =
            request.crop_mode == ENGINE_THUMBNAIL_CROP_ALPHA_BOUNDS;

        if (request.source_kind == ENGINE_THUMBNAIL_SOURCE_RASTER_PAYLOAD) {
            const DrawingId drawing_id = static_cast<DrawingId>(request.source_id);
            if (drawing_id == kInvalidDrawingId) {
                return false;
            }
            const RasterLayerRuntimeState* source_state =
                m_projectSession.m_rasterLayerRuntimes.findByDrawingId(drawing_id);
            if (!source_state) {
                return false;
            }
            source_framebuffer = m_thumbnailRenderer.renderRasterPayloadSource(
                *source_state,
                &m_layerCompositePass);
            if (!source_framebuffer) {
                return false;
            }
        } else if (request.source_kind == ENGINE_THUMBNAIL_SOURCE_COMPOSITION) {
            const std::uint32_t composition_id =
                static_cast<std::uint32_t>(request.source_id);
            const Composition* composition =
                find_composition_by_id(m_projectSession.m_projectDocument, composition_id);
            if (!composition) {
                return false;
            }
            FrameTime frame;
            frame.frame_index = std::clamp<std::int64_t>(
                request.frame_index,
                0,
                std::max<std::int64_t>(
                    0,
                    static_cast<std::int64_t>(composition->duration_frames) - 1));
            const RasterLayerRuntimeLookup lookup = m_projectSession.m_rasterLayerRuntimes.lookup();
            if (!m_compositionRenderer.renderComposition(
                    m_projectSession.m_projectDocument,
                    composition_id,
                    frame,
                    lookup)) {
                return false;
            }
            source_framebuffer = m_compositionRenderer.currentOutput();
            crop_to_alpha = false;
        } else {
            return false;
        }

        if (!source_framebuffer ||
            !m_thumbnailRenderer.renderFromFramebuffer(
                *source_framebuffer,
                crop_to_alpha,
                output_size,
                out_pixels,
                out_pixel_bytes)) {
            return false;
        }

        if (out_result) {
            *out_result = engine_thumbnail_result_defaults_v1();
            out_result->width = static_cast<std::uint32_t>(output_size);
            out_result->height = static_cast<std::uint32_t>(output_size);
            out_result->content_revision = 0u;
        }
        return true;
    }





















    const BrushSettings* Renderer::getBrushSettings() const
    {
        return &m_projectSession.m_brushToolState.settings();
    }

    int Renderer::applyBrushSettings(const BrushSettings& settings)
    {
        const int status = m_projectSession.m_brushToolState.applySettings(settings);
        if (status != 0) {
            return status;
        }
        PaintLayerRuntime* active_runtime = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
        if (active_runtime && !active_runtime->refreshBrushToolState()) {
            return 2;
        }
        m_overlayDirty = true;
        requestFrame();
        return 0;
    }

    bool Renderer::loadBrushPreset(const std::string& preset_name)
    {
        BrushSettings next_settings;
        if (!load_brush_preset_from_preferences(
                preset_name,
                m_projectSession.m_brushToolState.settings(),
                &next_settings)) {
            return false;
        }
        return applyBrushSettings(next_settings) == 0;
    }

    void Renderer::setBrushSettings(const BrushSettings& settings)
    {
        if (applyBrushSettings(settings) != 0) {
            return;
        }
    }

    bool Renderer::handlePointer(const EnginePointerEvent& event)
    {
        if (!m_projectSession.m_hasActiveProject) {
            return false;
        }
        if (!routePointerToViewportOverlay(event)) {
            ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to viewport overlay");
            return false;
        }
        if (!routePointerToActiveRasterLayer(event)) {
            ENGINE_LOG_ERROR("Renderer::handlePointer - failed to route pointer event to active raster layer");
            return false;
        }
        return true;
    }

    bool Renderer::routePointerToViewportOverlay(const EnginePointerEvent& event)
    {
        float output_x = event.x;
        float output_y = event.y;

        const bool canvas_space =
            event.coordinate_space ==
            ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS;
        const bool output_space =
            event.coordinate_space ==
            ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS;
        if (!output_space && canvas_space) {
            const Composition* composition = find_composition_by_id(
                m_projectSession.m_projectDocument,
                m_projectSession.m_projectDocument.active_composition_id);
            if (!composition ||
                composition->width == 0u ||
                composition->height == 0u) {
                return true;
            }
            const int output_width =
                m_renderFBO.isValid() ? m_renderFBO.getWidth() : m_viewportWidth;
            const int output_height =
                m_renderFBO.isValid() ? m_renderFBO.getHeight() : m_viewportHeight;
            const double comp_x = std::clamp(
                static_cast<double>(event.x),
                0.0,
                static_cast<double>(composition->width) - 1.0);
            const double comp_y = std::clamp(
                static_cast<double>(event.y),
                0.0,
                static_cast<double>(composition->height) - 1.0);
            if (!m_cameraController.mapCompositionToOutput(
                    comp_x,
                    comp_y,
                    composition->width,
                    composition->height,
                    output_width,
                    output_height,
                    &output_x,
                    &output_y)) {
                return true;
            }
        }

        if (!std::isfinite(output_x) || !std::isfinite(output_y)) {
            return true;
        }

        m_viewportOverlay.submitPointerEvent(event, output_x, output_y);
        return true;
    }

    bool Renderer::routePointerToActiveRasterLayer(const EnginePointerEvent& event)
    {
        const auto event_phase = static_cast<EnginePointerEventType>(event.phase);
        if (event_phase == ENGINE_POINTER_CANCEL) {
            m_hasBrushPreviewEvent = false;
            m_overlayDirty = true;
            m_viewportOverlay.clearBrushTipPreview();
        }

        if (event_phase == ENGINE_POINTER_DOWN &&
            !ensureActivePaintLayerRuntimeForEdit()) {
            ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to prepare active edit runtime");
            return false;
        }

        PaintLayerRuntime* active_runtime = m_projectSession.m_rasterLayerRuntimes.active(m_projectSession.m_projectDocument);
        if (!active_runtime) {
            resetEditPreviewState();
            return true;
        }
        if (!active_runtime->isValid()) {
            return false;
        }

        EnginePointerEvent mapped_event = event;
        if (event.coordinate_space == ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS) {
            const bool require_inside =
                event_phase == ENGINE_POINTER_DOWN ||
                (event_phase == ENGINE_POINTER_MOVE &&
                 !m_paintEditSession.isDrawing());
            const bool clamp_to_bounds = event_phase != ENGINE_POINTER_DOWN;
            if (!mapOutputPointerToComposition(
                    event,
                    require_inside,
                    clamp_to_bounds,
                    &mapped_event)) {
                if (event_phase == ENGINE_POINTER_UP ||
                    event_phase == ENGINE_POINTER_CANCEL) {
                    mapped_event.coordinate_space = static_cast<std::uint16_t>(
                        ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
                    mapped_event.x = 0.0f;
                    mapped_event.y = 0.0f;
                } else {
                    return true;
                }
            }
        }
        if (mapped_event.coordinate_space ==
            ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS) {
            // Flutter sends composition/project pixels. The active paint runtime
            // consumes active raster-layer pixels.
            const Composition* composition = find_composition_by_id(
                m_projectSession.m_projectDocument,
                m_projectSession.m_projectDocument.active_composition_id);
            if (!composition) {
                return false;
            }

            const Layer* layer = find_layer_by_id(
                *composition,
                composition->active_layer_id);
            if (!layer || layer->kind != LayerKind::Raster) {
                return false;
            }

            DrawingId active_drawing_id = kInvalidDrawingId;
            if (!resolve_active_raster_drawing_id(
                    m_projectSession.m_projectDocument,
                    &active_drawing_id)) {
                return false;
            }

            LayerCompositeState composite_state;
            if (!buildLayerCompositeStateForPayload(
                    *layer,
                    *composition,
                    &composite_state)) {
                return false;
            }

            const glm::vec3 layer_point =
                composite_state.composition_to_layer *
                glm::vec3(mapped_event.x, mapped_event.y, 1.0f);
            if (!std::isfinite(layer_point.x) || !std::isfinite(layer_point.y)) {
                return false;
            }

            const float max_x =
                static_cast<float>(active_runtime->getLayerWidth() - 1);
            const float max_y =
                static_cast<float>(active_runtime->getLayerHeight() - 1);
            const bool inside_active_layer =
                layer_point.x >= 0.0f &&
                layer_point.y >= 0.0f &&
                layer_point.x <= max_x &&
                layer_point.y <= max_y;
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] Renderer::routePointerToActiveRasterLayer phase=%u coord_space=%u "
                    "project=(%.2f,%.2f) comp_size=%ux%u active_layer=%u runtime_size=%dx%d "
                    "mapped_layer=(%.2f,%.2f) inside=%d comp_to_layer=[%.5f %.5f %.5f | %.5f %.5f %.5f | %.5f %.5f %.5f]",
                    static_cast<unsigned>(event.phase),
                    static_cast<unsigned>(mapped_event.coordinate_space),
                    mapped_event.x,
                    mapped_event.y,
                    composition->width,
                    composition->height,
                    composition->active_layer_id,
                    active_runtime->getLayerWidth(),
                    active_runtime->getLayerHeight(),
                    layer_point.x,
                    layer_point.y,
                    inside_active_layer ? 1 : 0,
                    composite_state.composition_to_layer[0][0],
                    composite_state.composition_to_layer[1][0],
                    composite_state.composition_to_layer[2][0],
                    composite_state.composition_to_layer[0][1],
                    composite_state.composition_to_layer[1][1],
                    composite_state.composition_to_layer[2][1],
                    composite_state.composition_to_layer[0][2],
                    composite_state.composition_to_layer[1][2],
                    composite_state.composition_to_layer[2][2]);
            }
            if (!inside_active_layer) {
                if (event_phase == ENGINE_POINTER_DOWN ||
                    !m_paintEditSession.isDrawing()) {
                    return true;
                }
                mapped_event.x = std::clamp(layer_point.x, 0.0f, max_x);
                mapped_event.y = std::clamp(layer_point.y, 0.0f, max_y);
            } else {
                mapped_event.x = layer_point.x;
                mapped_event.y = layer_point.y;
            }
        }

        if (event_phase == ENGINE_POINTER_DOWN ||
            event_phase == ENGINE_POINTER_MOVE ||
            event_phase == ENGINE_POINTER_UP) {
            m_lastBrushPreviewEvent = mapped_event;
            m_hasBrushPreviewEvent = true;
        }

        if (event_phase == ENGINE_POINTER_DOWN &&
            !prepareActiveLayerBrushUnderlay(*active_runtime)) {
            ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to prepare brush underlay");
            return false;
        }

        // Approximate dt from last rendered frame. Render thread serialization is
        // owned by the caller; the edit session only owns stroke-local state.
        const float dt = m_frameTimerStarted
            ? (float)Time::elapsedSeconds(m_lastFrameTime, Time::now())
            : 1.0f / 60.0f;
        const Composition* active_composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!active_composition) {
            return false;
        }
        PaintEditSessionContext context;
        context.viewport_width = m_viewportWidth;
        context.viewport_height = m_viewportHeight;
        context.composition_id = m_projectSession.m_projectDocument.active_composition_id;
        context.layer_id = active_composition->active_layer_id;
        context.dt = dt;
        context.now_seconds = Time::getTicksSec();

        if (event_phase == ENGINE_POINTER_MOVE && !m_paintEditSession.isDrawing()) {
            active_runtime->updateHoverPosition(
                glm::vec2(mapped_event.x, mapped_event.y),
                context.now_seconds);
            m_overlayDirty = true;
            return true;
        }

        const PaintEditSessionResult result =
            m_paintEditSession.handlePointer(mapped_event, *active_runtime, context);
        if (event_phase == ENGINE_POINTER_UP ||
            event_phase == ENGINE_POINTER_CANCEL ||
            result.stroke_committed) {
            active_runtime->clearCanvasSampleUnderlay();
        }
        if (result.stroke_committed) {
            DrawingId committed_drawing_id = kInvalidDrawingId;
            if (!resolve_active_raster_drawing_id(
                    m_projectSession.m_projectDocument,
                    &committed_drawing_id)) {
                ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to resolve committed drawing id");
                return false;
            }
            std::vector<PaintStrokeTileChange> stroke_changes =
                active_runtime->consumeCommittedStrokeTileChanges();
            if (!captureCommittedBrushStrokeUndo(
                    m_projectSession.m_projectDocument.active_composition_id,
                    active_composition->active_layer_id,
                    committed_drawing_id,
                    std::move(stroke_changes))) {
                ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to capture brush stroke undo");
                return false;
            }
            if (!active_runtime->usesBoundedWorkspace()) {
                if (RasterLayerRuntimeState* active_state =
                        m_projectSession.m_rasterLayerRuntimes.activeState(m_projectSession.m_projectDocument)) {
                    if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                        ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to flush committed stroke tiles");
                        return false;
                    }
                }
            }
            Composition* composition = find_composition_by_id(
                m_projectSession.m_projectDocument,
                m_projectSession.m_projectDocument.active_composition_id);
            if (composition) {
                Layer* layer = find_layer_by_id(
                    *composition,
                    composition->active_layer_id);
                if (layer) {
                    ++layer->render_revision;
                    ++layer->content_revision;
                }
                ++composition->render_revision;
            }
            invalidateActiveCompositionFrameCache();
        }
        if (result.frame_dirty && !result.stroke_committed) {
            m_inputStrokeDirty = true;
        }
        if (result.stroke_committed) {
            requestFrame();
        }
        return true;
    }

    bool Renderer::prepareActiveLayerBrushUnderlay(PaintLayerRuntime& active_runtime)
    {
        const BrushSettings& brush = active_runtime.getBrushSettings();
        if (brush.type != BrushType::Smudge && brush.type != BrushType::Blur) {
            active_runtime.clearCanvasSampleUnderlay();
            return true;
        }

        Composition* composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!composition || composition->width == 0u || composition->height == 0u) {
            return false;
        }

        std::size_t active_layer_index = composition->layers.size();
        for (std::size_t i = 0; i < composition->layers.size(); ++i) {
            if (composition->layers[i].id == composition->active_layer_id) {
                active_layer_index = i;
                break;
            }
        }
        if (active_layer_index == composition->layers.size()) {
            return false;
        }

        if (!ensure_framebuffer_target(
                m_activeLayerUnderlayFBO,
                "ActiveLayerUnderlay",
                make_linear_canvas_desc(
                    static_cast<int>(composition->width),
                    static_cast<int>(composition->height)))) {
            return false;
        }

        const RasterLayerRuntimeLookup lookup = m_projectSession.m_rasterLayerRuntimes.lookup();
        if (!m_compositionRenderer.renderCompositionPrefixToTarget(
                m_projectSession.m_projectDocument,
                composition->id,
                lookup,
                composition->active_frame,
                active_layer_index,
                m_activeLayerUnderlayFBO)) {
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::prepareActiveLayerBrushUnderlay brush='%s' comp=%u active_layer=%u active_index=%zu below_layers=%zu composition_size=%ux%u underlay_fbo=%u underlay_size=%dx%d",
                brush.name.c_str(),
                composition->id,
                composition->active_layer_id,
                active_layer_index,
                active_layer_index,
                composition->width,
                composition->height,
                m_activeLayerUnderlayFBO.getID(),
                m_activeLayerUnderlayFBO.getWidth(),
                m_activeLayerUnderlayFBO.getHeight());
            render_debug_log_texture_summary(
                "active layer brush underlay",
                m_activeLayerUnderlayFBO.getColorTexture()
                    ? m_activeLayerUnderlayFBO.getColorTexture()->getID()
                    : 0u,
                m_activeLayerUnderlayFBO.getWidth(),
                m_activeLayerUnderlayFBO.getHeight());
        }

        active_runtime.setCanvasSampleUnderlay(&m_activeLayerUnderlayFBO);
        return true;
    }

    bool Renderer::initEngine(const EngineInitParams* params)
    {
        m_viewportWidth  = params->viewport_width;
        m_viewportHeight = params->viewport_height;

        // GL function loading (desktop only — platform already bound the context)
        if (!initializeGLFunctions()) {
            ENGINE_LOG_ERROR("Failed to initialize OpenGL functions");
            return false;
        }

        ENGINE_LOG("OpenGL Version: %s", glGetString(GL_VERSION));
        ENGINE_LOG("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
        ENGINE_LOG("Renderer: %s", glGetString(GL_RENDERER));
        if (render_debug_enabled()) {
            ENGINE_LOG("[render.debug] Renderer render debug enabled via ANIMATIONAPP_RENDER_DEBUG");
        }
        render_debug_initialize_gl_debug_output();
        glDisable(GL_DITHER);

        if (!m_layerCompositePass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize layer composite pass");
            return false;
        }
        if (!m_onionSkinPass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize onion skin pass");
            return false;
        }
        if (!m_effectPass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize effect pass");
            return false;
        }
        if (!m_presentPass.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize present pass");
            return false;
        }
        if (!m_compositionRenderer.initialize()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize composition renderer");
            return false;
        }
        if (!m_frameCache.initialize(m_frameCacheConfig)) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize frame cache");
            return false;
        }

        if (!initializeOverlay()) {
            ENGINE_LOG_ERROR("Renderer::initEngine - failed to initialize viewport overlay");
            return false;
        }

        setViewport(0, 0, m_viewportWidth, m_viewportHeight);

        checkGLError("Renderer initialization");

        IconLib::LoadIconFromMem("AAIcon", Resources::appIconPNG, sizeof(Resources::appIconPNG));
        ensure_default_brush_presets_in_preferences();
        if (!initializeProjectDocumentDefaults()) {
            ENGINE_LOG_ERROR("Failed to initialize default project document");
            return false;
        }

        return true;
    }

    bool Renderer::ensureActivePaintLayerRuntime()
    {
        return m_projectSession.m_rasterLayerRuntimes.ensureActive(m_projectSession.m_projectDocument, &m_projectSession.m_brushToolState);
    }

    bool Renderer::ensureActivePaintLayerRuntimeForEdit()
    {
        if (!m_projectSession.m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectSession.m_projectDocument,
            m_projectSession.m_projectDocument.active_composition_id);
        if (!composition || composition->active_layer_id == 0u) {
            return true;
        }
        Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
        if (!layer || !raster_content(*layer) || !layer->visible || layer->locked) {
            return true;
        }

        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(m_projectSession.m_projectDocument, &drawing_id)) {
            return true;
        }
        return ensureActivePaintLayerRuntime();
    }

    bool Renderer::initializeProjectDocumentDefaults()
    {
        m_projectSession.m_projectDocument = make_default_project_document();

        if (m_projectSession.m_projectDocument.compositions.empty()) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - missing compositions");
            return false;
        }

        Composition* active_composition =
            find_composition_by_id(m_projectSession.m_projectDocument, m_projectSession.m_projectDocument.active_composition_id);
        if (!active_composition) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition id not found");
            return false;
        }
        if (active_composition->width == 0u || active_composition->height == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition has invalid size");
            return false;
        }
        if (active_composition->duration_frames == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - composition duration is invalid");
            return false;
        }
        if (active_composition->active_frame.frame_index < 0 ||
            active_composition->active_frame.frame_index >= static_cast<std::int64_t>(active_composition->duration_frames)) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active frame out of bounds");
            return false;
        }
        if (active_composition->active_layer_id != 0u &&
            !find_layer_by_id(*active_composition, active_composition->active_layer_id)) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active layer id not found");
            return false;
        }

        m_projectSession.m_rasterLayerRuntimes.clear();
        if (!m_projectSession.m_rasterLayerRuntimes.rebuild(m_projectSession.m_projectDocument)) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - failed to build raster runtime bindings");
            return false;
        }
        if (active_composition->active_layer_id != 0u &&
            !ensureActivePaintLayerRuntime()) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active raster runtime initialization failed");
            return false;
        }

        return true;
    }

} // namespace AnimationAPP

void checkGLError(const char* operation)
{
    GLenum error;
    while ((error = glGetError()) != GL_NO_ERROR) {
        ENGINE_LOG_ERROR("OpenGL Error after %s: 0x%x", operation, error);
    }
}
