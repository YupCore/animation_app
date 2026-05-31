#include "rendering/effect_pass.h"

#include "platform/log.h"
#include "rendering/gl/gl_render_device.h"
#include "utils/utilities.h"

#include <gtc/type_ptr.hpp>

#include <string>

namespace AnimationAPP {

bool EffectPass::initialize() {
  if (!m_device_acquired && !GlRenderDevice::acquireSharedState()) {
    ENGINE_LOG_ERROR("EffectPass::initialize - failed to allocate shared fullscreen VAO");
    return false;
  }
  m_device_acquired = true;
  if (loadShader()) {
    return true;
  }
  GlRenderDevice::releaseSharedState();
  m_device_acquired = false;
  return false;
}

void EffectPass::shutdown() {
  m_shader.destroy();
  m_u_source_texture = -1;
  m_u_multiply = -1;
  m_u_uv_transform = -1;
  if (m_device_acquired) {
    GlRenderDevice::releaseSharedState();
    m_device_acquired = false;
  }
}

bool EffectPass::recreate() {
  if (!m_device_acquired) {
    if (!GlRenderDevice::acquireSharedState()) {
      ENGINE_LOG_ERROR("EffectPass::recreate - failed to allocate shared fullscreen VAO");
      return false;
    }
    m_device_acquired = true;
  } else if (!GlRenderDevice::recreateSharedState()) {
    ENGINE_LOG_ERROR("EffectPass::recreate - failed to recreate shared fullscreen VAO");
    return false;
  }
  if (m_shader.isValid()) {
    if (!m_shader.recreate()) {
      ENGINE_LOG_ERROR("EffectPass::recreate - failed to recreate shader");
      return false;
    }
    m_u_source_texture =
        glGetUniformLocation(m_shader.getProgram(), "uSourceTexture");
    m_u_multiply = glGetUniformLocation(m_shader.getProgram(), "uMultiply");
    m_u_uv_transform =
        glGetUniformLocation(m_shader.getProgram(), "uUvTransform");
    return m_u_source_texture >= 0 && m_u_multiply >= 0 &&
           m_u_uv_transform >= 0;
  }
  return loadShader();
}

bool EffectPass::applyColorMultiply(
    const Framebuffer& src,
    Framebuffer& dst,
    const Effect& effect,
    const glm::mat4& uv_transform) {
  if (!m_shader.isValid() || !GlRenderDevice::sharedStateReady()) {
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

  GlRenderDevice::bindFramebuffer(dst, true);
  GlRenderDevice::setOverwriteState(false);

  m_shader.use();
  glUniform1i(m_u_source_texture, 0);
  glUniformMatrix4fv(
      m_u_uv_transform, 1, GL_FALSE, glm::value_ptr(uv_transform));

  const glm::vec4 multiply = effect.enabled
                                 ? glm::vec4(
                                       effect.param0,
                                       effect.param1,
                                       effect.param2,
                                       effect.param3)
                                 : glm::vec4(1.0f);
  glUniform4fv(m_u_multiply, 1, glm::value_ptr(multiply));

  GlRenderDevice::bindTexture2D(
      GlRenderDevice::kSourceTextureUnit, src_texture->getID());
  GlRenderDevice::drawFullscreenTriangle();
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

  m_u_source_texture = glGetUniformLocation(m_shader.getProgram(), "uSourceTexture");
  m_u_multiply = glGetUniformLocation(m_shader.getProgram(), "uMultiply");
  m_u_uv_transform = glGetUniformLocation(m_shader.getProgram(), "uUvTransform");
  if (m_u_source_texture < 0 || m_u_multiply < 0 || m_u_uv_transform < 0) {
    ENGINE_LOG_ERROR("EffectPass::loadShader - required uniform missing");
    return false;
  }

  m_shader.use();
  glUniform1i(m_u_source_texture, 0);
  return true;
}

}  // namespace AnimationAPP


