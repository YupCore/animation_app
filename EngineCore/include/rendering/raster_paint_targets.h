#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/two_attachment_framebuffer.h"

namespace AnimationAPP {

struct RasterPaintTargets {
    Framebuffer coverage_scratch_storage;
    Framebuffer color_scratch_storage;
    Framebuffer buffer_a_storage;
    Framebuffer buffer_b_storage;
    Framebuffer canvas_sample_storage;
    Framebuffer live_next_storage;
    TwoAttachmentFramebuffer filter_scratch_storage;
    Framebuffer* scratch = nullptr;
    Framebuffer* coverage_scratch = nullptr;
    Framebuffer* color_scratch = nullptr;
    Framebuffer* buffer_a = nullptr;
    Framebuffer* buffer_b = nullptr;
    Framebuffer* canvas_sample = nullptr;
    Framebuffer* live_next = nullptr;
    Framebuffer* clean_source = nullptr;
    Framebuffer* work_dest = nullptr;

    int width = 0;
    int height = 0;
    bool scratch_stores_color = false;

    RasterPaintTargets() = default;
    RasterPaintTargets(const RasterPaintTargets&) = delete;
    RasterPaintTargets& operator=(const RasterPaintTargets&) = delete;
    RasterPaintTargets(RasterPaintTargets&& other) noexcept;
    RasterPaintTargets& operator=(RasterPaintTargets&& other) noexcept;

    bool initialize(int target_width, int target_height);
    bool resize(int target_width, int target_height);
    bool recreate(int target_width, int target_height);
    void shutdown();

    bool selectScratchFormat(bool stores_color);
    bool ensureLiveSamplingTargets();
    void swapCanvasPingPong();
    void swapWorkAndLiveNext();

private:
    void relinkPointersFrom(RasterPaintTargets&& other);
};

} // namespace AnimationAPP
