#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/gl/readback_pbo_ring.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/readback_buffer.h"

namespace AnimationAPP
{

class RendererPresentation {
public:
    bool initialize();
    bool recreatePass();
    bool reloadPassShaders();
    void shutdown();
    void releaseContextResources();

    bool setViewport(int x, int y, int width, int height);
    bool setSamplingMode(ViewportSamplingMode mode);
    void setTransparencyBackground(
        TransparencyBackgroundMode mode,
        float r,
        float g,
        float b);

    bool presentComposition(
        const Framebuffer& composition_output,
        const PresentOutputRect* output_rect);
    bool presentOutputToCurrentSurface(int surface_width, int surface_height);
    bool readPixels(void* dst, int stride);
    bool readPixelsAsync(
        void* dst,
        int stride,
        const ReadbackPboMetadata& queued_metadata,
        ReadbackPboMetadata* out_published_metadata = nullptr,
        bool allow_frame_drop = false);

    // Synchronous readback path. Used for thumbnails and IO paths
    // that need the pixels for the *current* frame and cannot afford
    // a 1-frame PBO latency. Goes through the flipped-blit path but
    // skips the async PBO ring and reads straight into `dst`.
    bool readPixelsSync(void* dst, int stride);

    Framebuffer& outputFramebuffer() { return m_outputFBO; }
    const Framebuffer& outputFramebuffer() const { return m_outputFBO; }
    bool outputValid() const { return m_outputFBO.isValid(); }
    int outputWidth() const { return m_outputFBO.getWidth(); }
    int outputHeight() const { return m_outputFBO.getHeight(); }

    // Test/debug hooks for the PBO ring state.
    [[nodiscard]] bool pboRingReady() const { return m_pboRing.isReady(); }
    [[nodiscard]] bool pboRingPrimed() const { return m_pboRing.isPrimed(); }
    [[nodiscard]] bool pboRingHasPendingValidReadback() const {
        return m_pboRing.hasPendingValidReadback();
    }
    [[nodiscard]] ReadbackPboRing::LastOutcome pboRingLastOutcome() const {
        return m_pboRing.lastOutcome();
    }
    void flushPboRing() { m_pboRing.flush(); }

private:
    Framebuffer m_outputFBO;
    Framebuffer m_flippedReadbackFBO;
    PresentPass m_presentPass;
    ReadbackBuffer m_readbackBuffer;
    ReadbackPboRing m_pboRing;
};

} // namespace AnimationAPP
