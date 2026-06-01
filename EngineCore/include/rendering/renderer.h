#pragma once

#include "engine_api.h"
#include "project/renderer_project_session.h"
#include "rendering/raster/paint_layer_runtime.h"
#include "rendering/composition/composition_renderer.h"
#include "rendering/passes/effect_pass.h"
#include "rendering/composition/frame_cache.h"
#include "rendering/composition/frame_cache_invalidator.h"
#include "rendering/composition/layer_composite_pass.h"
#include "rendering/renderer_brush_input.h"
#include "rendering/renderer_frame_plan.h"
#include "rendering/presentation/renderer_presentation.h"
#include "rendering/presentation/thumbnail_renderer.h"
#include "rendering/viewport_camera_controller.h"
#include "rendering/overlays/transform_overlay_controller.h"
#include "rendering/overlays/viewport_overlay.h"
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
class EngineInstance;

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

class Renderer : public RendererBrushInputHost, public TransformOverlayHost {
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
    bool presentOutputToCurrentSurface(int surface_width, int surface_height);

    bool needsContinuousRendering() const; // Call this instead of frameDirty
    void requestFrame();

    // Input — forwarded from Flutter / platform layer.
    bool handlePointer(const EnginePointerEvent& event);

    inline static ImFont* g_fontIcons = nullptr;

    int getViewportWidth() const { return m_viewportWidth; }
    int getViewportHeight() const { return m_viewportHeight; }
    std::uint32_t activeCompositionId() const;
    std::int64_t activeFrameIndex() const;
    const RendererFramePlan& lastFramePlan() const { return m_lastFramePlan; }
    RendererProjectSession& projectSession() { return m_projectSession; }
    const RendererProjectSession& projectSession() const { return m_projectSession; }

    PaintLayerRuntime* getActivePaintLayerRuntime();

private:
    friend class RendererProjectSession;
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
    void setTransparencyBackground(
        TransparencyBackgroundMode mode,
        float r,
        float g,
        float b);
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

    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;
    ViewportCameraController m_cameraController;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    RendererProjectSession m_projectSession;
    LayerCompositePass m_layerCompositePass;
    EffectPass m_effectPass;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheInvalidator m_frameCacheInvalidator;
    FrameCacheConfig m_frameCacheConfig{8u, 64u};
    ThumbnailRenderer m_thumbnailRenderer;
    RendererFramePlan m_lastFramePlan;
    RendererPresentation m_presentation;
    ViewportOverlay m_viewportOverlay;
    TransformOverlayController m_transformOverlayController;

    RendererBrushInput m_brushInput;
    bool  m_contentDirty        = false;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    ProjectDocument& transformProjectDocument() override;
    const ProjectDocument& transformProjectDocument() const override;
    RasterLayerRuntimeTable& transformRasterLayerRuntimes() override;
    CompositionRenderer& transformCompositionRenderer() override;
    ThumbnailRenderer& transformThumbnailRenderer() override;
    LayerCompositePass& transformLayerCompositePass() override;
    ViewportCameraController& transformCameraController() override;
    const ViewportCameraController& transformCameraController() const override;
    ViewportOverlay& transformViewportOverlay() override;
    RendererBrushInput& transformBrushInput() override;
    RendererBrushInputHost& transformBrushInputHost() override;
    bool transformOutputValid() const override;
    int transformOutputWidth() const override;
    int transformOutputHeight() const override;
    Framebuffer& transformOutputFramebuffer() override;
    FrameCacheInvalidator& transformFrameCacheInvalidator() override;
    void transformRequestFrame() override;
    ProjectDocument& brushInputProjectDocument() override;
    const ProjectDocument& brushInputProjectDocument() const override;
    RasterLayerRuntimeTable& brushInputRasterLayerRuntimes() override;
    const RasterLayerRuntimeTable& brushInputRasterLayerRuntimes() const override;
    CompositionRenderer& brushInputCompositionRenderer() override;
    const ViewportCameraController& brushInputCameraController() const override;
    ViewportOverlay& brushInputViewportOverlay() override;
    int brushInputViewportWidth() const override;
    int brushInputViewportHeight() const override;
    int brushInputOutputWidth() const override;
    int brushInputOutputHeight() const override;
    bool brushInputFrameTimerStarted() const override;
    std::chrono::steady_clock::time_point brushInputLastFrameTime() const override;
    bool brushInputEnsureActivePaintLayerRuntimeForEdit() override;
    bool brushInputMapOutputPointerToComposition(
        const EnginePointerEvent& output_event,
        bool require_inside,
        bool clamp_to_bounds,
        EnginePointerEvent* out_composition_event) const override;
    bool brushInputFinalizeCommittedBrushStroke(
        PaintLayerRuntime& active_runtime) override;
    void brushInputResetEditPreviewState() override;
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
    bool contentDirty() const;
    void markContentDirty();
    void clearContentDirty();
    DirtyState collectDirtyState(
        const PaintLayerRuntime* active_canvas,
        bool force_present,
        bool paint_content_dirty) const;
    void clearDirtyState(const DirtyState& dirty_state);
    bool executeRendererFramePlan(
        RendererFramePlan* plan,
        const Framebuffer* composition_output,
        const PresentOutputRect* present_rect,
        void* readback_dst,
        int readback_stride);
    bool presentCompositionWithOverlay(const Framebuffer* composition_output);
    bool readbackOutputPixelsWithPlan(void* dst, int stride);
    bool renderViewportOverlayFrame();
    bool initializeOverlay();
    bool routePointerToViewportOverlay(const EnginePointerEvent& event);
    void invalidateCompositionAndParents(std::uint32_t composition_id);
    void invalidateLayerAndParents(std::uint32_t composition_id, std::uint32_t layer_id);
    void resetEditPreviewState();
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
