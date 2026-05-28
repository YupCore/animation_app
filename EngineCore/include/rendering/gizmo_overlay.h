#pragma once

#include "engine_api.h"
#include "rendering/gl/framebuffer.h"

#include <array>

struct ImGuiContext;

namespace AnimationAPP {

enum class TransformOverlayRectTarget : std::uint8_t {
    None = 0u,
    MoveRegion = 1u,
    Pivot = 2u,
    Handle0 = 3u,
    Handle1 = 4u,
    Handle2 = 5u,
    Handle3 = 6u,
    Handle4 = 7u,
    Handle5 = 8u,
    Handle6 = 9u,
    Handle7 = 10u,
};

struct TransformOverlayRectInteraction {
    bool valid = false;
    bool drag_began = false;
    bool drag_ended = false;
    bool drag_canceled = false;
    TransformOverlayRectTarget target = TransformOverlayRectTarget::None;
    float output_x = 0.0f;
    float output_y = 0.0f;
};

struct TransformOverlayRectGeometry {
    bool visible = false;
    std::array<float, 8> corners_xy = {
        0.0f, 0.0f,
        0.0f, 0.0f,
        0.0f, 0.0f,
        0.0f, 0.0f,
    }; // TL, TR, BR, BL
    float pivot_x = 0.0f;
    float pivot_y = 0.0f;
    float center_x = 0.0f;
    float center_y = 0.0f;
    float handle_size_px = 10.0f;
};

class GizmoOverlay {
public:
    bool initialize();
    void shutdown();

    void setViewport(int width, int height);
    void setEnabled(bool enabled);
    bool enabled() const { return m_enabled; }
    void setTransformOverlaySettings(
        const EngineTransformOverlaySettings& settings);
    void setTransformRectGeometry(const TransformOverlayRectGeometry& geometry);
    bool wantsPointerCapture() const;

    TransformOverlayRectInteraction submitPointerEvent(
        const EnginePointerEvent& event,
        float output_x,
        float output_y);
    void render(Framebuffer& output_target);

private:
    bool ensureContext();
    void shutdownContext();
    TransformOverlayRectTarget hitTestRect(float output_x, float output_y) const;
    static bool pointInsideParallelogram(
        float px,
        float py,
        const std::array<float, 8>& corners_xy);
    static bool pointNear(
        float px,
        float py,
        float tx,
        float ty,
        float radius);
    void drawRectOverlay();

    int m_viewportWidth = 0;
    int m_viewportHeight = 0;
    bool m_initialized = false;
    bool m_enabled = false;
    EngineTransformOverlayMode m_mode = ENGINE_TRANSFORM_OVERLAY_MODE_RECT;
    EngineTransformOverlayBoundsPolicy m_boundsPolicy =
        ENGINE_TRANSFORM_OVERLAY_BOUNDS_SOURCE;
    std::uint32_t m_activeCompositionId = 0u;
    std::uint32_t m_activeLayerId = 0u;
    TransformOverlayRectGeometry m_rectGeometry = {};
    float m_lastPointerOutputX = 0.0f;
    float m_lastPointerOutputY = 0.0f;
    bool m_hasPointerPosition = false;
    bool m_primaryButtonDown = false;
    TransformOverlayRectTarget m_hoverTarget = TransformOverlayRectTarget::None;
    TransformOverlayRectTarget m_activeTarget = TransformOverlayRectTarget::None;
    ImGuiContext* m_context = nullptr;
};

} // namespace AnimationAPP
