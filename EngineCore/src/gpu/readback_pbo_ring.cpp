#include "gpu/readback_pbo_ring.h"

#include "common/log.h"
#include "gpu/framebuffer.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"
//#include "rendering/render_debug.h"

#include <cstring>

namespace AnimationAPP {

namespace {

constexpr GLbitfield kMapReadBits = GL_MAP_READ_BIT;
constexpr GLbitfield kPersistentMapReadBits =
    GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;

bool supports_persistent_pbo_mapping() {
#if defined(GL_ARB_buffer_storage)
    return GLAD_GL_ARB_buffer_storage != 0 && glBufferStorage != nullptr;
#else
    return false;
#endif
}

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
    const std::size_t byte_count =
        static_cast<std::size_t>(row_bytes) * static_cast<std::size_t>(height);
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, slot.pbo);
    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] ReadbackPboRing::allocateSlot begin pbo=%u size=%dx%d row_bytes=%d byte_count=%zu persistent_supported=%d",
            slot.pbo,
            width,
            height,
            row_bytes,
            byte_count,
            supports_persistent_pbo_mapping() ? 1 : 0);
        render_debug_log_gl_errors("ReadbackPboRing::allocateSlot after bind");
    }

    if (supports_persistent_pbo_mapping()) {
        glBufferStorage(
            GL_PIXEL_PACK_BUFFER,
            static_cast<GLsizeiptr>(byte_count),
            nullptr,
            kPersistentMapReadBits);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("ReadbackPboRing::allocateSlot after glBufferStorage");
        }
        slot.persistent_map = glMapBufferRange(
            GL_PIXEL_PACK_BUFFER,
            0,
            static_cast<GLsizeiptr>(byte_count),
            kPersistentMapReadBits);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] ReadbackPboRing::allocateSlot persistent map pbo=%u mapped=%p flags=0x%x",
                slot.pbo,
                slot.persistent_map,
                static_cast<unsigned>(kPersistentMapReadBits));
            render_debug_log_gl_errors("ReadbackPboRing::allocateSlot after persistent glMapBufferRange");
        }
        if (slot.persistent_map) {
            slot.persistent = true;
            slot.byte_count = byte_count;
            return true;
        }
        ENGINE_LOG_WARN(
            "ReadbackPboRing::allocateSlot - persistent PBO map failed, falling back");
        glDeleteBuffers(1, &slot.pbo);
        slot.pbo = 0u;
        glGenBuffers(1, &slot.pbo);
        if (slot.pbo == 0u) {
            return false;
        }
        const ScopedBufferBinding fallback_pack_buffer(
            GL_PIXEL_PACK_BUFFER,
            slot.pbo);
        glBufferData(
            GL_PIXEL_PACK_BUFFER,
            static_cast<GLsizeiptr>(byte_count),
            nullptr,
            GL_STREAM_READ);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors(
                "ReadbackPboRing::allocateSlot fallback after glBufferData");
        }
        slot.byte_count = byte_count;
        return true;
    }

    glBufferData(
        GL_PIXEL_PACK_BUFFER,
        static_cast<GLsizeiptr>(byte_count),
        nullptr,
        GL_STREAM_READ);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("ReadbackPboRing::allocateSlot after glBufferData");
    }
    slot.byte_count = byte_count;
    return true;
}

void ReadbackPboRing::destroySlot(Slot& slot) {
    if (slot.fence) {
        glDeleteSync(slot.fence);
        slot.fence = nullptr;
    }
    if (slot.persistent_map && slot.pbo != 0u) {
        const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, slot.pbo);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("ReadbackPboRing::destroySlot after glUnmapBuffer");
        }
        slot.persistent_map = nullptr;
    }
    if (slot.pbo != 0u) {
        glDeleteBuffers(1, &slot.pbo);
        slot.pbo = 0u;
    }
    slot.byte_count = 0u;
    slot.persistent = false;
    slot.metadata = ReadbackPboMetadata{};
}

void ReadbackPboRing::flush() {
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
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
    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, 0u);
    {
        const ScopedFramebuffer read_fbo(src, GL_READ_FRAMEBUFFER, false);
        const ScopedFramebuffer draw_fbo(flipped_dst, GL_DRAW_FRAMEBUFFER, false);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] ReadbackPboRing::readFramebuffer begin src=%u flipped=%u size=%dx%d row_bytes=%d pbo_row_bytes=%d write_index=%u drop=%d",
                src.getID(),
                flipped_dst.getID(),
                w,
                h,
                row_bytes,
                pbo_row_bytes,
                m_write_index,
                allow_frame_drop ? 1 : 0);
            render_debug_log_gl_errors("ReadbackPboRing::readFramebuffer before blit");
        }
        glBlitFramebuffer(
            0, h,
            w, 0,
            0, 0,
            w, h,
            GL_COLOR_BUFFER_BIT,
            GL_NEAREST);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("ReadbackPboRing::readFramebuffer after blit");
        }
    }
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
    {
        const ScopedFramebuffer read_fbo(flipped_dst, GL_READ_FRAMEBUFFER, false);
        const ScopedPackAlignment pack_alignment(1);
        const ScopedBufferBinding write_pack_buffer(
            GL_PIXEL_PACK_BUFFER,
            write_slot.pbo);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] ReadbackPboRing::readFramebuffer before glReadPixels write_slot=%u pbo=%u persistent=%d mapped=%p",
                just_written_index,
                write_slot.pbo,
                write_slot.persistent ? 1 : 0,
                write_slot.persistent_map);
            render_debug_log_gl_errors("ReadbackPboRing::readFramebuffer before glReadPixels");
        }
        if (can_pack_direct_to_stride && pbo_row_bytes != w * 4) {
            glPixelStorei(GL_PACK_ROW_LENGTH, pbo_row_bytes / 4);
        }
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("ReadbackPboRing::readFramebuffer after glReadPixels");
        }
        if (can_pack_direct_to_stride && pbo_row_bytes != w * 4) {
            glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        }
    }
    write_slot.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (render_debug_enabled()) {
        render_debug_log_gl_errors("ReadbackPboRing::readFramebuffer after glFenceSync");
    }
    if (!write_slot.fence) {
        ENGINE_LOG_ERROR("ReadbackPboRing - glFenceSync returned null");
        m_last_outcome = LastOutcome::WaitFailed;
        return false;
    }
    write_slot.metadata = queued_metadata;
    m_write_index = (m_write_index + 1u) % kDepth;

    // Step 3: read the previously written slot. With a two-deep ring this is
    // one call behind the just-written slot, cutting readback latency by one
    // frame while keeping the same fence-based safety contract.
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
    if (!readSlotInto(
            read_slot,
            dst,
            row_bytes,
            out_published_metadata,
            !allow_frame_drop)) {
        return false;
    }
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

bool ReadbackPboRing::tryReadPendingRgba8TopToBottom(
    void* dst,
    int dst_stride,
    ReadbackPboMetadata* out_published_metadata,
    bool wait) {
    if (out_published_metadata) {
        *out_published_metadata = ReadbackPboMetadata{};
    }
    if (!dst || !isReady()) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    const int row_bytes = dst_stride > 0 ? dst_stride : m_row_bytes;
    if (row_bytes < m_width * 4) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }

    for (std::uint32_t offset = 0u; offset < kDepth; ++offset) {
        const std::uint32_t slot_index = (m_write_index + offset) % kDepth;
        Slot& slot = m_slots[slot_index];
        if (!slot.fence) {
            continue;
        }
        return readSlotInto(slot, dst, row_bytes, out_published_metadata, wait);
    }
    m_last_outcome = LastOutcome::SkipNoFence;
    return false;
}

bool ReadbackPboRing::readSlotInto(
    Slot& slot,
    void* dst,
    int dst_stride,
    ReadbackPboMetadata* out_published_metadata,
    bool wait) {
    if (out_published_metadata) {
        *out_published_metadata = ReadbackPboMetadata{};
    }
    if (!slot.fence || !dst || !isReady() || dst_stride < m_width * 4) {
        m_last_outcome = LastOutcome::SkipBadArguments;
        return false;
    }
    const GLenum wait_status = glClientWaitSync(
        slot.fence,
        0,
        wait ? GL_TIMEOUT_IGNORED : 0);
    if (!wait && wait_status == GL_TIMEOUT_EXPIRED) {
        m_last_outcome = LastOutcome::SkipFenceNotReady;
        return false;
    }
    if (wait_status == GL_WAIT_FAILED) {
        ENGINE_LOG_ERROR("ReadbackPboRing - glClientWaitSync failed on read");
        m_last_outcome = LastOutcome::WaitFailed;
        return false;
    }
    glDeleteSync(slot.fence);
    slot.fence = nullptr;

    const ScopedBufferBinding pack_buffer(GL_PIXEL_PACK_BUFFER, slot.pbo);
    const std::size_t source_row_bytes = static_cast<std::size_t>(m_row_bytes);
    const std::size_t copy_bytes =
        source_row_bytes * static_cast<std::size_t>(m_height);
    void* mapped = slot.persistent_map;
    if (!mapped) {
        mapped = glMapBufferRange(
            GL_PIXEL_PACK_BUFFER,
            0,
            static_cast<GLsizeiptr>(copy_bytes),
            kMapReadBits);
        if (render_debug_enabled()) {
            ENGINE_LOG(
                "[render.debug] ReadbackPboRing::readSlotInto glMapBufferRange pbo=%u mapped=%p copy_bytes=%zu wait=%d",
                slot.pbo,
                mapped,
                copy_bytes,
                wait ? 1 : 0);
            render_debug_log_gl_errors("ReadbackPboRing::readSlotInto after glMapBufferRange");
        }
    } else if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] ReadbackPboRing::readSlotInto persistent mapped pbo=%u mapped=%p copy_bytes=%zu wait=%d",
            slot.pbo,
            mapped,
            copy_bytes,
            wait ? 1 : 0);
        render_debug_log_gl_errors("ReadbackPboRing::readSlotInto using persistent map");
    }
    if (!mapped) {
        ENGINE_LOG_ERROR("ReadbackPboRing - glMapBufferRange returned null");
        m_last_outcome = LastOutcome::MapFailed;
        return false;
    }
    if (dst_stride == m_row_bytes) {
        std::memcpy(dst, mapped, copy_bytes);
    } else {
        const std::uint8_t* src_rows = static_cast<const std::uint8_t*>(mapped);
        auto* dst_rows = static_cast<std::uint8_t*>(dst);
        const std::size_t copied_row_bytes =
            static_cast<std::size_t>(m_width) * 4u;
        for (int row = 0; row < m_height; ++row) {
            std::memcpy(
                dst_rows + static_cast<std::size_t>(row) *
                               static_cast<std::size_t>(dst_stride),
                src_rows + static_cast<std::size_t>(row) * source_row_bytes,
                copied_row_bytes);
        }
    }
    if (!slot.persistent_map) {
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        if (render_debug_enabled()) {
            render_debug_log_gl_errors("ReadbackPboRing::readSlotInto after glUnmapBuffer");
        }
    }
    if (out_published_metadata) {
        *out_published_metadata = slot.metadata;
    }
    slot.metadata = ReadbackPboMetadata{};
    m_last_outcome = LastOutcome::Ok;
    return true;
}

} // namespace AnimationAPP
