#pragma once

#include "core/gl_includes.h"

#include <cstdint>

namespace AnimationAPP {

class Framebuffer;

// Asynchronous RGBA8 readback helper backed by a small ring of
// GL_PIXEL_PACK_BUFFER PBOs. Each call to readFramebufferRgba8 does
// two things on the render thread:
//
//   1. GPU-side flipped blit of the source FBO into `flipped_dst` (so
//      glReadPixels can read display top-to-bottom without per-row
//      flips), then `glReadPixels(0, 0, w, h, ..., nullptr)` with the
//      current PBO bound -- this returns immediately and the driver
//      streams the bytes into the PBO without stalling.
//   2. Wait for the *previous* PBO's fence (one frame behind). If the
//      fence has fired, map that PBO read-only and memcpy into `dst`.
//      If the timeout expires, return false so the caller can skip
//      this frame's readback and retry on the next tick.
//
// The N=2 ring is double-buffered: one PBO is being written, one is
// the "previous" write we are about to consume. With this depth the
// bytes the host receives are 1 frame stale. That is acceptable for
// the playback path because the Dart layer does not assume
// "I-requested-frame-F, I-get-frame-F-pixels" -- it polls
// `getPresentationStatus` to learn when the engine has actually
// published.
//
// PBO lifetime is tied to the FBO we read from. The helper must be
// destroyed (or flush()ed) on context loss / resize before the FBO
// goes away.
class ReadbackPboRing {
public:
    // Ring depth. 2 = double-buffered; 3 = triple-buffered (smoother
    // on slower GPUs at the cost of one extra frame of latency and
    // one extra N*w*h PBO of GPU memory). 2 is the default and is
    // enough for the playback path on iGPU-class hardware.
    static constexpr std::uint32_t kDepth = 2u;

    ReadbackPboRing();
    ~ReadbackPboRing();

    ReadbackPboRing(const ReadbackPboRing&) = delete;
    ReadbackPboRing& operator=(const ReadbackPboRing&) = delete;

    // (Re)allocate the ring PBOs to hold `width * height * 4` bytes
    // each. If the size changed, the existing PBOs are destroyed and
    // the new ones are empty (no in-flight data to consume).
    bool ensureSize(int width, int height);

    // True if the ring has PBOs allocated and they match the current
    // `width * height * 4` size.
    [[nodiscard]] bool isReady() const;

    // True once the ring has been used at least once and has an
    // in-flight readback. Callers that need real bytes on the very
    // first call (warmup) should check this and fall back to a
    // synchronous readback if it returns false.
    [[nodiscard]] bool isPrimed() const;

    int width() const { return m_width; }
    int height() const { return m_height; }
    std::uint32_t depth() const { return kDepth; }

    // Hard timeout for waiting on a PBO's fence, in nanoseconds. 1 ms
    // is the contract from the playback plan: the engine is allowed
    // to skip one frame's readback rather than block the render loop
    // waiting for a slow GPU.
    static constexpr std::uint64_t kFenceTimeoutNs = 1'000'000ull;

    // Per-call outcome of readFramebufferRgba8FlippedTopToBottom.
    // Exposed for the playback trace so the host can see whether a
    // missing readback was a warmup, a write-slot timeout, a read-slot
    // timeout, a fence-wait failure, or a map failure. The values are
    // monotonic in severity -- the host only needs to count timeouts
    // (SkipTimeoutWriteSlot / SkipTimeoutReadSlot) and hard failures
    // (WaitFailed / MapFailed) to know how much the ring is hurting.
    enum class LastOutcome : std::uint8_t {
        Ok = 0u,
        SkipNoFence = 1u,            // first call, nothing in flight
        SkipBadArguments = 2u,       // null/empty inputs
        SkipAllocFailed = 3u,        // PBO allocation failed
        SkipBlitFailed = 4u,         // glBlitFramebuffer failed
        SkipTimeoutWriteSlot = 5u,   // write-slot fence did not signal in 1ms
        SkipTimeoutReadSlot = 6u,    // read-slot fence did not signal in 1ms
        WaitFailed = 7u,             // glClientWaitSync returned GL_WAIT_FAILED
        MapFailed = 8u,              // glMapBufferRange returned null
    };

    [[nodiscard]] LastOutcome lastOutcome() const { return m_last_outcome; }
    [[nodiscard]] const char* lastOutcomeName() const;

    // Performs the async readback described in the class comment. On
    // success, `dst` holds the bytes the *previous* frame wrote. On
    // timeout, returns false and leaves `dst` untouched; the engine
    // should treat that as a "frame dropped on readback" and continue
    // to the next tick. Returns false on a hard failure (no PBOs,
    // FBO mismatch, OOM, no in-flight data on the first call) so
    // the caller can fall back to a synchronous readback if it has
    // one.
    bool readFramebufferRgba8FlippedTopToBottom(
        const Framebuffer& src,
        Framebuffer& flipped_dst,
        void* dst,
        int dst_stride);

    // Destroy all PBOs and fences. Called on context loss / resize
    // before the source FBO is replaced.
    void flush();

private:
    struct Slot {
        GLuint pbo = 0u;
        GLsync fence = nullptr;
    };

    bool allocateSlot(Slot& slot, int width, int height);
    void destroySlot(Slot& slot);

    Slot m_slots[kDepth];
    std::uint32_t m_write_index = 0u;
    int m_width = 0;
    int m_height = 0;
    LastOutcome m_last_outcome = LastOutcome::Ok;
};

} // namespace AnimationAPP
