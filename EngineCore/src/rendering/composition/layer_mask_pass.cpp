#include "rendering/composition/layer_mask_pass.h"

#include <algorithm>

#include "common/log.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"
#include "rendering/render_debug.h"

#include <gtc/type_ptr.hpp>

namespace AnimationAPP {

bool LayerMaskPass::initialize() {
  if (!m_triangle.initialize()) {
    ENGINE_LOG_ERROR(
        "LayerMaskPass::initialize - failed to allocate fullscreen triangle");
    return false;
  }
  return loadShader();
}

void LayerMaskPass::shutdown() {
  m_shader.destroy();
  m_uPassKind = -1;
  m_uTargetTexture = -1;
  m_uMaskTexture = -1;
  m_uMaskMode = -1;
  m_uHasMaskTexture = -1;
  m_uTargetTextureSize = -1;
  m_uTargetSourceOrigin = -1;
  m_uTargetLocalToComposition = -1;
  m_uMaskCompositionToLocal = -1;
  m_uMaskLayerSize = -1;
  m_uMaskSourceOrigin = -1;
  m_uMaskTextureSize = -1;
  m_uMaskOpacity = -1;
  m_uMaskFeatherRadius = -1;
  m_uMaskInverted = -1;
  m_triangle.shutdown();
}

bool LayerMaskPass::executeMaskCoverageRequest(
    const LayerMaskPassRequest &request, int pass_kind, const char *context) {
  if (!request.target_transform || !request.target_framebuffer ||
      !request.output_framebuffer || !request.slot) {
    return false;
  }
  if (!request.target_framebuffer->isValid() ||
      !request.output_framebuffer->isValid()) {
    return false;
  }
  if (request.target_framebuffer == request.output_framebuffer) {
    ENGINE_LOG_ERROR("%s - target and output framebuffers must differ",
                     context);
    return false;
  }
  if (request.target_framebuffer->getWidth() !=
          request.output_framebuffer->getWidth() ||
      request.target_framebuffer->getHeight() !=
          request.output_framebuffer->getHeight()) {
    ENGINE_LOG_ERROR("%s - target/output size mismatch "
                     "target=%dx%d output=%dx%d",
                     context,
                     request.target_framebuffer->getWidth(),
                     request.target_framebuffer->getHeight(),
                     request.output_framebuffer->getWidth(),
                     request.output_framebuffer->getHeight());
    return false;
  }
  if (!isInitialized() && !initialize()) {
    return false;
  }

  const Texture *target_texture = request.target_framebuffer->getColorTexture();
  if (!target_texture || !target_texture->isValid()) {
    return false;
  }

  const bool has_mask_texture =
      request.mask_framebuffer && request.mask_framebuffer->isValid() &&
      request.mask_framebuffer->getColorTexture() &&
      request.mask_framebuffer->getColorTexture()->isValid() &&
      request.mask_transform;

  GlHelpers::bindFramebuffer(*request.output_framebuffer, true);
  const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);
  const ScopedCommonDrawState common_draw_state(false);

  m_shader.use();
  m_shader.setInt(m_uPassKind, pass_kind);
  m_shader.setInt(m_uTargetTexture, 0);
  m_shader.setInt(m_uMaskTexture, 2);
  m_shader.setInt(m_uHasMaskTexture, has_mask_texture ? 1 : 0);
  m_shader.setInt(m_uMaskMode, static_cast<int>(request.slot->mode));
  m_shader.setVec2(m_uTargetTextureSize,
                   static_cast<float>(request.output_framebuffer->getWidth()),
                   static_cast<float>(request.output_framebuffer->getHeight()));
  const RasterIntRect target_rect =
      resolved_geometry_sample_rect(request.target_transform->source_geometry);
  m_shader.setVec2(m_uTargetSourceOrigin, static_cast<float>(target_rect.x),
                   static_cast<float>(target_rect.y));
  m_shader.setMat3(
      m_uTargetLocalToComposition,
      glm::value_ptr(request.target_transform->local_to_composition));
  m_shader.setFloat(m_uMaskOpacity,
                    std::clamp(request.slot->opacity, 0.0f, 1.0f));
  m_shader.setFloat(m_uMaskFeatherRadius,
                    std::max(request.slot->feather_radius, 0.0f));
  m_shader.setInt(m_uMaskInverted, request.slot->inverted ? 1 : 0);

  if (has_mask_texture) {
    const std::uint32_t mask_width =
        resolved_geometry_full_width(request.mask_transform->source_geometry);
    const std::uint32_t mask_height =
        resolved_geometry_full_height(request.mask_transform->source_geometry);
    const RasterIntRect mask_rect =
        resolved_geometry_sample_rect(request.mask_transform->source_geometry);
    const std::uint32_t mask_texture_width = resolved_geometry_texture_width(
        request.mask_transform->source_geometry);
    const std::uint32_t mask_texture_height = resolved_geometry_texture_height(
        request.mask_transform->source_geometry);
    m_shader.setMat3(
        m_uMaskCompositionToLocal,
        glm::value_ptr(request.mask_transform->composition_to_local));
    m_shader.setVec2(m_uMaskLayerSize, static_cast<float>(mask_width),
                     static_cast<float>(mask_height));
    m_shader.setVec2(m_uMaskSourceOrigin, static_cast<float>(mask_rect.x),
                     static_cast<float>(mask_rect.y));
    m_shader.setVec2(m_uMaskTextureSize, static_cast<float>(mask_texture_width),
                     static_cast<float>(mask_texture_height));
  } else {
    m_shader.setMat3(m_uMaskCompositionToLocal,
                     glm::value_ptr(glm::mat3(1.0f)));
    m_shader.setVec2(m_uMaskLayerSize, 0.0f, 0.0f);
    m_shader.setVec2(m_uMaskSourceOrigin, 0.0f, 0.0f);
    m_shader.setVec2(m_uMaskTextureSize, 0.0f, 0.0f);
  }

  GlHelpers::bindTexture2D(GlHelpers::kSourceTextureUnit,
                           target_texture->getID());
  GlHelpers::bindTexture2D(
      GlHelpers::kMaskTextureUnit,
      has_mask_texture ? request.mask_framebuffer->getColorTexture()->getID()
                       : 0u);
  m_triangle.draw();
  render_debug_log_gl_errors(context);
  return true;
}

bool LayerMaskPass::apply(const LayerMaskPassRequest &request) {
  return executeMaskCoverageRequest(request, 0, "LayerMaskPass::apply draw");
}

bool LayerMaskPass::combineCoverage(const LayerMaskPassRequest &request) {
  return executeMaskCoverageRequest(
      request, 1, "LayerMaskPass::combineCoverage draw");
}

bool LayerMaskPass::applyCoverage(
    const LayerMaskCoverageApplyRequest &request) {
  if (!request.target_framebuffer || !request.coverage_framebuffer ||
      !request.output_framebuffer) {
    return false;
  }
  if (!request.target_framebuffer->isValid() ||
      !request.coverage_framebuffer->isValid() ||
      !request.output_framebuffer->isValid()) {
    return false;
  }
  if (request.target_framebuffer == request.output_framebuffer ||
      request.coverage_framebuffer == request.output_framebuffer) {
    ENGINE_LOG_ERROR(
        "LayerMaskPass::applyCoverage - inputs and output must differ");
    return false;
  }
  if (request.target_framebuffer->getWidth() !=
          request.output_framebuffer->getWidth() ||
      request.target_framebuffer->getHeight() !=
          request.output_framebuffer->getHeight() ||
      request.coverage_framebuffer->getWidth() !=
          request.output_framebuffer->getWidth() ||
      request.coverage_framebuffer->getHeight() !=
          request.output_framebuffer->getHeight()) {
    ENGINE_LOG_ERROR(
        "LayerMaskPass::applyCoverage - framebuffer size mismatch");
    return false;
  }
  if (!isInitialized() && !initialize()) {
    return false;
  }

  const Texture *target_texture = request.target_framebuffer->getColorTexture();
  const Texture *coverage_texture =
      request.coverage_framebuffer->getColorTexture();
  if (!target_texture || !target_texture->isValid() || !coverage_texture ||
      !coverage_texture->isValid()) {
    return false;
  }

  GlHelpers::bindFramebuffer(*request.output_framebuffer, true);
  const ScopedBlendState blend_state(GlHelpers::BlendMode::Overwrite);
  const ScopedCommonDrawState common_draw_state(false);

  m_shader.use();
  m_shader.setInt(m_uPassKind, 2);
  m_shader.setInt(m_uTargetTexture, 0);
  m_shader.setInt(m_uMaskTexture, 2);
  m_shader.setInt(m_uHasMaskTexture, 1);
  m_shader.setInt(m_uMaskMode, static_cast<int>(LayerMaskMode::Add));
  m_shader.setVec2(m_uTargetTextureSize,
                   static_cast<float>(request.output_framebuffer->getWidth()),
                   static_cast<float>(request.output_framebuffer->getHeight()));
  m_shader.setVec2(m_uTargetSourceOrigin, 0.0f, 0.0f);
  m_shader.setMat3(m_uTargetLocalToComposition,
                   glm::value_ptr(glm::mat3(1.0f)));
  m_shader.setMat3(m_uMaskCompositionToLocal,
                   glm::value_ptr(glm::mat3(1.0f)));
  m_shader.setVec2(m_uMaskLayerSize, 0.0f, 0.0f);
  m_shader.setVec2(m_uMaskSourceOrigin, 0.0f, 0.0f);
  m_shader.setVec2(m_uMaskTextureSize, 0.0f, 0.0f);
  m_shader.setFloat(m_uMaskOpacity, 1.0f);
  m_shader.setFloat(m_uMaskFeatherRadius, 0.0f);
  m_shader.setInt(m_uMaskInverted, 0);

  GlHelpers::bindTexture2D(GlHelpers::kSourceTextureUnit,
                           target_texture->getID());
  GlHelpers::bindTexture2D(GlHelpers::kMaskTextureUnit,
                           coverage_texture->getID());
  m_triangle.draw();
  render_debug_log_gl_errors("LayerMaskPass::applyCoverage draw");
  return true;
}

bool LayerMaskPass::loadShader() {
  std::string vertex_source;
  std::string fragment_source;
  if (!Utilities::LoadString("assets/shaders/composite.vert", vertex_source) ||
      !Utilities::LoadString("assets/shaders/layer_mask_apply.frag",
                             fragment_source)) {
    ENGINE_LOG_ERROR(
        "LayerMaskPass::loadShader - failed to load shader source from assets");
    return false;
  }

  m_shader.setName("LayerMaskPass");
  m_shader.setSourceNames("assets/shaders/composite.vert",
                          "assets/shaders/layer_mask_apply.frag");
  if (!m_shader.loadFromSource(vertex_source, fragment_source)) {
    ENGINE_LOG_ERROR("LayerMaskPass::loadShader - shader compile/link failed");
    return false;
  }

  if (!refreshUniformLocations("LayerMaskPass::loadShader")) {
    return false;
  }

  m_shader.use();
  m_shader.setInt(m_uPassKind, 0);
  m_shader.setInt(m_uTargetTexture, 0);
  m_shader.setInt(m_uMaskTexture, 2);
  m_shader.setInt(m_uMaskMode, static_cast<int>(LayerMaskMode::Add));
  m_shader.setInt(m_uHasMaskTexture, 0);
  m_shader.setFloat(m_uMaskOpacity, 1.0f);
  m_shader.setFloat(m_uMaskFeatherRadius, 0.0f);
  m_shader.setInt(m_uMaskInverted, 0);
  return true;
}

bool LayerMaskPass::refreshUniformLocations(const char *context) {
  m_uPassKind = m_shader.requireUniform("uPassKind", context);
  m_uTargetTexture = m_shader.requireUniform("uTargetTexture", context);
  m_uMaskTexture = m_shader.requireUniform("uMaskTexture", context);
  m_uMaskMode = m_shader.requireUniform("uMaskMode", context);
  m_uHasMaskTexture = m_shader.requireUniform("uHasMaskTexture", context);
  m_uTargetTextureSize = m_shader.requireUniform("uTargetTextureSize", context);
  m_uTargetSourceOrigin =
      m_shader.requireUniform("uTargetSourceOrigin", context);
  m_uTargetLocalToComposition =
      m_shader.requireUniform("uTargetLocalToComposition", context);
  m_uMaskCompositionToLocal =
      m_shader.requireUniform("uMaskCompositionToLocal", context);
  m_uMaskLayerSize = m_shader.requireUniform("uMaskLayerSize", context);
  m_uMaskSourceOrigin = m_shader.requireUniform("uMaskSourceOrigin", context);
  m_uMaskTextureSize = m_shader.requireUniform("uMaskTextureSize", context);
  m_uMaskOpacity = m_shader.requireUniform("uMaskOpacity", context);
  m_uMaskFeatherRadius = m_shader.requireUniform("uMaskFeatherRadius", context);
  m_uMaskInverted = m_shader.requireUniform("uMaskInverted", context);
  if (m_uPassKind < 0 || m_uTargetTexture < 0 || m_uMaskTexture < 0 ||
      m_uMaskMode < 0 || m_uHasMaskTexture < 0 ||
      m_uTargetTextureSize < 0 || m_uTargetSourceOrigin < 0 ||
      m_uTargetLocalToComposition < 0 || m_uMaskCompositionToLocal < 0 ||
      m_uMaskLayerSize < 0 || m_uMaskSourceOrigin < 0 ||
      m_uMaskTextureSize < 0 || m_uMaskOpacity < 0 ||
      m_uMaskFeatherRadius < 0 || m_uMaskInverted < 0) {
    ENGINE_LOG_ERROR(
        "%s - required uniform missing target=%d mask=%d hasMask=%d "
        "passKind=%d maskMode=%d targetSize=%d targetOrigin=%d targetToComp=%d maskToLocal=%d "
        "maskSize=%d maskOrigin=%d maskTextureSize=%d maskOpacity=%d "
        "maskFeather=%d maskInverted=%d",
        context, m_uTargetTexture, m_uMaskTexture, m_uHasMaskTexture,
        m_uPassKind, m_uMaskMode, m_uTargetTextureSize, m_uTargetSourceOrigin,
        m_uTargetLocalToComposition, m_uMaskCompositionToLocal,
        m_uMaskLayerSize, m_uMaskSourceOrigin, m_uMaskTextureSize,
        m_uMaskOpacity, m_uMaskFeatherRadius, m_uMaskInverted);
    return false;
  }
  return true;
}

} // namespace AnimationAPP
