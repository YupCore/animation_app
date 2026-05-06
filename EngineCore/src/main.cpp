#include "core/gl_includes.h"
#include "rendering/renderer.h"
#include <cmath>
#include <imgui_impl_sdl3.h>
#include <iostream>

using namespace AnimationAPP;

int main(int argc, char* argv[])
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
        return 1;
    }

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

#if defined(PLATFORM_ANDROID)
    SDL_Window* window = SDL_CreateWindow("AnimationAPP", 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN);
#else
    SDL_Window* window = SDL_CreateWindow("AnimationAPP", 1280, 720, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
#endif

    if (!window)
    {
        SDL_Log("Failed to create window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    Renderer renderer;
    if (!renderer.initialize(window))
    {
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    bool visible = true;
    SDL_Event event;
    Uint64 startTime = SDL_GetTicks();

    while (running)
    {
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_QUIT)
            {
                running = false;
            }
            else if (event.type == SDL_EVENT_WINDOW_RESIZED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            {
                renderer.setViewport(0, 0, (int)event.window.data1, (int)event.window.data2);
            }
            else if (event.type == SDL_EVENT_WINDOW_MINIMIZED || event.type == SDL_EVENT_WINDOW_OCCLUDED)
            {
                visible = false;
            }
            else if (event.type == SDL_EVENT_WINDOW_RESTORED || event.type == SDL_EVENT_WINDOW_EXPOSED)
            {
                visible = true;
            }
            else if (event.type == SDL_EVENT_DID_ENTER_FOREGROUND)
            {
                visible = true;
#if defined(PLATFORM_ANDROID)
                // On Android, foreground entry often means we need to restore context
                SDL_Log("Android: App entered foreground, restoring context...");
                renderer.onContextRestored();
#endif
            }
            else if (event.type == SDL_EVENT_WILL_ENTER_BACKGROUND)
            {
#if defined(PLATFORM_ANDROID)
                renderer.onAppWillEnterBackground();
#endif
            }
            else if (event.type == SDL_EVENT_DID_ENTER_BACKGROUND)
            {
                visible = false;
            }
            else if (event.type == SDL_EVENT_RENDER_DEVICE_RESET || event.type == SDL_EVENT_RENDER_TARGETS_RESET)
            {
                SDL_Log("Render device reset detected!");
                renderer.onContextRestored();
            }
            // Forward pen/touch events for pressure sensitivity
            else if (event.type == SDL_EVENT_PEN_DOWN || event.type == SDL_EVENT_PEN_UP ||
                     event.type == SDL_EVENT_PEN_MOTION || event.type == SDL_EVENT_PEN_AXIS ||
                     event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_UP ||
                     event.type == SDL_EVENT_FINGER_MOTION)
            {
                renderer.handlePenEvent(event);
            }
        }

        if (!visible)
        {
            SDL_Delay(100);
            continue;
        }

        renderer.setClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        renderer.clear();

        renderer.render();
    }

    renderer.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
