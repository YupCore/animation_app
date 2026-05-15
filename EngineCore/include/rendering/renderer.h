#pragma once

#include "engine_api.h"
#include "project/project_document.h"
#include "rendering/paint_layer_runtime.h"
#include "rendering/composition_renderer.h"
#include "rendering/effect_pass.h"
#include "rendering/frame_cache.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/readback_buffer.h"
#include "rendering/layer_composite_pass.h"
#include "rendering/onion_skin_pass.h"
#include "rendering/present_pass.h"
#include "rendering/raster_layer_runtime.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

class Renderer {
public:
    using DialogRequestCallback = std::function<void(int requestId, bool isSave)>;

    Renderer();
    ~Renderer();

    bool initEngine(const EngineInitParams* params);
    void shutdown();

    void render();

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

    void recreateImGuiResources();

    // Input — forwarded from Flutter / platform layer.
    bool handlePointer(const EnginePointerEvent& event);

    void setBrushSettings(const BrushSettings& settings);
    const BrushSettings* getActiveBrushSettings() const;
    int applyBrushSettings(const BrushSettings& settings);
    bool loadBrushPreset(const std::string& preset_name);

    // File dialog integration — platform hooks this and shows native/flutter picker.
    // Callback receives (requestId, isSave). Returns result via deliverDialogResult.
    void setDialogCallback(DialogRequestCallback cb);
    void deliverDialogResult(bool isSave, const std::string& path);

    inline static ImFont* g_fontIcons = nullptr;

    int& getViewportWidth() { return m_viewportWidth; }
    int& getViewportHeight() { return m_viewportHeight; }

    PaintLayerRuntime* getActivePaintLayerRuntime();
    bool createProject(const ProjectSettings& settings);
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

    std::vector<RasterLayerRuntimeState> m_rasterLayerRuntimeStates;
    std::vector<RasterLayerBinding> m_rasterLayerBindings;
    ProjectDocument m_projectDocument;
    Framebuffer m_renderFBO;
    LayerCompositePass m_layerCompositePass;
    OnionSkinPass m_onionSkinPass;
    EffectPass m_effectPass;
    CompositionRenderer m_compositionRenderer;
    FrameCache m_frameCache;
    FrameCacheConfig m_frameCacheConfig{8u, 64u};
    PresentPass m_presentPass;
    ReadbackBuffer m_readbackBuffer;

    bool  m_isDrawing       = false;
    float m_penPressure     = 1.0f;
    float m_smoothPressure  = 1.0f;
    glm::vec2 m_penTilt     = glm::vec2(0.0f);
    bool  m_penDown         = false;
    bool  m_frameDirty      = false;

    // File dialog state
    DialogRequestCallback m_dialogCallback;
    std::mutex  m_dialogMutex;
    std::string m_pendingSavePath;
    std::string m_pendingLoadPath;
    int  m_nextDialogRequestId = 0;

    bool initializeGLFunctions();
    bool initializeProjectDocumentDefaults();
    bool rebuildRasterLayerRuntimeBindings();
    bool ensureRasterLayerRuntimeForActiveLayer();
    bool renderActiveCompositionFrame();
    bool routePointerToActiveRasterLayer(const EnginePointerEvent& event);
    PaintLayerRuntime* findActivePaintLayerRuntime();
    const PaintLayerRuntime* findActivePaintLayerRuntime() const;
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
