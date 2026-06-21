#pragma once

#include "engine_api.h"
#include "project/renderer_project_session.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/effects/effect_executor.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/presentation/renderer_presentation.h"
#include "rendering/presentation/thumbnail_renderer.h"
#include "rendering/viewport_camera_controller.h"
#include "rendering/overlays/transform_overlay_controller.h"
#include "rendering/overlays/viewport_overlay.h"
#include "rendering/raster/raster_proxy_level.h"
#include "rendering/raster/raster_tile.h"

#include <chrono>
#include <cmath>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

class EngineCommandHandler;
class EffectPackageIndex;
namespace media { struct HardwareCapabilities; }

struct RendererMemoryDiagnostics {
    RasterRuntimeResidencyStats residency;
    RasterPayloadStoreIoStats payload_store;
    FrameCacheStats frame_cache;
    EffectResultStoreStats effect_result_store;
};

struct RenderFrameResult {
    enum Value {
        kUnchanged,
        kOverlayOnlyPublished,
        kCameraOnlyPublished,
        kPublished,
        kFailed,
    };

    constexpr RenderFrameResult() = default;
    constexpr RenderFrameResult(Value next_value) : value(next_value) {}

    constexpr bool unchanged() const { return value == kUnchanged; }
    constexpr bool failed() const { return value == kFailed; }
    constexpr bool rendered() const { return !unchanged() && !failed(); }
    constexpr bool contentRendered() const { return value == kPublished; }
    constexpr bool overlayRendered() const
    {
        return value == kOverlayOnlyPublished ||
               value == kCameraOnlyPublished ||
               value == kPublished;
    }
    constexpr bool presentationPublished() const { return rendered(); }

    constexpr bool operator==(RenderFrameResult other) const
    {
        return value == other.value;
    }
    constexpr bool operator!=(RenderFrameResult other) const
    {
        return !(*this == other);
    }
    friend constexpr bool operator==(RenderFrameResult lhs, Value rhs)
    {
        return lhs.value == rhs;
    }
    friend constexpr bool operator==(Value lhs, RenderFrameResult rhs)
    {
        return lhs == rhs.value;
    }
    friend constexpr bool operator!=(RenderFrameResult lhs, Value rhs)
    {
        return !(lhs == rhs);
    }
    friend constexpr bool operator!=(Value lhs, RenderFrameResult rhs)
    {
        return !(lhs == rhs);
    }

    Value value = kUnchanged;
};

class Renderer {
public:
    explicit Renderer(
        RendererProjectSession& project_session,
        const EffectPackageIndex* effect_package_index = nullptr);
    ~Renderer();

    bool initEngine(const EngineInitParams* params);
    void shutdown();

    RenderFrameResult renderFrame(bool force_present = true);
    bool hasActiveProject() const;

    void setClearColor(float r, float g, float b, float a);
    void clear();

    // Context lifecycle — platform calls these on context loss/restore.
    // Context must be rebound before calling onContextRestored().
    void onContextLost();
    void onContextRestored();

    void setViewport(int x, int y, int width, int height);

    // Read the last rendered frame (RGBA, top-to-bottom) into dst.
    // dst must hold at least width * height * 4 bytes.
    // stride is the row pitch in bytes; pass 0 to use width*4.
    bool readPixels(void* dst, int stride);
    bool readPixels(
        void* dst,
        int stride,
        const ReadbackPboMetadata& queued_metadata,
        ReadbackPboMetadata* out_published_metadata,
        bool allow_frame_drop = false);
    bool presentOutputToCurrentSurface(int surface_width, int surface_height);
    void setPreviewFrameDropPolicy(bool allow_frame_drop);
    void setPreviewPlaybackActive(bool active);
    void setHardwareCapabilities(const media::HardwareCapabilities* hardware_caps);
    void setPreferredDecodeBackend(MediaDecodeBackend backend);

    bool needsContinuousRendering() const; // Call this instead of frameDirty
    void requestCompositionRender();
    void requestOverlayRender();

    // Input — forwarded from Flutter / platform layer.
    bool handlePointer(const EnginePointerEvent& event);

    inline static ImFont* g_fontIcons = nullptr;

    int getViewportWidth() const { return m_viewportWidth; }
    int getViewportHeight() const { return m_viewportHeight; }
    std::uint32_t activeCompositionId() const;
    std::int64_t activeFrameIndex() const;
    bool activeCompositionFrameIntervalUs(
        std::uint64_t* out_frame_interval_us) const;
    bool hasPendingPresentationReadback() const {
        return m_presentation.pboRingHasPendingValidReadback();
    }
    const FrameCacheStats& frameCacheStats() const { return m_frameCache.stats(); }
    RendererMemoryDiagnostics memoryDiagnostics() const;

    PaintLayerRuntime* getActivePaintLayerRuntime();
    bool setViewportCameraContext(const EngineViewportCameraContext& context);
    bool panViewportByOutput(double output_dx, double output_dy);
    bool zoomViewportAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor);
    bool resetViewportCamera();
    bool setViewportActualSize();
    bool setViewportSamplingMode(ViewportSamplingMode mode);
    bool setViewportProxyLevel(RasterProxyLevel level);
    const LastCompositionRenderInfo& lastRenderInfo() const {
        return m_compositionRenderer.lastRenderInfo();
    }
    void setTransparencyBackground(
        TransparencyBackgroundMode mode,
        float r,
        float g,
        float b);
    bool setTransformOverlaySettings(
        const EngineTransformOverlaySettings& settings);
    bool pickViewportTransformTarget(
        float x,
        float y,
        EngineViewportTransformPickResult* out_result);
    bool getViewportCameraSnapshot(
        EngineViewportCameraSnapshot* out_snapshot) const;
    void setBrushSettings(const BrushSettings& settings);
    const BrushSettings* getBrushSettings() const;
    int applyBrushSettings(const BrushSettings& settings);
    bool loadBrushPreset(const std::string& preset_name);
    bool reloadAllShaders();
    bool renderRasterPayloadThumbnailRgba8(
        const EngineRasterPayloadThumbnailRequest& request,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes,
        EngineRasterPayloadThumbnailResult* out_result);

private:
    friend class RendererProjectSession;
    friend class RendererBrushInput;
    friend class TransformOverlayController;

    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;
    ViewportCameraController m_cameraController;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    RendererProjectSession& m_projectSession;
    const EffectPackageIndex* m_effectPackageIndex = nullptr;
    LayerCompositePass m_layerCompositePass;
    EffectExecutor m_effectExecutor;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheConfig m_frameCacheConfig;
    FrameCacheStats m_lastLoggedFrameCacheStats;
    RasterRuntimeResidencyStats m_lastLoggedResidencyStats;
    RasterPayloadStoreIoStats m_lastLoggedPayloadStoreStats;
    EffectResultStoreStats m_lastLoggedEffectResultStoreStats;
    ThumbnailRenderer m_thumbnailRenderer;
    RendererPresentation m_presentation;
    ViewportOverlay m_viewportOverlay;
    TransformOverlayController m_transformOverlayController;

    RendererBrushInput m_brushInput;
    bool  m_contentDirty        = false;
    bool m_previewPlaybackActive = false;
    bool m_previewFrameDropAllowed = true;
    RasterProxyLevel m_viewportProxyLevel = RasterProxyLevel::Full;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    RendererBrushInputDeps makeBrushInputDeps();
    TransformOverlayContext makeTransformOverlayContext();
    bool ensureActivePaintLayerRuntime();
    bool ensureActivePaintLayerRuntimeForEdit();
    bool renderActiveCompositionFrame();
    bool resolveResponsivePreviewTarget(
        const Composition& composition,
        int* out_width,
        int* out_height) const;
    int presentationOutputWidth() const;
    int presentationOutputHeight() const;
    PresentOutputRect resolvePresentOutputRect() const;
    bool mapOutputPointToComposition(
        float output_x,
        float output_y,
        bool require_inside,
        bool clamp_to_bounds,
        float* out_composition_x,
        float* out_composition_y) const;
    bool presentCompositionWithOverlay(const Framebuffer* composition_output);
    bool readbackOutputPixels(
        void* dst,
        int stride,
        const ReadbackPboMetadata& queued_metadata = ReadbackPboMetadata{},
        ReadbackPboMetadata* out_published_metadata = nullptr,
        bool allow_frame_drop = false);
    void logFrameCacheDiagnosticsIfNeeded();
    bool renderViewportOverlayFrame();
    bool initializeOverlay();
    bool routePointerToViewportOverlay(const EnginePointerEvent& event);
    void resetEditPreviewState();
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
