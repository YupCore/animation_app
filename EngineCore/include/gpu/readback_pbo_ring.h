#pragma once

#include "gpu/gl_includes.h"

#include <cstddef>
#include <cstdint>

namespace AnimationAPP {

class Framebuffer;

struct ReadbackPboMetadata {
    std::uint32_t composition_id = 0u;
    std::int64_t frame_index = 0;
    std::uint64_t cache_key_hash = 0u;
    std::uint64_t render_time_us = 0u;
    bool content_rendered = false;
    bool valid = false;
};

// Asynchronous RGBA8 readback helper backed by a small ring of
// GL_PIXEL_PACK_BUFFER PBOs. Each call to readFramebufferRgba8 does
// two things on the render thread:
//
//   1. GPU-side flipped blit of the source FBO into `flipped_dst` (so
//      glReadPixels can read display top-to-bottom without per-row
//      flips), then `glReadPixels(0, 0, w, h, ..., nullptr)` with the
//      current PBO bound -- this returns immediately and the driver
//      streams the bytes into the PBO without stalling.
//   2. Wait for the *previous* PBO's fence (one frame behind), map
//      that PBO read-only, and memcpy into `dst`.
//
// The N=2 ring is double-buffered: one PBO is being written and one older
// write can be consumed. With this depth the bytes the host receives are up
// to 1 frame stale. That is acceptable for
// the playback path because the published PBO slot carries the
// metadata for the bytes actually copied into the host buffer.
//
// PBO lifetime is tied to the FBO we read from. The helper must be
// destroyed (or flush()ed) on context loss / resize before the FBO
// goes away.
class ReadbackPboRing {
public:
    // Ring depth. 2 keeps one queued readback in flight while publishing the
    // previous slot, which cuts presentation latency by one frame.
    static constexpr std::uint32_t kDepth = 2u;

    ReadbackPboRing();
    ~ReadbackPboRing();

    ReadbackPboRing(const ReadbackPboRing&) = delete;
    ReadbackPboRing& operator=(const ReadbackPboRing&) = delete;

    // (Re)allocate the ring PBOs to hold `width * height * 4` bytes
    // each. If the size changed, the existing PBOs are destroyed and
    // the new ones are empty (no in-flight data to consume).
    bool ensureSize(int width, int height, int row_bytes = 0);

    // True if the ring has PBOs allocated and they match the current
    // `width * height * 4` size.
    [[nodiscard]] bool isReady() const;

    // True once the ring has been used at least once and has an
    // in-flight readback. Callers that need real bytes on the very
    // first call (warmup) should check this and fall back to a
    // synchronous readback if it returns false.
    [[nodiscard]] bool isPrimed() const;
    [[nodiscard]] bool hasPendingValidReadback() const;

    int width() const { return m_width; }
    int height() const { return m_height; }
    int rowBytes() const { return m_row_bytes; }
    std::uint32_t depth() const { return kDepth; }

    // Per-call outcome of readFramebufferRgba8FlippedTopToBottom.
    // Exposed for the playback trace so the host can see whether a
    // missing readback was a warmup, allocation/blit failure,
    // fence-wait failure, or map failure.
    enum class LastOutcome : std::uint8_t {
        Ok = 0u,
        SkipNoFence = 1u,            // first call, nothing in flight
        SkipBadArguments = 2u,       // null/empty inputs
        SkipAllocFailed = 3u,        // PBO allocation failed
        SkipBlitFailed = 4u,         // glBlitFramebuffer failed
        WaitFailed = 5u,             // glClientWaitSync returned GL_WAIT_FAILED
        MapFailed = 6u,              // glMapBufferRange returned null
        SkipFenceNotReady = 7u,      // nonblocking fence poll was not ready
    };

    [[nodiscard]] LastOutcome lastOutcome() const { return m_last_outcome; }

    // Performs the async readback described in the class comment. On
    // success, `dst` holds the bytes the *previous* frame wrote. On
    // first call, returns false and leaves `dst` untouched because
    // there is not yet a previous PBO to publish.
    bool readFramebufferRgba8FlippedTopToBottom(
        const Framebuffer& src,
        Framebuffer& flipped_dst,
        void* dst,
        int dst_stride,
        const ReadbackPboMetadata& queued_metadata = ReadbackPboMetadata{},
        ReadbackPboMetadata* out_published_metadata = nullptr,
        bool allow_frame_drop = false);

    // Consumes one already queued PBO readback without queuing a new
    // glReadPixels. This is used by background persistence paths that queue
    // opportunistically and publish later when the fence is ready.
    bool tryReadPendingRgba8TopToBottom(
        void* dst,
        int dst_stride,
        ReadbackPboMetadata* out_published_metadata = nullptr,
        bool wait = false);

    // Destroy all PBOs and fences. Called on context loss / resize
    // before the source FBO is replaced.
    void flush();

private:
    struct Slot {
        GLuint pbo = 0u;
        GLsync fence = nullptr;
        void* persistent_map = nullptr;
        std::size_t byte_count = 0u;
        bool persistent = false;
        ReadbackPboMetadata metadata{};
    };

    bool allocateSlot(Slot& slot, int width, int height, int row_bytes);
    void destroySlot(Slot& slot);
    bool readSlotInto(
        Slot& slot,
        void* dst,
        int dst_stride,
        ReadbackPboMetadata* out_published_metadata,
        bool wait);

    Slot m_slots[kDepth];
    std::uint32_t m_write_index = 0u;
    int m_width = 0;
    int m_height = 0;
    int m_row_bytes = 0;
    LastOutcome m_last_outcome = LastOutcome::Ok;
};

} // namespace AnimationAPP
