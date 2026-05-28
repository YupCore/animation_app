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
    void setTransformOverlaySettings(
        const EngineTransformOverlaySettings& settings);
    bool wantsPointerCapture() const;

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
    EngineTransformOverlayMode m_mode = ENGINE_TRANSFORM_OVERLAY_MODE_RECT;
    EngineTransformOverlayBoundsPolicy m_boundsPolicy =
        ENGINE_TRANSFORM_OVERLAY_BOUNDS_SOURCE;
    std::uint32_t m_activeCompositionId = 0u;
    std::uint32_t m_activeLayerId = 0u;
    ImGuiContext* m_context = nullptr;
};

} // namespace AnimationAPP
