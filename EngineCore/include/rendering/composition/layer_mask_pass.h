#pragma once

#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"
#include "project/layer.h"
#include "rendering/visual_transform.h"

namespace AnimationAPP {

struct LayerMaskPassRequest {
  const LayerRenderTransform *target_transform = nullptr;
  const Framebuffer *target_framebuffer = nullptr;
  const LayerMaskSlot *slot = nullptr;
  const LayerRenderTransform *mask_transform = nullptr;
  const Framebuffer *mask_framebuffer = nullptr;
  Framebuffer *output_framebuffer = nullptr;
};

struct LayerMaskCoverageApplyRequest {
  const Framebuffer *target_framebuffer = nullptr;
  const Framebuffer *coverage_framebuffer = nullptr;
  Framebuffer *output_framebuffer = nullptr;
};

class LayerMaskPass {
public:
  bool initialize();
  void shutdown();

  bool isInitialized() const {
    return m_triangle.isValid() && m_shader.isValid();
  }

  bool apply(const LayerMaskPassRequest &request);
  bool combineCoverage(const LayerMaskPassRequest &request);
  bool applyCoverage(const LayerMaskCoverageApplyRequest &request);

private:
  bool loadShader();
  bool refreshUniformLocations(const char *context);
  bool executeMaskCoverageRequest(const LayerMaskPassRequest &request,
                                  int pass_kind, const char *context);

  Shader m_shader;
  FullscreenTriangle m_triangle;
  GLint m_uPassKind = -1;
  GLint m_uTargetTexture = -1;
  GLint m_uMaskTexture = -1;
  GLint m_uMaskMode = -1;
  GLint m_uHasMaskTexture = -1;
  GLint m_uTargetTextureSize = -1;
  GLint m_uTargetSourceOrigin = -1;
  GLint m_uTargetLocalToComposition = -1;
  GLint m_uMaskCompositionToLocal = -1;
  GLint m_uMaskLayerSize = -1;
  GLint m_uMaskSourceOrigin = -1;
  GLint m_uMaskTextureSize = -1;
  GLint m_uMaskOpacity = -1;
  GLint m_uMaskFeatherRadius = -1;
  GLint m_uMaskInverted = -1;
};

} // namespace AnimationAPP
