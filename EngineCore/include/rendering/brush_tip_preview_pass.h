#pragma once

#include "rendering/brush_tip_preview.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

namespace AnimationAPP {

class BrushTipPreviewPass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    bool render(
        Framebuffer& output_target,
        const BrushTipPreview& preview,
        const Framebuffer* underlay_target = nullptr);

private:
    bool loadShader();
    bool ensureScratch(int width, int height);
    bool copyUnderlayToScratch(
        Framebuffer& output_target,
        const Framebuffer* underlay_target,
        const BrushTipPreview& preview,
        int x,
        int y,
        int width,
        int height);

    Shader m_shader;
    FullscreenTriangle m_fullscreen_triangle;
    Framebuffer m_underlay_scratch;

    GLint m_uUnderlay = -1;
    GLint m_uTipTexture = -1;
    GLint m_uTipTextureArray = -1;
    GLint m_uUnderlayOrigin = -1;
    GLint m_uUnderlaySize = -1;
    GLint m_uCenter = -1;
    GLint m_uSize = -1;
    GLint m_uAspect = -1;
    GLint m_uRotation = -1;
    GLint m_uTipMode = -1;
    GLint m_uLayerIndex = -1;
};

} // namespace AnimationAPP
