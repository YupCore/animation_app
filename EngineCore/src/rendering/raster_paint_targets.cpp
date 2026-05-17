#include "rendering/raster_paint_targets.h"

#include "platform/log.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"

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
    relinkPointersFrom(std::move(other));
}

RasterPaintTargets& RasterPaintTargets::operator=(RasterPaintTargets&& other) noexcept {
    if (this != &other) {
        shutdown();
        relinkPointersFrom(std::move(other));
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
            make_filter_result_texture_desc(width, height),
            make_mask_texture_desc(width, height))) {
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

    clean_source = buffer_a;
    work_dest = buffer_b;
    canvas_sample = nullptr;
    live_next = nullptr;
    smudge_state_a = nullptr;
    smudge_state_b = nullptr;
    smudge_state_read = nullptr;
    smudge_state_write = nullptr;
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

    resized_targets.coverage_scratch->clear(0.0f, 0.0f, 0.0f, 0.0f);
    resized_targets.color_scratch->clear(0.0f, 0.0f, 0.0f, 0.0f);
    resized_targets.filter_scratch_storage.clear(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    resized_targets.buffer_a->clear(0.0f, 0.0f, 0.0f, 0.0f);
    resized_targets.buffer_b->clear(0.0f, 0.0f, 0.0f, 0.0f);

    if (old_display && old_display->isValid()) {
        old_display->bind(false, GL_READ_FRAMEBUFFER);
        resized_targets.buffer_a->bind(false, GL_DRAW_FRAMEBUFFER);
        glBlitFramebuffer(
            0,
            0,
            old_width,
            old_height,
            0,
            0,
            target_width,
            target_height,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
        Framebuffer::bindDefault();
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
    smudge_state_a_storage.destroy();
    smudge_state_b_storage.destroy();
    scratch = nullptr;
    coverage_scratch = nullptr;
    color_scratch = nullptr;
    buffer_a = nullptr;
    buffer_b = nullptr;
    canvas_sample = nullptr;
    live_next = nullptr;
    smudge_state_a = nullptr;
    smudge_state_b = nullptr;
    clean_source = nullptr;
    work_dest = nullptr;
    smudge_state_read = nullptr;
    smudge_state_write = nullptr;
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
    scratch->clear(0.0f, 0.0f, 0.0f, 0.0f);
    return true;
}

bool RasterPaintTargets::ensureSmudgeStateTargets() {
    if (smudge_state_a && smudge_state_a->isValid() && smudge_state_b &&
        smudge_state_b->isValid()) {
        return true;
    }

    const TextureDesc color_desc = make_filter_result_texture_desc(256, 1);
    const TextureDesc valid_desc = make_mask_texture_desc(256, 1);
    if (!smudge_state_a_storage.create("SmudgeStateA", color_desc, valid_desc) ||
        !smudge_state_b_storage.create("SmudgeStateB", color_desc, valid_desc)) {
        ENGINE_LOG(
            "RasterPaintTargets::ensureSmudgeStateTargets - Failed to create smudge state targets");
        smudge_state_a_storage.destroy();
        smudge_state_b_storage.destroy();
        smudge_state_a = nullptr;
        smudge_state_b = nullptr;
        smudge_state_read = nullptr;
        smudge_state_write = nullptr;
        return false;
    }

    smudge_state_a = &smudge_state_a_storage;
    smudge_state_b = &smudge_state_b_storage;
    smudge_state_read = smudge_state_a;
    smudge_state_write = smudge_state_b;
    clearSmudgeStateTargets();
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RasterPaintTargets::ensureSmudgeStateTargets read_tex=%u write_tex=%u",
            smudge_state_read && smudge_state_read->getColor0Texture()
                ? smudge_state_read->getColor0Texture()->getID()
                : 0,
            smudge_state_write && smudge_state_write->getColor0Texture()
                ? smudge_state_write->getColor0Texture()->getID()
                : 0);
    }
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
    canvas_sample->clear(0.0f, 0.0f, 0.0f, 0.0f);
    live_next->clear(0.0f, 0.0f, 0.0f, 0.0f);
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

void RasterPaintTargets::clearSmudgeStateTargets() {
    if (smudge_state_a && smudge_state_a->isValid()) {
        smudge_state_a->clear(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (smudge_state_b && smudge_state_b->isValid()) {
        smudge_state_b->clear(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    smudge_state_read = smudge_state_a;
    smudge_state_write = smudge_state_b;
}

void RasterPaintTargets::swapCanvasPingPong() {
    std::swap(clean_source, work_dest);
}

void RasterPaintTargets::swapWorkAndLiveNext() {
    std::swap(work_dest, live_next);
}

void RasterPaintTargets::swapSmudgePingPong() {
    std::swap(smudge_state_read, smudge_state_write);
}

void RasterPaintTargets::relinkPointersFrom(RasterPaintTargets&& other) {
    const bool other_has_scratch = other.scratch != nullptr;
    const bool other_has_coverage_scratch = other.coverage_scratch != nullptr;
    const bool other_has_color_scratch = other.color_scratch != nullptr;
    const bool scratch_was_color = other.scratch == &other.color_scratch_storage;
    const bool other_has_buffer_a = other.buffer_a != nullptr;
    const bool other_has_buffer_b = other.buffer_b != nullptr;
    const bool other_has_canvas_sample = other.canvas_sample != nullptr;
    const bool other_has_live_next = other.live_next != nullptr;
    const bool clean_was_a = other.clean_source == &other.buffer_a_storage;
    const bool clean_was_b = other.clean_source == &other.buffer_b_storage;
    const bool clean_was_live_next = other.clean_source == &other.live_next_storage;
    const bool work_was_a = other.work_dest == &other.buffer_a_storage;
    const bool work_was_b = other.work_dest == &other.buffer_b_storage;
    const bool work_was_live_next = other.work_dest == &other.live_next_storage;
    const bool live_next_was_a = other.live_next == &other.buffer_a_storage;
    const bool live_next_was_b = other.live_next == &other.buffer_b_storage;
    const bool other_has_smudge_a = other.smudge_state_a != nullptr;
    const bool other_has_smudge_b = other.smudge_state_b != nullptr;
    const bool smudge_read_was_a =
        other.smudge_state_read == &other.smudge_state_a_storage;
    const bool smudge_write_was_a =
        other.smudge_state_write == &other.smudge_state_a_storage;

    coverage_scratch_storage = std::move(other.coverage_scratch_storage);
    color_scratch_storage = std::move(other.color_scratch_storage);
    buffer_a_storage = std::move(other.buffer_a_storage);
    buffer_b_storage = std::move(other.buffer_b_storage);
    canvas_sample_storage = std::move(other.canvas_sample_storage);
    live_next_storage = std::move(other.live_next_storage);
    filter_scratch_storage = std::move(other.filter_scratch_storage);
    smudge_state_a_storage = std::move(other.smudge_state_a_storage);
    smudge_state_b_storage = std::move(other.smudge_state_b_storage);

    width = other.width;
    height = other.height;
    scratch_stores_color = other.scratch_stores_color;

    coverage_scratch = other_has_coverage_scratch ? &coverage_scratch_storage : nullptr;
    color_scratch = other_has_color_scratch ? &color_scratch_storage : nullptr;
    scratch = nullptr;
    if (other_has_scratch) {
        scratch = scratch_was_color ? color_scratch : coverage_scratch;
    }
    buffer_a = other_has_buffer_a ? &buffer_a_storage : nullptr;
    buffer_b = other_has_buffer_b ? &buffer_b_storage : nullptr;
    canvas_sample = other_has_canvas_sample ? &canvas_sample_storage : nullptr;
    live_next = nullptr;
    if (other_has_live_next) {
        if (live_next_was_a) {
            live_next = buffer_a;
        } else if (live_next_was_b) {
            live_next = buffer_b;
        } else {
            live_next = &live_next_storage;
        }
    }
    if (clean_was_a) {
        clean_source = buffer_a;
    } else if (clean_was_b) {
        clean_source = buffer_b;
    } else if (clean_was_live_next) {
        clean_source = &live_next_storage;
    } else {
        clean_source = nullptr;
    }
    if (work_was_a) {
        work_dest = buffer_a;
    } else if (work_was_b) {
        work_dest = buffer_b;
    } else if (work_was_live_next) {
        work_dest = &live_next_storage;
    } else {
        work_dest = nullptr;
    }

    smudge_state_a = other_has_smudge_a ? &smudge_state_a_storage : nullptr;
    smudge_state_b = other_has_smudge_b ? &smudge_state_b_storage : nullptr;
    smudge_state_read = smudge_read_was_a ? smudge_state_a : smudge_state_b;
    smudge_state_write = smudge_write_was_a ? smudge_state_a : smudge_state_b;

    if (!other.clean_source) {
        clean_source = nullptr;
    }
    if (!other.work_dest) {
        work_dest = nullptr;
    }
    if (!other.smudge_state_read) {
        smudge_state_read = nullptr;
    }
    if (!other.smudge_state_write) {
        smudge_state_write = nullptr;
    }

    other.scratch = nullptr;
    other.coverage_scratch = nullptr;
    other.color_scratch = nullptr;
    other.buffer_a = nullptr;
    other.buffer_b = nullptr;
    other.canvas_sample = nullptr;
    other.live_next = nullptr;
    other.clean_source = nullptr;
    other.work_dest = nullptr;
    other.smudge_state_a = nullptr;
    other.smudge_state_b = nullptr;
    other.smudge_state_read = nullptr;
    other.smudge_state_write = nullptr;
    other.width = 0;
    other.height = 0;
    other.scratch_stores_color = false;
}

} // namespace AnimationAPP
