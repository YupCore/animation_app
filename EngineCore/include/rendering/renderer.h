#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/shader.h"
#include "rendering/canvas.h"
#include "project/project_document.h"
#include "engine_api.h"
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct ImFont;

namespace AnimationAPP
{

struct RasterLayerRuntimeState {
    std::uint32_t width = 0u;
    std::uint32_t height = 0u;
    std::unique_ptr<Canvas> canvas;
};

struct RasterLayerBinding {
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    std::uint32_t runtime_index = 0u;
};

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

    // File dialog integration — platform hooks this and shows native/flutter picker.
    // Callback receives (requestId, isSave). Returns result via deliverDialogResult.
    void setDialogCallback(DialogRequestCallback cb);
    void deliverDialogResult(bool isSave, const std::string& path);

    inline static ImFont* g_fontIcons = nullptr;

    int& getViewportWidth() { return m_viewportWidth; }
    int& getViewportHeight() { return m_viewportHeight; }

    Canvas* getCanvas();
    bool saveActiveRasterLayerToFile(const std::string& path);
    bool loadActiveRasterLayerFromFile(const std::string& path);

private:
    int m_viewportWidth  = 0;
    int m_viewportHeight = 0;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    bool m_frameTimerStarted = false;

    std::vector<RasterLayerRuntimeState> m_rasterLayerRuntimeStates;
    std::vector<RasterLayerBinding> m_rasterLayerBindings;
    ProjectDocument m_projectDocument;
    Framebuffer m_renderFBO;
    std::shared_ptr<Shader> m_presentShader;
    std::vector<uint8_t> m_readbackScratch;
    GLuint m_presentVao = 0;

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
    bool routePointerToActiveRasterLayer(const EnginePointerEvent& event);
    bool syncActiveRasterLayerDimensionsFromCanvas();
    Canvas* findActiveCanvas();
    const Canvas* findActiveCanvas() const;
};

} // namespace AnimationAPP

void checkGLError(const char* operation);
