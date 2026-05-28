#pragma once

#include "engine_api.h"
#include "project/renderer_project_session.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/composition_renderer.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/renderer_presentation.h"
#include "rendering/thumbnail_renderer.h"
#include "rendering/viewport_camera_controller.h"
#include "rendering/viewport_overlay.h"

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

class EngineCommandHandler;
class EngineInstance;

enum class RenderFrameResult {
    kUnchanged,
    kOverlayOnlyPublished,
    kCameraOnlyPublished,
    kPublished,
    kFailed,
};

class Renderer {
public:
    Renderer();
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
    void readPixels(void* dst, int stride);

    bool needsContinuousRendering() const; // Call this instead of frameDirty
    void requestFrame();

    // Input — forwarded from Flutter / platform layer.
    bool handlePointer(const EnginePointerEvent& event);

    inline static ImFont* g_fontIcons = nullptr;

    int& getViewportWidth() { return m_viewportWidth; }
    int& getViewportHeight() { return m_viewportHeight; }
    std::uint32_t activeCompositionId() const;
    std::int64_t activeFrameIndex() const;
    RendererProjectSession& projectSession() { return m_projectSession; }
    const RendererProjectSession& projectSession() const { return m_projectSession; }

    PaintLayerRuntime* getActivePaintLayerRuntime();

private:
    friend class RendererProjectSession;
    friend class RendererBrushInput;
    friend class EngineInstance;

    bool setViewportCameraContext(const EngineViewportCameraContext& context);
    bool panViewportByOutput(double output_dx, double output_dy);
    bool zoomViewportAtOutput(
        double anchor_output_x,
        double anchor_output_y,
        double zoom_factor);
    bool resetViewportCamera();
    bool setViewportActualSize();
    bool setViewportSamplingMode(ViewportSamplingMode mode);
    bool setTransformOverlaySettings(
        const EngineTransformOverlaySettings& settings);
    bool getViewportCameraSnapshot(
        EngineViewportCameraSnapshot* out_snapshot) const;

    void setBrushSettings(const BrushSettings& settings);
    const BrushSettings* getBrushSettings() const;
    int applyBrushSettings(const BrushSettings& settings);
    bool loadBrushPreset(const std::string& preset_name);

    bool renderThumbnailRgba8(
        const EngineThumbnailRequest& request,
        std::uint8_t* out_pixels,
        std::size_t out_pixel_bytes,
        EngineThumbnailResult* out_result);
    void invalidateActiveCompositionFrameCache();

    struct DirtyState {
        bool content_dirty = false;
        bool camera_dirty = false;
        bool overlay_dirty = false;
    };

    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;
    ViewportCameraController m_cameraController;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    RendererProjectSession m_projectSession;
    LayerCompositePass m_layerCompositePass;
    OnionSkinPass m_onionSkinPass;
    EffectPass m_effectPass;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheConfig m_frameCacheConfig{8u, 64u};
    ThumbnailRenderer m_thumbnailRenderer;
    RendererPresentation m_presentation;
    ViewportOverlay m_viewportOverlay;
    EngineTransformOverlaySettings m_transformOverlaySettings =
        engine_transform_overlay_settings_defaults_v1();

    RendererBrushInput m_brushInput;
    bool  m_contentDirty        = false;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    bool ensureActivePaintLayerRuntime();
    bool ensureActivePaintLayerRuntimeForEdit();
    bool renderActiveCompositionFrame();
    int presentationOutputWidth() const;
    int presentationOutputHeight() const;
    PresentOutputRect resolvePresentOutputRect() const;
    bool mapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const;
    DirtyState collectDirtyState(
        bool force_present,
        bool paint_content_dirty) const;
    void clearDirtyState();
    bool renderViewportOverlayFrame();
    bool initializeOverlay();
    bool routePointerToViewportOverlay(const EnginePointerEvent& event);
    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void resetEditPreviewState();
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
