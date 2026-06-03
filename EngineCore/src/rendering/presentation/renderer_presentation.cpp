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
    return GlHelpers::readFramebufferRgba8TopToBottom(
        m_outputFBO, m_readbackBuffer, dst, stride);
}

void Renderer::readPixels(void* dst, int stride)
{
    if (!readbackOutputPixelsWithPlan(dst, stride)) {
        ENGINE_LOG_ERROR("Renderer::readPixels - output readback failed");
    }
}

} // namespace AnimationAPP
