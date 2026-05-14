#pragma once

#include "rendering/gl/framebuffer.h"

#include <memory>

namespace AnimationAPP {

struct RasterPaintTargets {
    std::shared_ptr<Framebuffer> scratch;
    std::shared_ptr<Framebuffer> buffer_a;
    std::shared_ptr<Framebuffer> buffer_b;
    Framebuffer* clean_source = nullptr;
    Framebuffer* work_dest = nullptr;

    std::shared_ptr<Framebuffer> smudge_state_a;
    std::shared_ptr<Framebuffer> smudge_state_b;
    Framebuffer* smudge_state_read = nullptr;
    Framebuffer* smudge_state_write = nullptr;

    int width = 0;
    int height = 0;
    bool scratch_stores_color = false;

    bool initialize(int target_width, int target_height);
    bool resize(int target_width, int target_height);
    bool recreate(int target_width, int target_height);
    void shutdown();

    bool ensureScratchFormat(bool stores_color);
    bool ensureSmudgeStateTargets();
    void clearSmudgeStateTargets();
    void swapCanvasPingPong();
    void swapSmudgePingPong();
};

} // namespace AnimationAPP
