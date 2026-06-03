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

  [[nodiscard]] bool isInitialized() const {
    return m_triangle.isValid() &&
           m_color_multiply_shader.isValid() &&
           m_fast_blur_shader.isValid();
  }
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
  [[nodiscard]] bool applyFastBlur(
      const Framebuffer& src,
      Framebuffer& dst,
      Framebuffer& scratch,
      const Effect& effect,
      const glm::mat4& uv_transform);

  [[nodiscard]] bool reloadShaders();

private:
  [[nodiscard]] bool loadShaders();
  [[nodiscard]] bool refreshColorMultiplyUniformLocations(const char* context);
  [[nodiscard]] bool refreshFastBlurUniformLocations(const char* context);

  Shader m_color_multiply_shader;
  Shader m_fast_blur_shader;
  FullscreenTriangle m_triangle;
  GLint m_u_color_multiply_source_texture = -1;
  GLint m_u_color_multiply_multiply = -1;
  GLint m_u_color_multiply_uv_transform = -1;
  GLint m_u_fast_blur_source_texture = -1;
  GLint m_u_fast_blur_original_texture = -1;
  GLint m_u_fast_blur_texel_step = -1;
  GLint m_u_fast_blur_radius = -1;
  GLint m_u_fast_blur_repeat_edge_pixels = -1;
  GLint m_u_fast_blur_blend_opacity = -1;
  GLint m_u_fast_blur_apply_blend = -1;
  GLint m_u_fast_blur_uv_transform = -1;
};

}  // namespace AnimationAPP
