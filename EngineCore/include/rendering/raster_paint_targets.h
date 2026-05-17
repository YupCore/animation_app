#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/two_attachment_framebuffer.h"
#include <cstdint>

namespace AnimationAPP {

enum class RasterPaintTargetSlot : std::uint8_t {
    None = 0u,
    BufferA = 1u,
    BufferB = 2u,
    LiveNext = 3u,
};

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
    void copyWorkRectToLive(int x, int y, int w, int h);
    void swapCanvasPingPong();
    void swapWorkAndLiveNext();

private:
    Framebuffer* target(RasterPaintTargetSlot slot);
    const Framebuffer* target(RasterPaintTargetSlot slot) const;
    void syncPointers();
    void moveFrom(RasterPaintTargets&& other);

    RasterPaintTargetSlot clean_source_slot = RasterPaintTargetSlot::None;
    RasterPaintTargetSlot work_dest_slot = RasterPaintTargetSlot::None;
    RasterPaintTargetSlot live_next_slot = RasterPaintTargetSlot::None;
};

} // namespace AnimationAPP
