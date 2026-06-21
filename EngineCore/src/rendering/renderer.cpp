#include "rendering/renderer.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "common/time.h"
#include "rendering/render_debug.h"

#include <algorithm>
#include <cmath>
#include <cstring>
namespace AnimationAPP
{
namespace {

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

bool frame_cache_stats_changed(
    const FrameCacheStats& lhs,
    const FrameCacheStats& rhs) {
    return lhs.hits != rhs.hits ||
           lhs.misses != rhs.misses ||
           lhs.stores != rhs.stores ||
           lhs.invalidations != rhs.invalidations ||
           lhs.evictions != rhs.evictions ||
           lhs.current_bytes != rhs.current_bytes ||
           lhs.peak_bytes != rhs.peak_bytes ||
           lhs.evicted_bytes != rhs.evicted_bytes ||
           lhs.live_edit_bypasses != rhs.live_edit_bypasses ||
           lhs.admission_attempts != rhs.admission_attempts ||
           lhs.admission_accepts != rhs.admission_accepts ||
           lhs.admission_rejections != rhs.admission_rejections;
}

bool residency_stats_changed(
    const RasterRuntimeResidencyStats& lhs,
    const RasterRuntimeResidencyStats& rhs) {
    return lhs.active_workspaces != rhs.active_workspaces ||
           lhs.resident_full_res_tiles != rhs.resident_full_res_tiles ||
           lhs.resident_proxy_tiles != rhs.resident_proxy_tiles ||
           lhs.active_workspace_bytes != rhs.active_workspace_bytes ||
           lhs.resident_full_res_bytes != rhs.resident_full_res_bytes ||
           lhs.resident_proxy_bytes != rhs.resident_proxy_bytes;
}

bool payload_store_stats_changed(
    const RasterPayloadStoreIoStats& lhs,
    const RasterPayloadStoreIoStats& rhs) {
    return std::memcmp(&lhs, &rhs, sizeof(lhs)) != 0;
}

bool effect_store_stats_changed(
    const EffectResultStoreStats& lhs,
    const EffectResultStoreStats& rhs) {
    return std::memcmp(&lhs, &rhs, sizeof(lhs)) != 0;
}

} // namespace

Renderer::Renderer(
    RendererProjectSession& project_session,
    const EffectPackageIndex* effect_package_index)
    : m_projectSession(project_session),
      m_effectPackageIndex(effect_package_index),
      m_compositionRenderer(
          &m_layerCompositePass,
          &m_effectExecutor,
          effect_package_index) {
    m_frameCacheConfig.max_entries = 8u;
    m_frameCacheConfig.max_megapixels_per_entry = 64u;
    m_frameCacheConfig.allow_post_effect_layer_entries = true;
}

Renderer::~Renderer()
{
    shutdown();
}

RendererMemoryDiagnostics Renderer::memoryDiagnostics() const
{
    const RendererProjectSessionMemoryStats session_stats =
        m_projectSession.memoryStats();
    return RendererMemoryDiagnostics{
        session_stats.residency,
        session_stats.payload_store,
        m_frameCache.stats(),
        m_compositionRenderer.effectResultStore().stats(),
    };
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
    RasterLayerRuntimeState* active_state = nullptr;
    if (active_canvas) {
        paint_update = active_canvas->update();
        active_state = m_projectSession.m_rasterLayerRuntimes.activeState(
            m_projectSession.m_projectDocument);
        if (active_state) {
            active_state->last_dirty_rect =
                paint_update.painted ? paint_update.dirty_rect : RasterIntRect{};
            active_state->workspace_dirty = paint_update.painted;
            active_state->workspace_pending_flush = paint_update.painted;
        }
        if (paint_update.painted &&
            !paint_update.stroke_active &&
            !active_canvas->usesBoundedWorkspace()) {
            if (active_state &&
                !flush_paint_workspace_to_tiled_runtime(*active_state)) {
                ENGINE_LOG_ERROR(
                    "Renderer::render - failed to flush paint runtime to tiled runtime");
                return RenderFrameResult::kFailed;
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
    const bool force_full_render = debug_force_render_enabled();
    dirty_state.content_dirty =
        force_full_render ||
        force_present ||
        m_contentDirty ||
        paint_update.painted ||
        m_compositionRenderer.hasPendingMediaDecodeWork();
    dirty_state.camera_dirty = force_full_render || m_cameraController.dirty();
    dirty_state.stroke_input_dirty = m_brushInput.inputStrokeDirty();
    dirty_state.overlay_dirty = m_brushInput.overlayDirty();
    dirty_state.runtime_continuous =
        force_full_render ||
        (active_canvas && active_canvas->needsContinuousRendering()) ||
        m_compositionRenderer.hasPendingMediaDecodeWork();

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

bool Renderer::activeCompositionFrameIntervalUs(
    std::uint64_t* out_frame_interval_us) const
{
    if (!out_frame_interval_us) {
        return false;
    }
    const Composition* composition = find_composition_by_id(
        m_projectSession.m_projectDocument,
        m_projectSession.m_projectDocument.active_composition_id);
    if (!composition || composition->fps_num == 0u || composition->fps_den == 0u) {
        return false;
    }
    *out_frame_interval_us = composition_frame_interval_us(*composition);
    return *out_frame_interval_us > 0u;
}

TransformOverlayContext Renderer::makeTransformOverlayContext()
{
    TransformOverlayContext context;
    context.renderer = this;
    context.project_document = &m_projectSession.m_projectDocument;
    context.raster_layer_runtimes = &m_projectSession.m_rasterLayerRuntimes;
    context.layer_composite_pass = &m_layerCompositePass;
    context.composition_renderer = &m_compositionRenderer;
    context.thumbnail_renderer = &m_thumbnailRenderer;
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
    if (debug_force_render_enabled()) {
        return true;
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
        (active_canvas && active_canvas->needsContinuousRendering()) ||
        m_compositionRenderer.hasPendingMediaDecodeWork();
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

void Renderer::setPreviewFrameDropPolicy(bool allow_frame_drop)
{
    m_previewFrameDropAllowed = allow_frame_drop;
    m_compositionRenderer.setPreviewFrameDropPolicy(allow_frame_drop);
}

void Renderer::setPreviewPlaybackActive(bool active)
{
    m_previewPlaybackActive = active;
    m_compositionRenderer.setPreviewPlaybackActive(active);
}

void Renderer::setHardwareCapabilities(
    const media::HardwareCapabilities* hardware_caps)
{
    m_compositionRenderer.setHardwareCapabilities(hardware_caps);
}

void Renderer::setPreferredDecodeBackend(MediaDecodeBackend backend)
{
    m_compositionRenderer.setPreferredDecodeBackend(backend);
}

void Renderer::setTransparencyBackground(
    TransparencyBackgroundMode mode,
    float r,
    float g,
    float b)
{
    m_presentation.setTransparencyBackground(mode, r, g, b);
    requestOverlayRender();
}

void Renderer::requestCompositionRender()
{
    m_contentDirty = true;
}

void Renderer::requestOverlayRender()
{
    m_brushInput.markOverlayDirty();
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

    const PaintLayerRuntime* active_canvas =
        m_projectSession.m_rasterLayerRuntimes.active(
            m_projectSession.m_projectDocument);
    const bool bypass_cache_for_live_edit =
        active_canvas &&
        (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());
    if (!m_projectSession.hydrateCompositionFramePayloads(
            active_composition->id,
            active_composition->active_frame,
            bypass_cache_for_live_edit ? RasterProxyLevel::Full : m_viewportProxyLevel)) {
        ENGINE_LOG_ERROR(
            "Renderer::renderActiveCompositionFrame - failed to hydrate visible raster payloads");
        return false;
    }

    m_frameCache.beginFrameTick();
    const RasterLayerRuntimeLookup lookup = m_projectSession.m_rasterLayerRuntimes.lookup();
    const FrameTime render_frame = active_composition->active_frame;
    const bool force_full_render = debug_force_render_enabled();

    const std::uint32_t quality_tier =
        raster_proxy_quality_tier(
            bypass_cache_for_live_edit ? RasterProxyLevel::Full : m_viewportProxyLevel);
    std::uint64_t frame_budget_us = 0u;
    activeCompositionFrameIntervalUs(&frame_budget_us);
    m_compositionRenderer.setEffectResultSessionIdentity(
        m_projectSession.payloadSessionIdentity());

    CompositionRenderRequest request;
    request.document = &m_projectSession.m_projectDocument;
    request.composition_id = m_projectSession.m_projectDocument.active_composition_id;
    request.frame = render_frame;
    request.runtime_lookup = &lookup;
    request.quality_tier = quality_tier;
    request.frame_budget_us = frame_budget_us;
    if (!bypass_cache_for_live_edit &&
        m_previewPlaybackActive &&
        m_previewFrameDropAllowed) {
        int preview_width = 0;
        int preview_height = 0;
        if (resolveResponsivePreviewTarget(
                *active_composition,
                &preview_width,
                &preview_height)) {
            request.responsive_preview = true;
            request.preview_target_width =
                static_cast<std::uint32_t>(preview_width);
            request.preview_target_height =
                static_cast<std::uint32_t>(preview_height);
        }
    }

    if (force_full_render || bypass_cache_for_live_edit) {
        if (bypass_cache_for_live_edit) {
            m_frameCache.noteLiveEditBypass();
        }
        if (!m_compositionRenderer.renderWithCache(nullptr, request)) {
            ENGINE_LOG_ERROR(
                "Renderer::renderActiveCompositionFrame - live composition render failed");
            return false;
        }
    } else {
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
    logFrameCacheDiagnosticsIfNeeded();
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

void Renderer::logFrameCacheDiagnosticsIfNeeded()
{
    if (!render_debug_enabled()) {
        return;
    }
    const FrameCacheStats& stats = m_frameCache.stats();
    const bool frame_cache_changed =
        frame_cache_stats_changed(m_lastLoggedFrameCacheStats, stats);

    const RendererProjectSessionMemoryStats session_stats =
        m_projectSession.memoryStats();
    const bool residency_changed = residency_stats_changed(
            m_lastLoggedResidencyStats,
            session_stats.residency);
    if (frame_cache_changed) {
        ENGINE_LOG(
            "[render.debug] frame_cache hits=%llu misses=%llu stores=%llu invalidations=%llu "
            "evictions=%llu bytes=%llu peak_bytes=%llu evicted_bytes=%llu "
            "live_edit_bypasses=%llu admission_attempts=%llu admission_accepts=%llu "
            "admission_rejections=%llu",
            static_cast<unsigned long long>(stats.hits),
            static_cast<unsigned long long>(stats.misses),
            static_cast<unsigned long long>(stats.stores),
            static_cast<unsigned long long>(stats.invalidations),
            static_cast<unsigned long long>(stats.evictions),
            static_cast<unsigned long long>(stats.current_bytes),
            static_cast<unsigned long long>(stats.peak_bytes),
            static_cast<unsigned long long>(stats.evicted_bytes),
            static_cast<unsigned long long>(stats.live_edit_bypasses),
            static_cast<unsigned long long>(stats.admission_attempts),
            static_cast<unsigned long long>(stats.admission_accepts),
            static_cast<unsigned long long>(stats.admission_rejections));
        m_lastLoggedFrameCacheStats = stats;
    }
    if (residency_changed) {
        ENGINE_LOG(
            "[render.debug] residency workspaces=%u workspace_bytes=%llu "
            "full_res_tiles=%u full_res_bytes=%llu proxy_tiles=%u proxy_bytes=%llu",
            session_stats.residency.active_workspaces,
            static_cast<unsigned long long>(
                session_stats.residency.active_workspace_bytes),
            session_stats.residency.resident_full_res_tiles,
            static_cast<unsigned long long>(
                session_stats.residency.resident_full_res_bytes),
            session_stats.residency.resident_proxy_tiles,
            static_cast<unsigned long long>(
                session_stats.residency.resident_proxy_bytes));
        m_lastLoggedResidencyStats = session_stats.residency;
    }
    if (payload_store_stats_changed(
            m_lastLoggedPayloadStoreStats,
            session_stats.payload_store)) {
        ENGINE_LOG(
            "[render.debug] payload_store payload_reads=%llu payload_writes=%llu "
            "proxy_reads=%llu proxy_writes=%llu bytes_read=%llu bytes_written=%llu "
            "bytes_before_read=%llu bytes_before_written=%llu "
            "bytes_compressed_read=%llu bytes_compressed_written=%llu",
            static_cast<unsigned long long>(
                session_stats.payload_store.payload_read_ops),
            static_cast<unsigned long long>(
                session_stats.payload_store.payload_write_ops),
            static_cast<unsigned long long>(
                session_stats.payload_store.proxy_read_ops),
            static_cast<unsigned long long>(
                session_stats.payload_store.proxy_write_ops),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_read),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_written),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_before_shuffle_read),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_before_shuffle_written),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_after_compression_read),
            static_cast<unsigned long long>(
                session_stats.payload_store.bytes_after_compression_written));
        m_lastLoggedPayloadStoreStats = session_stats.payload_store;
    }

    const EffectResultStoreStats effect_stats =
        m_compositionRenderer.effectResultStore().stats();
    if (effect_store_stats_changed(
            m_lastLoggedEffectResultStoreStats,
            effect_stats)) {
        ENGINE_LOG(
            "[render.debug] effect_store hits=%llu misses=%llu load_failures=%llu "
            "stores=%llu store_failures=%llu trim_deletions=%llu budget_rejections=%llu "
            "bytes_read=%llu bytes_written=%llu uncompressed_read=%llu "
            "uncompressed_written=%llu current_bytes=%llu peak_bytes=%llu",
            static_cast<unsigned long long>(effect_stats.load_hits),
            static_cast<unsigned long long>(effect_stats.load_misses),
            static_cast<unsigned long long>(effect_stats.load_failures),
            static_cast<unsigned long long>(effect_stats.store_writes),
            static_cast<unsigned long long>(effect_stats.store_failures),
            static_cast<unsigned long long>(effect_stats.trim_deletions),
            static_cast<unsigned long long>(effect_stats.budget_rejections),
            static_cast<unsigned long long>(effect_stats.bytes_read),
            static_cast<unsigned long long>(effect_stats.bytes_written),
            static_cast<unsigned long long>(effect_stats.uncompressed_bytes_read),
            static_cast<unsigned long long>(effect_stats.uncompressed_bytes_written),
            static_cast<unsigned long long>(effect_stats.current_bytes),
            static_cast<unsigned long long>(effect_stats.peak_bytes));
        m_lastLoggedEffectResultStoreStats = effect_stats;
    }
}

bool Renderer::resolveResponsivePreviewTarget(
    const Composition& composition,
    int* out_width,
    int* out_height) const
{
    auto trace_reject = [&](const char* reason) {
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] responsive_preview reject reason=%s comp=%ux%u output=%dx%d",
                reason ? reason : "unknown",
                composition.width,
                composition.height,
                presentationOutputWidth(),
                presentationOutputHeight());
        }
        return false;
    };
    if (!out_width || !out_height ||
        composition.width == 0u || composition.height == 0u) {
        return trace_reject("invalid_args_or_composition");
    }
    const int output_width = presentationOutputWidth();
    const int output_height = presentationOutputHeight();
    if (output_width <= 0 || output_height <= 0) {
        return trace_reject("invalid_output");
    }
    const PresentOutputRect present_rect = resolvePresentOutputRect();
    if (!present_rect.isValid()) {
        return trace_reject("invalid_present_rect");
    }
    // The current responsive path renders a scaled full-composition source.
    // Zoom-in destinations larger than the viewport need a visible-crop source
    // path to avoid losing too much detail, so leave those on the full-res path.
    if (present_rect.width > output_width ||
        present_rect.height > output_height) {
        return trace_reject("zoomed_in_or_cropped");
    }

    const double scale_x =
        static_cast<double>(present_rect.width) /
        static_cast<double>(composition.width);
    const double scale_y =
        static_cast<double>(present_rect.height) /
        static_cast<double>(composition.height);
    const double scale = std::min({1.0, scale_x, scale_y});
    if (!std::isfinite(scale) || scale <= 0.0 || scale >= 0.995) {
        return trace_reject("scale_not_reduced");
    }

    const int target_width = std::clamp(
        static_cast<int>(std::lround(static_cast<double>(composition.width) * scale)),
        1,
        static_cast<int>(composition.width));
    const int target_height = std::clamp(
        static_cast<int>(std::lround(static_cast<double>(composition.height) * scale)),
        1,
        static_cast<int>(composition.height));
    if (target_width >= static_cast<int>(composition.width) &&
        target_height >= static_cast<int>(composition.height)) {
        return trace_reject("rounded_to_full_res");
    }

    if (playback_trace_enabled()) {
        ENGINE_LOG(
            "[playback.trace] responsive_preview candidate target=%dx%d comp=%ux%u output=%dx%d present_rect=(%d,%d %dx%d) scale=%.4f",
            target_width,
            target_height,
            composition.width,
            composition.height,
            output_width,
            output_height,
            present_rect.left,
            present_rect.bottom,
            present_rect.width,
            present_rect.height,
            scale);
    }
    *out_width = target_width;
    *out_height = target_height;
    return true;
}

bool Renderer::presentCompositionWithOverlay(const Framebuffer* composition_output)
{
    if (composition_output && composition_output->isValid()) {
        const PresentOutputRect present_rect = resolvePresentOutputRect();
        if (!m_presentation.presentComposition(*composition_output, &present_rect)) {
            return false;
        }
    }
    if (!renderViewportOverlayFrame()) {
        return false;
    }
    return true;
}

bool Renderer::readbackOutputPixels(
    void* dst,
    int stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata,
    bool allow_frame_drop)
{
    if (!dst || !m_presentation.outputValid()) {
        return false;
    }
    return out_published_metadata
        ? m_presentation.readPixelsAsync(
              dst,
              stride,
              queued_metadata,
              out_published_metadata,
              allow_frame_drop)
        : m_presentation.readPixels(dst, stride);
}

bool Renderer::renderViewportOverlayFrame()
{
    TransformOverlayContext overlay_context = makeTransformOverlayContext();
    return m_transformOverlayController.renderOverlayFrame(overlay_context);
}

bool Renderer::reloadAllShaders()
{
    ENGINE_LOG("Renderer::reloadAllShaders - reloading all shaders from disk");
    bool ok = true;

    m_compositionRenderer.invalidateEffectRuntimes();
    if (!m_effectExecutor.recreate()) {
        ENGINE_LOG_ERROR("Renderer::reloadAllShaders - EffectExecutor reload failed");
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
