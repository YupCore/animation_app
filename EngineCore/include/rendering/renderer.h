#pragma once

#include "rendering/gl/shader.h"
#include "rendering/gl/texture.h"
#include "rendering/canvas.h"
#include <memory>
#include <mutex>

struct ImFont;

namespace AnimationAPP
{
    class Renderer {
    public:
        Renderer();
        ~Renderer();

        bool initialize(SDL_Window* window);
        void shutdown();

        void render();

        void setClearColor(float r, float g, float b, float a);
        void clear();

        SDL_GLContext getContext() const { return glContext; }

        // Context restoration for Android/Mobile
        void onContextLost();
        void onContextRestored();

        // Viewport management
        void setViewport(int x, int y, int width, int height);

        void recreateImGuiResources();

        inline static ImFont* g_fontIcons = nullptr;

        // File Dialog Callbacks
        static void SDLCALL onSaveDialog(void* userdata, const char* const* filelist, int filter);
        static void SDLCALL onLoadDialog(void* userdata, const char* const* filelist, int filter);

    private:
        SDL_GLContext glContext;
        SDL_Window* window;
        bool m_needsLayoutReset = true;
        
        std::unique_ptr<Canvas> m_canvas;
        bool m_brushToolActive = false;
        bool m_isDrawing = false;
        float m_penPressure = 1.0f;  // Current pen/touch pressure (0.0 to 1.0)
        float m_smoothPressure = 1.0f; // Smoothed pressure for touch inputs
        glm::vec2 m_penTilt = glm::vec2(0.0f, 0.0f); // Current pen tilt (X, Y)
        bool m_penDown = false;      // Track if pen/finger is touching

        // File Dialog State
        std::mutex m_dialogMutex;
        std::string m_pendingSavePath;
        std::string m_pendingLoadPath;
        Uint64 m_lastCounter = 0;

        bool initializeGLFunctions();

    public:
        // Handle pen/touch events for pressure sensitivity
        void handlePenEvent(const SDL_Event& event);
    };
}

// Helper function to check GL errors
void checkGLError(const char* operation);
