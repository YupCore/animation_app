#include "rendering/passes/effect_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_helpers.h"
#include "rendering/gl/shared_pass_lifecycle.h"
#include "utils/utilities.h"

#include <gtc/type_ptr.hpp>

#include <string>

namespace AnimationAPP {

bool EffectPass::initialize() {
  return initialize_shared_gl_pass(
      m_device_acquired,
      "EffectPass::initialize - failed to allocate shared fullscreen VAO",
      [this]() { return loadShader(); });
}

void EffectPass::shutdown() {
  m_shader.destroy();
  m_u_source_texture = -1;
  m_u_multiply = -1;
  m_u_uv_transform = -1;
  if (m_device_acquired) {
    GlHelpers::releaseSharedState();
    m_device_acquired = false;
  }
}

bool EffectPass::recreate() {
  return recreate_shared_gl_pass(
      m_device_acquired,
      m_shader.isValid(),
      "EffectPass::recreate - failed to allocate shared fullscreen VAO",
      "EffectPass::recreate - failed to recreate shared fullscreen VAO",
      [this]() {
        if (!m_shader.recreate()) {
          ENGINE_LOG_ERROR("EffectPass::recreate - failed to recreate shader");
          return false;
        }
        m_u_source_texture =
            m_shader.requireUniform("uSourceTexture", "EffectPass::recreate");
        m_u_multiply = m_shader.requireUniform("uMultiply", "EffectPass::recreate");
        m_u_uv_transform =
            m_shader.requireUniform("uUvTransform", "EffectPass::recreate");
        return m_u_source_texture >= 0 && m_u_multiply >= 0 &&
               m_u_uv_transform >= 0;
      },
      [this]() { return loadShader(); });
}

bool EffectPass::applyColorMultiply(
    const Framebuffer& src,
    Framebuffer& dst,
    const Effect& effect,
    const glm::mat4& uv_transform) {
  if (!m_shader.isValid() || !GlHelpers::sharedStateReady()) {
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
      dst, GlHelpers::BlendMode::Overwrite,
      tex_bindings, 1,
      [&]() {
          m_shader.use();
          m_shader.setInt(m_u_source_texture, 0);
          m_shader.setMat4(m_u_uv_transform, glm::value_ptr(uv_transform));

          const glm::vec4 multiply = effect.enabled
                                         ? glm::vec4(
                                               effect.param0,
                                               effect.param1,
                                               effect.param2,
                                               effect.param3)
                                         : glm::vec4(1.0f);
          m_shader.setVec4(m_u_multiply, multiply.x, multiply.y, multiply.z, multiply.w);
      });
  return glGetError() == GL_NO_ERROR;
}

bool EffectPass::loadShader() {
  std::string vertex_source;
  std::string fragment_source;
  if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
      !Utilities::LoadString(
          "assets/shaders/effect_color_multiply.frag", fragment_source)) {
    ENGINE_LOG_ERROR("EffectPass::loadShader - failed to load shader source");
    return false;
  }

  m_shader.setName("EffectPassColorMultiply");
  m_shader.setSourceNames(
      "assets/shaders/composite.vert",
      "assets/shaders/effect_color_multiply.frag");
  if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
    ENGINE_LOG_ERROR("EffectPass::loadShader - shader compile/link failed");
    return false;
  }

  m_u_source_texture = m_shader.requireUniform("uSourceTexture", "EffectPass::loadShader");
  m_u_multiply = m_shader.requireUniform("uMultiply", "EffectPass::loadShader");
  m_u_uv_transform = m_shader.requireUniform("uUvTransform", "EffectPass::loadShader");
  if (m_u_source_texture < 0 || m_u_multiply < 0 || m_u_uv_transform < 0) {
    ENGINE_LOG_ERROR("EffectPass::loadShader - required uniform missing");
    return false;
  }

  m_shader.use();
  m_shader.setInt(m_u_source_texture, 0);
  return true;
}

}  // namespace AnimationAPP

