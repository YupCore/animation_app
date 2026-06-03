#include "rendering/passes/effect_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/render_debug.h"
#include "utils/utilities.h"

#include <gtc/type_ptr.hpp>

#include <string>

namespace AnimationAPP {

namespace {

constexpr float kFastBlurMaxRadius = 24.0f;

float clamp_blur_radius(float radius) {
  return std::max(0.0f, std::min(radius, kFastBlurMaxRadius));
}

float clamp_blend_opacity(float opacity) {
  return std::max(0.0f, std::min(opacity, 1.0f));
}

bool apply_fast_blur_pass(
    Shader& shader,
    const FullscreenTriangle& triangle,
    GLint u_source_texture,
    GLint u_original_texture,
    GLint u_texel_step,
    GLint u_radius,
    GLint u_repeat_edge_pixels,
    GLint u_blend_opacity,
    GLint u_apply_blend,
    GLint u_uv_transform,
    const Texture& source_texture,
    const Texture& original_texture,
    Framebuffer& dst,
    const glm::vec2& texel_step,
    float radius,
    bool repeat_edge_pixels,
    float blend_opacity,
    bool apply_blend,
    const glm::mat4& uv_transform) {
  const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
      {GlHelpers::kSourceTextureUnit, source_texture.getID()},
      {GlHelpers::kScratchTextureUnit, original_texture.getID()},
  };
  return GlHelpers::runFullscreenPass(
      triangle,
      dst,
      GlHelpers::BlendMode::Overwrite,
      tex_bindings,
      2,
      [&]() {
        shader.use();
        shader.setInt(u_source_texture, 0);
        shader.setInt(u_original_texture, 1);
        shader.setVec2(u_texel_step, texel_step.x, texel_step.y);
        shader.setFloat(u_radius, radius);
        shader.setFloat(u_repeat_edge_pixels, repeat_edge_pixels ? 1.0f : 0.0f);
        shader.setFloat(u_blend_opacity, blend_opacity);
        shader.setInt(u_apply_blend, apply_blend ? 1 : 0);
        shader.setMat4(u_uv_transform, glm::value_ptr(uv_transform));
      });
}

}  // namespace

bool EffectPass::initialize() {
  if (!m_triangle.initialize()) {
    ENGINE_LOG_ERROR(
        "EffectPass::initialize - failed to allocate fullscreen triangle");
    return false;
  }
  return loadShaders();
}

void EffectPass::shutdown() {
  m_color_multiply_shader.destroy();
  m_fast_blur_shader.destroy();
  m_u_color_multiply_source_texture = -1;
  m_u_color_multiply_multiply = -1;
  m_u_color_multiply_uv_transform = -1;
  m_u_fast_blur_source_texture = -1;
  m_u_fast_blur_original_texture = -1;
  m_u_fast_blur_texel_step = -1;
  m_u_fast_blur_radius = -1;
  m_u_fast_blur_repeat_edge_pixels = -1;
  m_u_fast_blur_blend_opacity = -1;
  m_u_fast_blur_apply_blend = -1;
  m_u_fast_blur_uv_transform = -1;
  m_triangle.shutdown();
}

bool EffectPass::recreate() {
  if (!m_triangle.recreate()) {
    ENGINE_LOG_ERROR(
        "EffectPass::recreate - failed to allocate fullscreen triangle");
    return false;
  }
  if (m_color_multiply_shader.isValid() || m_fast_blur_shader.isValid()) {
    if (!m_color_multiply_shader.recreate()) {
      ENGINE_LOG_ERROR(
          "EffectPass::recreate - failed to recreate color multiply shader");
      return false;
    }
    if (!m_fast_blur_shader.recreate()) {
      ENGINE_LOG_ERROR(
          "EffectPass::recreate - failed to recreate fast blur shader");
      return false;
    }
    return refreshColorMultiplyUniformLocations("EffectPass::recreate") &&
           refreshFastBlurUniformLocations("EffectPass::recreate");
  }
  return loadShaders();
}

bool EffectPass::applyColorMultiply(
    const Framebuffer& src,
    Framebuffer& dst,
    const Effect& effect,
    const glm::mat4& uv_transform) {
  if (!m_color_multiply_shader.isValid() || !m_triangle.isValid()) {
    return false;
  }
  if (!src.isValid() || !dst.isValid()) {
    return false;
  }
  if (src.getID() == dst.getID()) {
    return false;
  }
  if (effect.type != EffectType::kColorMultiply) {
    return false;
  }
  if (src.getWidth() <= 0 || src.getHeight() <= 0) {
    return false;
  }
  if (src.getWidth() != dst.getWidth() || src.getHeight() != dst.getHeight()) {
    return false;
  }

  const Texture* src_texture = src.getColorTexture();
  if (!src_texture || !src_texture->isValid()) {
    return false;
  }

  const GlHelpers::FullscreenTextureBinding tex_bindings[] = {
      {GlHelpers::kSourceTextureUnit, src_texture->getID()},
  };
  GlHelpers::runFullscreenPass(
      m_triangle,
      dst, GlHelpers::BlendMode::Overwrite,
      tex_bindings, 1,
      [&]() {
          m_color_multiply_shader.use();
          m_color_multiply_shader.setInt(m_u_color_multiply_source_texture, 0);
          m_color_multiply_shader.setMat4(
              m_u_color_multiply_uv_transform,
              glm::value_ptr(uv_transform));

          const glm::vec4 multiply = effect.enabled
                                         ? glm::vec4(
                                               effect.param0,
                                               effect.param1,
                                               effect.param2,
                                               effect.param3)
                                         : glm::vec4(1.0f);
          m_color_multiply_shader.setVec4(
              m_u_color_multiply_multiply,
              multiply.x,
              multiply.y,
              multiply.z,
              multiply.w);
      });
  if (render_debug_enabled()) {
      if (GlHelpers::checkBoundFramebuffer() != GL_FRAMEBUFFER_COMPLETE) {
          ENGINE_LOG_ERROR("EffectPass::applyColorMultiply - framebuffer incomplete after draw");
      }
  }
  return true;
}

bool EffectPass::applyFastBlur(
    const Framebuffer& src,
    Framebuffer& dst,
    Framebuffer& scratch,
    const Effect& effect,
    const glm::mat4& uv_transform) {
  if (!m_fast_blur_shader.isValid() || !m_triangle.isValid()) {
    return false;
  }
  if (!src.isValid() || !dst.isValid() || !scratch.isValid()) {
    return false;
  }
  if (src.getID() == dst.getID() ||
      src.getID() == scratch.getID() ||
      dst.getID() == scratch.getID()) {
    return false;
  }
  if (effect.type != EffectType::kFastBlur) {
    return false;
  }
  if (src.getWidth() <= 0 || src.getHeight() <= 0) {
    return false;
  }
  if (src.getWidth() != dst.getWidth() ||
      src.getHeight() != dst.getHeight() ||
      src.getWidth() != scratch.getWidth() ||
      src.getHeight() != scratch.getHeight()) {
    return false;
  }

  const Texture* src_texture = src.getColorTexture();
  const Texture* dst_texture = dst.getColorTexture();
  const Texture* scratch_texture = scratch.getColorTexture();
  if (!src_texture || !src_texture->isValid() ||
      !dst_texture || !dst_texture->isValid() ||
      !scratch_texture || !scratch_texture->isValid()) {
    return false;
  }

  const float radius_x = clamp_blur_radius(effect.param0);
  const float radius_y = clamp_blur_radius(effect.param1);
  const float blend_opacity = clamp_blend_opacity(effect.param3);
  const bool repeat_edge_pixels = effect.param2 >= 0.5f;
  if (radius_x <= 0.0f && radius_y <= 0.0f) {
    return GlHelpers::copyFramebufferColor(src, dst);
  }

  const glm::mat4 identity_uv_transform(1.0f);
  const glm::vec2 horizontal_texel_step(
      1.0f / static_cast<float>(src.getWidth()),
      0.0f);
  if (!apply_fast_blur_pass(
          m_fast_blur_shader,
          m_triangle,
          m_u_fast_blur_source_texture,
          m_u_fast_blur_original_texture,
          m_u_fast_blur_texel_step,
          m_u_fast_blur_radius,
          m_u_fast_blur_repeat_edge_pixels,
          m_u_fast_blur_blend_opacity,
          m_u_fast_blur_apply_blend,
          m_u_fast_blur_uv_transform,
          *src_texture,
          *src_texture,
          scratch,
          horizontal_texel_step,
          radius_x,
          repeat_edge_pixels,
          1.0f,
          false,
          uv_transform)) {
    return false;
  }

  const glm::vec2 vertical_texel_step(
      0.0f,
      1.0f / static_cast<float>(src.getHeight()));
  if (!apply_fast_blur_pass(
          m_fast_blur_shader,
          m_triangle,
          m_u_fast_blur_source_texture,
          m_u_fast_blur_original_texture,
          m_u_fast_blur_texel_step,
          m_u_fast_blur_radius,
          m_u_fast_blur_repeat_edge_pixels,
          m_u_fast_blur_blend_opacity,
          m_u_fast_blur_apply_blend,
          m_u_fast_blur_uv_transform,
          *scratch_texture,
          *src_texture,
          dst,
          vertical_texel_step,
          radius_y,
          repeat_edge_pixels,
          blend_opacity,
          true,
          identity_uv_transform)) {
    return false;
  }

  if (render_debug_enabled()) {
    if (GlHelpers::checkBoundFramebuffer() != GL_FRAMEBUFFER_COMPLETE) {
      ENGINE_LOG_ERROR(
          "EffectPass::applyFastBlur - framebuffer incomplete after draw");
    }
  }
  return true;
}

bool EffectPass::reloadShaders() {
  ENGINE_LOG("EffectPass::reloadShaders - reloading shaders from disk");
  m_color_multiply_shader.destroy();
  m_fast_blur_shader.destroy();
  m_u_color_multiply_source_texture = -1;
  m_u_color_multiply_multiply = -1;
  m_u_color_multiply_uv_transform = -1;
  m_u_fast_blur_source_texture = -1;
  m_u_fast_blur_original_texture = -1;
  m_u_fast_blur_texel_step = -1;
  m_u_fast_blur_radius = -1;
  m_u_fast_blur_repeat_edge_pixels = -1;
  m_u_fast_blur_blend_opacity = -1;
  m_u_fast_blur_apply_blend = -1;
  m_u_fast_blur_uv_transform = -1;
  return loadShaders();
}

bool EffectPass::loadShaders() {
  std::string vertex_source;
  std::string color_multiply_fragment_source;
  std::string fast_blur_fragment_source;
  if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
      !Utilities::LoadString(
          "assets/shaders/effect_color_multiply.frag",
          color_multiply_fragment_source) ||
      !Utilities::LoadString(
          "assets/shaders/effect_fast_blur.frag",
          fast_blur_fragment_source)) {
    ENGINE_LOG_ERROR("EffectPass::loadShaders - failed to load shader source");
    return false;
  }

  m_color_multiply_shader.setName("EffectPassColorMultiply");
  m_color_multiply_shader.setSourceNames(
      "assets/shaders/composite.vert",
      "assets/shaders/effect_color_multiply.frag");
  if (!m_color_multiply_shader.loadFromSource(
          vertex_source,
          color_multiply_fragment_source)) {
    ENGINE_LOG_ERROR(
        "EffectPass::loadShaders - color multiply shader compile/link failed");
    return false;
  }

  m_fast_blur_shader.setName("EffectPassFastBlur");
  m_fast_blur_shader.setSourceNames(
      "assets/shaders/composite.vert",
      "assets/shaders/effect_fast_blur.frag");
  if (!m_fast_blur_shader.loadFromSource(vertex_source, fast_blur_fragment_source)) {
    ENGINE_LOG_ERROR(
        "EffectPass::loadShaders - fast blur shader compile/link failed");
    return false;
  }

  if (!refreshColorMultiplyUniformLocations("EffectPass::loadShaders") ||
      !refreshFastBlurUniformLocations("EffectPass::loadShaders")) {
    return false;
  }

  m_color_multiply_shader.use();
  m_color_multiply_shader.setInt(m_u_color_multiply_source_texture, 0);
  m_fast_blur_shader.use();
  m_fast_blur_shader.setInt(m_u_fast_blur_source_texture, 0);
  m_fast_blur_shader.setInt(m_u_fast_blur_original_texture, 1);
  return true;
}

bool EffectPass::refreshColorMultiplyUniformLocations(const char* context) {
  m_u_color_multiply_source_texture =
      m_color_multiply_shader.requireUniform("uSourceTexture", context);
  m_u_color_multiply_multiply =
      m_color_multiply_shader.requireUniform("uMultiply", context);
  m_u_color_multiply_uv_transform =
      m_color_multiply_shader.requireUniform("uUvTransform", context);
  if (m_u_color_multiply_source_texture < 0 ||
      m_u_color_multiply_multiply < 0 ||
      m_u_color_multiply_uv_transform < 0) {
    ENGINE_LOG_ERROR("%s - required color multiply uniform missing", context);
    return false;
  }
  return true;
}

bool EffectPass::refreshFastBlurUniformLocations(const char* context) {
  m_u_fast_blur_source_texture =
      m_fast_blur_shader.requireUniform("uSourceTexture", context);
  m_u_fast_blur_original_texture =
      m_fast_blur_shader.requireUniform("uOriginalTexture", context);
  m_u_fast_blur_texel_step =
      m_fast_blur_shader.requireUniform("uTexelStep", context);
  m_u_fast_blur_radius =
      m_fast_blur_shader.requireUniform("uRadius", context);
  m_u_fast_blur_repeat_edge_pixels =
      m_fast_blur_shader.requireUniform("uRepeatEdgePixels", context);
  m_u_fast_blur_blend_opacity =
      m_fast_blur_shader.requireUniform("uBlendOpacity", context);
  m_u_fast_blur_apply_blend =
      m_fast_blur_shader.requireUniform("uApplyBlendWithOriginal", context);
  m_u_fast_blur_uv_transform =
      m_fast_blur_shader.requireUniform("uUvTransform", context);
  if (m_u_fast_blur_source_texture < 0 ||
      m_u_fast_blur_original_texture < 0 ||
      m_u_fast_blur_texel_step < 0 ||
      m_u_fast_blur_radius < 0 ||
      m_u_fast_blur_repeat_edge_pixels < 0 ||
      m_u_fast_blur_blend_opacity < 0 ||
      m_u_fast_blur_apply_blend < 0 ||
      m_u_fast_blur_uv_transform < 0) {
    ENGINE_LOG_ERROR("%s - required uniform missing", context);
    return false;
  }
  return true;
}

}  // namespace AnimationAPP
