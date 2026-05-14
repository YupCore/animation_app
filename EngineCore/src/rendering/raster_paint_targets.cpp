#include "rendering/raster_paint_targets.h"

#include "platform/log.h"

#include <utility>

namespace AnimationAPP {

namespace {

bool create_canvas_buffer(
    const char* name,
    std::shared_ptr<Framebuffer>& framebuffer,
    int width,
    int height) {
    framebuffer = std::make_shared<Framebuffer>();
    return framebuffer->create(
        name,
        width,
        height,
        false,
        GL_RGBA16F,
        GL_RGBA,
        GL_FLOAT,
        GL_NEAREST,
        GL_CLAMP_TO_EDGE);
}

} // namespace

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

    scratch = std::make_shared<Framebuffer>();
    scratch_stores_color = false;
    if (!scratch->create(
            "ScratchFBO",
            width,
            height,
            false,
            GL_R16F,
            GL_RED,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE)) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create scratch framebuffer");
        return false;
    }

    if (!create_canvas_buffer("Ping", buffer_a, width, height)) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create ping framebuffer");
        return false;
    }
    if (!create_canvas_buffer("Pong", buffer_b, width, height)) {
        ENGINE_LOG("RasterPaintTargets::initialize - Failed to create pong framebuffer");
        return false;
    }

    clean_source = buffer_a.get();
    work_dest = buffer_b.get();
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

    Framebuffer* old_display = work_dest ? work_dest : clean_source;
    const int old_width = width;
    const int old_height = height;

    RasterPaintTargets resized_targets;
    if (!resized_targets.initialize(target_width, target_height)) {
        return false;
    }

    resized_targets.scratch->clear(0.0f, 0.0f, 0.0f, 0.0f);
    resized_targets.buffer_a->clear(1.0f, 1.0f, 1.0f, 1.0f);
    resized_targets.buffer_b->clear(1.0f, 1.0f, 1.0f, 1.0f);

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
            GL_LINEAR);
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
    scratch.reset();
    buffer_a.reset();
    buffer_b.reset();
    smudge_state_a.reset();
    smudge_state_b.reset();
    clean_source = nullptr;
    work_dest = nullptr;
    smudge_state_read = nullptr;
    smudge_state_write = nullptr;
    width = 0;
    height = 0;
    scratch_stores_color = false;
}

bool RasterPaintTargets::ensureScratchFormat(bool stores_color) {
    if (scratch && scratch->isValid() && scratch_stores_color == stores_color) {
        return true;
    }

    const GLint internal_format = stores_color ? GL_RGBA16F : GL_R16F;
    const GLenum format = stores_color ? GL_RGBA : GL_RED;
    if (!scratch) {
        scratch = std::make_shared<Framebuffer>();
    }

    if (!scratch->create(
            "ScratchFBO",
            width,
            height,
            false,
            internal_format,
            format,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE)) {
        ENGINE_LOG("RasterPaintTargets::ensureScratchFormat - Failed to create scratch framebuffer");
        return false;
    }

    scratch_stores_color = stores_color;
    scratch->clear(0.0f, 0.0f, 0.0f, 0.0f);
    return true;
}

bool RasterPaintTargets::ensureSmudgeStateTargets() {
    if (smudge_state_a && smudge_state_a->isValid() && smudge_state_b &&
        smudge_state_b->isValid()) {
        return true;
    }

    smudge_state_a = std::make_shared<Framebuffer>();
    smudge_state_b = std::make_shared<Framebuffer>();
    if (!smudge_state_a->create(
            "SmudgeStateA",
            256,
            1,
            false,
            GL_RGBA16F,
            GL_RGBA,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE) ||
        !smudge_state_b->create(
            "SmudgeStateB",
            256,
            1,
            false,
            GL_RGBA16F,
            GL_RGBA,
            GL_FLOAT,
            GL_NEAREST,
            GL_CLAMP_TO_EDGE)) {
        ENGINE_LOG(
            "RasterPaintTargets::ensureSmudgeStateTargets - Failed to create smudge state targets");
        smudge_state_a.reset();
        smudge_state_b.reset();
        smudge_state_read = nullptr;
        smudge_state_write = nullptr;
        return false;
    }

    smudge_state_read = smudge_state_a.get();
    smudge_state_write = smudge_state_b.get();
    clearSmudgeStateTargets();
    return true;
}

void RasterPaintTargets::clearSmudgeStateTargets() {
    if (smudge_state_a && smudge_state_a->isValid()) {
        smudge_state_a->clear(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (smudge_state_b && smudge_state_b->isValid()) {
        smudge_state_b->clear(0.0f, 0.0f, 0.0f, 0.0f);
    }
    smudge_state_read = smudge_state_a.get();
    smudge_state_write = smudge_state_b.get();
}

void RasterPaintTargets::swapCanvasPingPong() {
    std::swap(clean_source, work_dest);
}

void RasterPaintTargets::swapSmudgePingPong() {
    std::swap(smudge_state_read, smudge_state_write);
}

} // namespace AnimationAPP
