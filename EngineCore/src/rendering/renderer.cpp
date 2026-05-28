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
    namespace {

    constexpr std::uint32_t kBrushStrokeUndoTokenMagic = 0x54534842u; // BSHT
    constexpr std::uint32_t kBrushStrokeUndoTokenVersion = 1u;
    constexpr std::size_t kBrushStrokeUndoTokenSize =
        sizeof(std::uint32_t) * 2u + sizeof(std::uint64_t) * 2u;
    constexpr std::uint32_t kNativeUndoTokenMagic = 0x4f444e55u; // UNDO
    constexpr std::uint32_t kNativeUndoTokenVersion = 1u;
    constexpr std::size_t kNativeUndoTokenSize =
        sizeof(std::uint32_t) * 3u + sizeof(std::uint64_t) * 2u;

    struct UndoSnapshotCaptureMetrics {
        std::uint64_t descriptor_count = 0u;
        std::uint64_t exported_payload_count = 0u;
        std::uint64_t exported_bytes = 0u;
        std::uint64_t elapsed_us = 0u;
    };

    bool undo_transport_debug_enabled() {
        static const bool enabled =
            envTruthy(std::getenv("ANIMATIONAPP_UNDO_DEBUG")) ||
            envTruthy(std::getenv("ANIMATIONAPP_INPUT_DEBUG"));
        return enabled;
    }

    void log_undo_capture_metrics(
        const char* label,
        const UndoSnapshotCaptureMetrics& metrics) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        ENGINE_LOG_BRIDGE(
            "undo_capture label=%s descriptors=%llu exported_payloads=%llu exported_bytes=%llu elapsed_ms=%.3f",
            label ? label : "unknown",
            static_cast<unsigned long long>(metrics.descriptor_count),
            static_cast<unsigned long long>(metrics.exported_payload_count),
            static_cast<unsigned long long>(metrics.exported_bytes),
            static_cast<double>(metrics.elapsed_us) / 1000.0);
    }

    void log_undo_token_metrics(
        const char* label,
        std::size_t token_bytes,
        const UndoSnapshotCaptureMetrics* before_metrics,
        const UndoSnapshotCaptureMetrics* after_metrics) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        const auto before_exports = before_metrics
            ? static_cast<unsigned long long>(before_metrics->exported_payload_count)
            : 0ull;
        const auto after_exports = after_metrics
            ? static_cast<unsigned long long>(after_metrics->exported_payload_count)
            : 0ull;
        const auto before_bytes = before_metrics
            ? static_cast<unsigned long long>(before_metrics->exported_bytes)
            : 0ull;
        const auto after_bytes = after_metrics
            ? static_cast<unsigned long long>(after_metrics->exported_bytes)
            : 0ull;
        ENGINE_LOG_BRIDGE(
            "undo_token label=%s token_bytes=%llu before_exported_payloads=%llu before_exported_bytes=%llu after_exported_payloads=%llu after_exported_bytes=%llu",
            label ? label : "unknown",
            static_cast<unsigned long long>(token_bytes),
            before_exports,
            before_bytes,
            after_exports,
            after_bytes);
    }

    void log_structural_cel_zero_export(
        const char* label,
        bool success) {
        if (!undo_transport_debug_enabled()) {
            return;
        }
        ENGINE_LOG_BRIDGE(
            "structural_cel_command label=%s success=%d exported_payloads=0 exported_bytes=0",
            label ? label : "unknown",
            success ? 1 : 0);
    }

    void write_u32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    void write_u64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    }

    ViewportZoomMode to_viewport_zoom_mode(std::uint32_t mode) {
        switch (mode) {
            case ENGINE_VIEWPORT_ZOOM_MODE_MANUAL:
                return ViewportZoomMode::Manual;
            case ENGINE_VIEWPORT_ZOOM_MODE_FIT:
            default:
                return ViewportZoomMode::Fit;
        }
    }

    std::uint32_t to_engine_viewport_zoom_mode(ViewportZoomMode mode) {
        switch (mode) {
            case ViewportZoomMode::Manual:
                return static_cast<std::uint32_t>(ENGINE_VIEWPORT_ZOOM_MODE_MANUAL);
            case ViewportZoomMode::Fit:
            default:
                return static_cast<std::uint32_t>(ENGINE_VIEWPORT_ZOOM_MODE_FIT);
        }
    }

    bool read_u32(
        const std::vector<std::uint8_t>& bytes,
        std::size_t offset,
        std::uint32_t* out_value) {
        if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
            return false;
        }
        std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
        return true;
    }

    bool read_u64(
        const std::vector<std::uint8_t>& bytes,
        std::size_t offset,
        std::uint64_t* out_value) {
        if (!out_value || bytes.size() < offset + sizeof(*out_value)) {
            return false;
        }
        std::memcpy(out_value, bytes.data() + offset, sizeof(*out_value));
        return true;
    }

    bool encode_brush_stroke_token(
        std::uint64_t id,
        std::uint64_t generation,
        std::vector<std::uint8_t>* out_payload) {
        if (!out_payload || id == 0u || generation == 0u) {
            return false;
        }
        out_payload->assign(kBrushStrokeUndoTokenSize, 0u);
        write_u32(*out_payload, 0u, kBrushStrokeUndoTokenMagic);
        write_u32(*out_payload, 4u, kBrushStrokeUndoTokenVersion);
        write_u64(*out_payload, 8u, id);
        write_u64(*out_payload, 16u, generation);
        return true;
    }

    bool decode_brush_stroke_token(
        const std::vector<std::uint8_t>& payload,
        std::uint64_t* out_id,
        std::uint64_t* out_generation) {
        if (!out_id || !out_generation || payload.size() != kBrushStrokeUndoTokenSize) {
            return false;
        }
        std::uint32_t magic = 0u;
        std::uint32_t version = 0u;
        if (!read_u32(payload, 0u, &magic) ||
            !read_u32(payload, 4u, &version) ||
            !read_u64(payload, 8u, out_id) ||
            !read_u64(payload, 16u, out_generation)) {
            return false;
        }
        return magic == kBrushStrokeUndoTokenMagic &&
               version == kBrushStrokeUndoTokenVersion &&
               *out_id != 0u &&
               *out_generation != 0u;
    }

    bool encode_native_undo_token(
        NativeUndoEntryKind kind,
        std::uint64_t id,
        std::uint64_t generation,
        std::vector<std::uint8_t>* out_payload) {
        if (!out_payload || id == 0u || generation == 0u) {
            return false;
        }
        out_payload->assign(kNativeUndoTokenSize, 0u);
        write_u32(*out_payload, 0u, kNativeUndoTokenMagic);
        write_u32(*out_payload, 4u, kNativeUndoTokenVersion);
        write_u32(*out_payload, 8u, static_cast<std::uint32_t>(kind));
        write_u64(*out_payload, 12u, id);
        write_u64(*out_payload, 20u, generation);
        return true;
    }

    bool decode_native_undo_token(
        const std::vector<std::uint8_t>& payload,
        NativeUndoEntryKind* out_kind,
        std::uint64_t* out_id,
        std::uint64_t* out_generation) {
        if (!out_kind || !out_id || !out_generation ||
            payload.size() != kNativeUndoTokenSize) {
            return false;
        }
        std::uint32_t magic = 0u;
        std::uint32_t version = 0u;
        std::uint32_t raw_kind = 0u;
        if (!read_u32(payload, 0u, &magic) ||
            !read_u32(payload, 4u, &version) ||
            !read_u32(payload, 8u, &raw_kind) ||
            !read_u64(payload, 12u, out_id) ||
            !read_u64(payload, 20u, out_generation)) {
            return false;
        }
        if (magic != kNativeUndoTokenMagic ||
            version != kNativeUndoTokenVersion ||
            *out_id == 0u ||
            *out_generation == 0u) {
            return false;
        }
        switch (static_cast<NativeUndoEntryKind>(raw_kind)) {
            case NativeUndoEntryKind::StructuralTimeline:
                *out_kind = NativeUndoEntryKind::StructuralTimeline;
                return true;
            case NativeUndoEntryKind::PixelRuntime:
                *out_kind = NativeUndoEntryKind::PixelRuntime;
                return true;
            default:
                return false;
        }
    }

    bool collect_added_payload_descriptors(
        const ProjectDocument& before_document,
        const ProjectDocument& after_document,
        std::vector<RasterPayloadDescriptor>* out_descriptors) {
        if (!out_descriptors) {
            return false;
        }
        std::vector<RasterPayloadDescriptor> before_descriptors;
        std::vector<RasterPayloadDescriptor> after_descriptors;
        if (!collect_raster_payload_descriptors(before_document, &before_descriptors) ||
            !collect_raster_payload_descriptors(after_document, &after_descriptors)) {
            return false;
        }
        std::unordered_set<DrawingId> before_ids;
        before_ids.reserve(before_descriptors.size());
        for (const RasterPayloadDescriptor& descriptor : before_descriptors) {
            before_ids.insert(descriptor.drawing_id);
        }
        out_descriptors->clear();
        for (const RasterPayloadDescriptor& descriptor : after_descriptors) {
            if (before_ids.find(descriptor.drawing_id) == before_ids.end()) {
                out_descriptors->push_back(descriptor);
            }
        }
        return true;
    }

    bool capture_runtime_payload_pixels(
        const RasterLayerRuntimeTable& runtimes,
        const std::vector<RasterPayloadDescriptor>& descriptors,
        std::vector<NativeUndoPayloadPixels>* out_payloads,
        UndoSnapshotCaptureMetrics* out_metrics) {
        if (!out_payloads) {
            return false;
        }
        UndoSnapshotCaptureMetrics metrics;
        metrics.descriptor_count = static_cast<std::uint64_t>(descriptors.size());
        out_payloads->clear();
        out_payloads->reserve(descriptors.size());
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                return false;
            }
            const RasterLayerRuntimeState* runtime =
                runtimes.findByDrawingId(descriptor.drawing_id);
            if (!runtime) {
                return false;
            }
            NativeUndoPayloadPixels payload;
            payload.descriptor = descriptor;
            if (!export_raster_runtime_srgb_rgba8(*runtime, &payload.pixels)) {
                return false;
            }
            metrics.exported_payload_count += 1u;
            metrics.exported_bytes +=
                static_cast<std::uint64_t>(payload.pixels.size());
            out_payloads->push_back(std::move(payload));
        }
        if (out_metrics) {
            *out_metrics = metrics;
        }
        return true;
    }

    bool raster_layer_contains_drawing(
        const RasterLayer& raster,
        DrawingId drawing_id) {
        if (drawing_id == kInvalidDrawingId) {
            return false;
        }
        for (const ExposureSpan& exposure : raster.exposures) {
            if (exposure.drawing_id == drawing_id) {
                return true;
            }
        }
        return false;
    }

    bool validate_brush_stroke_target(
        ProjectDocument& document,
        const BrushStrokeHistoryEntry& entry,
        Composition** out_composition,
        Layer** out_layer) {
        if (!out_composition || !out_layer) {
            return false;
        }
        *out_composition = nullptr;
        *out_layer = nullptr;
        Composition* composition =
            find_composition_by_id(document, entry.composition_id);
        Layer* layer = composition
            ? find_layer_by_id(*composition, entry.layer_id)
            : nullptr;
        const RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, entry.layer_id)
            : nullptr;
        if (!composition || !layer || !raster ||
            !raster_layer_contains_drawing(*raster, entry.drawing_id) ||
            raster->width != entry.layer_width ||
            raster->height != entry.layer_height) {
            return false;
        }
        *out_composition = composition;
        *out_layer = layer;
        return true;
    }

    bool apply_brush_stroke_history_entry(
        RasterLayerRuntimeState& state,
        const BrushStrokeHistoryEntry& entry,
        bool restore_after) {
        if (!state.tiled_runtime) {
            return false;
        }
        for (const PaintStrokeTileChange& tile : entry.tiles) {
            const bool present = restore_after ? tile.after_present : tile.before_present;
            const Framebuffer* source = restore_after
                ? (tile.after_present ? &tile.after_framebuffer : nullptr)
                : (tile.before_present ? &tile.before_framebuffer : nullptr);
            if (present && (!source || !source->isValid())) {
                return false;
            }
            if (!state.tiled_runtime->restoreTileFromFramebuffer(tile.coord, source)) {
                return false;
            }
        }
        return sync_paint_workspace_from_tiled_runtime(state);
    }

    }  // namespace

    ThumbnailAlphaBounds padded_alpha_bounds(
        const ThumbnailAlphaBounds& bounds,
        int width,
        int height)
    {
        if (!bounds.has_pixels) {
            return ThumbnailAlphaBounds{
                0,
                0,
                std::max(1, width),
                std::max(1, height),
                false,
            };
        }

        const int painted_width = bounds.max_x_exclusive - bounds.min_x;
        const int painted_height = bounds.max_y_exclusive - bounds.min_y;
        const int padding = std::max(
            2,
            static_cast<int>(std::round(
                static_cast<double>(std::max(painted_width, painted_height)) * 0.08)));
        const int min_x = std::max(0, bounds.min_x - padding);
        const int min_y = std::max(0, bounds.min_y - padding);
        const int max_x = std::min(width, bounds.max_x_exclusive + padding);
        const int max_y = std::min(height, bounds.max_y_exclusive + padding);
        return ThumbnailAlphaBounds{min_x, min_y, max_x, max_y, true};
    }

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
        m_rasterLayerRuntimes.shutdown();
        m_viewportOverlay.shutdown();

        IconLib::Shutdown();

        m_compositionRenderer.shutdown();
        m_frameCache.shutdown();
        m_thumbnailBoundsReduceShader.destroy();
        m_thumbnailBoundsInitShader.destroy();
        m_thumbnailShader.destroy();
        m_thumbnailTriangle.shutdown();
        m_thumbnailFBO.destroy();
        m_thumbnailSourceFBO.destroy();
        for (Framebuffer& bounds_fbo : m_thumbnailBoundsFBOs) {
            bounds_fbo.destroy();
        }
        m_thumbnailBoundsFBOs.clear();
        m_thumbnailCanvasUniform = -1;
        m_thumbnailCropMinUniform = -1;
        m_thumbnailCropMaxUniform = -1;
        m_thumbnailSourceSizeUniform = -1;
        m_thumbnailBoundsInitCanvasUniform = -1;
        m_thumbnailBoundsInitSourceSizeUniform = -1;
        m_thumbnailBoundsReduceSourceUniform = -1;
        m_thumbnailBoundsReduceSourceSizeUniform = -1;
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
                "renderer_drawing=%d pen_down=%d content_dirty=%d camera_dirty=%d canvas=%dx%d canvas_drawing=%d display_tex=%u",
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
                m_contentDirty ? 1 : 0,
                m_cameraDirty ? 1 : 0,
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
                        m_rasterLayerRuntimes.activeState(m_projectDocument)) {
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

        const bool content_dirty =
            force_present || m_contentDirty || paint_update.painted;
        const bool camera_dirty = m_cameraDirty;
        const bool should_present =
            content_dirty || camera_dirty || m_overlayDirty;
        if (!should_present) {
            if (render_debug_enabled()) {
                ENGINE_LOG(
                    "[render.debug] Renderer::render skipped present no output change "
                    "force=%d content_dirty=%d camera_dirty=%d stroke_input_dirty=%d paint_painted=%d",
                    force_present ? 1 : 0,
                    m_contentDirty ? 1 : 0,
                    m_cameraDirty ? 1 : 0,
                    m_strokeInputDirty ? 1 : 0,
                    paint_update.painted ? 1 : 0);
            }
            m_strokeInputDirty = false;
            m_overlayDirty = false;
            Framebuffer::bindDefault();
            return RenderFrameResult::kUnchanged;
        }

        if (!content_dirty && !camera_dirty && m_overlayDirty) {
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
            m_strokeInputDirty = false;
            m_overlayDirty = false;
            Framebuffer::bindDefault();
            render_debug_log_gl_errors("Renderer::render overlay-only-publish end");
            return RenderFrameResult::kOverlayOnlyPublished;
        }

        if (!renderActiveCompositionFrame()) {
            ENGINE_LOG_ERROR("Renderer::render - failed to render active composition");
            Framebuffer::bindDefault();
            return RenderFrameResult::kFailed;
        }
        m_contentDirty = false;
        m_cameraDirty = false;
        m_strokeInputDirty = false;
        m_overlayDirty = false;

        // Restore default FBO — platform plugin owns swap/present.
        Framebuffer::bindDefault();
        render_debug_log_gl_errors("Renderer::render end");
        if (!content_dirty && camera_dirty) {
            return RenderFrameResult::kCameraOnlyPublished;
        }
        return RenderFrameResult::kPublished;
    }

    bool Renderer::hasActiveProject() const
    {
        return m_hasActiveProject;
    }

    std::uint32_t Renderer::activeCompositionId() const
    {
        return m_projectDocument.active_composition_id;
    }

    std::int64_t Renderer::activeFrameIndex() const
    {
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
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
        m_rasterLayerRuntimes.backupAndReleaseGpuResourcesForContextLoss();

        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
        m_renderFBO.destroy();
        m_activeLayerUnderlayFBO.destroy();
        m_readbackBuffer = ReadbackBuffer{};
        m_compositionRenderer.shutdown();
        ENGINE_LOG("Renderer::onContextLost - frame cache GPU targets invalidated");
        m_frameCache.shutdown();
        m_brushToolState.releaseGpuResourcesForContextLoss();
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
        if (!m_brushToolState.reloadResources()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - brush tool resources reload failed");
        }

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
        if (context.viewport_width == 0u ||
            context.viewport_height == 0u ||
            context.composition_width == 0u ||
            context.composition_height == 0u ||
            !std::isfinite(context.device_pixel_ratio) ||
            context.device_pixel_ratio <= 0.0f) {
            return false;
        }

        const ViewportSizeD next_viewport_size{
            static_cast<double>(context.viewport_width),
            static_cast<double>(context.viewport_height)};
        const ViewportSizeD next_composition_size{
            static_cast<double>(context.composition_width),
            static_cast<double>(context.composition_height)};
        const double next_device_pixel_ratio =
            static_cast<double>(context.device_pixel_ratio);
        const bool changed =
            !m_hasViewportCameraState ||
            m_cameraViewportSize.width != next_viewport_size.width ||
            m_cameraViewportSize.height != next_viewport_size.height ||
            m_cameraCompositionSize.width != next_composition_size.width ||
            m_cameraCompositionSize.height != next_composition_size.height ||
            m_cameraDevicePixelRatio != next_device_pixel_ratio;

        m_cameraViewportSize = next_viewport_size;
        m_cameraCompositionSize = next_composition_size;
        m_cameraDevicePixelRatio = next_device_pixel_ratio;
        if (!m_hasViewportCameraState) {
            m_cameraTransform = ViewportTransformState{};
            m_hasViewportCameraState = true;
        }
        if (changed) {
            m_cameraDirty = true;
        }
        return true;
    }

    bool Renderer::setViewportCameraState(const EngineViewportCameraState& state)
    {
        m_cameraViewportSize = ViewportSizeD{
            static_cast<double>(state.viewport_width),
            static_cast<double>(state.viewport_height)};
        m_cameraCompositionSize = ViewportSizeD{
            static_cast<double>(state.composition_width),
            static_cast<double>(state.composition_height)};
        m_cameraTransform.zoom_mode = to_viewport_zoom_mode(state.zoom_mode);
        m_cameraTransform.manual_scale = static_cast<double>(state.manual_scale);
        m_cameraTransform.pan = ViewportVec2{
            static_cast<double>(state.pan_x),
            static_cast<double>(state.pan_y)};
        m_cameraDevicePixelRatio = static_cast<double>(state.device_pixel_ratio);
        m_hasViewportCameraState = true;
        m_cameraDirty = true;
        return true;
    }

    bool Renderer::panViewportByOutput(double output_dx, double output_dy)
    {
        if (!m_hasViewportCameraState ||
            !std::isfinite(output_dx) ||
            !std::isfinite(output_dy)) {
            return false;
        }
        if (output_dx == 0.0 && output_dy == 0.0) {
            return true;
        }

        int output_width = m_viewportWidth;
        int output_height = m_viewportHeight;
        if (m_renderFBO.isValid()) {
            output_width = m_renderFBO.getWidth();
            output_height = m_renderFBO.getHeight();
        }
        if (output_width <= 0 ||
            output_height <= 0 ||
            !std::isfinite(m_cameraDevicePixelRatio) ||
            m_cameraDevicePixelRatio <= 0.0 ||
            m_cameraViewportSize.width <= 0.0 ||
            m_cameraViewportSize.height <= 0.0) {
            return false;
        }

        const double expected_output_width =
            m_cameraViewportSize.width * m_cameraDevicePixelRatio;
        const double expected_output_height =
            m_cameraViewportSize.height * m_cameraDevicePixelRatio;
        if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
            return false;
        }
        const double output_scale_x =
            static_cast<double>(output_width) / expected_output_width;
        const double output_scale_y =
            static_cast<double>(output_height) / expected_output_height;
        if (!std::isfinite(output_scale_x) ||
            !std::isfinite(output_scale_y) ||
            output_scale_x <= 0.0 ||
            output_scale_y <= 0.0) {
            return false;
        }

        const ViewportVec2 viewport_delta{
            output_dx / (m_cameraDevicePixelRatio * output_scale_x),
            output_dy / (m_cameraDevicePixelRatio * output_scale_y)};
        const bool changed = pan_viewport_by(
            viewport_delta,
            m_cameraViewportSize,
            m_cameraCompositionSize,
            &m_cameraTransform);
        if (changed) {
            m_cameraDirty = true;
        }
        return true;
    }

    bool Renderer::zoomViewportAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor)
    {
        if (!m_hasViewportCameraState ||
            !std::isfinite(anchor_output_x) ||
            !std::isfinite(anchor_output_y) ||
            !std::isfinite(zoom_factor)) {
            return false;
        }

        int output_width = m_viewportWidth;
        int output_height = m_viewportHeight;
        if (m_renderFBO.isValid()) {
            output_width = m_renderFBO.getWidth();
            output_height = m_renderFBO.getHeight();
        }
        if (output_width <= 0 ||
            output_height <= 0 ||
            !std::isfinite(m_cameraDevicePixelRatio) ||
            m_cameraDevicePixelRatio <= 0.0 ||
            m_cameraViewportSize.width <= 0.0 ||
            m_cameraViewportSize.height <= 0.0) {
            return false;
        }

        const double expected_output_width =
            m_cameraViewportSize.width * m_cameraDevicePixelRatio;
        const double expected_output_height =
            m_cameraViewportSize.height * m_cameraDevicePixelRatio;
        if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
            return false;
        }
        const double output_scale_x =
            static_cast<double>(output_width) / expected_output_width;
        const double output_scale_y =
            static_cast<double>(output_height) / expected_output_height;
        if (!std::isfinite(output_scale_x) ||
            !std::isfinite(output_scale_y) ||
            output_scale_x <= 0.0 ||
            output_scale_y <= 0.0) {
            return false;
        }

        const ViewportVec2 viewport_anchor{
            anchor_output_x / (m_cameraDevicePixelRatio * output_scale_x),
            anchor_output_y / (m_cameraDevicePixelRatio * output_scale_y)};
        const ZoomConfig config{};
        const ZoomAtResult result = zoom_viewport_at(
            viewport_anchor,
            m_cameraViewportSize,
            m_cameraCompositionSize,
            zoom_factor,
            config,
            &m_cameraTransform);
        if (result == ZoomAtResult::NoChange) {
            return true;
        }
        m_cameraDirty = true;
        return true;
    }

    bool Renderer::resetViewportCamera()
    {
        if (!m_hasViewportCameraState) {
            return false;
        }
        const bool unchanged =
            m_cameraTransform.zoom_mode == ViewportZoomMode::Fit &&
            m_cameraTransform.manual_scale == 1.0 &&
            m_cameraTransform.pan.x == 0.0 &&
            m_cameraTransform.pan.y == 0.0;
        if (unchanged) {
            return true;
        }
        m_cameraTransform = ViewportTransformState{};
        m_cameraDirty = true;
        return true;
    }

    bool Renderer::setViewportActualSize()
    {
        if (!m_hasViewportCameraState) {
            return false;
        }
        const bool unchanged =
            m_cameraTransform.zoom_mode == ViewportZoomMode::Manual &&
            m_cameraTransform.manual_scale == 1.0 &&
            m_cameraTransform.pan.x == 0.0 &&
            m_cameraTransform.pan.y == 0.0;
        if (unchanged) {
            return true;
        }
        m_cameraTransform.zoom_mode = ViewportZoomMode::Manual;
        m_cameraTransform.manual_scale = 1.0;
        m_cameraTransform.pan = ViewportVec2{};
        m_cameraDirty = true;
        return true;
    }

    bool Renderer::getViewportCameraSnapshot(
        EngineViewportCameraSnapshot* out_snapshot) const
    {
        if (!out_snapshot) {
            return false;
        }

        *out_snapshot = engine_viewport_camera_snapshot_defaults_v1();
        if (!m_hasViewportCameraState) {
            return true;
        }

        out_snapshot->valid = 1u;
        out_snapshot->viewport_width =
            static_cast<std::uint32_t>(m_cameraViewportSize.width);
        out_snapshot->viewport_height =
            static_cast<std::uint32_t>(m_cameraViewportSize.height);
        out_snapshot->composition_width =
            static_cast<std::uint32_t>(m_cameraCompositionSize.width);
        out_snapshot->composition_height =
            static_cast<std::uint32_t>(m_cameraCompositionSize.height);
        out_snapshot->zoom_mode =
            to_engine_viewport_zoom_mode(m_cameraTransform.zoom_mode);
        out_snapshot->manual_scale =
            static_cast<float>(m_cameraTransform.manual_scale);
        out_snapshot->pan_x = static_cast<float>(m_cameraTransform.pan.x);
        out_snapshot->pan_y = static_cast<float>(m_cameraTransform.pan.y);
        out_snapshot->device_pixel_ratio =
            static_cast<float>(m_cameraDevicePixelRatio);

        const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
            m_cameraViewportSize,
            m_cameraCompositionSize,
            m_cameraTransform);
        out_snapshot->fit_scale = static_cast<float>(metrics.fit_scale);
        out_snapshot->display_scale = static_cast<float>(metrics.display_scale);
        out_snapshot->canvas_left = static_cast<float>(metrics.canvas_rect.left);
        out_snapshot->canvas_top = static_cast<float>(metrics.canvas_rect.top);
        out_snapshot->canvas_width = static_cast<float>(metrics.canvas_rect.width);
        out_snapshot->canvas_height =
            static_cast<float>(metrics.canvas_rect.height);

        const NativePresentationSize presentation =
            compute_native_presentation_size(
                m_cameraViewportSize,
                m_cameraDevicePixelRatio);
        out_snapshot->presentation_width =
            static_cast<std::uint32_t>(presentation.width);
        out_snapshot->presentation_height =
            static_cast<std::uint32_t>(presentation.height);
        return true;
    }

    PresentOutputRect Renderer::resolvePresentOutputRect(
        int output_width,
        int output_height) const
    {
        PresentOutputRect rect{
            0,
            0,
            output_width,
            output_height,
        };
        if (!m_hasViewportCameraState ||
            output_width <= 0 ||
            output_height <= 0 ||
            !std::isfinite(m_cameraDevicePixelRatio) ||
            m_cameraDevicePixelRatio <= 0.0 ||
            m_cameraViewportSize.width <= 0.0 ||
            m_cameraViewportSize.height <= 0.0 ||
            m_cameraCompositionSize.width <= 0.0 ||
            m_cameraCompositionSize.height <= 0.0) {
            return rect;
        }

        const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
            m_cameraViewportSize,
            m_cameraCompositionSize,
            m_cameraTransform);
        if (metrics.canvas_rect.is_empty()) {
            return rect;
        }

        const double expected_output_width =
            m_cameraViewportSize.width * m_cameraDevicePixelRatio;
        const double expected_output_height =
            m_cameraViewportSize.height * m_cameraDevicePixelRatio;
        const double output_scale_x =
            expected_output_width > 0.0
                ? static_cast<double>(output_width) / expected_output_width
                : 1.0;
        const double output_scale_y =
            expected_output_height > 0.0
                ? static_cast<double>(output_height) / expected_output_height
                : 1.0;

        if (!std::isfinite(output_scale_x) ||
            !std::isfinite(output_scale_y) ||
            output_scale_x <= 0.0 ||
            output_scale_y <= 0.0) {
            return rect;
        }

        const auto snap_output_x = [&](double logical_x) -> int {
            const double output_x =
                logical_x * m_cameraDevicePixelRatio * output_scale_x;
            return static_cast<int>(std::llround(output_x));
        };
        const auto snap_output_y = [&](double logical_y) -> int {
            const double output_y =
                logical_y * m_cameraDevicePixelRatio * output_scale_y;
            return static_cast<int>(std::llround(output_y));
        };

        const int left_px = snap_output_x(metrics.canvas_rect.left);
        const int right_px =
            snap_output_x(metrics.canvas_rect.left + metrics.canvas_rect.width);
        const int top_px = snap_output_y(metrics.canvas_rect.top);
        const int bottom_px =
            snap_output_y(metrics.canvas_rect.top + metrics.canvas_rect.height);

        const int width_px = right_px - left_px;
        const int height_px = bottom_px - top_px;
        if (width_px <= 0 || height_px <= 0) {
            return rect;
        }

        rect.left = left_px;
        rect.bottom = output_height - bottom_px;
        rect.width = width_px;
        rect.height = height_px;
        return rect;
    }

    bool Renderer::mapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const
    {
        if (!out_composition_event) {
            return false;
        }
        if (!m_hasViewportCameraState ||
            !std::isfinite(m_cameraDevicePixelRatio) ||
            m_cameraDevicePixelRatio <= 0.0 ||
            !std::isfinite(output_event.x) ||
            !std::isfinite(output_event.y)) {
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

        ViewportVec2 composition_point = {};
        if (!map_output_to_composition(
                ViewportVec2{
                    static_cast<double>(output_event.x),
                    static_cast<double>(output_event.y)},
                ViewportSizeD{
                    static_cast<double>(output_width),
                    static_cast<double>(output_height)},
                m_cameraViewportSize,
                m_cameraCompositionSize,
                m_cameraTransform,
                m_cameraDevicePixelRatio,
                require_inside,
                clamp_to_bounds,
                &composition_point)) {
            return false;
        }

        *out_composition_event = output_event;
        out_composition_event->coordinate_space =
            static_cast<std::uint16_t>(
                ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS);
        out_composition_event->x = static_cast<float>(composition_point.x);
        out_composition_event->y = static_cast<float>(composition_point.y);
        return true;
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
        return m_contentDirty ||
               m_cameraDirty ||
               m_strokeInputDirty ||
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
            m_projectDocument,
            m_projectDocument.active_composition_id);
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

    void Renderer::clearBrushStrokeHistory()
    {
        std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
        m_brushStrokeHistory.clear();
    }

    void Renderer::clearNativeUndoStore()
    {
        m_nativeUndoEntries.clear();
    }

    bool Renderer::captureStructuralTimelineUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        NativeUndoEntry entry;
        const std::uint64_t entry_id = m_nextNativeUndoEntryId++;
        if (m_nextNativeUndoEntryId == 0u) {
            m_nextNativeUndoEntryId = 1u;
        }
        entry.generation = m_nextNativeUndoEntryGeneration++;
        if (m_nextNativeUndoEntryGeneration == 0u) {
            m_nextNativeUndoEntryGeneration = 1u;
        }
        entry.kind = NativeUndoEntryKind::StructuralTimeline;
        entry.before_document = before_document;
        entry.after_document = m_projectDocument;
        if (!encode_native_undo_token(
                entry.kind,
                entry_id,
                entry.generation,
                out_token)) {
            return false;
        }
        m_nativeUndoEntries[entry_id] = std::move(entry);
        const UndoSnapshotCaptureMetrics no_export_metrics{};
        log_undo_token_metrics(
            debug_label,
            out_token->size(),
            &no_export_metrics,
            &no_export_metrics);
        return true;
    }

    bool Renderer::capturePixelRuntimeUndoToken(
        const char* debug_label,
        const ProjectDocument& before_document,
        std::vector<NativeUndoPayloadPixels> after_payloads,
        std::vector<std::uint8_t>* out_token)
    {
        if (!out_token) {
            return false;
        }
        NativeUndoEntry entry;
        const std::uint64_t entry_id = m_nextNativeUndoEntryId++;
        if (m_nextNativeUndoEntryId == 0u) {
            m_nextNativeUndoEntryId = 1u;
        }
        entry.generation = m_nextNativeUndoEntryGeneration++;
        if (m_nextNativeUndoEntryGeneration == 0u) {
            m_nextNativeUndoEntryGeneration = 1u;
        }
        entry.kind = NativeUndoEntryKind::PixelRuntime;
        entry.before_document = before_document;
        entry.after_document = m_projectDocument;
        entry.after_payloads = std::move(after_payloads);
        if (!encode_native_undo_token(
                entry.kind,
                entry_id,
                entry.generation,
                out_token)) {
            return false;
        }
        UndoSnapshotCaptureMetrics after_metrics;
        after_metrics.descriptor_count =
            static_cast<std::uint64_t>(entry.after_payloads.size());
        after_metrics.exported_payload_count = after_metrics.descriptor_count;
        for (const NativeUndoPayloadPixels& payload : entry.after_payloads) {
            after_metrics.exported_bytes +=
                static_cast<std::uint64_t>(payload.pixels.size());
        }
        m_nativeUndoEntries[entry_id] = std::move(entry);
        const UndoSnapshotCaptureMetrics before_metrics{};
        log_undo_token_metrics(
            debug_label,
            out_token->size(),
            &before_metrics,
            &after_metrics);
        return true;
    }

    bool Renderer::applyProjectDocumentForUndo(
        const ProjectDocument& document,
        const std::vector<NativeUndoPayloadPixels>* payloads)
    {
        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_content_dirty = m_contentDirty;

        m_projectDocument = document;

        RasterLayerRuntimeTable restored_runtimes;
        if (!restored_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }
        restored_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        std::vector<RasterPayloadDescriptor> descriptors;
        if (!collect_raster_payload_descriptors(m_projectDocument, &descriptors)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }
        for (const RasterPayloadDescriptor& descriptor : descriptors) {
            if (descriptor.drawing_id == kInvalidDrawingId ||
                descriptor.width == 0u ||
                descriptor.height == 0u) {
                continue;
            }
            if (!restored_runtimes.ensurePayloadRuntime(
                    descriptor.drawing_id,
                    descriptor.width,
                    descriptor.height)) {
                m_projectDocument = std::move(previous_document);
                m_rasterLayerRuntimes = std::move(previous_runtimes);
                m_paintEditSession = std::move(previous_edit_session);
                m_contentDirty = previous_content_dirty;
                return false;
            }
        }
        if (payloads) {
            for (const NativeUndoPayloadPixels& payload : *payloads) {
                if (payload.descriptor.drawing_id == kInvalidDrawingId ||
                    payload.descriptor.width == 0u ||
                    payload.descriptor.height == 0u ||
                    payload.pixels.empty()) {
                    m_projectDocument = std::move(previous_document);
                    m_rasterLayerRuntimes = std::move(previous_runtimes);
                    m_paintEditSession = std::move(previous_edit_session);
                    m_contentDirty = previous_content_dirty;
                    return false;
                }
                RasterLayerRuntimeState* runtime =
                    restored_runtimes.findByDrawingId(payload.descriptor.drawing_id);
                if (!runtime ||
                    !import_raster_runtime_srgb_rgba8(
                        *runtime,
                        payload.pixels.data(),
                        static_cast<int>(payload.descriptor.width),
                        static_cast<int>(payload.descriptor.height),
                        true)) {
                    m_projectDocument = std::move(previous_document);
                    m_rasterLayerRuntimes = std::move(previous_runtimes);
                    m_paintEditSession = std::move(previous_edit_session);
                    m_contentDirty = previous_content_dirty;
                    return false;
                }
            }
        }
        m_rasterLayerRuntimes = std::move(restored_runtimes);
        resetEditPreviewState();
        m_frameCache.invalidateAll();
        requestFrame();
        return true;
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
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!active_composition) {
            return false;
        }

        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] Renderer::renderActiveCompositionFrame output_fbo=%u output_size=%dx%d active_comp=%u active_layer=%u",
                m_renderFBO.getID(),
                m_renderFBO.getWidth(),
                m_renderFBO.getHeight(),
                m_projectDocument.active_composition_id,
                active_composition ? active_composition->active_layer_id : 0u);
        }

        m_frameCache.beginFrameTick();
        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        const FrameTime render_frame = active_composition->active_frame;
        const PaintLayerRuntime* active_canvas = m_rasterLayerRuntimes.active(m_projectDocument);
        const bool bypass_cache_for_live_edit =
            active_canvas &&
            (active_canvas->isDrawing() || active_canvas->needsContinuousRendering());

        if (bypass_cache_for_live_edit) {
            // Live-edit frames must reflect current stroke evolution; render directly.
            if (!m_compositionRenderer.renderComposition(
                    m_projectDocument,
                    m_projectDocument.active_composition_id,
                    render_frame,
                    lookup)) {
                ENGINE_LOG_ERROR("Renderer::renderActiveCompositionFrame - live composition render failed");
                return false;
            }
        } else {
            CompositionRenderRequest request;
            request.document = &m_projectDocument;
            request.composition_id = m_projectDocument.active_composition_id;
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

        DrawingId active_drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(
                m_projectDocument,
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

        if (!m_hasViewportCameraState ||
            !std::isfinite(m_cameraDevicePixelRatio) ||
            m_cameraDevicePixelRatio <= 0.0) {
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

        const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
            m_cameraViewportSize,
            m_cameraCompositionSize,
            m_cameraTransform);
        if (metrics.canvas_rect.is_empty() ||
            composition->width == 0u ||
            composition->height == 0u) {
            return false;
        }

        const double expected_output_width =
            m_cameraViewportSize.width * m_cameraDevicePixelRatio;
        const double expected_output_height =
            m_cameraViewportSize.height * m_cameraDevicePixelRatio;
        if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
            return false;
        }
        const double output_scale_x =
            static_cast<double>(output_width) / expected_output_width;
        const double output_scale_y =
            static_cast<double>(output_height) / expected_output_height;
        if (!std::isfinite(output_scale_x) ||
            !std::isfinite(output_scale_y) ||
            output_scale_x <= 0.0 ||
            output_scale_y <= 0.0) {
            return false;
        }

        const double composition_scale_x =
            metrics.canvas_rect.width / static_cast<double>(composition->width);
        const double composition_scale_y =
            metrics.canvas_rect.height / static_cast<double>(composition->height);
        if (!std::isfinite(composition_scale_x) ||
            !std::isfinite(composition_scale_y) ||
            composition_scale_x <= 0.0 ||
            composition_scale_y <= 0.0) {
            return false;
        }

        const double output_px_per_composition_x =
            composition_scale_x * m_cameraDevicePixelRatio * output_scale_x;
        const double output_px_per_composition_y =
            composition_scale_y * m_cameraDevicePixelRatio * output_scale_y;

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

        const double viewport_x =
            metrics.canvas_rect.left +
            static_cast<double>(composition_position.x) * composition_scale_x;
        const double viewport_y =
            metrics.canvas_rect.top +
            static_cast<double>(composition_position.y) * composition_scale_y;
        preview.output_position = {
            static_cast<float>(
                viewport_x * m_cameraDevicePixelRatio * output_scale_x),
            static_cast<float>(
                viewport_y * m_cameraDevicePixelRatio * output_scale_y)};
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

    bool Renderer::createProject(const CompositionCreateParams& settings)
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
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
                continue;
            }
            if (raster->width == 0u || raster->height == 0u) {
                return false;
            }
        }

        RasterLayerRuntimeTable runtimes;
        if (!runtimes.rebuild(document)) {
            return false;
        }
        if (composition.active_layer_id != 0u &&
            !runtimes.ensureActive(document, &m_brushToolState)) {
            return false;
        }

        m_projectDocument = std::move(document);
        m_rasterLayerRuntimes = std::move(runtimes);
        clearBrushStrokeHistory();
        clearNativeUndoStore();
        resetEditPreviewState();
        requestFrame();
        m_hasActiveProject = true;
        m_frameCache.invalidateAll();
        return true;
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

    bool Renderer::getCompositionLayers(
        std::uint32_t composition_id,
        EngineCompositionLayerList* out_list,
        EngineLayerSummary* out_layers,
        std::uint32_t layer_capacity) const
    {
        if (!m_hasActiveProject || !out_list) {
            return false;
        }
        if (!out_layers && layer_capacity != 0u) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        if (out_layers && layer_capacity < composition->layers.size()) {
            return false;
        }

        EngineCompositionLayerList list =
            engine_composition_layer_list_defaults_v1();
        list.composition_id = composition->id;
        list.layer_count =
            static_cast<std::uint32_t>(composition->layers.size());
        list.active_layer_id = composition->active_layer_id;
        *out_list = list;

        if (!out_layers) {
            return true;
        }

        for (std::size_t index = 0u; index < composition->layers.size(); ++index) {
            const Layer& layer = composition->layers[index];
            EngineLayerSummary summary = engine_layer_summary_defaults_v1();
            summary.composition_id = composition->id;
            summary.layer_id = layer.id;
            summary.order = static_cast<std::uint32_t>(index);
            summary.kind = static_cast<std::uint32_t>(layer.kind);
            summary.visible = layer.visible ? 1u : 0u;
            summary.locked = layer.locked ? 1u : 0u;
            summary.fx_count =
                static_cast<std::uint32_t>(layer.effect_stack.effects.size());
            if (const CompositionLayerContent* content =
                    composition_content(layer)) {
                summary.source_composition_id = content->source_composition_id;
            }
            summary.start_frame = layer.frame_range.start_frame;
            summary.end_frame_exclusive =
                layer.frame_range.end_frame_exclusive;
            summary.position_x = layer.transform.position[0];
            summary.position_y = layer.transform.position[1];
            summary.scale_x = layer.transform.scale[0];
            summary.scale_y = layer.transform.scale[1];
            constexpr float kRadiansToDegrees = 57.29577951308232f;
            summary.rotation_degrees =
                layer.transform.rotation_radians * kRadiansToDegrees;
            summary.anchor_x = layer.transform.anchor[0];
            summary.anchor_y = layer.transform.anchor[1];
            summary.opacity = layer.opacity;
            const std::size_t copy_size = (std::min)(
                layer.name.size(),
                static_cast<std::size_t>(
                    ENGINE_LAYER_SUMMARY_NAME_CAPACITY - 1u));
            if (copy_size > 0u) {
                std::memcpy(summary.name, layer.name.data(), copy_size);
            }
            summary.name[copy_size] = '\0';
            summary.label_slot = layer.label_slot;
            out_layers[index] = summary;
        }
        return true;
    }

    bool Renderer::getCompositionTimeline(
        std::uint32_t composition_id,
        EngineCompositionTimeline* out_timeline,
        EngineRasterLayerTimeline* out_layers,
        std::uint32_t layer_capacity,
        EngineExposureSpanSummary* out_exposures,
        std::uint32_t exposure_capacity) const
    {
        if (!m_hasActiveProject || !out_timeline) {
            return false;
        }
        if (!out_layers && layer_capacity != 0u) {
            return false;
        }
        if (!out_exposures && exposure_capacity != 0u) {
            return false;
        }
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }

        std::uint32_t raster_layer_count = 0u;
        std::uint32_t exposure_count = 0u;
        for (const Layer& layer : composition->layers) {
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
                continue;
            }
            ++raster_layer_count;
            exposure_count += static_cast<std::uint32_t>(
                raster->exposures.size());
        }

        EngineCompositionTimeline timeline =
            engine_composition_timeline_defaults_v1();
        timeline.composition_id = composition->id;
        timeline.active_layer_id = composition->active_layer_id;
        timeline.active_frame = composition->active_frame.frame_index;
        timeline.duration_frames = composition->duration_frames;
        timeline.fps_numerator = composition->fps_num;
        timeline.fps_denominator = composition->fps_den;
        timeline.raster_layer_count = raster_layer_count;
        timeline.exposure_count = exposure_count;
        timeline.onion_enabled = composition->onion_skin.enabled ? 1u : 0u;
        timeline.onion_previous_count = composition->onion_skin.previous_count;
        timeline.onion_next_count = composition->onion_skin.next_count;
        timeline.onion_sampling =
            static_cast<std::uint32_t>(composition->onion_skin.sampling);
        timeline.onion_color_mode =
            static_cast<std::uint32_t>(composition->onion_skin.color_mode);
        timeline.onion_opacity_levels_enabled =
            composition->onion_skin.opacity_levels_enabled ? 1u : 0u;
        timeline.onion_opacity_start =
            composition->onion_skin.opacity_start;
        timeline.onion_opacity_step = composition->onion_skin.opacity_step;
        for (std::size_t index = 0u; index < 4u; ++index) {
            timeline.onion_previous_tint_rgba[index] =
                composition->onion_skin.previous_tint_rgba[index];
            timeline.onion_next_tint_rgba[index] =
                composition->onion_skin.next_tint_rgba[index];
        }
        *out_timeline = timeline;

        if (out_layers && layer_capacity < raster_layer_count) {
            return false;
        }
        if (out_exposures && exposure_capacity < exposure_count) {
            return false;
        }
        if (!out_layers && !out_exposures) {
            return true;
        }

        std::uint32_t raster_index = 0u;
        std::uint32_t exposure_index = 0u;
        for (const Layer& layer : composition->layers) {
            const RasterLayer* raster = raster_content(layer);
            if (!raster) {
                continue;
            }

            if (out_layers) {
                EngineRasterLayerTimeline layer_timeline =
                    engine_raster_layer_timeline_defaults_v1();
                layer_timeline.composition_id = composition->id;
                layer_timeline.layer_id = layer.id;
                layer_timeline.creation_mode =
                    static_cast<std::uint32_t>(raster->creation_mode);
                layer_timeline.fixed_exposure_length =
                    raster->fixed_exposure_length;
                layer_timeline.pre_behavior =
                    static_cast<std::uint32_t>(raster->pre_behavior);
                layer_timeline.post_behavior =
                    static_cast<std::uint32_t>(raster->post_behavior);
                layer_timeline.exposure_start_index = exposure_index;
                layer_timeline.exposure_count =
                    static_cast<std::uint32_t>(raster->exposures.size());
                out_layers[raster_index] = layer_timeline;
            }

            if (out_exposures) {
                for (const ExposureSpan& exposure : raster->exposures) {
                    EngineExposureSpanSummary summary =
                        engine_exposure_span_summary_defaults_v1();
                    summary.composition_id = composition->id;
                    summary.layer_id = layer.id;
                    summary.start = exposure.start;
                    summary.length = exposure.length;
                    summary.drawing_id = exposure.drawing_id;
                    summary.is_blank =
                        exposure.drawing_id == kInvalidDrawingId ? 1u : 0u;
                    out_exposures[exposure_index] = summary;
                    ++exposure_index;
                }
            } else {
                exposure_index += static_cast<std::uint32_t>(
                    raster->exposures.size());
            }
            ++raster_index;
        }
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
        if (size_changed &&
            std::any_of(
                composition->layers.begin(),
                composition->layers.end(),
                [](const Layer& layer) { return raster_content(layer) != nullptr; })) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable updated_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_content_dirty = m_contentDirty;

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
                RasterLayer* canonical = raster_content(layer);
                if (!canonical) {
                    continue;
                }
                std::size_t write_index = 0u;
                for (std::size_t read_index = 0u;
                     read_index < canonical->exposures.size();
                     ++read_index) {
                    ExposureSpan exposure = canonical->exposures[read_index];
                    if (exposure.start >= 0 && exposure.start < end_frame) {
                        const FrameIndex clamped_end =
                            std::min<FrameIndex>(
                                exposure.start + exposure.length,
                                end_frame);
                        exposure.length = clamped_end - exposure.start;
                        if (exposure.length > 0) {
                            canonical->exposures[write_index++] = exposure;
                        }
                    }
                }
                canonical->exposures.resize(write_index);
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
            m_contentDirty = previous_content_dirty;
        };

        if (duration_changed &&
            std::any_of(
                composition->layers.begin(),
                composition->layers.end(),
                [](const Layer& layer) { return raster_content(layer) != nullptr; })) {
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
                const RasterLayer* canonical = raster_content(layer);
                if (!canonical) {
                    continue;
                }
                for (const ExposureSpan& exposure :
                     canonical->exposures) {
                    if (exposure.drawing_id == kInvalidDrawingId) {
                        continue;
                    }
                    const RasterLayerRuntimeKey exposure_key{
                        composition->id,
                        layer.id,
                        exposure.drawing_id,
                    };
                    if (!updated_runtimes.ensureDrawingRuntime(
                            exposure_key,
                            canonical->width,
                            canonical->height,
                            &m_brushToolState)) {
                        rollback();
                        return false;
                    }
                }
            }

            if (m_projectDocument.active_composition_id == composition_id &&
                composition->active_layer_id != 0u &&
                !updated_runtimes.ensureActive(m_projectDocument, &m_brushToolState)) {
                rollback();
                return false;
            }
        }
        m_rasterLayerRuntimes = std::move(updated_runtimes);

        resetEditPreviewState();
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

    bool Renderer::renameComposition(
        std::uint32_t composition_id,
        const std::string& name)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::rename_composition(
            m_projectDocument,
            composition_id,
            name);
    }

    bool Renderer::deleteComposition(std::uint32_t composition_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_content_dirty = m_contentDirty;

        if (!AnimationAPP::delete_composition(m_projectDocument, composition_id)) {
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }

        m_rasterLayerRuntimes = std::move(updated_runtimes);
        resetEditPreviewState();
        m_frameCache.invalidateAll();
        requestFrame();
        return true;
    }

    bool Renderer::createRasterLayer(
        std::uint32_t composition_id,
        ExposureCreationMode creation_mode,
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        Layer* layer = AnimationAPP::create_raster_layer(
            m_projectDocument,
            composition_id,
            creation_mode,
            label_slot);
        if (!layer) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition || !raster_content(*layer)) {
            return false;
        }

        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument)) {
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
        std::uint32_t label_slot,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_layer_id) {
            return false;
        }
        Layer* layer = AnimationAPP::create_composition_layer(
            m_projectDocument,
            parent_composition_id,
            source_composition_id,
            label_slot);
        if (!layer) {
            return false;
        }
        *out_layer_id = layer->id;
        m_frameCache.invalidateComposition(parent_composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::precomposeLayers(
        std::uint32_t parent_composition_id,
        const std::uint32_t* layer_ids,
        std::size_t layer_count,
        const std::string& name,
        std::uint32_t label_slot,
        std::uint32_t* out_composition_id,
        std::uint32_t* out_layer_id)
    {
        if (!m_hasActiveProject || !out_composition_id || !out_layer_id) {
            return false;
        }
        *out_composition_id = 0u;
        *out_layer_id = 0u;

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_content_dirty = m_contentDirty;

        PrecomposeLayersResult precompose_result;
        if (!AnimationAPP::precompose_layers(
                m_projectDocument,
                parent_composition_id,
                layer_ids,
                layer_count,
                name,
                &precompose_result,
                label_slot)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }

        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        for (const RasterRuntimeRemap& remap :
             precompose_result.raster_runtime_remaps) {
            if (!updated_runtimes.transferRuntimeFrom(
                    previous_runtimes,
                    RasterLayerRuntimeKey{
                        remap.old_composition_id,
                        remap.old_layer_id,
                        remap.old_drawing_id,
                    },
                    RasterLayerRuntimeKey{
                        remap.new_composition_id,
                        remap.new_layer_id,
                        remap.new_drawing_id,
                    })) {
                m_projectDocument = std::move(previous_document);
                m_rasterLayerRuntimes = std::move(previous_runtimes);
                m_paintEditSession = std::move(previous_edit_session);
                m_contentDirty = previous_content_dirty;
                return false;
            }
        }

        m_rasterLayerRuntimes = std::move(updated_runtimes);
        resetEditPreviewState();
        invalidateCompositionAndParents(parent_composition_id);
        m_frameCache.invalidateComposition(precompose_result.composition_id);
        requestFrame();

        *out_composition_id = precompose_result.composition_id;
        *out_layer_id = precompose_result.layer_id;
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
            Layer* remembered_layer =
                find_layer_by_id(*composition, composition->active_layer_id);
            if (remembered_layer && remembered_layer->kind == LayerKind::Raster) {
                active_layer = remembered_layer;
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
        if (active_layer &&
            active_layer->visible &&
            !active_layer->locked &&
            !ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        resetEditPreviewState();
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
        if (layer_id != 0u && !layer) {
            return false;
        }

        const std::uint32_t previous_composition_id =
            m_projectDocument.active_composition_id;
        const std::uint32_t previous_layer_id = composition->active_layer_id;
        m_projectDocument.active_composition_id = composition_id;
        composition->active_layer_id = layer_id;

        if (layer &&
            raster_content(*layer) &&
            layer->visible &&
            !layer->locked &&
            !ensureActivePaintLayerRuntime()) {
            m_projectDocument.active_composition_id = previous_composition_id;
            composition->active_layer_id = previous_layer_id;
            return false;
        }

        resetEditPreviewState();
        requestFrame();
        return true;
    }

    bool Renderer::renameLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const std::string& name)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::rename_layer(
            m_projectDocument,
            composition_id,
            layer_id,
            name);
    }

    bool Renderer::setLayerLabelSlot(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t label_slot)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        return AnimationAPP::set_layer_label_slot(
            m_projectDocument,
            composition_id,
            layer_id,
            label_slot);
    }

    bool Renderer::setLayerVisible(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        bool visible)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_visible(
                m_projectDocument,
                composition_id,
                layer_id,
                visible)) {
            return false;
        }
        if (!visible &&
            m_projectDocument.active_composition_id == composition_id) {
            Composition* composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (composition && composition->active_layer_id == layer_id) {
                resetEditPreviewState();
            }
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::setLayerFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameRange frame_range)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_frame_range(
                m_projectDocument,
                composition_id,
                layer_id,
                frame_range)) {
            return false;
        }
        if (m_projectDocument.active_composition_id == composition_id) {
            Composition* composition = find_composition_by_id(
                m_projectDocument,
                composition_id);
            if (composition && composition->active_layer_id == layer_id) {
                resetEditPreviewState();
            }
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::setLayerProperties(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        const LayerTransform& transform,
        float opacity)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::set_layer_properties(
                m_projectDocument,
                composition_id,
                layer_id,
                transform,
                opacity)) {
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::deleteLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        ProjectDocument previous_document = m_projectDocument;
        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        PaintEditSession previous_edit_session = std::move(m_paintEditSession);
        const bool previous_content_dirty = m_contentDirty;

        if (!AnimationAPP::delete_layer(
                m_projectDocument,
                composition_id,
                layer_id)) {
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
            return false;
        }

        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        m_rasterLayerRuntimes = std::move(updated_runtimes);
        resetEditPreviewState();
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::deleteLayerForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!deleteLayer(composition_id, layer_id)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "delete_layer_for_undo",
                before_document,
                out_snapshot)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::deleteCompositionForUndo(
        std::uint32_t composition_id,
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!m_hasActiveProject || !out_snapshot) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!deleteComposition(composition_id)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "delete_composition_for_undo",
                before_document,
                out_snapshot)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::restoreUndoSnapshot(
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        return applyNativeUndoToken(snapshot_payload, true);
    }

    bool Renderer::restoreUndoSnapshotPairBefore(
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return applyNativeUndoToken(snapshot_pair_payload, true);
    }

    bool Renderer::restoreUndoSnapshotPairAfter(
        const std::vector<std::uint8_t>& snapshot_pair_payload)
    {
        return applyNativeUndoToken(snapshot_pair_payload, false);
    }

    bool Renderer::consumeBrushStrokeUndoSnapshot(
        std::vector<std::uint8_t>* out_snapshot)
    {
        if (!out_snapshot) {
            return false;
        }
        *out_snapshot = std::move(m_pendingBrushStrokeUndoToken);
        std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
        return true;
    }

    bool Renderer::captureCommittedBrushStrokeUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        DrawingId drawing_id,
        std::vector<PaintStrokeTileChange> changes)
    {
        if (!m_pendingBrushStrokeUndoToken.empty()) {
            std::uint64_t pending_id = 0u;
            std::uint64_t pending_generation = 0u;
            if (decode_brush_stroke_token(
                    m_pendingBrushStrokeUndoToken,
                    &pending_id,
                    &pending_generation)) {
                auto pending_it = m_brushStrokeHistory.find(pending_id);
                if (pending_it != m_brushStrokeHistory.end() &&
                    pending_it->second.generation == pending_generation) {
                    m_brushStrokeHistory.erase(pending_it);
                }
            }
        }
        std::vector<std::uint8_t>().swap(m_pendingBrushStrokeUndoToken);
        if (changes.empty() || drawing_id == kInvalidDrawingId) {
            return true;
        }
        const Composition* composition =
            find_composition_by_id(m_projectDocument, composition_id);
        const RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, layer_id)
            : nullptr;
        const PaintLayerRuntime* active_runtime = getActivePaintLayerRuntime();
        if (!composition || !raster || !active_runtime) {
            return false;
        }

        BrushStrokeHistoryEntry entry;
        entry.id = m_nextBrushStrokeHistoryId++;
        if (m_nextBrushStrokeHistoryId == 0u) {
            m_nextBrushStrokeHistoryId = 1u;
        }
        entry.generation = m_nextBrushStrokeHistoryGeneration++;
        if (m_nextBrushStrokeHistoryGeneration == 0u) {
            m_nextBrushStrokeHistoryGeneration = 1u;
        }
        entry.composition_id = composition_id;
        entry.layer_id = layer_id;
        entry.drawing_id = drawing_id;
        entry.layer_width = raster->width;
        entry.layer_height = raster->height;
        entry.brush_type =
            static_cast<std::uint32_t>(active_runtime->getBrushSettings().type);
        entry.label = active_runtime->getBrushSettings().name;
        entry.tiles.reserve(changes.size());

        for (PaintStrokeTileChange& change : changes) {
            if (raster_rect_empty(change.bounds)) {
                continue;
            }
            const RasterIntRect expected_bounds = raster_tile_bounds(
                change.coord,
                static_cast<int>(raster->width),
                static_cast<int>(raster->height));
            if (change.bounds.x != expected_bounds.x ||
                change.bounds.y != expected_bounds.y ||
                change.bounds.width != expected_bounds.width ||
                change.bounds.height != expected_bounds.height) {
                return false;
            }
            if ((change.before_present && !change.before_framebuffer.isValid()) ||
                (change.after_present && !change.after_framebuffer.isValid())) {
                return false;
            }
            entry.tiles.push_back(std::move(change));
        }

        if (entry.tiles.empty()) {
            return true;
        }
        std::vector<std::uint8_t> token;
        if (!encode_brush_stroke_token(entry.id, entry.generation, &token)) {
            return false;
        }
        const std::uint64_t entry_id = entry.id;
        m_brushStrokeHistory.emplace(entry_id, std::move(entry));
        m_pendingBrushStrokeUndoToken = std::move(token);
        return true;
    }

    bool Renderer::undoBrushStroke(const std::vector<std::uint8_t>& snapshot_payload)
    {
        if (!m_hasActiveProject || m_paintEditSession.isDrawing()) {
            return false;
        }
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it == m_brushStrokeHistory.end() ||
            history_it->second.generation != generation ||
            history_it->second.tiles.empty()) {
            return false;
        }
        BrushStrokeHistoryEntry& entry = history_it->second;
        Composition* composition = nullptr;
        Layer* layer = nullptr;
        if (!validate_brush_stroke_target(
                m_projectDocument,
                entry,
                &composition,
                &layer)) {
            return false;
        }
        if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                entry.drawing_id,
                entry.layer_width,
                entry.layer_height)) {
            return false;
        }
        RasterLayerRuntimeState* state =
            m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
        if (!state || !apply_brush_stroke_history_entry(*state, entry, false)) {
            return false;
        }
        ++layer->render_revision;
        ++layer->content_revision;
        ++composition->render_revision;
        resetEditPreviewState();
        invalidateCompositionAndParents(entry.composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::redoBrushStroke(const std::vector<std::uint8_t>& snapshot_payload)
    {
        if (!m_hasActiveProject || m_paintEditSession.isDrawing()) {
            return false;
        }
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it == m_brushStrokeHistory.end() ||
            history_it->second.generation != generation ||
            history_it->second.tiles.empty()) {
            return false;
        }
        BrushStrokeHistoryEntry& entry = history_it->second;
        Composition* composition = nullptr;
        Layer* layer = nullptr;
        if (!validate_brush_stroke_target(
                m_projectDocument,
                entry,
                &composition,
                &layer)) {
            return false;
        }
        if (!m_rasterLayerRuntimes.ensurePayloadRuntime(
                entry.drawing_id,
                entry.layer_width,
                entry.layer_height)) {
            return false;
        }
        RasterLayerRuntimeState* state =
            m_rasterLayerRuntimes.findByDrawingId(entry.drawing_id);
        if (!state || !apply_brush_stroke_history_entry(*state, entry, true)) {
            return false;
        }
        ++layer->render_revision;
        ++layer->content_revision;
        ++composition->render_revision;
        resetEditPreviewState();
        invalidateCompositionAndParents(entry.composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::releaseBrushStrokeUndoSnapshot(
        const std::vector<std::uint8_t>& snapshot_payload)
    {
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_brush_stroke_token(snapshot_payload, &id, &generation)) {
            return false;
        }
        auto history_it = m_brushStrokeHistory.find(id);
        if (history_it != m_brushStrokeHistory.end() &&
            history_it->second.generation == generation) {
            m_brushStrokeHistory.erase(history_it);
        }
        return true;
    }

    bool Renderer::applyNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload,
        bool restore_before_state)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_native_undo_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            return false;
        }
        const auto entry_it = m_nativeUndoEntries.find(id);
        if (entry_it == m_nativeUndoEntries.end() ||
            entry_it->second.generation != generation ||
            entry_it->second.kind != kind) {
            return false;
        }
        switch (kind) {
            case NativeUndoEntryKind::StructuralTimeline:
                return applyProjectDocumentForUndo(
                    restore_before_state
                        ? entry_it->second.before_document
                        : entry_it->second.after_document,
                    nullptr);
            case NativeUndoEntryKind::PixelRuntime:
                return applyProjectDocumentForUndo(
                    restore_before_state
                        ? entry_it->second.before_document
                        : entry_it->second.after_document,
                    restore_before_state
                        ? &entry_it->second.before_payloads
                        : &entry_it->second.after_payloads);
            default:
                return false;
        }
    }

    bool Renderer::releaseNativeUndoToken(
        const std::vector<std::uint8_t>& token_payload)
    {
        NativeUndoEntryKind kind = NativeUndoEntryKind::StructuralTimeline;
        std::uint64_t id = 0u;
        std::uint64_t generation = 0u;
        if (!decode_native_undo_token(
                token_payload,
                &kind,
                &id,
                &generation)) {
            // Not a native undo token in the current format.
            return true;
        }
        const auto entry_it = m_nativeUndoEntries.find(id);
        if (entry_it != m_nativeUndoEntries.end() &&
            entry_it->second.generation == generation &&
            entry_it->second.kind == kind) {
            m_nativeUndoEntries.erase(entry_it);
        }
        return true;
    }

    bool Renderer::moveLayer(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        std::uint32_t before_layer_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        if (!AnimationAPP::move_layer(
                m_projectDocument,
                composition_id,
                layer_id,
                before_layer_id)) {
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::setActiveFrame(std::uint32_t composition_id, FrameTime frame)
    {
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        if (!composition) {
            return false;
        }
        const bool frame_changed =
            composition->active_frame.frame_index != frame.frame_index;
        if (!composition->set_active_frame(frame)) {
            return false;
        }
        if (frame_changed) {
            if (composition_id == m_projectDocument.active_composition_id) {
                resetEditPreviewState();
            }
            requestFrame();
        }
        return true;
    }

    bool Renderer::createBlankFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        DrawingId drawing_id = kInvalidDrawingId;
        if (!AnimationAPP::create_blank_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                &drawing_id)) {
            return false;
        }

        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        const RasterLayer* raster =
            composition ? find_raster_layer_by_layer_id(*composition, layer_id) : nullptr;
        if (!composition || !raster ||
            !m_rasterLayerRuntimes.rebuild(m_projectDocument) ||
            !m_rasterLayerRuntimes.ensureDrawingRuntime(
                RasterLayerRuntimeKey{composition_id, layer_id, drawing_id},
                raster->width,
                raster->height, &m_brushToolState)) {
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::createBlankFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        if (!m_hasActiveProject || !out_snapshot_pair) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!createBlankFrame(composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "create_blank_frame_for_undo",
                before_document,
                out_snapshot_pair)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::insertHoldFrameForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!insertHoldFrame(composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "insert_hold_frame_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::clearExposureForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!clearExposure(composition_id, layer_id, frame)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "clear_exposure_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::setRasterExposureFrameRangeForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!setRasterExposureFrameRange(
                composition_id,
                layer_id,
                original_start,
                frame_range)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "set_raster_exposure_frame_range_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::batchEditRasterExposuresForUndo(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count,
        std::vector<std::uint8_t>* out_token)
    {
        if (!m_hasActiveProject || !out_token) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!batchEditRasterExposures(
                composition_id,
                operation,
                spans,
                span_count)) {
            return false;
        }
        if (!captureStructuralTimelineUndoToken(
                "batch_edit_raster_exposures_for_undo",
                before_document,
                out_token)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::duplicateDrawing(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
        const Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        const RasterLayer* raster =
            composition ? find_raster_layer_by_layer_id(*composition, layer_id) : nullptr;
        if (!composition || !raster) {
            return false;
        }
        RasterDrawingResolveResult resolved;
        if (!resolve_drawing_for_frame(*raster, frame, &resolved) ||
            resolved.drawing_id == kInvalidDrawingId) {
            return false;
        }
        const RasterLayerRuntimeState* source_state =
            lookup.find(composition_id, layer_id, resolved.drawing_id);
        if (!source_state) {
            return false;
        }
        std::vector<std::uint8_t> pixels;
        if (!export_raster_runtime_srgb_rgba8(*source_state, &pixels)) {
            return false;
        }

        DrawingId source_drawing_id = kInvalidDrawingId;
        DrawingId new_drawing_id = kInvalidDrawingId;
        if (!AnimationAPP::duplicate_drawing_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                &source_drawing_id,
                &new_drawing_id)) {
            return false;
        }
        const RasterLayer* updated_raster =
            find_raster_layer_by_layer_id(*composition, layer_id);
        if (!updated_raster ||
            !m_rasterLayerRuntimes.rebuild(m_projectDocument) ||
            !m_rasterLayerRuntimes.ensureDrawingRuntime(
                RasterLayerRuntimeKey{composition_id, layer_id, new_drawing_id},
                updated_raster->width,
                updated_raster->height, &m_brushToolState)) {
            return false;
        }
        RasterLayerRuntimeState* new_state = m_rasterLayerRuntimes.find(
            RasterLayerRuntimeKey{composition_id, layer_id, new_drawing_id});
        if (!new_state ||
            !import_raster_runtime_srgb_rgba8(
                *new_state,
                pixels.data(),
                static_cast<int>(updated_raster->width),
                static_cast<int>(updated_raster->height),
                true)) {
            return false;
        }

        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::duplicateDrawingForUndo(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        std::vector<std::uint8_t>* out_snapshot_pair)
    {
        if (!m_hasActiveProject || !out_snapshot_pair) {
            return false;
        }
        const ProjectDocument before_document = m_projectDocument;
        if (!duplicateDrawing(composition_id, layer_id, frame)) {
            return false;
        }
        std::vector<RasterPayloadDescriptor> added_descriptors;
        if (!collect_added_payload_descriptors(
                before_document,
                m_projectDocument,
                &added_descriptors)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        UndoSnapshotCaptureMetrics after_capture_metrics;
        const auto capture_started_at = std::chrono::steady_clock::now();
        std::vector<NativeUndoPayloadPixels> after_payloads;
        if (!capture_runtime_payload_pixels(
                m_rasterLayerRuntimes,
                added_descriptors,
                &after_payloads,
                &after_capture_metrics)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        after_capture_metrics.elapsed_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - capture_started_at)
                .count());
        log_undo_capture_metrics(
            "duplicate_drawing_for_undo.after",
            after_capture_metrics);
        if (!capturePixelRuntimeUndoToken(
                "duplicate_drawing_for_undo",
                before_document,
                std::move(after_payloads),
                out_snapshot_pair)) {
            (void)applyProjectDocumentForUndo(before_document);
            return false;
        }
        return true;
    }

    bool Renderer::createFrameReference(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame,
        DrawingId drawing_id)
    {
        if (!m_hasActiveProject) {
            return false;
        }

        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        ProjectDocument previous_document = m_projectDocument;
        if (!AnimationAPP::create_frame_reference_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame,
                drawing_id)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }
        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        m_rasterLayerRuntimes = std::move(updated_runtimes);
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::insertHoldFrame(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject ||
            !AnimationAPP::insert_hold_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame)) {
            log_structural_cel_zero_export("insert_hold_frame", false);
            return false;
        }
        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument)) {
            log_structural_cel_zero_export("insert_hold_frame", false);
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        log_structural_cel_zero_export("insert_hold_frame", true);
        return true;
    }

    bool Renderer::clearExposure(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameTime frame)
    {
        if (!m_hasActiveProject ||
            !AnimationAPP::clear_exposure_at_frame(
                m_projectDocument,
                composition_id,
                layer_id,
                frame)) {
            log_structural_cel_zero_export("clear_exposure", false);
            return false;
        }
        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument)) {
            log_structural_cel_zero_export("clear_exposure", false);
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        log_structural_cel_zero_export("clear_exposure", true);
        return true;
    }

    bool Renderer::setRasterExposureFrameRange(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        FrameIndex original_start,
        FrameRange frame_range)
    {
        if (!m_hasActiveProject ||
            !AnimationAPP::set_raster_exposure_frame_range(
                m_projectDocument,
                composition_id,
                layer_id,
                original_start,
                frame_range)) {
            log_structural_cel_zero_export("set_raster_exposure_frame_range", false);
            return false;
        }
        if (!m_rasterLayerRuntimes.rebuild(m_projectDocument)) {
            log_structural_cel_zero_export("set_raster_exposure_frame_range", false);
            return false;
        }
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        log_structural_cel_zero_export("set_raster_exposure_frame_range", true);
        return true;
    }

    bool Renderer::batchEditRasterExposures(
        std::uint32_t composition_id,
        RasterCelEditOperation operation,
        const RasterCelEditSpan* spans,
        std::size_t span_count)
    {
        if (!m_hasActiveProject) {
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }

        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        ProjectDocument previous_document = m_projectDocument;
        if (!AnimationAPP::batch_edit_raster_exposures(
                m_projectDocument,
                composition_id,
                operation,
                spans,
                span_count)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            log_structural_cel_zero_export("batch_edit_raster_exposures", false);
            return false;
        }
        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        m_rasterLayerRuntimes = std::move(updated_runtimes);
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        log_structural_cel_zero_export("batch_edit_raster_exposures", true);
        return true;
    }

    bool Renderer::ensureThumbnailResources(int output_size)
    {
        if (output_size <= 0 || output_size > 2048) {
            return false;
        }

        if (!m_thumbnailTriangle.isValid() &&
            !m_thumbnailTriangle.initialize()) {
            ENGINE_LOG_ERROR("Renderer::ensureThumbnailResources - failed to allocate thumbnail VAO");
            return false;
        }

        if (!m_thumbnailShader.isValid()) {
            std::string vertex_source;
            std::string fragment_source;
            if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
                !Utilities::LoadString("assets/shaders/thumbnail.frag", fragment_source)) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailResources - failed to load shader source");
                return false;
            }
            m_thumbnailShader.setName("ThumbnailPass");
            m_thumbnailShader.setSourceNames(
                "assets/shaders/composite.vert",
                "assets/shaders/thumbnail.frag");
            if (!m_thumbnailShader.loadFromSource(vertex_source, fragment_source)) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailResources - shader compile/link failed");
                return false;
            }
            m_thumbnailCanvasUniform =
                glGetUniformLocation(m_thumbnailShader.getProgram(), "uCanvas");
            m_thumbnailCropMinUniform =
                glGetUniformLocation(m_thumbnailShader.getProgram(), "uCropMin");
            m_thumbnailCropMaxUniform =
                glGetUniformLocation(m_thumbnailShader.getProgram(), "uCropMax");
            m_thumbnailSourceSizeUniform =
                glGetUniformLocation(m_thumbnailShader.getProgram(), "uSourceSize");
            if (m_thumbnailCanvasUniform < 0 ||
                m_thumbnailCropMinUniform < 0 ||
                m_thumbnailCropMaxUniform < 0 ||
                m_thumbnailSourceSizeUniform < 0) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailResources - shader uniform missing");
                return false;
            }
            m_thumbnailShader.use();
            glUniform1i(m_thumbnailCanvasUniform, 0);
        }

        if (!m_thumbnailFBO.isValid() ||
            m_thumbnailFBO.getWidth() != output_size ||
            m_thumbnailFBO.getHeight() != output_size) {
            m_thumbnailFBO.destroy();
            if (!m_thumbnailFBO.create(
                    "ThumbnailOutput",
                    make_output_rgba8_desc(output_size, output_size))) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailResources - failed to create thumbnail FBO");
                return false;
            }
        }

        return true;
    }

    bool Renderer::ensureThumbnailBoundsResources(int source_width, int source_height)
    {
        if (source_width <= 0 || source_height <= 0) {
            return false;
        }
        if (!m_thumbnailTriangle.isValid() &&
            !m_thumbnailTriangle.initialize()) {
            ENGINE_LOG_ERROR("Renderer::ensureThumbnailBoundsResources - failed to allocate thumbnail VAO");
            return false;
        }

        if (!m_thumbnailBoundsInitShader.isValid()) {
            std::string vertex_source;
            std::string fragment_source;
            if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
                !Utilities::LoadString("assets/shaders/thumbnail_bounds_init.frag", fragment_source)) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailBoundsResources - failed to load init shader");
                return false;
            }
            m_thumbnailBoundsInitShader.setName("ThumbnailBoundsInit");
            m_thumbnailBoundsInitShader.setSourceNames(
                "assets/shaders/composite.vert",
                "assets/shaders/thumbnail_bounds_init.frag");
            if (!m_thumbnailBoundsInitShader.loadFromSource(vertex_source, fragment_source)) {
                return false;
            }
            m_thumbnailBoundsInitCanvasUniform = glGetUniformLocation(
                m_thumbnailBoundsInitShader.getProgram(),
                "uCanvas");
            m_thumbnailBoundsInitSourceSizeUniform = glGetUniformLocation(
                m_thumbnailBoundsInitShader.getProgram(),
                "uSourceSize");
            if (m_thumbnailBoundsInitCanvasUniform < 0 ||
                m_thumbnailBoundsInitSourceSizeUniform < 0) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailBoundsResources - init uniform missing");
                return false;
            }
            m_thumbnailBoundsInitShader.use();
            glUniform1i(m_thumbnailBoundsInitCanvasUniform, 0);
        }

        if (!m_thumbnailBoundsReduceShader.isValid()) {
            std::string vertex_source;
            std::string fragment_source;
            if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
                !Utilities::LoadString("assets/shaders/thumbnail_bounds_reduce.frag", fragment_source)) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailBoundsResources - failed to load reduce shader");
                return false;
            }
            m_thumbnailBoundsReduceShader.setName("ThumbnailBoundsReduce");
            m_thumbnailBoundsReduceShader.setSourceNames(
                "assets/shaders/composite.vert",
                "assets/shaders/thumbnail_bounds_reduce.frag");
            if (!m_thumbnailBoundsReduceShader.loadFromSource(vertex_source, fragment_source)) {
                return false;
            }
            m_thumbnailBoundsReduceSourceUniform = glGetUniformLocation(
                m_thumbnailBoundsReduceShader.getProgram(),
                "uSource");
            m_thumbnailBoundsReduceSourceSizeUniform = glGetUniformLocation(
                m_thumbnailBoundsReduceShader.getProgram(),
                "uSourceSize");
            if (m_thumbnailBoundsReduceSourceUniform < 0 ||
                m_thumbnailBoundsReduceSourceSizeUniform < 0) {
                ENGINE_LOG_ERROR("Renderer::ensureThumbnailBoundsResources - reduce uniform missing");
                return false;
            }
            m_thumbnailBoundsReduceShader.use();
            glUniform1i(m_thumbnailBoundsReduceSourceUniform, 0);
        }

        std::vector<std::pair<int, int>> levels;
        int width = source_width;
        int height = source_height;
        while (true) {
            levels.emplace_back(width, height);
            if (width == 1 && height == 1) {
                break;
            }
            width = std::max(1, (width + 1) / 2);
            height = std::max(1, (height + 1) / 2);
        }

        if (m_thumbnailBoundsFBOs.size() != levels.size()) {
            for (Framebuffer& bounds_fbo : m_thumbnailBoundsFBOs) {
                bounds_fbo.destroy();
            }
            m_thumbnailBoundsFBOs.clear();
            m_thumbnailBoundsFBOs.resize(levels.size());
        }

        for (std::size_t index = 0; index < levels.size(); ++index) {
            Framebuffer& fbo = m_thumbnailBoundsFBOs[index];
            if (fbo.isValid() &&
                fbo.getWidth() == levels[index].first &&
                fbo.getHeight() == levels[index].second) {
                continue;
            }
            FramebufferDesc desc;
            desc.with_depth = false;
            desc.color.target = GL_TEXTURE_2D;
            desc.color.width = levels[index].first;
            desc.color.height = levels[index].second;
            desc.color.internal_format = GL_RGBA32F;
            desc.color.format = GL_RGBA;
            desc.color.type = GL_FLOAT;
            desc.color.min_filter = GL_NEAREST;
            desc.color.mag_filter = GL_NEAREST;
            desc.color.wrap_s = GL_CLAMP_TO_EDGE;
            desc.color.wrap_t = GL_CLAMP_TO_EDGE;
            if (!fbo.create("ThumbnailBounds", desc)) {
                return false;
            }
        }
        return true;
    }

    bool Renderer::findThumbnailAlphaBoundsGpu(
        const Framebuffer& source_framebuffer,
        ThumbnailAlphaBounds* out_bounds)
    {
        if (!out_bounds || !source_framebuffer.isValid()) {
            return false;
        }
        const int source_width = source_framebuffer.getWidth();
        const int source_height = source_framebuffer.getHeight();
        if (!ensureThumbnailBoundsResources(source_width, source_height) ||
            m_thumbnailBoundsFBOs.empty()) {
            return false;
        }
        const Texture2D* source_texture = source_framebuffer.getColorTexture();
        if (!source_texture || !source_texture->isValid()) {
            return false;
        }

        Framebuffer& first_level = m_thumbnailBoundsFBOs.front();
        first_level.bind(true);
        gl_pass::setOverwriteState(false);
        m_thumbnailBoundsInitShader.use();
        glUniform1i(m_thumbnailBoundsInitCanvasUniform, 0);
        glUniform2f(
            m_thumbnailBoundsInitSourceSizeUniform,
            static_cast<float>(source_width),
            static_cast<float>(source_height));
        gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture->getID());
        m_thumbnailTriangle.draw();

        for (std::size_t index = 1; index < m_thumbnailBoundsFBOs.size(); ++index) {
            Framebuffer& previous = m_thumbnailBoundsFBOs[index - 1u];
            Framebuffer& current = m_thumbnailBoundsFBOs[index];
            const Texture2D* previous_texture = previous.getColorTexture();
            if (!previous_texture || !previous_texture->isValid()) {
                return false;
            }
            current.bind(true);
            gl_pass::setOverwriteState(false);
            m_thumbnailBoundsReduceShader.use();
            glUniform1i(m_thumbnailBoundsReduceSourceUniform, 0);
            glUniform2i(
                m_thumbnailBoundsReduceSourceSizeUniform,
                previous.getWidth(),
                previous.getHeight());
            gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, previous_texture->getID());
            m_thumbnailTriangle.draw();
        }

        const Framebuffer& final_level = m_thumbnailBoundsFBOs.back();
        float bounds_values[4] = {1.0f, 1.0f, 0.0f, 0.0f};
        glBindFramebuffer(GL_READ_FRAMEBUFFER, final_level.getID());
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, bounds_values);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        render_debug_log_gl_errors("Renderer::findThumbnailAlphaBoundsGpu readback");

        if (!(bounds_values[2] > bounds_values[0]) ||
            !(bounds_values[3] > bounds_values[1])) {
            *out_bounds = ThumbnailAlphaBounds{
                0,
                0,
                source_width,
                source_height,
                false,
            };
            return true;
        }

        const int min_x = std::clamp(
            static_cast<int>(std::floor(bounds_values[0] * source_width)),
            0,
            source_width);
        const int min_y = std::clamp(
            static_cast<int>(std::floor(bounds_values[1] * source_height)),
            0,
            source_height);
        const int max_x = std::clamp(
            static_cast<int>(std::ceil(bounds_values[2] * source_width)),
            0,
            source_width);
        const int max_y = std::clamp(
            static_cast<int>(std::ceil(bounds_values[3] * source_height)),
            0,
            source_height);
        *out_bounds = ThumbnailAlphaBounds{
            min_x,
            min_y,
            std::max(min_x + 1, max_x),
            std::max(min_y + 1, max_y),
            true,
        };
        return true;
    }

    bool Renderer::renderThumbnailFromFramebuffer(
        const Framebuffer& source_framebuffer,
        bool crop_to_alpha,
        int output_size,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes)
    {
        if (!source_framebuffer.isValid() ||
            output_size <= 0 ||
            !out_pixels ||
            out_pixel_bytes <
                static_cast<std::size_t>(output_size) *
                    static_cast<std::size_t>(output_size) * 4u) {
            return false;
        }

        if (!ensureThumbnailResources(output_size)) {
            return false;
        }

        const int source_width = source_framebuffer.getWidth();
        const int source_height = source_framebuffer.getHeight();
        if (source_width <= 0 || source_height <= 0) {
            return false;
        }

        ThumbnailAlphaBounds crop_bounds{
            0,
            0,
            source_width,
            source_height,
            false,
        };
        if (crop_to_alpha) {
            crop_bounds = padded_alpha_bounds(
                [&]() {
                    ThumbnailAlphaBounds bounds;
                    if (!findThumbnailAlphaBoundsGpu(source_framebuffer, &bounds)) {
                        return ThumbnailAlphaBounds{
                            0,
                            0,
                            source_width,
                            source_height,
                            false,
                        };
                    }
                    return bounds;
                }(),
                source_width,
                source_height);
        }

        const Texture2D* source_texture = source_framebuffer.getColorTexture();
        if (!source_texture || !source_texture->isValid()) {
            return false;
        }

        m_thumbnailFBO.bind(true);
        gl_pass::setOverwriteState(false);
        m_thumbnailShader.use();
        glUniform1i(m_thumbnailCanvasUniform, 0);
        glUniform2f(
            m_thumbnailCropMinUniform,
            static_cast<float>(crop_bounds.min_x) /
                static_cast<float>(source_width),
            static_cast<float>(crop_bounds.min_y) /
                static_cast<float>(source_height));
        glUniform2f(
            m_thumbnailCropMaxUniform,
            static_cast<float>(crop_bounds.max_x_exclusive) /
                static_cast<float>(source_width),
            static_cast<float>(crop_bounds.max_y_exclusive) /
                static_cast<float>(source_height));
        glUniform2f(
            m_thumbnailSourceSizeUniform,
            static_cast<float>(source_width),
            static_cast<float>(source_height));
        gl_pass::bindTexture2D(gl_pass::kSourceTextureUnit, source_texture->getID());
        m_thumbnailTriangle.draw();
        render_debug_log_gl_errors("Renderer::renderThumbnailFromFramebuffer draw");

        return readFramebufferPixels(
            m_thumbnailFBO,
            m_readbackBuffer,
            out_pixels,
            output_size * 4);
    }

    bool Renderer::renderThumbnailRgba8(
        const EngineThumbnailRequest& request,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes,
        EngineThumbnailResult* out_result)
    {
        if (!m_hasActiveProject ||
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
                m_rasterLayerRuntimes.findByDrawingId(drawing_id);
            if (!source_state) {
                return false;
            }
            if (source_state->tiled_runtime &&
                source_state->tiled_runtime->isInitialized()) {
                const int source_width = static_cast<int>(source_state->width);
                const int source_height = static_cast<int>(source_state->height);
                if (source_width <= 0 || source_height <= 0) {
                    return false;
                }
                if (!m_thumbnailSourceFBO.isValid() ||
                    m_thumbnailSourceFBO.getWidth() != source_width ||
                    m_thumbnailSourceFBO.getHeight() != source_height) {
                    m_thumbnailSourceFBO.destroy();
                    if (!m_thumbnailSourceFBO.create(
                            "ThumbnailRasterSource",
                            make_linear_canvas_desc(source_width, source_height))) {
                        return false;
                    }
                }
                m_layerCompositePass.beginCompositionTarget(
                    m_thumbnailSourceFBO,
                    glm::vec4(0.0f));
                LayerCompositeState tile_state;
                tile_state.source_width = source_state->width;
                tile_state.source_height = source_state->height;
                tile_state.opacity = 1.0f;
                for (const RasterTileRuntime& tile : source_state->tiled_runtime->tiles()) {
                    if (!tile.framebuffer.isValid()) {
                        continue;
                    }
                    const Texture2D* tile_texture = tile.framebuffer.getColorTexture();
                    const GLuint tile_texture_id =
                        tile_texture ? tile_texture->getID() : 0u;
                    if (tile_texture_id == 0u) {
                        continue;
                    }
                    const RasterIntRect bounds =
                        raster_tile_bounds(tile.coord, source_width, source_height);
                    tile_state.source_origin =
                        glm::vec2(static_cast<float>(bounds.x), static_cast<float>(bounds.y));
                    tile_state.source_texture_width =
                        static_cast<std::uint32_t>(bounds.width);
                    tile_state.source_texture_height =
                        static_cast<std::uint32_t>(bounds.height);
                    if (!m_layerCompositePass.compositeRasterLayer(
                            tile_state,
                            tile_texture_id,
                            m_thumbnailSourceFBO)) {
                        return false;
                    }
                }
                source_framebuffer = &m_thumbnailSourceFBO;
            } else if (source_state->paint_workspace &&
                       source_state->paint_workspace->isValid() &&
                       !source_state->paint_workspace->usesBoundedWorkspace()) {
                source_framebuffer = source_state->paint_workspace->getDisplayFramebuffer();
            } else {
                return false;
            }
        } else if (request.source_kind == ENGINE_THUMBNAIL_SOURCE_COMPOSITION) {
            const std::uint32_t composition_id =
                static_cast<std::uint32_t>(request.source_id);
            const Composition* composition =
                find_composition_by_id(m_projectDocument, composition_id);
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
            const RasterLayerRuntimeLookup lookup = m_rasterLayerRuntimes.lookup();
            if (!m_compositionRenderer.renderComposition(
                    m_projectDocument,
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
            !renderThumbnailFromFramebuffer(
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

    bool Renderer::getRasterPayloadLibrary(
        std::vector<RasterPayloadDescriptor>* out_payloads) const
    {
        if (!m_hasActiveProject || !out_payloads) {
            return false;
        }
        return collect_raster_payload_descriptors(m_projectDocument, out_payloads);
    }

    bool Renderer::deleteRasterPayloadReferences(DrawingId drawing_id)
    {
        if (!m_hasActiveProject || drawing_id == kInvalidDrawingId) {
            return false;
        }

        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        ProjectDocument previous_document = m_projectDocument;
        std::vector<std::uint32_t> changed_composition_ids;
        if (!AnimationAPP::delete_raster_payload_references(
                m_projectDocument,
                drawing_id,
                &changed_composition_ids)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }
        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        m_rasterLayerRuntimes = std::move(updated_runtimes);
        for (const std::uint32_t composition_id : changed_composition_ids) {
            invalidateCompositionAndParents(composition_id);
        }
        requestFrame();
        return true;
    }

    bool Renderer::deleteUnusedRasterPayloads()
    {
        if (!m_hasActiveProject) {
            return false;
        }

        RasterLayerRuntimeTable previous_runtimes = std::move(m_rasterLayerRuntimes);
        ProjectDocument previous_document = m_projectDocument;
        std::vector<DrawingId> deleted_payloads;
        if (!AnimationAPP::delete_unused_raster_payloads(
                m_projectDocument,
                &deleted_payloads)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }
        if (deleted_payloads.empty()) {
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return true;
        }

        RasterLayerRuntimeTable updated_runtimes;
        if (!updated_runtimes.rebuild(m_projectDocument)) {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            return false;
        }
        updated_runtimes.transferMatchingRuntimesFrom(previous_runtimes);
        m_rasterLayerRuntimes = std::move(updated_runtimes);
        requestFrame();
        return true;
    }

    bool Renderer::setOnionSkinSettings(
        std::uint32_t composition_id,
        const OnionSkinSettings& settings)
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

        OnionSkinSettings normalized = settings;
        normalized.opacity_start =
            std::clamp(normalized.opacity_start, 0.0f, 1.0f);
        normalized.opacity_step =
            std::clamp(normalized.opacity_step, 0.0f, 1.0f);
        for (float& value : normalized.previous_tint_rgba) {
            value = std::clamp(value, 0.0f, 1.0f);
        }
        for (float& value : normalized.next_tint_rgba) {
            value = std::clamp(value, 0.0f, 1.0f);
        }
        if (normalized.sampling != OnionSkinSampling::ByTimelineFrame &&
            normalized.sampling != OnionSkinSampling::ByDistinctDrawing) {
            return false;
        }
        if (normalized.color_mode != OnionSkinColorMode::Color &&
            normalized.color_mode != OnionSkinColorMode::HalfColor &&
            normalized.color_mode != OnionSkinColorMode::Monochrome) {
            return false;
        }

        composition->onion_skin = normalized;
        ++composition->render_revision;
        invalidateCompositionAndParents(composition_id);
        requestFrame();
        return true;
    }

    bool Renderer::setPaintLayerExposureOptions(
        std::uint32_t composition_id,
        std::uint32_t layer_id,
        ExposureCreationMode creation_mode,
        std::uint32_t fixed_exposure_length,
        PrePostBehavior pre_behavior,
        PrePostBehavior post_behavior)
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            composition_id);
        RasterLayer* raster = composition
            ? find_raster_layer_by_layer_id(*composition, layer_id)
            : nullptr;
        Layer* layer = composition ? find_layer_by_id(*composition, layer_id) : nullptr;
        if (!composition || !raster || !layer) {
            return false;
        }
        if (creation_mode != ExposureCreationMode::HoldUntilNext &&
            creation_mode != ExposureCreationMode::SingleFrame &&
            creation_mode != ExposureCreationMode::FixedExposure &&
            creation_mode != ExposureCreationMode::ShiftReplace) {
            return false;
        }
        if (pre_behavior != PrePostBehavior::None &&
            pre_behavior != PrePostBehavior::Hold &&
            pre_behavior != PrePostBehavior::Loop &&
            pre_behavior != PrePostBehavior::PingPong) {
            return false;
        }
        if (post_behavior != PrePostBehavior::None &&
            post_behavior != PrePostBehavior::Hold &&
            post_behavior != PrePostBehavior::Loop &&
            post_behavior != PrePostBehavior::PingPong) {
            return false;
        }

        raster->creation_mode = creation_mode;
        raster->fixed_exposure_length =
            (std::max)(1u, fixed_exposure_length);
        raster->pre_behavior = pre_behavior;
        raster->post_behavior = post_behavior;
        ++raster->drawing_token;
        ++layer->content_revision;
        ++composition->render_revision;
        invalidateCompositionAndParents(composition_id);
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
        const bool previous_content_dirty = m_contentDirty;

        const auto rollback = [&]() {
            m_projectDocument = std::move(previous_document);
            m_rasterLayerRuntimes = std::move(previous_runtimes);
            m_paintEditSession = std::move(previous_edit_session);
            m_contentDirty = previous_content_dirty;
        };

        m_projectDocument = std::move(loaded_document);
        if (!find_default_composition(m_projectDocument) ||
            !find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id)) {
            rollback();
            return false;
        }
        m_rasterLayerRuntimes.clear();
        resetEditPreviewState();
        m_contentDirty = true;

        if (!import_project_runtime_payloads(
                m_projectDocument,
                m_rasterLayerRuntimes,
                loaded_payloads) ||
            !ensureActivePaintLayerRuntime()) {
            rollback();
            return false;
        }

        clearBrushStrokeHistory();
        clearNativeUndoStore();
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
        if (!m_rasterLayerRuntimes.ensureActive(m_projectDocument, &m_brushToolState)) {
            return false;
        }
        RasterLayerRuntimeState* active_state =
            m_rasterLayerRuntimes.activeState(m_projectDocument);
        if (!active_state || active_state->width == 0u || active_state->height == 0u) {
            return false;
        }
        ImageRgba8 image;
        image.width = static_cast<int>(active_state->width);
        image.height = static_cast<int>(active_state->height);
        if (!export_raster_runtime_srgb_rgba8(*active_state, &image.pixels)) {
            return false;
        }
        return write_png_rgba8(image, path.c_str());
    }

    bool Renderer::loadActiveRasterLayerFromFile(const std::string& path)
    {
        if (!m_rasterLayerRuntimes.ensureActive(m_projectDocument, &m_brushToolState)) {
            return false;
        }
        RasterLayerRuntimeState* active_state =
            m_rasterLayerRuntimes.activeState(m_projectDocument);
        if (!active_state || active_state->width == 0u || active_state->height == 0u) {
            return false;
        }
        ImageRgba8 image;
        if (!read_png_rgba8(path.c_str(), &image) ||
            image.width != static_cast<int>(active_state->width) ||
            image.height != static_cast<int>(active_state->height)) {
            return false;
        }
        if (!import_raster_runtime_srgb_rgba8(
                *active_state,
                image.pixels.data(),
                image.width,
                image.height,
                true)) {
            return false;
        }
        invalidateActiveCompositionFrameCache();
        requestFrame();
        return true;
    }

    const BrushSettings* Renderer::getBrushSettings() const
    {
        return &m_brushToolState.settings();
    }

    int Renderer::applyBrushSettings(const BrushSettings& settings)
    {
        const int status = m_brushToolState.applySettings(settings);
        if (status != 0) {
            return status;
        }
        PaintLayerRuntime* active_runtime = m_rasterLayerRuntimes.active(m_projectDocument);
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
                m_brushToolState.settings(),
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
        const bool output_space =
            event.coordinate_space ==
            ENGINE_POINTER_SPACE_ENGINE_OUTPUT_PIXELS;
        if (!output_space && canvas_space) {
            const Composition* composition = find_composition_by_id(
                m_projectDocument,
                m_projectDocument.active_composition_id);
            if (!composition ||
                composition->width == 0u ||
                composition->height == 0u ||
                !m_hasViewportCameraState ||
                !std::isfinite(m_cameraDevicePixelRatio) ||
                m_cameraDevicePixelRatio <= 0.0) {
                return true;
            }

            int output_width = m_viewportWidth;
            int output_height = m_viewportHeight;
            if (m_renderFBO.isValid()) {
                output_width = m_renderFBO.getWidth();
                output_height = m_renderFBO.getHeight();
            }
            if (output_width <= 0 || output_height <= 0) {
                return true;
            }

            const ViewportDisplayMetrics metrics = compute_viewport_display_metrics(
                m_cameraViewportSize,
                m_cameraCompositionSize,
                m_cameraTransform);
            if (metrics.canvas_rect.is_empty()) {
                return true;
            }

            const double expected_output_width =
                m_cameraViewportSize.width * m_cameraDevicePixelRatio;
            const double expected_output_height =
                m_cameraViewportSize.height * m_cameraDevicePixelRatio;
            if (expected_output_width <= 0.0 || expected_output_height <= 0.0) {
                return true;
            }
            const double output_scale_x =
                static_cast<double>(output_width) / expected_output_width;
            const double output_scale_y =
                static_cast<double>(output_height) / expected_output_height;
            if (!std::isfinite(output_scale_x) ||
                !std::isfinite(output_scale_y) ||
                output_scale_x <= 0.0 ||
                output_scale_y <= 0.0) {
                return true;
            }

            const double comp_x = std::clamp(
                static_cast<double>(event.x),
                0.0,
                static_cast<double>(composition->width) - 1.0);
            const double comp_y = std::clamp(
                static_cast<double>(event.y),
                0.0,
                static_cast<double>(composition->height) - 1.0);
            const double viewport_x =
                metrics.canvas_rect.left +
                comp_x / static_cast<double>(composition->width) *
                    metrics.canvas_rect.width;
            const double viewport_y =
                metrics.canvas_rect.top +
                comp_y / static_cast<double>(composition->height) *
                    metrics.canvas_rect.height;
            output_x = static_cast<float>(
                viewport_x * m_cameraDevicePixelRatio * output_scale_x);
            output_y = static_cast<float>(
                viewport_y * m_cameraDevicePixelRatio * output_scale_y);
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

        PaintLayerRuntime* active_runtime = m_rasterLayerRuntimes.active(m_projectDocument);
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

            DrawingId active_drawing_id = kInvalidDrawingId;
            if (!resolve_active_raster_drawing_id(
                    m_projectDocument,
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
                    m_projectDocument,
                    &committed_drawing_id)) {
                ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to resolve committed drawing id");
                return false;
            }
            std::vector<PaintStrokeTileChange> stroke_changes =
                active_runtime->consumeCommittedStrokeTileChanges();
            if (!captureCommittedBrushStrokeUndo(
                    m_projectDocument.active_composition_id,
                    active_composition->active_layer_id,
                    committed_drawing_id,
                    std::move(stroke_changes))) {
                ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to capture brush stroke undo");
                return false;
            }
            if (!active_runtime->usesBoundedWorkspace()) {
                if (RasterLayerRuntimeState* active_state =
                        m_rasterLayerRuntimes.activeState(m_projectDocument)) {
                    if (!flush_paint_workspace_to_tiled_runtime(*active_state)) {
                        ENGINE_LOG_ERROR("Renderer::routePointerToActiveRasterLayer - failed to flush committed stroke tiles");
                        return false;
                    }
                }
            }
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
        return m_rasterLayerRuntimes.ensureActive(m_projectDocument, &m_brushToolState);
    }

    bool Renderer::ensureActivePaintLayerRuntimeForEdit()
    {
        if (!m_hasActiveProject) {
            return false;
        }
        Composition* composition = find_composition_by_id(
            m_projectDocument,
            m_projectDocument.active_composition_id);
        if (!composition || composition->active_layer_id == 0u) {
            return true;
        }
        Layer* layer = find_layer_by_id(*composition, composition->active_layer_id);
        if (!layer || !raster_content(*layer) || !layer->visible || layer->locked) {
            return true;
        }

        DrawingId drawing_id = kInvalidDrawingId;
        if (!resolve_active_raster_drawing_id(m_projectDocument, &drawing_id)) {
            return true;
        }
        return ensureActivePaintLayerRuntime();
    }

    bool Renderer::initializeProjectDocumentDefaults()
    {
        m_projectDocument = make_default_project_document();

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
