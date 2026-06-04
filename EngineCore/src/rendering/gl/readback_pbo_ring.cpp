#include "rendering/gl/readback_pbo_ring.h"

#include "platform/log.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/render_debug.h"

#include <cstring>

namespace AnimationAPP {

namespace {

constexpr GLbitfield kMapReadBits = GL_MAP_READ_BIT;

} // namespace

ReadbackPboRing::ReadbackPboRing() = default;

ReadbackPboRing::~ReadbackPboRing() {
    flush();
}

const char* ReadbackPboRing::lastOutcomeName() const {
    switch (m_last_outcome) {
    case LastOutcome::Ok:
        return "ok";
    case LastOutcome::SkipNoFence:
        return "skip_no_fence";
    case LastOutcome::SkipBadArguments:
        return "skip_bad_args";
    case LastOutcome::SkipAllocFailed:
        return "skip_alloc_failed";
    case LastOutcome::SkipBlitFailed:
        return "skip_blit_failed";
    case LastOutcome::SkipTimeoutWriteSlot:
        return "skip_timeout_write_slot";
    case LastOutcome::SkipTimeoutReadSlot:
        return "skip_timeout_read_slot";
    case LastOutcome::WaitFailed:
        return "wait_failed";
    case LastOutcome::MapFailed:
        return "map_failed";
    }
    return "unknown";
}

bool ReadbackPboRing::isReady() const {
    if (m_width <= 0 || m_height <= 0) {
        return false;
    }
    for (const Slot& slot : m_slots) {
        if (slot.pbo == 0u) {
            return false;
        }
    }
    return true;
}

bool ReadbackPboRing::isPrimed() const {
    if (!isReady()) {
        return false;
    }
    for (const Slot& slot : m_slots) {
        if (slot.fence != nullptr) {
            return true;
        }
    }
    return false;
}

bool ReadbackPboRing::allocateSlot(Slot& slot, int width, int height) {
    destroySlot(slot);
    glGenBuffers(1, &slot.pbo);
    if (slot.pbo == 0u) {
        return false;
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.pbo);
    glBufferData(
        GL_PIXEL_PACK_BUFFER,
        static_cast<GLsizeiptr>(width) * static_cast<GLsizeiptr>(height) * 4,
        nullptr,
        GL_STREAM_READ);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    return true;
}

void ReadbackPboRing::destroySlot(Slot& slot) {
    if (slot.fence) {
        glDeleteSync(slot.fence);
        slot.fence = nullptr;
    }
    if (slot.pbo != 0u) {
        glDeleteBuffers(1, &slot.pbo);
        slot.pbo = 0u;
    }
}

void ReadbackPboRing::flush() {
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    for (Slot& slot : m_slots) {
        destroySlot(slot);
    }
    m_write_index = 0u;
    m_width = 0;
    m_height = 0;
}

bool ReadbackPboRing::ensureSize(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    if (m_width == width && m_height == height && isReady()) {
        return true;
    }
    flush();
    m_width = width;
    m_height = height;
    for (Slot& slot : m_slots) {
        if (!allocateSlot(slot, width, height)) {
            ENGINE_LOG_ERROR(
                "ReadbackPboRing::ensureSize - PBO allocation failed at %dx%d",
                width,
                height);
            flush();
            return false;
        }
    }
    return true;
}

bool ReadbackPboRing::readFramebufferRgba8FlippedTopToBottom(
    const Framebuffer& src,
    Framebuffer& flipped_dst,
    void* dst,
    int dst_stride) {
    if (!dst || !src.isValid() || !flipped_dst.isValid()) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    const int w = src.getWidth();
    const int h = src.getHeight();
    if (w <= 0 || h <= 0) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    if (flipped_dst.getWidth() != w || flipped_dst.getHeight() != h) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    const int row_bytes = (dst_stride > 0) ? dst_stride : w * 4;
    if (row_bytes < w * 4) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    if (!ensureSize(w, h)) {
        ENGINE_LOG_ERROR("ReadbackPboRing - ensureSize failed");
        m_last_outcome = LastOutcome::SkipAllocFailed;
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] pbo_ring outcome=skip_alloc_failed w=%d h=%d",
                w,
                h);
        }
        return false;
    }

    // Step 1: GPU-side flipped blit. Make sure the PBO is not bound
    // here: some drivers reject the blit if GL_PIXEL_PACK_BUFFER
    // carries a non-zero name from a previous call (the readback in
    // step 2 binds the PBO for the async write).
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.getID());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, flipped_dst.getID());
    glBlitFramebuffer(
        0, h,
        w, 0,
        0, 0,
        w, h,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    const GLenum blit_err = glGetError();
    if (blit_err != 0) {
        ENGINE_LOG_ERROR(
            "ReadbackPboRing - glBlitFramebuffer failed err=0x%x src=%u dst=%u",
            static_cast<unsigned>(blit_err),
            static_cast<unsigned>(src.getID()),
            static_cast<unsigned>(flipped_dst.getID()));
        m_last_outcome = LastOutcome::SkipBlitFailed;
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] pbo_ring outcome=skip_blit_failed err=0x%x",
                static_cast<unsigned>(blit_err));
        }
    }

    // Step 2: async PBO write. The "current" slot is the one we are
    // about to overwrite this frame; advance the index afterwards.
    const std::uint32_t just_written_index = m_write_index;
    Slot& write_slot = m_slots[just_written_index];
    if (write_slot.fence) {
        // We are about to overwrite a PBO that may still be in
        // flight. Wait for the previous fence so the driver does not
        // race the GPU against itself. Use the same 1 ms budget.
        const GLenum wait =
            glClientWaitSync(write_slot.fence, 0, kFenceTimeoutNs);
        if (wait == GL_TIMEOUT_EXPIRED) {
            // GPU is still finishing the previous write into this
            // PBO. Skip this frame's readback entirely; the next
            // call will retry the overwrite and the read.
            m_last_outcome = LastOutcome::SkipTimeoutWriteSlot;
            if (playback_trace_enabled()) {
                ENGINE_LOG(
                    "[playback.trace] pbo_ring outcome=skip_timeout_write_slot "
                    "write_index=%u w=%d h=%d",
                    just_written_index,
                    w,
                    h);
            }
            return false;
        }
        if (wait == GL_WAIT_FAILED) {
            ENGINE_LOG_ERROR(
                "ReadbackPboRing - glClientWaitSync failed on overwrite");
            m_last_outcome = LastOutcome::WaitFailed;
            return false;
        }
        glDeleteSync(write_slot.fence);
        write_slot.fence = nullptr;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, flipped_dst.getID());
    {
        const ScopedPackAlignment pack_alignment(1);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, write_slot.pbo);
        const int row_pixels = row_bytes / 4;
        if (row_pixels != w) {
            glPixelStorei(GL_PACK_ROW_LENGTH, row_pixels);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    }
    write_slot.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!write_slot.fence) {
        ENGINE_LOG_ERROR("ReadbackPboRing - glFenceSync returned null");
        m_last_outcome = LastOutcome::WaitFailed;
        return false;
    }
    m_write_index = (m_write_index + 1u) % kDepth;

    // Step 3: read the *previous* slot -- the one written at the call
    // before this one. Its index is one before just_written_index
    // (mod N). We are allowed to copy its bytes into `dst` only after
    // the GPU has finished writing them.
    const std::uint32_t read_slot_index =
        (just_written_index + kDepth - 1u) % kDepth;
    Slot& read_slot = m_slots[read_slot_index];
    if (!read_slot.fence) {
        // First readback: nothing in flight. The bytes themselves
        // are still in `dst` from the async glReadPixels call --
        // glReadPixels with a PBO bound writes the bytes into the
        // PBO, not into the client pointer. The client pointer still
        // holds whatever the caller passed in, so we cannot return
        // success yet.
        m_last_outcome = LastOutcome::SkipNoFence;
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] pbo_ring outcome=skip_no_fence w=%d h=%d",
                w,
                h);
        }
        return false;
    }
    const GLenum wait_status =
        glClientWaitSync(read_slot.fence, 0, kFenceTimeoutNs);
    if (wait_status == GL_TIMEOUT_EXPIRED) {
        // GPU is behind. Drop this frame's readback. We will retry
        // on the next tick with the same slot, by which point the
        // fence should have fired.
        m_last_outcome = LastOutcome::SkipTimeoutReadSlot;
        if (playback_trace_enabled()) {
            ENGINE_LOG(
                "[playback.trace] pbo_ring outcome=skip_timeout_read_slot "
                "read_index=%u w=%d h=%d",
                read_slot_index,
                w,
                h);
        }
        return false;
    }
    if (wait_status == GL_WAIT_FAILED) {
        ENGINE_LOG_ERROR(
            "ReadbackPboRing - glClientWaitSync failed on read");
        m_last_outcome = LastOutcome::WaitFailed;
        return false;
    }
    glDeleteSync(read_slot.fence);
    read_slot.fence = nullptr;

    glBindBuffer(GL_PIXEL_PACK_BUFFER, read_slot.pbo);
    const std::size_t copy_bytes =
        static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u;
    void* mapped = glMapBufferRange(
        GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(copy_bytes), kMapReadBits);
    if (!mapped) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
        ENGINE_LOG_ERROR("ReadbackPboRing - glMapBufferRange returned null");
        m_last_outcome = LastOutcome::MapFailed;
        return false;
    }
    if (row_bytes == w * 4) {
        std::memcpy(dst, mapped, copy_bytes);
    } else {
        const std::uint8_t* src_rows = static_cast<const std::uint8_t*>(mapped);
        auto* dst_rows = static_cast<std::uint8_t*>(dst);
        for (int row = 0; row < h; ++row) {
            std::memcpy(
                dst_rows + static_cast<std::size_t>(row) * row_bytes,
                src_rows + static_cast<std::size_t>(row) * w * 4,
                static_cast<std::size_t>(w) * 4u);
        }
    }
    glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    m_last_outcome = LastOutcome::Ok;
    if (playback_trace_enabled()) {
        ENGINE_LOG(
            "[playback.trace] pbo_ring outcome=ok w=%d h=%d size_bytes=%llu",
            w,
            h,
            static_cast<unsigned long long>(copy_bytes));
    }
    return true;
}

} // namespace AnimationAPP
