#pragma once

#include "project/effect.h"
#include "rendering/gl/framebuffer.h"
#include "rendering/gl/fullscreen_triangle.h"
#include "rendering/gl/shader.h"

#include <glm.hpp>

namespace AnimationAPP {

class EffectPass {
public:
  [[nodiscard]] bool initialize();
  void shutdown();
  [[nodiscard]] bool recreate();

  [[nodiscard]] bool isInitialized() const { return m_triangle.isValid() && m_shader.isValid(); }
  GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

  // Contract: reads src color texture on unit 0 and writes dst with overwrite
  // blending disabled, scissor/depth/cull disabled, and framebuffer sRGB off.
  // src and dst must be distinct, same-sized FBOs. Returns false on invalid
  // resources, unsupported effect type, size mismatch, or GL draw error.
  [[nodiscard]] bool applyColorMultiply(
      const Framebuffer& src,
      Framebuffer& dst,
      const Effect& effect,
      const glm::mat4& uv_transform);

private:
  [[nodiscard]] bool loadShader();
  [[nodiscard]] bool refreshUniformLocations(const char* context);

  Shader m_shader;
  FullscreenTriangle m_triangle;
  GLint m_u_source_texture = -1;
  GLint m_u_multiply = -1;
  GLint m_u_uv_transform = -1;
};

}  // namespace AnimationAPP
