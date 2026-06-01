#pragma once

#include "rendering/gl/framebuffer.h"
#include "rendering/passes/present_pass.h"
#include "rendering/presentation/readback_buffer.h"

namespace AnimationAPP
{

class RendererPresentation {
public:
    bool initialize();
    bool recreatePass();
    void shutdown();
    void releaseContextResources();

    bool setViewport(int x, int y, int width, int height);
    bool setSamplingMode(ViewportSamplingMode mode);
    ViewportSamplingMode samplingMode() const { return m_presentPass.samplingMode(); }
    void setTransparencyBackground(
        TransparencyBackgroundMode mode,
        float r,
        float g,
        float b);

    bool presentComposition(
        const Framebuffer& composition_output,
        const PresentOutputRect* output_rect);
    bool presentOutputToCurrentSurface(int surface_width, int surface_height);
    void readPixels(void* dst, int stride);

    Framebuffer& outputFramebuffer() { return m_outputFBO; }
    const Framebuffer& outputFramebuffer() const { return m_outputFBO; }
    bool outputValid() const { return m_outputFBO.isValid(); }
    int outputWidth() const { return m_outputFBO.getWidth(); }
    int outputHeight() const { return m_outputFBO.getHeight(); }

private:
    bool readOutputFramebufferPixels(void* dst, int stride);

    Framebuffer m_outputFBO;
    PresentPass m_presentPass;
    ReadbackBuffer m_readbackBuffer;
};

} // namespace AnimationAPP
