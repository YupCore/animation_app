#include "rendering/presentation/renderer_presentation.h"

#include "platform/log.h"
#include "rendering/renderer.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"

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

void RendererPresentation::shutdown()
{
    m_outputFBO.destroy();
    m_readbackBuffer = ReadbackBuffer{};
    m_presentPass.shutdown();
}

void RendererPresentation::releaseContextResources()
{
    m_outputFBO.destroy();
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
    glViewport(x, y, width, height);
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

    m_outputFBO.destroy();
    if (!m_outputFBO.create(
            "RendererOutputCanvas",
            make_output_rgba8_desc(width, height))) {
        ENGINE_LOG_ERROR(
            "RendererPresentation::setViewport - failed to recreate output FBO");
        return false;
    }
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
    if (!outputValid()) {
        return false;
    }
    return m_presentPass.presentToScreen(
        m_outputFBO,
        surface_width,
        surface_height);
}

bool RendererPresentation::readPixels(void* dst, int stride)
{
    return readOutputFramebufferPixels(dst, stride);
}

bool RendererPresentation::readOutputFramebufferPixels(void* dst, int stride)
{
    if (!dst || !m_outputFBO.isValid()) return false;

    const int w = m_outputFBO.getWidth();
    const int h = m_outputFBO.getHeight();
    if (w <= 0 || h <= 0) return false;

    const int rowBytes = (stride > 0) ? stride : w * 4;

    // Presentation/readback boundary contract: Flutter consumes top-to-bottom
    // rows, while glReadPixels returns bottom-to-top rows.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_outputFBO.getID());
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    if (!m_readbackBuffer.ensure_size(w, h, 4)) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    std::uint8_t* scratch = m_readbackBuffer.data();
    if (!scratch) {
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return false;
    }
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, scratch);
    const bool copied = m_readbackBuffer.copy_to(dst, w, h, 4, rowBytes);

    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return copied;
}

void Renderer::readPixels(void* dst, int stride)
{
    if (!readbackOutputPixelsWithPlan(dst, stride)) {
        ENGINE_LOG_ERROR("Renderer::readPixels - output readback failed");
    }
}

} // namespace AnimationAPP
