#pragma once

#include "engine_api.h"
#include "rendering/gl/framebuffer.h"

struct ImGuiContext;

namespace AnimationAPP {

class GizmoOverlay {
public:
    bool initialize();
    void shutdown();

    void setViewport(int width, int height);
    void setEnabled(bool enabled);
    bool enabled() const { return m_enabled; }

    void submitPointerEvent(
        const EnginePointerEvent& event,
        float output_x,
        float output_y);
    void render(Framebuffer& output_target);

private:
    bool ensureContext();
    void shutdownContext();

    int m_viewportWidth = 0;
    int m_viewportHeight = 0;
    bool m_initialized = false;
    bool m_enabled = false;
    ImGuiContext* m_context = nullptr;
};

} // namespace AnimationAPP
