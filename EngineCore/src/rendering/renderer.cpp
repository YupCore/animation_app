#include "rendering/renderer.h"
#include "brush_engine/brush_preset_store.h"
#include "io/paint_layer_runtime_io.h"
#include "io/project_runtime_payload_io.h"
#include "rendering/layer_transform_math.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"
#include "rendering/viewport_overlay.h"
#include "platform/log.h"
#include "platform/time.h"
#include <glm.hpp>
#include "utils/icon_lib.h"
#include "generated/images.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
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
        for (RenderViewport& viewport : m_renderViewports) {
            viewport.output.destroy();
        }
        m_renderViewports.clear();
        m_rasterLayerRuntimes.shutdown();
        m_viewportOverlay.shutdown();

        IconLib::Shutdown();

        m_compositionRenderer.shutdown();
        m_frameCache.shutdown();
        m_activeLayerUnderlayFBO.destroy();
        m_effectPass.shutdown();
        m_onionSkinPass.shutdown();
        m_layerCompositePass.shutdown();
        m_presentPass.shutdown();
    }

    RenderFrameResult Renderer::renderFrame(bool force_present)
    {
        if (!m_hasActiveProject) {
            return RenderFrameResult::kUnchanged;
        }
        PaintLayerRuntime* active_canvas = m_rasterLayerRuntimes.active(m_projectDocument);
        if (active_canvas && !active_canvas->isValid()) {
            ENGINE_LOG_ERROR("Renderer::render - active canvas unavailable");
            return RenderFrameResult::kFailed;
        }
        if (render_debug_enabled()) {
            const Composition* active_composition = find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id);
            ENGINE_LOG(
                "[render.debug] Renderer::render begin output=%dx%d render_fbo=%u render_valid=%d "
                "active_comp=%u active_layer=%u runtime_bindings=%zu runtime_states=%zu "
                "renderer_drawing=%d pen_down=%d frame_dirty=%d canvas=%dx%d canvas_drawing=%d display_tex=%u",
                m_viewportWidth,
                m_viewportHeight,
                m_renderFBO.getID(),
                m_renderFBO.isValid() ? 1 : 0,
                m_projectDocument.active_composition_id,
                active_composition ? active_composition->active_layer_id : 0u,
                m_rasterLayerRuntimes.bindingCount(),
                m_rasterLayerRuntimes.stateCount(),
                m_paintEditSession.isDrawing() ? 1 : 0,
                m_paintEditSession.penDown() ? 1 : 0,
                m_frameDirty ? 1 : 0,
                active_canvas ? active_canvas->getWidth() : 0,
                active_canvas ? active_canvas->getHeight() : 0,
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
        }
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("Renderer::render after PaintLayerRuntime::update");
            if (active_canvas) {
                render_debug_log_texture_summary(
                    "active canvas after update",
                    active_canvas->getDisplayTextureID(),
                    active_canvas->getWidth(),
                    active_canvas->getHeight());
            }
        }

        const bool should_present =
            force_present || m_frameDirty || m_brushPreviewDirty || paint_update.painted;
        if (!should_present) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] Renderer::render skipped present no output change "
                    "force=%d frame_dirty=%d stroke_input_dirty=%d paint_painted=%d",
                    force_present ? 1 : 0,
                    m_frameDirty ? 1 : 0,
                    m_strokeInputDirty ? 1 : 0,
                    paint_update.painted ? 1 : 0);
            }
            m_strokeInputDirty = false;
            m_brushPreviewDirty = false;
            Framebuffer::bindDefault();
            return RenderFrameResult::kUnchanged;
        }

        if (!renderActiveCompositionFrame()) {
            ENGINE_LOG_ERROR("Renderer::render - failed to render active composition");
            Framebuffer::bindDefault();
            return RenderFrameResult::kFailed;
        }
        m_frameDirty = false;
        m_strokeInputDirty = false;
        m_brushPreviewDirty = false;

        // Restore default FBO — platform plugin owns swap/present.
        Framebuffer::bindDefault();
        render_debug_log_gl_errors("Renderer::render end");
        return RenderFrameResult::kRendered;
    }

    RenderViewport* Renderer::findRenderViewport(std::uint32_t viewport_id)
    {
        for (RenderViewport& viewport : m_renderViewports) {
            if (viewport.id == viewport_id) {
                return &viewport;
            }
        }
        return nullptr;
    }

    const RenderViewport* Renderer::findRenderViewport(std::uint32_t viewport_id) const
    {
        for (const RenderViewport& viewport : m_renderViewports) {
            if (viewport.id == viewport_id) {
                return &viewport;
            }
        }
        return nullptr;
    }

    std::uint32_t Renderer::createRenderViewport(
        std::uint32_t composition_id,
        int width,
        int height)
    {
        if (width <= 0 || height <= 0) {
            return 0u;
        }
        if (!find_composition_by_id(m_projectDocument, composition_id)) {
            return 0u;
        }
        RenderViewport viewport;
        viewport.id = m_nextRenderViewportId++;
        if (viewport.id == 0u) {
            viewport.id = m_nextRenderViewportId++;
        }
        viewport.composition_id = composition_id;
        viewport.width = width;
        viewport.height = height;
        viewport.dirty = true;
        if (!viewport.output.create(
                "RenderViewportOutput",
                make_output_rgba8_desc(width, height))) {
            return 0u;
        }
        m_renderViewports.push_back(std::move(viewport));
        return m_renderViewports.back().id;
    }

    bool Renderer::resizeRenderViewport(
        std::uint32_t viewport_id,
        int width,
        int height)
    {
        RenderViewport* viewport = findRenderViewport(viewport_id);
        if (!viewport || width <= 0 || height <= 0) {
            return false;
        }
        if (viewport->width == width &&
            viewport->height == height &&
            viewport->output.isValid()) {
            return true;
        }
        viewport->width = width;
        viewport->height = height;
        viewport->readback = ReadbackBuffer{};
        viewport->dirty = true;
        viewport->output.destroy();
        return viewport->output.create(
            "RenderViewportOutput",
            make_output_rgba8_desc(width, height));
    }

    bool Renderer::setRenderViewportComposition(
        std::uint32_t viewport_id,
        std::uint32_t composition_id)
    {
        RenderViewport* viewport = findRenderViewport(viewport_id);
        if (!viewport || !find_composition_by_id(m_projectDocument, composition_id)) {
            return false;
        }
        if (viewport->composition_id == composition_id) {
            return true;
        }
        viewport->composition_id = composition_id;
        viewport->dirty = true;
        viewport->has_rendered_frame = false;
        return true;
    }

    RenderFrameResult Renderer::renderViewportFrame(
        std::uint32_t viewport_id,
        FrameTime timeline_frame,
        bool force_present)
    {
        RenderViewport* viewport = findRenderViewport(viewport_id);
        if (!viewport || !viewport->output.isValid()) {
            return RenderFrameResult::kFailed;
        }
        if (!m_hasActiveProject) {
            return RenderFrameResult::kUnchanged;
        }
        const bool frame_changed =
            !viewport->has_rendered_frame ||
            viewport->last_rendered_frame.frame_index != timeline_frame.frame_index;
        const bool should_present =
            force_present || viewport->dirty || frame_changed;
        if (!should_present) {
            return RenderFrameResult::kUnchanged;
        }

        m_frameCache.beginFrameTick();
        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        CompositionRenderRequest request;
        request.document = &m_projectDocument;
        request.composition_id = viewport->composition_id;
        request.frame = timeline_frame;
        request.runtime_lookup = &lookup;
        request.quality_tier = 0u;
        if (!m_compositionRenderer.renderWithCache(&m_frameCache, request)) {
            return RenderFrameResult::kFailed;
        }
        const Framebuffer* composition_output = m_compositionRenderer.currentOutput();
        if (!composition_output) {
            return RenderFrameResult::kFailed;
        }
        if (!m_presentPass.presentToOutput(*composition_output, viewport->output)) {
            return RenderFrameResult::kFailed;
        }
        viewport->dirty = false;
        viewport->last_rendered_frame = timeline_frame;
        viewport->has_rendered_frame = true;
        Framebuffer::bindDefault();
        return RenderFrameResult::kRendered;
    }

    void Renderer::readViewportPixels(
        std::uint32_t viewport_id,
        void* dst,
        int stride)
    {
        RenderViewport* viewport = findRenderViewport(viewport_id);
        if (!viewport) {
            return;
        }
        readFramebufferPixels(viewport->output, viewport->readback, dst, stride);
    }

    bool Renderer::getRenderViewportSize(
        std::uint32_t viewport_id,
        int* out_width,
        int* out_height) const
    {
        const RenderViewport* viewport = findRenderViewport(viewport_id);
        if (!viewport) {
            return false;
        }
        if (out_width) {
            *out_width = viewport->width;
        }
        if (out_height) {
            *out_height = viewport->height;
        }
        return true;
    }

    bool Renderer::destroyRenderViewport(std::uint32_t viewport_id)
    {
        for (auto it = m_renderViewports.begin(); it != m_renderViewports.end(); ++it) {
            if (it->id != viewport_id) {
                continue;
            }
            it->output.destroy();
            m_renderViewports.erase(it);
            return true;
        }
        return false;
    }

    bool Renderer::hasActiveProject() const
    {
        return m_hasActiveProject;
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
        m_rasterLayerRuntimes.backupAndReleaseGpuResourcesForContextLoss();

        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
        m_renderFBO.destroy();
        m_activeLayerUnderlayFBO.destroy();
        m_readbackBuffer = ReadbackBuffer{};
        m_compositionRenderer.shutdown();
        ENGINE_LOG("Renderer::onContextLost - frame cache GPU targets invalidated");
        m_frameCache.shutdown();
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

        ENGINE_LOG("Renderer::onContextRestored - recreating paint runtime targets/resources");
        m_rasterLayerRuntimes.recreateGpuResourcesForContextRestore();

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
            ENGINE_LOG("Renderer::setViewport - Invalid dimensions: %dx%d", width, height);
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

        m_viewportWidth  = width;
        m_viewportHeight = height;
        m_viewportOverlay.setViewport(width, height);
        glViewport(x, y, width, height);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::setViewport output_rect=(%d,%d %dx%d) render_fbo_valid=%d",
                x,
                y,
                width,
                height,
                m_renderFBO.isValid() ? 1 : 0);
        }

        m_renderFBO.destroy();
        if (!m_renderFBO.create("RendererOutput", make_output_rgba8_desc(width, height))) {
            ENGINE_LOG_ERROR("Renderer::setViewport - failed to recreate render FBO");
        }

        m_readbackBuffer = ReadbackBuffer{};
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
        if (!m_hasActiveProject) {
            return false;
        }
        const PaintLayerRuntime* active_canvas = m_rasterLayerRuntimes.active(m_projectDocument);
        return m_frameDirty ||
               m_strokeInputDirty ||
               m_brushPreviewDirty ||
               (active_canvas && active_canvas->needsContinuousRendering());
    }

    void Renderer::requestFrame()
    {
        m_frameDirty = true;
        for (RenderViewport& viewport : m_renderViewports) {
            viewport.dirty = true;
        }
    }

    void Renderer::invalidateActiveCompositionFrameCache()
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.default_composition_id);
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
            for (const Composition& composition : m_projectDocument.compositions) {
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
                    if (layer.kind == LayerKind::Composition &&
                        layer.source_composition_id == child_id) {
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

        const Composition* default_composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.default_composition_id);
        if (!default_composition) {
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::renderActiveCompositionFrame output_fbo=%u output_size=%dx%d active_comp=%u active_layer=%u",
                m_renderFBO.getID(),
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight(),
                m_projectDocument.default_composition_id,
                default_composition ? default_composition->active_layer_id : 0u);
        }

        m_frameCache.beginFrameTick();
        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        const FrameTime render_frame = default_composition->active_frame;
        const PaintLayerRuntime* active_canvas = m_rasterLayerRuntimes.active(m_projectDocument);
        const bool bypass_cache_for_live_edit =
            active_canvas &&
            (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());

        if (bypass_cache_for_live_edit) {
            // Live-edit frames must reflect current stroke evolution; render directly.
            if (!m_compositionRenderer.renderComposition(
                    m_projectDocument,
                    m_projectDocument.default_composition_id,
                    render_frame,
                    lookup)) {
                ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - live composition render failed");
                return false;
            }
        } else {
            CompositionRenderRequest request;
            request.document = &m_projectDocument;
            request.composition_id = m_projectDocument.default_composition_id;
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

        if (!m_presentPass.presentToOutput(*composition_output, m_renderFBO)) {
            ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - present pass failed");
            return false;
        }
        BrushTipPreview brush_preview;
        if (buildActiveBrushTipPreview(&brush_preview)) {
            m_viewportOverlay.setBrushTipPreview(brush_preview);
        } else {
            m_viewportOverlay.clearBrushTipPreview();
        }
        m_viewportOverlay.render(m_renderFBO);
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

    PaintLayerRuntime* Renderer::getActivePaintLayerRuntime()
    {
        if (!ensureActivePaintLayerRuntime()) {
            return nullptr;
        }
        return m_rasterLayerRuntimes.active(m_projectDocument);
    }

    bool Renderer::buildActiveBrushTipPreview(BrushTipPreview* out_preview)
    {
        if (!out_preview || !m_hasBrushPreviewEvent) {
            return false;
        }

        PaintLayerRuntime* active_runtime = m_rasterLayerRuntimes.active(m_projectDocument);
        if (!active_runtime || !active_runtime->isValid()) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition || composition->width == 0u || composition->height == 0u) {
            return false;
        }

        Layer* layer = find_layer_by_id(
            *composition,
            composition->active_layer_id);
        if (!layer || layer->kind != LayerKind::Raster) {
            return false;
        }

        std::uint32_t active_payload_id = 0u;
        if (!resolve_active_raster_payload_id(
                m_projectDocument,
                &active_payload_id)) {
            return false;
        }

        glm::mat3 layer_to_composition(1.0f);
        if (!build_layer_to_composition_matrix(
                *layer,
                *composition,
                layer->raster_layer_index,
                &layer_to_composition)) {
            return false;
        }

        PaintEditSessionContext context;
        context.viewport_width = m_viewportWidth;
        context.viewport_height = m_viewportHeight;
        context.composition_id = m_projectDocument.active_composition_id;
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

        const float output_scale_x =
            static_cast<float>(m_renderFBO.getWidth()) /
            static_cast<float>(composition->width);
        const float output_scale_y =
            static_cast<float>(m_renderFBO.getHeight()) /
            static_cast<float>(composition->height);
        const glm::vec2 layer_x_axis =
            glm::vec2(layer_to_composition * glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::vec2 layer_y_axis =
            glm::vec2(layer_to_composition * glm::vec3(0.0f, 1.0f, 0.0f));
        const float transformed_x_scale =
            glm::length(glm::vec2(layer_x_axis.x * output_scale_x, layer_x_axis.y * output_scale_y));
        const float transformed_y_scale =
            glm::length(glm::vec2(layer_y_axis.x * output_scale_x, layer_y_axis.y * output_scale_y));
        if (transformed_x_scale <= 0.0f || transformed_y_scale <= 0.0f) {
            return false;
        }

        preview.output_position = {
            composition_position.x * output_scale_x,
            composition_position.y * output_scale_y};
        preview.output_size *= transformed_x_scale;
        preview.aspect *= transformed_y_scale / transformed_x_scale;
        preview.rotation += std::atan2(layer_x_axis.y, layer_x_axis.x);
        preview.visible =
            preview.output_size > 0.0f &&
            std::isfinite(preview.output_position.x) &&
            std::isfinite(preview.output_position.y);

        *out_preview = preview;
        return preview.visible;
    }

    bool Renderer::createProject(const ProjectSettings& settings)
    {
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        ProjectDocument document = make_project_document(settings);
        if (document.compositions.empty()) {
            return false;
        }

        Composition& composition = document.compositions[0];
        composition.onion_skin.enabled = false;
        for (Layer& layer : composition.layers) {
            if (layer.kind != LayerKind::Raster) {
                continue;
            }
            if (layer.raster_layer_index >= composition.raster_layers.size()) {
                return false;
            }
            RasterLayer& raster = composition.raster_layers[layer.raster_layer_index];
            if (raster.layer_id != layer.id) {
                return false;
            }
        }

        RasterLayerRuntimeTable runtimes;
        if (!runtimes.rebuild(document)) {
            return false;
        }
        if (composition.active_layer_id != 0u &&
            !runtimes.ensureActive(document)) {
            return false;
        }

        m_projectDocument = std::move(document);
        m_rasterLayerRuntimes = std::move(runtimes);
        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        requestFrame();
        m_hasActiveProject = true;
        m_frameCache.invalidateAll();
        return true;
    }

    const ProjectSettings& Renderer::projectSettings() const
    {
        return m_projectDocument.settings;
    }

    bool Renderer::getProjectSnapshot(
        EngineProjectSnapshot* out_snapshot,
        EngineCompositionSummary* out_compositions,
        std::uint32_t composition_capacity) const
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        if (!out_compositions && composition_capacity != 0u) {
            return false;
        }
        if (out_compositions &&
            composition_capacity < m_projectDocument.compositions.size()) {
            return false;
        }

        EngineProjectSnapshot snapshot =
            engine_project_snapshot_defaults_v1();
        snapshot.default_composition_id =
            m_projectDocument.default_composition_id;
        snapshot.active_composition_id =
            m_projectDocument.active_composition_id;
        snapshot.composition_count =
            static_cast<std::uint32_t>(m_projectDocument.compositions.size());
        *out_snapshot = snapshot;

        if (!out_compositions) {
            return true;
        }

        for (std::size_t index = 0u;
             index < m_projectDocument.compositions.size();
             ++index) {
            const Composition& composition =
                m_projectDocument.compositions[index];
            EngineCompositionSummary summary =
                engine_composition_summary_defaults_v1();
            summary.composition_id = composition.id;
            summary.width = composition.width;
            summary.height = composition.height;
            summary.fps_numerator = composition.fps_num;
            summary.fps_denominator = composition.fps_den;
            summary.duration_frames = composition.duration_frames;
            summary.background_rgba[0] = composition.bg_rgba[0];
            summary.background_rgba[1] = composition.bg_rgba[1];
            summary.background_rgba[2] = composition.bg_rgba[2];
            summary.background_rgba[3] = composition.bg_rgba[3];
            const std::size_t copy_size = (std::min)(
                composition.name.size(),
                static_cast<std::size_t>(
                    ENGINE_COMPOSITION_SUMMARY_NAME_CAPACITY - 1u));
            if (copy_size > 0u) {
                std::memcpy(summary.name, composition.name.data(), copy_size);
            }
            summary.name[copy_size] = '\0';
            out_compositions[index] = summary;
        }
        return true;
    }

    bool Renderer::updateProjectSettings(const ProjectSettings& settings)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        if (m_projectDocument.settings.width == settings.width &&
            m_projectDocument.settings.height == settings.height &&
            m_projectDocument.settings.fps_num == settings.fps_num &&
            m_projectDocument.settings.fps_den == settings.fps_den &&
            m_projectDocument.settings.duration_frames == settings.duration_frames &&
            m_projectDocument.settings.bg_rgba == settings.bg_rgba) {
            return true;
        }

        m_projectDocument.settings = settings;
        return true;
    }

    bool Renderer::updateCompositionSettings(
        std::uint32_t composition_id,
        const CompositionCreateParams& settings)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        const bool size_changed =
            composition->width != settings.width ||
            composition->height != settings.height;
        const bool duration_changed =
            composition->duration_frames != settings.duration_frames;
        const bool background_changed =
            composition->bg_rgba != settings.bg_rgba;
        const bool fps_changed =
            composition->fps_num != settings.fps_num ||
            composition->fps_den != settings.fps_den;
        if (!size_changed &&
            !duration_changed &&
            !background_changed &&
            !fps_changed) {
            return true;
        }
        if (size_changed && !composition->raster_layers.empty()) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable updated_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_frame_dirty = m_frameDirty;

        composition->width = settings.width;
        composition->height = settings.height;
        composition->fps_num = settings.fps_num;
        composition->fps_den = settings.fps_den;
        composition->duration_frames = settings.duration_frames;
        composition->bg_rgba = settings.bg_rgba;
        if (composition->active_frame.frame_index < 0 ||
            composition->active_frame.frame_index >=
                static_cast<std::int64_t>(settings.duration_frames)) {
            composition->active_frame.frame_index =
                static_cast<std::int64_t>(settings.duration_frames - 1u);
        }

        const std::int64_t end_frame =
            static_cast<std::int64_t>(settings.duration_frames);
        for (Layer& layer : composition->layers) {
            if (duration_changed) {
                if (layer.frame_range.start_frame >= end_frame) {
                    layer.frame_range.start_frame = end_frame - 1;
                }
                if (layer.frame_range.end_frame_exclusive > end_frame ||
                    layer.frame_range.end_frame_exclusive <=
                        layer.frame_range.start_frame) {
                    layer.frame_range.end_frame_exclusive = end_frame;
                }
            }
            if (duration_changed || background_changed || fps_changed) {
                ++layer.render_revision;
            }
            if (duration_changed || size_changed) {
                ++layer.transform_revision;
            }
        }

        if (duration_changed) {
            for (Layer& layer : composition->layers) {
                if (layer.kind != LayerKind::Raster ||
                    layer.raster_layer_index >= composition->raster_layers.size()) {
                    continue;
                }
                RasterLayer& canonical =
                    composition->raster_layers[layer.raster_layer_index];
                std::size_t write_index = 0u;
                for (std::size_t read_index = 0u;
                     read_index < canonical.exposures.size();
                     ++read_index) {
                    if (canonical.exposures[read_index].frame_index >= 0 &&
                        canonical.exposures[read_index].frame_index < end_frame) {
                        canonical.exposures[write_index++] =
                            canonical.exposures[read_index];
                    }
                }
                canonical.exposures.resize(write_index);
                if (canonical.exposures.empty()) {
                    canonical.exposures.push_back(
                        {0,
                         next_raster_payload_id(
                             m_projectDocument,
                             composition->id,
                             layer.id)});
                }
            }
        }

        if (size_changed || duration_changed || background_changed || fps_changed) {
            ++composition->render_revision;
        }
        if (size_changed || duration_changed || fps_changed) {
            ++composition->structure_revision;
        }

        const auto rollback = [&]() {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(updated_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_frameDirty = previous_frame_dirty;
        };

        if (duration_changed && !composition->raster_layers.empty()) {
            if (!updated_runtimes.rebuild(m_projectDocument)) {
                rollback();
                return false;
            }

            composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (!composition) {
                rollback();
                return false;
            }
            for (const Layer& layer : composition->layers) {
                if (layer.kind != LayerKind::Raster ||
                    layer.raster_layer_index >= composition->raster_layers.size()) {
                    continue;
                }
                const RasterLayer& canonical =
                    composition->raster_layers[layer.raster_layer_index];
                for (const RasterLayer::RasterFrameExposure& exposure :
                     canonical.exposures) {
                    if (exposure.payload_id == kInvalidRasterPayloadId) {
                        continue;
                    }
                    const RasterLayerRuntimeKey exposure_key{
                        composition->id,
                        layer.id,
                        exposure.payload_id,
                    };
                    if (!updated_runtimes.ensurePayloadRuntime(
                            exposure_key,
                            canonical.width,
                            canonical.height)) {
                        rollback();
                        return false;
                    }
                }
            }

            if (m_projectDocument.active_composition_id == composition_id &&
                composition->active_layer_id != 0u &&
                !updated_runtimes.ensureActive(m_projectDocument)) {
                rollback();
                return false;
            }
        }
        m_rasterLayerRuntimes = std::move(updated_runtimes);

        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::createComposition(
        const CompositionCreateParams& params,
        std::uint32_t* out_composition_id)
    {
        if (!m_hasActiveProject || !out_composition_id) {
            return false;
        }
        Composition* composition = AnimationAPP::create_composition(
            m_projectDocument,
            params);
        if (!composition) {
            return false;
        }
        *out_composition_id = composition->id;
        m_frameCache.invalidateAll();
        return true;
    }

    bool Renderer::setDefaultComposition(std::uint32_t composition_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (m_projectDocument.default_composition_id == composition_id) {
            return true;
        }
        if (!AnimationAPP::set_default_composition(
                m_projectDocument,
                composition_id)) {
            return false;
        }
        requestFrame();
        m_frameCache.invalidateAll();
        return true;
    }

    bool Renderer::createRasterLayer(
        std::uint32_t composition_id,
        RasterExposureMode exposure_mode,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        Layer* layer = AnimationAPP::create_raster_layer(
            m_projectDocument,
            composition_id,
            exposure_mode);
        if (!layer) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition ||
            layer->raster_layer_index >= composition->raster_layers.size()) {
            return false;
        }
        RasterLayer& raster = composition->raster_layers[layer->raster_layer_index];
        const RasterLayer::RasterFrameExposure* exposure =
            find_raster_exposure(raster, composition->active_frame);
        if (!exposure || exposure->payload_id == kInvalidRasterPayloadId) {
            return false;
        }

        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument) ||
            !m_rasterLayerRuntimes.ensurePayloadRuntime(
                RasterLayerRuntimeKey{
                    composition_id,
                    layer->id,
                    exposure->payload_id,
                },
                raster.width,
                raster.height)) {
            return false;
        }

        *out_layer_id = layer->id;
        m_frameCache.invalidateComposition(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::createCompositionLayer(
        std::uint32_t parent_composition_id,
        std::uint32_t source_composition_id,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        Layer* layer = AnimationAPP::create_composition_layer(
            m_projectDocument,
            parent_composition_id,
            source_composition_id);
        if (!layer) {
            return false;
        }
        *out_layer_id = layer->id;
        m_frameCache.invalidateComposition(parent_composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::setActiveComposition(std::uint32_t composition_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        Layer* active_layer = nullptr;
        if (composition->active_layer_id != 0u) {
            active_layer = find_layer_by_id(*composition, composition->active_layer_id);
            if (!active_layer || active_layer->kind != LayerKind::Raster) {
                active_layer = nullptr;
            }
        }
        if (!active_layer) {
            for (Layer& layer : composition->layers) {
                if (layer.kind == LayerKind::Raster) {
                    active_layer = &layer;
                    break;
                }
            }
        }
        const std::uint32_t previous_composition_id =
            m_projectDocument.active_composition_id;
        m_projectDocument.active_composition_id = composition_id;
        const std::uint32_t previous_layer_id = composition->active_layer_id;
        composition->active_layer_id = active_layer ? active_layer->id : 0u;
        if (composition->active_layer_id != 0u && !ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        requestFrame();
        return true;
    }

    bool Renderer::setActiveLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        Layer* layer = (composition && layer_id != 0u)
            ? find_layer_by_id(*composition, layer_id)
            : nullptr;
        if (!m_hasActiveProject || !composition) {
            return false;
        }
        if (layer_id != 0u && (!layer || layer->kind != LayerKind::Raster)) {
            return false;
        }

        const std::uint32_t previous_composition_id =
            m_projectDocument.active_composition_id;
        const std::uint32_t previous_layer_id = composition->active_layer_id;
        m_projectDocument.active_composition_id = composition_id;
        composition->active_layer_id = layer_id;

        if (layer_id != 0u && !ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        requestFrame();
        return true;
    }

    bool Renderer::setActiveFrame(FrameTime frame)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition) {
            return false;
        }
        if (!composition->set_active_frame(frame)) {
            return false;
        }
        if (composition->active_layer_id == 0u) {
            m_paintEditSession.reset();
            m_hasBrushPreviewEvent = false;
            m_brushPreviewDirty = false;
            m_viewportOverlay.clearBrushTipPreview();
            requestFrame();
            return true;
        }
        Layer* active_layer = find_layer_by_id(
            *composition,
            composition->active_layer_id);
        RasterLayer* active_raster = nullptr;
        std::uint32_t duplicate_source_payload_id = kInvalidRasterPayloadId;
        bool clone_duplicate_payload = false;
        if (active_layer &&
            active_layer->kind == LayerKind::Raster &&
            active_layer->raster_layer_index < composition->raster_layers.size()) {
            active_raster = &composition->raster_layers[active_layer->raster_layer_index];
            const bool has_exact_exposure =
                find_raster_exposure(*active_raster, frame) != nullptr;
            if (active_raster->exposure_mode ==
                    RasterExposureMode::DuplicateOnCreate &&
                !has_exact_exposure) {
                clone_duplicate_payload = resolve_raster_payload_for_frame(
                    *active_raster,
                    frame,
                    active_raster->exposure_mode,
                    &duplicate_source_payload_id) &&
                    duplicate_source_payload_id != kInvalidRasterPayloadId;
            }
        }
        std::uint32_t edit_payload_id = kInvalidRasterPayloadId;
        ensure_raster_payload_for_edit(
            m_projectDocument,
            m_projectDocument.active_composition_id,
            composition->active_layer_id,
            frame,
            &edit_payload_id);
        if (!ensureActivePaintLayerRuntime()) {
            return false;
        }
        if (clone_duplicate_payload &&
            active_raster &&
            duplicate_source_payload_id != edit_payload_id &&
            edit_payload_id != kInvalidRasterPayloadId) {
            const RasterLayerRuntimeKey source_key{
                m_projectDocument.active_composition_id,
                composition->active_layer_id,
                duplicate_source_payload_id,
            };
            const RasterLayerRuntimeKey target_key{
                m_projectDocument.active_composition_id,
                composition->active_layer_id,
                edit_payload_id,
            };
            if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                    source_key,
                    active_raster->width,
                    active_raster->height) ||
                !m_rasterLayerRuntimes.ensurePayloadRuntime(
                    target_key,
                    active_raster->width,
                    active_raster->height)) {
                return false;
            }
            RasterLayerRuntimeState* source_state =
                m_rasterLayerRuntimes.find(source_key);
            RasterLayerRuntimeState* target_state =
                m_rasterLayerRuntimes.find(target_key);
            if (!source_state ||
                !target_state ||
                !source_state->paint_runtime ||
                !target_state->paint_runtime) {
                return false;
            }
            std::vector<std::uint8_t> pixels;
            if (!source_state->paint_runtime->exportSrgbRgba8(&pixels) ||
                !target_state->paint_runtime->importSrgbRgba8(
                    pixels.data(),
                    source_state->paint_runtime->getWidth(),
                    source_state->paint_runtime->getHeight(),
                    true)) {
                return false;
            }
        }
        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        requestFrame();
        return true;
    }

    bool Renderer::saveProjectToFile(const std::string& path)
    {
        return save_project_runtime_payloads(
            m_projectDocument,
            m_rasterLayerRuntimes,
            path);
    }

    bool Renderer::loadProjectFromFile(const std::string& path)
    {
        ProjectDocument loaded_document;
        std::vector<LoadedPaintPayload> loaded_payloads;
        if (!load_project_runtime_payloads(
                path,
                &loaded_document,
                &loaded_payloads)) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_frame_dirty = m_frameDirty;

        const auto rollback = [&]() {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_frameDirty = previous_frame_dirty;
        };

        m_projectDocument = std::move(loaded_document);
        if (!find_default_composition(m_projectDocument)) {
            rollback();
            return false;
        }
        m_projectDocument.active_composition_id =
            m_projectDocument.default_composition_id;
        m_rasterLayerRuntimes.clear();
        m_paintEditSession.reset();
        m_hasBrushPreviewEvent = false;
        m_brushPreviewDirty = false;
        m_viewportOverlay.clearBrushTipPreview();
        m_frameDirty = true;

        if (!import_project_runtime_payloads(
                m_projectDocument,
                m_rasterLayerRuntimes,
                loaded_payloads) ||
            !ensureActivePaintLayerRuntime()) {
            rollback();
            return false;
        }

        m_frameCache.invalidateAll();
        requestFrame();
        m_hasActiveProject = true;
        return true;
    }

    bool Renderer::importImageToActiveRasterLayer(
        const char* path,
        bool fit_to_layer_bounds)
    {
        if (!import_png_to_active_paint_payload(
                m_projectDocument,
                m_rasterLayerRuntimes,
                path,
                fit_to_layer_bounds)) {
            return false;
        }
        invalidateActiveCompositionFrameCache();
        requestFrame();
        return true;
    }

    bool Renderer::saveActiveRasterLayerToFile(const std::string& path)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        return active_runtime && save_paint_layer_runtime_png(*active_runtime, path);
    }

    bool Renderer::loadActiveRasterLayerFromFile(const std::string& path)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        return active_runtime && load_paint_layer_runtime_png(*active_runtime, path);
    }

    const BrushSettings* Renderer::getActiveBrushSettings() const
    {
        const PaintLayerRuntime* active_runtime = m_rasterLayerRuntimes.active(m_projectDocument);
        return active_runtime ? &active_runtime->getBrushSettings() : nullptr;
    }

    int Renderer::applyBrushSettings(const BrushSettings& settings)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        if (!active_runtime) {
            return 1;
        }
        return active_runtime->applyBrushSettings(settings);
    }

    bool Renderer::loadBrushPreset(const std::string& preset_name)
    {
        PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        if (!active_runtime) {
            return false;
        }
        BrushSettings next_settings;
        if (!load_brush_preset_from_preferences(
                preset_name,
                active_runtime->getBrushSettings(),
                &next_settings)) {
            return false;
        }
        return active_runtime->applyBrushSettings(next_settings) == 0;
    }

    void Renderer::setBrushSettings(const BrushSettings& settings)
    {
        if (applyBrushSettings(settings) != 0) {
            return;
        }
    }

    bool Renderer::handlePointer(const EnginePointerEvent& event)
    {
        if (!m_hasActiveProject) {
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
        if (canvas_space) {
            const Composition* composition = find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id);
            if (composition &&
                composition->width > 0u &&
                composition->height > 0u &&
                m_viewportWidth > 0 &&
                m_viewportHeight > 0) {
                const float scale_x =
                    static_cast<float>(m_viewportWidth) /
                    static_cast<float>(composition->width);
                const float scale_y =
                    static_cast<float>(m_viewportHeight) /
                    static_cast<float>(composition->height);
                output_x = event.x * scale_x;
                output_y = event.y * scale_y;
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
            m_brushPreviewDirty = false;
            m_viewportOverlay.clearBrushTipPreview();
        }

        PaintLayerRuntime* active_runtime = m_rasterLayerRuntimes.active(m_projectDocument);
        if (!active_runtime) {
            m_paintEditSession.reset();
            m_hasBrushPreviewEvent = false;
            m_brushPreviewDirty = false;
            m_viewportOverlay.clearBrushTipPreview();
            return true;
        }
        if (!active_runtime->isValid()) {
            return false;
        }

        EnginePointerEvent mapped_event = event;
        if (event.coordinate_space == ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS) {
            // Flutter sends composition/project pixels. The active paint runtime
            // consumes active raster-layer pixels.
            const Composition* composition = find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id);
            if (!composition) {
                return false;
            }

            const Layer* layer = find_layer_by_id(
                *composition,
                composition->active_layer_id);
            if (!layer || layer->kind != LayerKind::Raster) {
                return false;
            }

            std::uint32_t active_payload_id = 0u;
            if (!resolve_active_raster_payload_id(
                    m_projectDocument,
                    &active_payload_id)) {
                return false;
            }

            LayerCompositeState composite_state;
            if (!buildLayerCompositeStateForPayload(
                    *layer,
                    *composition,
                    layer->raster_layer_index,
                    &composite_state)) {
                return false;
            }

            const glm::vec3 layer_point =
                composite_state.composition_to_layer *
                glm::vec3(event.x, event.y, 1.0f);
            if (!std::isfinite(layer_point.x) || !std::isfinite(layer_point.y)) {
                return false;
            }

            const float max_x =
                static_cast<float>(active_runtime->getWidth() - 1);
            const float max_y =
                static_cast<float>(active_runtime->getHeight() - 1);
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
                    static_cast<unsigned>(event.coordinate_space),
                    event.x,
                    event.y,
                    composition->width,
                    composition->height,
                    composition->active_layer_id,
                    active_runtime->getWidth(),
                    active_runtime->getHeight(),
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
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!active_composition) {
            return false;
        }
        PaintEditSessionContext context;
        context.viewport_width = m_viewportWidth;
        context.viewport_height = m_viewportHeight;
        context.composition_id = m_projectDocument.active_composition_id;
        context.layer_id = active_composition->active_layer_id;
        context.dt = dt;
        context.now_seconds = Time::getTicksSec();

        if (event_phase == ENGINE_POINTER_MOVE && !m_paintEditSession.isDrawing()) {
            active_runtime->updateHoverPosition(
                glm::vec2(mapped_event.x, mapped_event.y),
                context.now_seconds);
            m_brushPreviewDirty = true;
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
            Composition* composition = find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id);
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
            m_strokeInputDirty = true;
            for (RenderViewport& viewport : m_renderViewports) {
                viewport.dirty = true;
            }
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
            m_projectDocument,
            m_projectDocument.active_composition_id);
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

        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        if (!m_compositionRenderer.renderCompositionPrefixToTarget(
                m_projectDocument,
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
        return m_rasterLayerRuntimes.ensureActive(m_projectDocument);
    }

    bool Renderer::initializeProjectDocumentDefaults()
    {
        m_projectDocument = make_default_project_document();

        const ProjectSettings& settings = m_projectDocument.settings;
        if (settings.width == 0u ||
            settings.height == 0u ||
            settings.fps_num == 0u ||
            settings.fps_den == 0u ||
            settings.duration_frames == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - invalid project settings");
            return false;
        }
        if (m_projectDocument.compositions.empty()) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - missing compositions");
            return false;
        }

        Composition* active_composition =
            find_composition_by_id(m_projectDocument, m_projectDocument.active_composition_id);
        if (!active_composition) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition id not found");
            return false;
        }
        if (active_composition->width == 0u || active_composition->height == 0u) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - active composition has invalid size");
            return false;
        }
        if (active_composition->width != settings.width ||
            active_composition->height != settings.height) {
            ENGINE_LOG_ERROR("Renderer::initializeProjectDocumentDefaults - composition size must match project settings");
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

        m_rasterLayerRuntimes.clear();
        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument)) {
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
