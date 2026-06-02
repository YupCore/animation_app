#include "rendering/raster/raster_paint_targets.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/raster/paint_layer_pixel_io.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"

#include <cstring>
#include <utility>

namespace AnimationAPP {

namespace {

bool create_canvas_buffer(
    const char* name,
    Framebuffer& framebuffer,
    Framebuffer** framebuffer_ptr,
    int width,
    int height) {
    if (!framebuffer.create(name, make_linear_canvas_desc(width, height))) {
        *framebuffer_ptr = nullptr;
        return false;
    }
    *framebuffer_ptr = &framebuffer;
    return true;
}

} // namespace

RasterPaintTargets::RasterPaintTargets(RasterPaintTargets&& other) noexcept {
    moveFrom(std::move(other));
}

RasterPaintTargets& RasterPaintTargets::operator=(RasterPaintTargets&& other) noexcept {
    if (this != &other) {
        shutdown();
        moveFrom(std::move(other));
    }
    return *this;
}

bool RasterPaintTargets::initialize(int target_width, int target_height) {
    if (target_width <= 0 || target_height <= 0) {
        ENGINE_LOG(
            "RasterPaintTargets::initialize - Invalid dimensions: %dx%d",
            target_width,
            target_height);
        return false;
    }

    width = target_width;
    height = target_height;

    scratch_stores_color = false;
    if (!coverage_scratch_storage.create(
            "CoverageScratchFBO",
            make_scratch_desc(width, height, /*stores_color=*/false))) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create coverage scratch framebuffer");
        scratch = nullptr;
        return false;
    }
    coverage_scratch = &coverage_scratch_storage;
    if (!color_scratch_storage.create(
            "ColorScratchFBO",
            make_scratch_desc(width, height, /*stores_color=*/true))) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create color scratch framebuffer");
        scratch = nullptr;
        return false;
    }
    color_scratch = &color_scratch_storage;
    if (!filter_scratch_storage.create(
            "FilterScratchFBO",
            make_filter_scratch_desc(width, height))) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create filter scratch framebuffer");
        scratch = nullptr;
        return false;
    }
    scratch = coverage_scratch;

    if (!create_canvas_buffer("Ping", buffer_a_storage, &buffer_a, width, height)) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create ping framebuffer");
        return false;
    }
    if (!create_canvas_buffer("Pong", buffer_b_storage, &buffer_b, width, height)) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create pong framebuffer");
        return false;
    }

    clean_source_slot = RasterPaintTargetSlot::BufferA;
    work_dest_slot = RasterPaintTargetSlot::BufferB;
    syncPointers();
    return true;
}

bool RasterPaintTargets::resize(int target_width, int target_height) {
    if (target_width <= 0 || target_height <= 0) {
        ENGINE_LOG(
            "RasterPaintTargets::resize - Invalid dimensions: %dx%d",
            target_width,
            target_height);
        return false;
    }

    if (target_width == width && target_height == height) {
        return true;
    }

    if (!scratch || !scratch->isValid() || !buffer_a || !buffer_a->isValid() ||
        !buffer_b || !buffer_b->isValid()) {
        return recreate(target_width, target_height);
    }

    Framebuffer* old_display = clean_source ? clean_source : work_dest;
    const int old_width = width;
    const int old_height = height;

    RasterPaintTargets resized_targets;
    if (!resized_targets.initialize(target_width, target_height)) {
        return false;
    }

    GlHelpers::clearFramebuffer(
        *resized_targets.coverage_scratch, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(
        *resized_targets.color_scratch, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(
        resized_targets.filter_scratch_storage, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(
        *resized_targets.buffer_a, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(
        *resized_targets.buffer_b, 0.0f, 0.0f, 0.0f, 0.0f);

    if (old_display && old_display->isValid()) {
        GlHelpers::blitFramebufferColor(
            *old_display,
            0, 0, old_width, old_height,
            *resized_targets.buffer_a,
            0, 0, target_width, target_height,
            GL_NEAREST);
    }

    *this = std::move(resized_targets);
    return true;
}

bool RasterPaintTargets::recreate(int target_width, int target_height) {
    shutdown();
    return initialize(target_width, target_height);
}

void RasterPaintTargets::shutdown() {
    coverage_scratch_storage.destroy();
    color_scratch_storage.destroy();
    buffer_a_storage.destroy();
    buffer_b_storage.destroy();
    canvas_sample_storage.destroy();
    live_next_storage.destroy();
    filter_scratch_storage.destroy();
    scratch = nullptr;
    coverage_scratch = nullptr;
    color_scratch = nullptr;
    buffer_a = nullptr;
    buffer_b = nullptr;
    canvas_sample = nullptr;
    live_next = nullptr;
    clean_source = nullptr;
    work_dest = nullptr;
    clean_source_slot = RasterPaintTargetSlot::None;
    work_dest_slot = RasterPaintTargetSlot::None;
    width = 0;
    height = 0;
    scratch_stores_color = false;
}

bool RasterPaintTargets::selectScratchFormat(bool stores_color) {
    Framebuffer* selected = stores_color ? color_scratch : coverage_scratch;
    if (!selected || !selected->isValid()) {
        return false;
    }
    scratch = selected;
    scratch_stores_color = stores_color;
    GlHelpers::clearFramebuffer(*scratch, 0.0f, 0.0f, 0.0f, 0.0f);
    syncPointers();
    return true;
}

bool RasterPaintTargets::ensureLiveSamplingTargets() {
    if (canvas_sample && canvas_sample->isValid() &&
        live_next && live_next->isValid()) {
        return true;
    }

    if (!create_canvas_buffer(
            "CanvasSample",
            canvas_sample_storage,
            &canvas_sample,
            width,
            height)) {
        ENGINE_LOG("RasterPaintTargets::ensureLiveSamplingTargets - Failed to create canvas sample framebuffer");
        canvas_sample = nullptr;
        return false;
    }
    if (canvas_sample && canvas_sample->getColorTexture()) {
        canvas_sample->getColorTexture()->setParameters(
            GL_LINEAR,
            GL_LINEAR,
            GL_CLAMP_TO_EDGE,
            GL_CLAMP_TO_EDGE);
    }
    if (!create_canvas_buffer(
            "LiveNext",
            live_next_storage,
            &live_next,
            width,
            height)) {
        ENGINE_LOG("RasterPaintTargets::ensureLiveSamplingTargets - Failed to create live next framebuffer");
        live_next = nullptr;
        return false;
    }
    syncPointers();
    GlHelpers::clearFramebuffer(*canvas_sample, 0.0f, 0.0f, 0.0f, 0.0f);
    GlHelpers::clearFramebuffer(*live_next, 0.0f, 0.0f, 0.0f, 0.0f);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintTargets::ensureLiveSamplingTargets canvas_sample_tex=%u live_next_tex=%u size=%dx%d",
            canvas_sample && canvas_sample->getColorTexture()
                ? canvas_sample->getColorTexture()->getID()
                : 0,
            live_next && live_next->getColorTexture()
                ? live_next->getColorTexture()->getID()
                : 0,
            width,
            height);
    }
    return true;
}

bool RasterPaintTargets::importLinearLayerPixels(
    const std::uint8_t* srgb,
    int source_width,
    int source_height) {
    if (!srgb || source_width <= 0 || source_height <= 0 ||
        !clean_source || !work_dest) {
        return false;
    }

    std::vector<std::uint8_t> pixel_copy(
        static_cast<std::size_t>(source_width) *
        static_cast<std::size_t>(source_height) *
        4u);
    std::memcpy(pixel_copy.data(), srgb, pixel_copy.size());
    flip_rows_rgba8(&pixel_copy, source_width, source_height);
    std::vector<float> linear_pixels =
        srgbBytesToLinearFloats(pixel_copy.data(), source_width, source_height);
    clean_source->getColorTexture()->update(
        linear_pixels.data(), 0, 0, source_width, source_height);
    work_dest->getColorTexture()->update(
        linear_pixels.data(), 0, 0, source_width, source_height);
    return true;
}

void RasterPaintTargets::swapCanvasPingPong() {
    std::swap(clean_source_slot, work_dest_slot);
    syncPointers();
}

Framebuffer* RasterPaintTargets::target(RasterPaintTargetSlot slot) {
    switch (slot) {
    case RasterPaintTargetSlot::BufferA:
        return buffer_a;
    case RasterPaintTargetSlot::BufferB:
        return buffer_b;
    case RasterPaintTargetSlot::None:
    default:
        return nullptr;
    }
}

const Framebuffer* RasterPaintTargets::target(RasterPaintTargetSlot slot) const {
    return const_cast<RasterPaintTargets*>(this)->target(slot);
}

void RasterPaintTargets::syncPointers() {
    coverage_scratch = coverage_scratch_storage.isValid() ? &coverage_scratch_storage : nullptr;
    color_scratch = color_scratch_storage.isValid() ? &color_scratch_storage : nullptr;
    scratch = scratch_stores_color ? color_scratch : coverage_scratch;
    buffer_a = buffer_a_storage.isValid() ? &buffer_a_storage : nullptr;
    buffer_b = buffer_b_storage.isValid() ? &buffer_b_storage : nullptr;
    canvas_sample = canvas_sample_storage.isValid() ? &canvas_sample_storage : nullptr;
    live_next = live_next_storage.isValid() ? &live_next_storage : nullptr;
    clean_source = target(clean_source_slot);
    work_dest = target(work_dest_slot);
}

void RasterPaintTargets::moveFrom(RasterPaintTargets&& other) {
    coverage_scratch_storage = std::move(other.coverage_scratch_storage);
    color_scratch_storage = std::move(other.color_scratch_storage);
    buffer_a_storage = std::move(other.buffer_a_storage);
    buffer_b_storage = std::move(other.buffer_b_storage);
    canvas_sample_storage = std::move(other.canvas_sample_storage);
    live_next_storage = std::move(other.live_next_storage);
    filter_scratch_storage = std::move(other.filter_scratch_storage);

    width = other.width;
    height = other.height;
    scratch_stores_color = other.scratch_stores_color;
    clean_source_slot = other.clean_source_slot;
    work_dest_slot = other.work_dest_slot;

    syncPointers();
    other.scratch = nullptr;
    other.coverage_scratch = nullptr;
    other.color_scratch = nullptr;
    other.buffer_a = nullptr;
    other.buffer_b = nullptr;
    other.canvas_sample = nullptr;
    other.live_next = nullptr;
    other.clean_source = nullptr;
    other.work_dest = nullptr;
    other.width = 0;
    other.height = 0;
    other.scratch_stores_color = false;
    other.clean_source_slot = RasterPaintTargetSlot::None;
    other.work_dest_slot = RasterPaintTargetSlot::None;
}

} // namespace AnimationAPP
