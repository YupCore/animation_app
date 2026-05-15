#pragma once

#include "engine_api.h"

#include <cstdint>

namespace AnimationAPP {

class PaintLayerRuntime;

struct PaintEditSessionContext {
    int viewport_width = 0;
    int viewport_height = 0;
    std::uint32_t composition_id = 0u;
    std::uint32_t layer_id = 0u;
    float dt = 1.0f / 60.0f;
    double now_seconds = 0.0;
};

struct PaintEditSessionResult {
    bool frame_dirty = false;
    bool stroke_committed = false;
};

class PaintEditSession {
public:
    void reset();
    bool isDrawing() const { return m_isDrawing; }
    bool penDown() const { return m_penDown; }

    PaintEditSessionResult handlePointer(
        const EnginePointerEvent& event,
        PaintLayerRuntime& runtime,
        const PaintEditSessionContext& context);

private:
    bool m_isDrawing = false;
    float m_penPressure = 1.0f;
    float m_smoothPressure = 1.0f;
    float m_penTiltX = 0.0f;
    float m_penTiltY = 0.0f;
    bool m_penDown = false;
};

} // namespace AnimationAPP
