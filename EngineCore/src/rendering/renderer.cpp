#include "rendering/renderer.h"
#include "rendering/gl/gl_resource.h"
#include "platform/log.h"
#include "platform/time.h"
#include <string>
#include <glm.hpp>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include "utils/icon_lib.h"
#include "generated/fonts.h"
#include "generated/images.h"
#include <cstring>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>
#include "core/constants.h"
#include "utils/utilities.h"

namespace AnimationAPP
{
    namespace fs = std::filesystem;
    using json = nlohmann::json;
    static float GetUIScale()
    {
#if defined(PLATFORM_ANDROID)
        return 2.5f;
#else
        return 1.0f;
#endif
    }

    Renderer::Renderer() {}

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
        if (m_canvas) {
            m_canvas->shutdown();
            m_canvas.reset();
        }

        if (ImGui::GetCurrentContext()) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }

        IconLib::Shutdown();
    }

    void Renderer::render()
    {
        // Bind offscreen FBO — platform reads pixels from here after each render.
        if (m_renderFBO.isValid())
            m_renderFBO.bind(/*setViewport=*/true);

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // Delta time
        auto frameNow = Time::now();
        double dt = 0.0;
        if (m_frameTimerStarted)
            dt = Time::elapsedSeconds(m_lastFrameTime, frameNow);
        m_lastFrameTime     = frameNow;
        m_frameTimerStarted = true;

        // Flush pending file ops (written by deliverDialogResult / engine_save / engine_load)
        {
            std::lock_guard<std::mutex> lock(m_dialogMutex);
            if (!m_pendingSavePath.empty()) {
                m_canvas->saveToFile(m_pendingSavePath);
                m_pendingSavePath.clear();
            }
            if (!m_pendingLoadPath.empty()) {
                m_canvas->loadFromFile(m_pendingLoadPath);
                m_pendingLoadPath.clear();
            }
        }

        // Advance canvas compositing (brush strokes → FBO ping-pong)
        m_canvas->update();

        // Canvas compositing binds scratch/work/default FBOs internally.
        // Restore the platform-readback target before drawing the display image.
        if (m_renderFBO.isValid())
            m_renderFBO.bind(/*setViewport=*/true);

        // ImGui frame — bare canvas blit, no editor shell.
        // Flutter owns all UI; ImGui stays linked for future viewport overlays/gizmos.
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2((float)m_viewportWidth, (float)m_viewportHeight);
        io.DeltaTime   = dt > 0.0 ? (float)dt : 1.0f / 60.0f;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();

        // Full-viewport canvas background — no title bar, no decorations, no input capture.
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2((float)m_viewportWidth, (float)m_viewportHeight));
        ImGui::Begin("##canvas_bg", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoInputs);
        ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
        if (m_canvas && m_canvas->isValid()) {
            ImGui::Image(
                reinterpret_cast<void*>(static_cast<intptr_t>(m_canvas->getDisplayTextureID())),
                ImVec2((float)m_viewportWidth, (float)m_viewportHeight),
                ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        }
        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // Restore default FBO — platform plugin owns swap/present.
        Framebuffer::bindDefault();
    }

    void Renderer::recreateImGuiResources()
    {
        if (ImGui::GetCurrentContext()) {
            if (ImGui::GetIO().BackendRendererName != nullptr)
                ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }

        ImGui::CreateContext();

#if defined(USING_GLES)
        ImGui_ImplOpenGL3_Init("#version 300 es");
#else
        ImGui_ImplOpenGL3_Init("#version 330");
#endif

        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        io.ConfigWindowsMoveFromTitleBarOnly = true;
        io.MouseDrawCursor         = false;
        io.ConfigWindowsResizeFromEdges = true;

        io.Fonts->Clear();
        float fontSize = 14.0f;
        ImFontConfig fontConfig;
        fontConfig.FontDataOwnedByAtlas = false;
        io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfGilroy), sizeof(Resources::ttfGilroy),
            fontSize, &fontConfig);
        g_fontIcons = io.Fonts->AddFontFromMemoryTTF(
            reinterpret_cast<void*>(Resources::ttfIcons), sizeof(Resources::ttfIcons),
            fontSize * 2, &fontConfig);
        io.Fonts->Build();

        auto& style = ImGui::GetStyle();
        style.WindowRounding  = 0.0f;
        style.WindowBorderSize = 0.0f;
        style.WindowPadding   = ImVec2(0, 0);

#if defined(PLATFORM_ANDROID)
        style.GrabMinSize   = 40.0f;
        style.ScrollbarSize = 35.0f;
        style.FramePadding  = ImVec2(12, 10);
        style.ItemSpacing   = ImVec2(12, 12);
        style.ItemInnerSpacing = ImVec2(10, 10);
        style.TouchExtraPadding = ImVec2(5.0f, 5.0f);
        style.WindowBorderSize  = 0.0f;
        style.WindowTitleAlign  = ImVec2(0.5f, 0.5f);
#endif

        ImGui::StyleColorsDark();
        auto* colors = style.Colors;
        colors[ImGuiCol_WindowBg]       = ImVec4(0.08f, 0.08f, 0.09f, 0.94f);
        colors[ImGuiCol_Header]         = ImVec4(0.20f, 0.25f, 0.35f, 0.80f);
        colors[ImGuiCol_HeaderHovered]  = ImVec4(0.26f, 0.35f, 0.50f, 0.80f);
        colors[ImGuiCol_HeaderActive]   = ImVec4(0.30f, 0.45f, 0.65f, 1.00f);
        colors[ImGuiCol_Button]         = ImVec4(0.15f, 0.15f, 0.18f, 1.00f);
        colors[ImGuiCol_ButtonHovered]  = ImVec4(0.24f, 0.24f, 0.28f, 1.00f);
        colors[ImGuiCol_ButtonActive]   = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    }

    void Renderer::onContextLost()
    {
        ENGINE_LOG("App entering background - Backing up canvas...");
        if (m_canvas) m_canvas->backup();

        ENGINE_LOG("OpenGL Context Lost - Cleaning up resources");
        GLResourceManager::instance().onContextLost();

        if (ImGui::GetCurrentContext()) {
            ImGui_ImplOpenGL3_Shutdown();
            ImGui::DestroyContext();
        }
    }

    void Renderer::onContextRestored()
    {
        ENGINE_LOG("OpenGL Context Restored - Re-initializing");

        // Context is already rebound by the platform layer before this call.
        initializeGLFunctions();
        recreateImGuiResources();
        IconLib::ReloadAllIcons();

        GLResourceManager::instance().setPostRecreateCallback([this]() {
            if (m_canvas) m_canvas->onResourcesRecreated();
        });
        if (!GLResourceManager::instance().onContextRestored()) {
            ENGINE_LOG_ERROR("Renderer::onContextRestored - resource recreation failed");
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

        if (width == m_viewportWidth && height == m_viewportHeight)
            return;

        m_viewportWidth  = width;
        m_viewportHeight = height;
        glViewport(x, y, width, height);

        if (m_renderFBO.isValid()) {
            m_renderFBO.destroy();
            if (!m_renderFBO.create("RendererOutput", width, height, false,
                    GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR, GL_CLAMP_TO_EDGE)) {
                ENGINE_LOG_ERROR("Renderer::setViewport - failed to recreate render FBO");
            }
        }

        m_readbackScratch.clear();
    }

    void Renderer::readPixels(void* dst, int stride)
    {
        if (!dst || !m_renderFBO.isValid()) return;

        const int w = m_viewportWidth;
        const int h = m_viewportHeight;
        if (w <= 0 || h <= 0) return;

        const int rowBytes = (stride > 0) ? stride : w * 4;

        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_renderFBO.getID());

        if (rowBytes == w * 4) {
            // Flip rows: GL stores bottom-to-top, callers expect top-to-bottom.
            m_readbackScratch.resize(static_cast<size_t>(w) * h * 4);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, m_readbackScratch.data());
            uint8_t* out = static_cast<uint8_t*>(dst);
            for (int row = 0; row < h; ++row) {
                std::memcpy(out + row * rowBytes,
                            m_readbackScratch.data() + (h - 1 - row) * w * 4,
                            static_cast<size_t>(w) * 4);
            }
        } else {
            // Non-packed stride — flip row by row.
            uint8_t* out = static_cast<uint8_t*>(dst);
            std::vector<uint8_t> rowBuf(static_cast<size_t>(w) * 4);
            for (int row = 0; row < h; ++row) {
                int glRow = h - 1 - row;
                glReadPixels(0, glRow, w, 1, GL_RGBA, GL_UNSIGNED_BYTE, rowBuf.data());
                std::memcpy(out + row * rowBytes, rowBuf.data(), static_cast<size_t>(w) * 4);
            }
        }

        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }

    bool Renderer::needsContinuousRendering() const
    {
        if (!m_canvas) return false;

        // Render while a stroke is active. Airbrush and other time-based modes
        // may still request continuous updates via Canvas::needsContinuousRendering().
        return m_canvas->isDrawing() || m_canvas->needsContinuousRendering();
    }

    void Renderer::handlePointer(const EnginePointerEvent& event)
    {
        if (!m_canvas || !m_canvas->isValid()) return;

        // Feed position into ImGui IO (for future overlay/gizmo hit-testing).
        ImGuiIO& io = ImGui::GetIO();
        io.MousePos = ImVec2(event.x, event.y);

        // Map viewport coords → canvas pixel coords.
        float canvasX = 0.0f, canvasY = 0.0f;
        if (m_viewportWidth > 0 && m_viewportHeight > 0) {
            canvasX = event.x / (float)m_viewportWidth  * (float)m_canvas->getWidth();
            canvasY = event.y / (float)m_viewportHeight * (float)m_canvas->getHeight();
        }

        // Approximate dt from last rendered frame (render() and handlePointer share the mutex).
        float dt = m_frameTimerStarted
            ? (float)Time::elapsedSeconds(m_lastFrameTime, Time::now())
            : 1.0f / 60.0f;

        double now = Time::getTicksSec();

        switch (event.type) {
        case ENGINE_POINTER_DOWN:
            m_penDown       = true;
            io.MouseDown[0] = true;
            if (event.kind == ENGINE_POINTER_KIND_STYLUS) {
                m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penTilt.x   = event.tilt_x;
                m_penTilt.y   = event.tilt_y;
            } else {
                m_smoothPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penPressure    = m_smoothPressure;
            }
            if (!m_isDrawing) {
                m_canvas->beginStroke(StrokePoint(glm::vec2(canvasX, canvasY), m_penPressure, m_penTilt, now));
                m_isDrawing = true;
            }
            break;

        case ENGINE_POINTER_MOVE:
            if (event.kind == ENGINE_POINTER_KIND_STYLUS) {
                m_penPressure = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_penTilt.x   = event.tilt_x;
                m_penTilt.y   = event.tilt_y;
            } else {
                float target     = event.pressure > 0.0f ? event.pressure : 1.0f;
                m_smoothPressure = glm::mix(m_smoothPressure, target, 0.3f);
                m_penPressure    = m_smoothPressure;
            }
            if (m_isDrawing && m_penDown) {
                m_canvas->continueStroke(StrokePoint(glm::vec2(canvasX, canvasY), m_penPressure, m_penTilt, now), dt);
            } else {
                m_canvas->updateHoverPosition(glm::vec2(canvasX, canvasY), now);
            }
            break;

        case ENGINE_POINTER_UP:
        case ENGINE_POINTER_CANCEL:
            m_penDown       = false;
            m_penPressure   = 1.0f;
            io.MouseDown[0] = false;
            if (m_isDrawing) {
                m_canvas->endStroke();
                m_isDrawing = false;
            }
            break;
        }
    }

    void Renderer::setDialogCallback(DialogRequestCallback cb)
    {
        m_dialogCallback = std::move(cb);
    }

    void Renderer::deliverDialogResult(bool isSave, const std::string& path)
    {
        std::lock_guard<std::mutex> lock(m_dialogMutex);
        if (isSave) {
            m_pendingSavePath = path;
        } else {
            m_pendingLoadPath = path;
        }
    }

    bool Renderer::initEngine(const EngineInitParams* params)
    {
        m_viewportWidth  = params->viewport_width;
        m_viewportHeight = params->viewport_height;


        //     // Wire renderer dialog requests → Flutter callback.
        // setDialogCallback(
        // [this](int requestId, bool isSave) {
        //     {
        //         std::lock_guard<std::mutex> lk(m_dialogMapMutex);
        //         m_pendingDialogs[requestId] = isSave;
        //     }
        //     if (core->dialogCb)
        //         core->dialogCb(core, requestId, isSave ? 1 : 0, core->dialogData);
        // });

        // GL function loading (desktop only — platform already bound the context)
        if (!initializeGLFunctions()) {
            ENGINE_LOG_ERROR("Failed to initialize OpenGL functions");
            return false;
        }

        ENGINE_LOG("OpenGL Version: %s", glGetString(GL_VERSION));
        ENGINE_LOG("GLSL Version: %s", glGetString(GL_SHADING_LANGUAGE_VERSION));
        ENGINE_LOG("Renderer: %s", glGetString(GL_RENDERER));

        setViewport(0, 0, m_viewportWidth, m_viewportHeight);

        // Initialize ImGui
        recreateImGuiResources();

        if (!m_renderFBO.create("RendererOutput", m_viewportWidth, m_viewportHeight, /*depth=*/false,
                GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR, GL_CLAMP_TO_EDGE)) {
            ENGINE_LOG_ERROR("Failed to create render FBO");
            return false;
        }

        checkGLError("Renderer initialization");

        IconLib::LoadIconFromMem("AAIcon", Resources::appIconPNG, sizeof(Resources::appIconPNG));

        m_canvas = std::make_unique<Canvas>();
        if (!m_canvas->initialize(m_viewportWidth, m_viewportHeight)) {
            ENGINE_LOG_ERROR("Failed to initialize canvas");
            return false;
        }

        return true;
    }

    EngineResponse Renderer::handleCommand(int type, const char* payload, size_t payload_size)
    {
        EngineResponse response{};
        if (!m_canvas) {
            response.statusCode = -2;
            return response;
        }

        response.statusCode = -1; // Default to unhandled/unknown command

        switch (type) {
            case ENGINE_COMMAND_BRUSH_SETTINGS_GET:
            {
                auto settings = m_canvas->getBrushSettings();
                json settingsJson = settings;
                std::vector<uint8_t> data = json::to_msgpack(settingsJson);
                m_commandResponseScratch.assign(data.begin(), data.end());

                response.json_payload = m_commandResponseScratch.empty()
                    ? nullptr
                    : m_commandResponseScratch.data();
                response.payload_size = m_commandResponseScratch.size();
                response.statusCode = 0;
                break;
            }
            case ENGINE_COMMAND_BRUSH_SETTINGS_SET:
            {
                if (!payload || payload_size == 0) {
                    response.statusCode = 1;
                    break;
                }
                try {
                    std::vector<uint8_t> bytes(payload, payload + payload_size);
                    json settingsJson = json::from_msgpack(bytes);
                    auto settings = settingsJson.get<BrushSettings>();
                    response.statusCode = m_canvas->applyBrushSettings(settings);
                } catch (...) {
                    response.statusCode = 2;
                }
                break;
            }
            case ENGINE_COMMAND_BRUSH_PRESET_LIST:
            {
                std::vector<std::string> presetNames;
                std::string brushDir = Utilities::getPrefDir("brushes/");
                if (!brushDir.empty() && fs::exists(brushDir)) {
                    for (const auto& entry : fs::directory_iterator(brushDir)) {
                        if (entry.path().extension() == BRUSH_FILE_EXT) {
                            presetNames.push_back(entry.path().stem().generic_string());
                        }
                    }
                }

                std::sort(presetNames.begin(), presetNames.end());
                json names = presetNames;
                std::vector<uint8_t> data = json::to_msgpack(names);
                m_commandResponseScratch.assign(data.begin(), data.end());
                response.json_payload = m_commandResponseScratch.empty()
                    ? nullptr
                    : m_commandResponseScratch.data();
                response.payload_size = m_commandResponseScratch.size();
                response.statusCode = 0;
                break;
            }
            case ENGINE_COMMAND_BRUSH_PRESET_LOAD:
            {
                if (!payload || payload_size == 0) {
                    response.statusCode = 1;
                    break;
                }
                try {
                    std::vector<uint8_t> bytes(payload, payload + payload_size);
                    json cmdJson = json::from_msgpack(bytes);
                    const std::string presetName = cmdJson.value("name", "");
                    if (presetName.empty()) {
                        response.statusCode = 2;
                        break;
                    }
                    response.statusCode = m_canvas->loadBrushPreset(presetName) ? 0 : 3;
                } catch (...) {
                    response.statusCode = 4;
                }
                break;
            }
            default:
                response.statusCode = -1;
                response.json_payload = nullptr;
                response.payload_size = 0;
                break;
        }
        return response;
    }

} // namespace AnimationAPP

void checkGLError(const char* operation)
{
    GLenum error;
    while ((error = glGetError()) != GL_NO_ERROR) {
        ENGINE_LOG_ERROR("OpenGL Error after %s: 0x%x", operation, error);
    }
}
