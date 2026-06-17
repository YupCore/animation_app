#pragma once

#include "rendering/overlays/brush_tip_preview.h"
#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"

namespace AnimationAPP {

class BrushTipPreviewPass {
public:
    bool initialize();
    bool recreate();
    void shutdown();

    bool isInitialized() const { return m_triangle.isValid() && m_shader.isValid(); }
    GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

    bool render(
        Framebuffer& output_target,
        const BrushTipPreview& preview,
        const Framebuffer* underlay_target = nullptr);

private:
    bool loadShader();
    bool ensureUnderlaySnapshot(int width, int height);
    bool copyOutputToUnderlaySnapshot(
        const Framebuffer& output_target,
        int x,
        int y,
        int width,
        int height);

    Shader m_shader;
    FullscreenTriangle m_triangle;
    Framebuffer m_underlaySnapshot;

    GLint m_uTipTexture = -1;
    GLint m_uTipTextureArray = -1;
    GLint m_uUnderlay = -1;
    GLint m_uUnderlaySize = -1;
    GLint m_uUseUnderlay = -1;
    GLint m_uCenter = -1;
    GLint m_uSize = -1;
    GLint m_uAspect = -1;
    GLint m_uRotation = -1;
    GLint m_uTipMode = -1;
    GLint m_uLayerIndex = -1;
};

} // namespace AnimationAPP
