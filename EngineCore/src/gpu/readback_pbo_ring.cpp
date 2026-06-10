#include "gpu/readback_pbo_ring.h"

#include "common/log.h"
#include "gpu/framebuffer.h"
#include "gpu/gl_helpers.h"
//#include "rendering/render_debug.h"

#include <chrono>
#include <cstring>

namespace AnimationAPP {

namespace {

constexpr GLbitfield kMapReadBits = GL_MAP_READ_BIT;

} // namespace

ReadbackPboRing::ReadbackPboRing() = default;

ReadbackPboRing::~ReadbackPboRing() {
    flush();
}

bool ReadbackPboRing::isReady() const {
    if (m_width <= 0 || m_height <= 0 || m_row_bytes < m_width * 4) {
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

bool ReadbackPboRing::hasPendingValidReadback() const {
    if (!isReady()) {
        return false;
    }
    for (const Slot& slot : m_slots) {
        if (slot.fence != nullptr && slot.metadata.valid) {
            return true;
        }
    }
    return false;
}

bool ReadbackPboRing::allocateSlot(
    Slot& slot,
    int width,
    int height,
    int row_bytes) {
    destroySlot(slot);
    glGenBuffers(1, &slot.pbo);
    if (slot.pbo == 0u) {
        return false;
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, slot.pbo);
    glBufferData(
        GL_PIXEL_PACK_BUFFER,
        static_cast<GLsizeiptr>(row_bytes) *
            static_cast<GLsizeiptr>(height),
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
    slot.metadata = ReadbackPboMetadata{};
}

void ReadbackPboRing::flush() {
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    for (Slot& slot : m_slots) {
        destroySlot(slot);
    }
    m_write_index = 0u;
    m_width = 0;
    m_height = 0;
    m_row_bytes = 0;
}

bool ReadbackPboRing::ensureSize(int width, int height, int row_bytes) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    const int resolved_row_bytes = row_bytes > 0 ? row_bytes : width * 4;
    if (resolved_row_bytes < width * 4) {
        return false;
    }
    if (m_width == width && m_height == height &&
        m_row_bytes == resolved_row_bytes && isReady()) {
        return true;
    }
    flush();
    m_width = width;
    m_height = height;
    m_row_bytes = resolved_row_bytes;
    for (Slot& slot : m_slots) {
        if (!allocateSlot(slot, width, height, resolved_row_bytes)) {
            ENGINE_LOG_ERROR(
                "ReadbackPboRing::ensureSize - PBO allocation failed at %dx%d stride=%d",
                width,
                height,
                resolved_row_bytes);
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
    int dst_stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata,
    bool allow_frame_drop) {
    if (out_published_metadata) {
        *out_published_metadata = ReadbackPboMetadata{};
    }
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
    const bool can_pack_direct_to_stride = (row_bytes % 4) == 0;
    const int pbo_row_bytes = can_pack_direct_to_stride ? row_bytes : w * 4;
    if (!ensureSize(w, h, pbo_row_bytes)) {
        ENGINE_LOG_ERROR("ReadbackPboRing - ensureSize failed");
        m_last_outcome = LastOutcome::SkipAllocFailed;
        // if (playback_trace_enabled()) {
        //     ENGINE_LOG(
        //         "[playback.trace] pbo_ring outcome=skip_alloc_failed w=%d h=%d",
        //         w,
        //         h);
        // }
        return false;
    }

    // Step 1: GPU-side flipped blit. Make sure the PBO is not bound
    // here: some drivers reject the blit if GL_PIXEL_PACK_BUFFER
    // carries a non-zero name from a previous call (the readback in
    // step 2 binds the PBO for the async write).
    const auto blit_start = std::chrono::steady_clock::now();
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
    // const auto blit_end = std::chrono::steady_clock::now();
    // if (render_debug_enabled() || playback_trace_enabled()) {
    //     const GLenum blit_err = glGetError();
    //     if (blit_err != 0) {
    //         ENGINE_LOG_ERROR(
    //             "ReadbackPboRing - glBlitFramebuffer failed err=0x%x src=%u dst=%u",
    //             static_cast<unsigned>(blit_err),
    //             static_cast<unsigned>(src.getID()),
    //             static_cast<unsigned>(flipped_dst.getID()));
    //         m_last_outcome = LastOutcome::SkipBlitFailed;
    //         ENGINE_LOG(
    //             "[playback.trace] pbo_ring outcome=skip_blit_failed err=0x%x",
    //             static_cast<unsigned>(blit_err));
    //         return false;
    //     }
    // }

    // Step 2: async PBO write. The "current" slot is the one we are
    // about to overwrite this frame; advance the index afterwards.
    const std::uint32_t just_written_index = m_write_index;
    Slot& write_slot = m_slots[just_written_index];
    if (write_slot.fence) {
        // We are about to overwrite a PBO that may still be in
        // flight. In responsive preview mode, poll once and skip
        // this publish if the GPU has not finished; exact/no-drop
        // mode waits so ordered preview can fall behind instead.
        const GLenum wait = glClientWaitSync(
            write_slot.fence,
            0,
            allow_frame_drop ? 0 : GL_TIMEOUT_IGNORED);
        if (allow_frame_drop && wait == GL_TIMEOUT_EXPIRED) {
            m_last_outcome = LastOutcome::SkipFenceNotReady;
            // if (playback_trace_enabled()) {
            //     ENGINE_LOG(
            //         "[playback.trace] pbo_ring outcome=skip_fence_not_ready phase=overwrite w=%d h=%d",
            //         w,
            //         h);
            // }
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
    const auto read_start = std::chrono::steady_clock::now();
    {
        const ScopedPackAlignment pack_alignment(1);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, write_slot.pbo);
        if (can_pack_direct_to_stride && pbo_row_bytes != w * 4) {
            glPixelStorei(GL_PACK_ROW_LENGTH, pbo_row_bytes / 4);
        }
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        if (can_pack_direct_to_stride && pbo_row_bytes != w * 4) {
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    }
    const auto read_end = std::chrono::steady_clock::now();
    write_slot.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!write_slot.fence) {
        ENGINE_LOG_ERROR("ReadbackPboRing - glFenceSync returned null");
        m_last_outcome = LastOutcome::WaitFailed;
        return false;
    }
    write_slot.metadata = queued_metadata;
    m_write_index = (m_write_index + 1u) % kDepth;

    // Step 3: read the oldest queued slot. With a three-deep ring this is
    // two calls behind the just-written slot, giving the GPU enough slack
    // for responsive frame-drop mode instead of polling the previous slot
    // too early and skipping most publishes.
    const std::uint32_t read_slot_index = m_write_index;
    Slot& read_slot = m_slots[read_slot_index];
    if (!read_slot.fence) {
        // First readback: nothing in flight. The bytes themselves
        // are still in `dst` from the async glReadPixels call --
        // glReadPixels with a PBO bound writes the bytes into the
        // PBO, not into the client pointer. The client pointer still
        // holds whatever the caller passed in, so we cannot return
        // success yet.
        m_last_outcome = LastOutcome::SkipNoFence;
        // if (playback_trace_enabled()) {
        //     ENGINE_LOG(
        //         "[playback.trace] pbo_ring outcome=skip_no_fence w=%d h=%d",
        //         w,
        //         h);
        // }
        return false;
    }
    const GLenum wait_status = glClientWaitSync(
        read_slot.fence,
        0,
        allow_frame_drop ? 0 : GL_TIMEOUT_IGNORED);
    if (allow_frame_drop && wait_status == GL_TIMEOUT_EXPIRED) {
        m_last_outcome = LastOutcome::SkipFenceNotReady;
        // if (playback_trace_enabled()) {
        //     ENGINE_LOG(
        //         "[playback.trace] pbo_ring outcome=skip_fence_not_ready phase=read w=%d h=%d",
        //         w,
        //         h);
        // }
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
        static_cast<std::size_t>(pbo_row_bytes) * static_cast<std::size_t>(h);
    const auto map_start = std::chrono::steady_clock::now();
    void* mapped = glMapBufferRange(
        GL_PIXEL_PACK_BUFFER, 0, static_cast<GLsizeiptr>(copy_bytes), kMapReadBits);
    if (!mapped) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
        ENGINE_LOG_ERROR("ReadbackPboRing - glMapBufferRange returned null");
        m_last_outcome = LastOutcome::MapFailed;
        return false;
    }
    if (can_pack_direct_to_stride) {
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
    const auto map_end = std::chrono::steady_clock::now();
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0u);
    if (out_published_metadata) {
        *out_published_metadata = read_slot.metadata;
    }
    read_slot.metadata = ReadbackPboMetadata{};
    m_last_outcome = LastOutcome::Ok;
    // if (playback_trace_enabled()) {
    //     const auto micros = [](auto duration) {
    //         return static_cast<unsigned long long>(
    //             std::chrono::duration_cast<std::chrono::microseconds>(
    //                 duration)
    //                 .count());
    //     };
    //     ENGINE_LOG(
    //         "[playback.trace] pbo_ring outcome=ok w=%d h=%d row_bytes=%d size_bytes=%llu blit_us=%llu read_enqueue_us=%llu map_copy_us=%llu",
    //         w,
    //         h,
    //         pbo_row_bytes,
    //         static_cast<unsigned long long>(copy_bytes),
    //         micros(blit_end - blit_start),
    //         micros(read_end - read_start),
    //         micros(map_end - map_start));
    // }
    return true;
}

} // namespace AnimationAPP
