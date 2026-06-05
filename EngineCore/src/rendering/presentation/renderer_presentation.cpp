#include "rendering/presentation/renderer_presentation.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

namespace AnimationAPP
{

bool RendererPresentation::initialize()
{
    if (!m_presentPass.initialize()) {
        ENGINE_LOG_ERROR("RendererPresentation::initialize - failed to initialize present pass");
        return false;
    }
    return true;
}

bool RendererPresentation::recreatePass()
{
    if (!m_presentPass.recreate()) {
        ENGINE_LOG_ERROR("RendererPresentation::recreatePass - present pass recreation failed");
        return false;
    }
    return true;
}

bool RendererPresentation::reloadPassShaders()
{
    if (!m_presentPass.reloadShaders()) {
        ENGINE_LOG_ERROR("RendererPresentation::reloadPassShaders - present pass shader reload failed");
        return false;
    }
    return true;
}

void RendererPresentation::shutdown()
{
    m_pboRing.flush();
    m_outputFBO.destroy();
    m_flippedReadbackFBO.destroy();
    m_readbackBuffer = ReadbackBuffer{};
    m_presentPass.shutdown();
}

void RendererPresentation::releaseContextResources()
{
    m_pboRing.flush();
    m_outputFBO.destroy();
    m_flippedReadbackFBO.destroy();
    m_readbackBuffer = ReadbackBuffer{};
    m_presentPass.shutdown();
}

bool RendererPresentation::setViewport(int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0) {
        ENGINE_LOG(
            "RendererPresentation::setViewport - Invalid dimensions: %dx%d",
            width,
            height);
        return false;
    }

    const bool size_unchanged =
        outputValid() &&
        width == outputWidth() &&
        height == outputHeight();
    GlHelpers::setViewport(x, y, width, height);
    if (size_unchanged) {
        return true;
    }

    if (render_debug_enabled()) {
        ENGINE_LOG(
            "[render.debug] RendererPresentation::setViewport output_rect=(%d,%d %dx%d) output_fbo_valid=%d",
            x,
            y,
            width,
            height,
            outputValid() ? 1 : 0);
    }

    if (!ensure_framebuffer_target(
            m_outputFBO,
            "RendererOutputCanvas",
            make_output_rgba8_desc(width, height))) {
        ENGINE_LOG_ERROR(
            "RendererPresentation::setViewport - failed to recreate output FBO");
        return false;
    }
    // Drop the flipped readback FBO and the PBO ring: both are
    // sized to the previous output dimensions and would be the
    // wrong shape for the new output. The next readPixels will
    // reallocate them lazily. The PBO ring in particular is tied
    // to the GL context state for the old size, so we must flush
    // it on resize to avoid leaking GPU memory and stale fences.
    m_flippedReadbackFBO.destroy();
    m_pboRing.flush();
    m_readbackBuffer = ReadbackBuffer{};
    return true;
}

bool RendererPresentation::setSamplingMode(ViewportSamplingMode mode)
{
    m_presentPass.setSamplingMode(mode);
    return true;
}

void RendererPresentation::setTransparencyBackground(
    TransparencyBackgroundMode mode,
    float r,
    float g,
    float b)
{
    m_presentPass.setTransparencyBackground(mode, r, g, b);
}

bool RendererPresentation::presentComposition(
    const Framebuffer& composition_output,
    const PresentOutputRect* output_rect)
{
    if (!outputValid()) {
        return false;
    }
    return m_presentPass.presentToOutput(
        composition_output,
        m_outputFBO,
        output_rect);
}

bool RendererPresentation::presentOutputToCurrentSurface(
    int surface_width,
    int surface_height)
{
    if (!outputValid() || surface_width <= 0 || surface_height <= 0) {
        return false;
    }
    const ScopedBlendState draw_state(GlHelpers::BlendMode::Overwrite);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_outputFBO.getID());
    GlHelpers::bindDefaultFramebuffer(
        surface_width,
        surface_height,
        GL_DRAW_FRAMEBUFFER);
    glBlitFramebuffer(
        0,
        0,
        m_outputFBO.getWidth(),
        m_outputFBO.getHeight(),
        0,
        0,
        surface_width,
        surface_height,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST);
    GlHelpers::bindDefaultFramebuffer(surface_width, surface_height);
    render_debug_log_gl_errors(
        "RendererPresentation::presentOutputToCurrentSurface blit");
    return true;
}

bool RendererPresentation::readPixels(void* dst, int stride)
{
    return readPixelsSync(dst, stride);
}

bool RendererPresentation::readPixelsAsync(
    void* dst,
    int stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata,
    bool allow_frame_drop)
{
    if (!dst || !outputValid()) {
        return false;
    }
    const int w = outputWidth();
    const int h = outputHeight();
    if (w <= 0 || h <= 0) {
        return false;
    }
    if (!m_flippedReadbackFBO.isValid() ||
        m_flippedReadbackFBO.getWidth() != w ||
        m_flippedReadbackFBO.getHeight() != h) {
        if (!ensure_framebuffer_target(
                m_flippedReadbackFBO,
                "FlippedReadback",
                make_output_rgba8_desc(w, h))) {
            ENGINE_LOG_ERROR(
                "RendererPresentation::readPixels - failed to allocate flipped readback FBO");
            return false;
        }
    }
    // The PBO ring queues this frame and publishes the previous one.
    // First call after allocation returns false because there is no
    // previous PBO to publish yet.
    return m_pboRing.readFramebufferRgba8FlippedTopToBottom(
        m_outputFBO,
        m_flippedReadbackFBO,
        dst,
        stride,
        queued_metadata,
        out_published_metadata,
        allow_frame_drop);
}

bool RendererPresentation::readPixelsSync(void* dst, int stride)
{
    if (!dst || !outputValid()) {
        return false;
    }
    const int w = outputWidth();
    const int h = outputHeight();
    if (w <= 0 || h <= 0) {
        return false;
    }
    if (!m_flippedReadbackFBO.isValid() ||
        m_flippedReadbackFBO.getWidth() != w ||
        m_flippedReadbackFBO.getHeight() != h) {
        if (!ensure_framebuffer_target(
                m_flippedReadbackFBO,
                "FlippedReadbackSync",
                make_output_rgba8_desc(w, h))) {
            ENGINE_LOG_ERROR(
                "RendererPresentation::readPixelsSync - failed to allocate flipped readback FBO");
            return false;
        }
    }
    return GlHelpers::readFramebufferRgba8FlippedTopToBottom(
        m_outputFBO, m_flippedReadbackFBO, dst, stride);
}

bool Renderer::readPixels(void* dst, int stride)
{
    if (!readbackOutputPixels(dst, stride)) {
        ENGINE_LOG_ERROR("Renderer::readPixels - output readback failed");
        return false;
    }
    return true;
}

bool Renderer::readPixels(
    void* dst,
    int stride,
    const ReadbackPboMetadata& queued_metadata,
    ReadbackPboMetadata* out_published_metadata,
    bool allow_frame_drop)
{
    if (!readbackOutputPixels(
            dst,
            stride,
            queued_metadata,
            out_published_metadata,
            allow_frame_drop)) {
        if (dst &&
            m_presentation.outputValid() &&
            (m_presentation.pboRingLastOutcome() ==
             ReadbackPboRing::LastOutcome::SkipNoFence ||
             m_presentation.pboRingLastOutcome() ==
             ReadbackPboRing::LastOutcome::SkipFenceNotReady)) {
            return false;
        }
        ENGINE_LOG_ERROR("Renderer::readPixels - output readback failed");
        return false;
    }
    return true;
}

} // namespace AnimationAPP
