#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/composition_renderer.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/paint_edit_session.h"
#include "rendering/readback_buffer.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/present_pass.h"
#include "rendering/raster_layer_runtime.h"
#include "rendering/viewport_overlay.h"

#include <chrono>
#include <string>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

enum class RenderFrameResult {
    kUnchanged,
    kRendered,
    kFailed,
};

struct RenderViewport {
    std::uint32_t id = 0u;
    std::uint32_t composition_id = 0u;
    int width = 0;
    int height = 0;
    Framebuffer output;
    ReadbackBuffer readback;
    FrameTime last_rendered_frame;
    bool dirty = true;
    bool has_rendered_frame = false;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool initEngine(const EngineInitParams* params);
    void shutdown();

    RenderFrameResult renderFrame(bool force_present = true);
    std::uint32_t createRenderViewport(std::uint32_t composition_id, int width, int height);
    bool resizeRenderViewport(std::uint32_t viewport_id, int width, int height);
    bool setRenderViewportComposition(std::uint32_t viewport_id, std::uint32_t composition_id);
    RenderFrameResult renderViewportFrame(
        std::uint32_t viewport_id,
        FrameTime timeline_frame,
        bool force_present = true);
    void readViewportPixels(std::uint32_t viewport_id, void* dst, int stride);
    bool getRenderViewportSize(std::uint32_t viewport_id, int* out_width, int* out_height) const;
    bool destroyRenderViewport(std::uint32_t viewport_id);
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

    void setBrushSettings(const BrushSettings& settings);
    const BrushSettings* getActiveBrushSettings() const;
    int applyBrushSettings(const BrushSettings& settings);
    bool loadBrushPreset(const std::string& preset_name);

    inline static ImFont* g_fontIcons = nullptr;

    int& getViewportWidth() { return m_viewportWidth; }
    int& getViewportHeight() { return m_viewportHeight; }

    PaintLayerRuntime* getActivePaintLayerRuntime();
    bool createProject(const ProjectSettings& settings);
    const ProjectSettings& projectSettings() const;
    bool getProjectSnapshot(
        EngineProjectSnapshot* out_snapshot,
        EngineCompositionSummary* out_compositions,
        std::uint32_t composition_capacity) const;
    bool updateProjectSettings(const ProjectSettings& settings);
    bool updateCompositionSettings(
        std::uint32_t composition_id,
        const CompositionCreateParams& settings);
    bool createComposition(
        const CompositionCreateParams& params,
        std::uint32_t* out_composition_id);
    bool setDefaultComposition(std::uint32_t composition_id);
    bool createRasterLayer(
        std::uint32_t composition_id,
        RasterExposureMode exposure_mode,
        std::uint32_t* out_layer_id);
    bool createCompositionLayer(
        std::uint32_t parent_composition_id,
        std::uint32_t source_composition_id,
        std::uint32_t* out_layer_id);
    bool setActiveComposition(std::uint32_t composition_id);
    bool setActiveLayer(std::uint32_t composition_id, std::uint32_t layer_id);
    bool setActiveFrame(FrameTime frame);
    bool saveProjectToFile(const std::string& path);
    bool loadProjectFromFile(const std::string& path);
    bool importImageToActiveRasterLayer(const char* path, bool fit_to_layer_bounds);
    bool saveActiveRasterLayerToFile(const std::string& path);
    bool loadActiveRasterLayerFromFile(const std::string& path);
    void invalidateActiveCompositionFrameCache();

private:
    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    RasterLayerRuntimeTable m_rasterLayerRuntimes;
    ProjectDocument m_projectDocument;
    Framebuffer m_renderFBO;
    LayerCompositePass m_layerCompositePass;
    OnionSkinPass m_onionSkinPass;
    EffectPass m_effectPass;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheConfig m_frameCacheConfig{8u, 64u};
    Framebuffer m_activeLayerUnderlayFBO;
    PresentPass m_presentPass;
    ReadbackBuffer m_readbackBuffer;
    ViewportOverlay m_viewportOverlay;
    std::vector<RenderViewport> m_renderViewports;
    std::uint32_t m_nextRenderViewportId = 1u;

    PaintEditSession m_paintEditSession;
    bool  m_frameDirty      = false;
    bool m_strokeInputDirty = false;
    bool m_hasActiveProject = false;
    EnginePointerEvent m_lastBrushPreviewEvent{};
    bool m_hasBrushPreviewEvent = false;
    bool m_brushPreviewDirty = false;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    bool ensureActivePaintLayerRuntime();
    bool renderActiveCompositionFrame();
    RenderViewport* findRenderViewport(std::uint32_t viewport_id);
    const RenderViewport* findRenderViewport(std::uint32_t viewport_id) const;
    bool readFramebufferPixels(Framebuffer& framebuffer, ReadbackBuffer& readback, void* dst, int stride);
    bool initializeOverlay();
    bool routePointerToViewportOverlay(const EnginePointerEvent& event);
    bool routePointerToActiveRasterLayer(const EnginePointerEvent& event);
    bool prepareActiveLayerBrushUnderlay(PaintLayerRuntime& active_runtime);
    bool buildActiveBrushTipPreview(BrushTipPreview* out_preview);
    void invalidateCompositionAndParents(std::uint32_t composition_id);
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
