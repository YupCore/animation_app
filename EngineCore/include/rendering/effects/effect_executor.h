#pragma once

#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/shader.h"
#include "gpu/effect_shader_compiler.h"
#include "project/effect.h"

#include <memory>
#include <string>
#include <unordered_map>

namespace AnimationAPP {

struct EffectTimeState {
  float time_seconds = 0.0f;
  std::int32_t frame_index = 0;
  float frame_rate = 0.0f;
};

struct EffectPackageRuntime {
  const EffectPackage* package = nullptr;
  std::string package_hash;
  std::unordered_map<std::string, CompiledEffectProgram> programs;
  std::unordered_map<std::string, std::shared_ptr<Texture>> assets;

  void shutdown();
};

struct EffectExecutionImages {
  const Framebuffer* input = nullptr;
  const Framebuffer* backdrop = nullptr;
  const Framebuffer* mask = nullptr;
  const Framebuffer* previous = nullptr;
  const std::unordered_map<std::string, Framebuffer>* scratch_buffers = nullptr;
};

struct EffectExecutionRequest {
  const EffectPackage* package = nullptr;
  const Effect* effect = nullptr;
  const EffectOperation* operation = nullptr;
  EffectPackageRuntime* runtime = nullptr;
  EffectExecutionImages images;
  EffectTimeState time;
  Framebuffer* output = nullptr;
};

class EffectExecutor {
 public:
  [[nodiscard]] bool initialize();
  void shutdown();
  [[nodiscard]] bool recreate();

  [[nodiscard]] bool prepareRuntime(
      const EffectPackage& package,
      EffectPackageRuntime* runtime);
  void invalidateRuntime(EffectPackageRuntime* runtime);

  [[nodiscard]] bool execute(const EffectExecutionRequest& request);
  GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

 private:
  struct BuiltinBlurProgram {
    Shader shader;
    GLint source_texture = -1;
    GLint original_texture = -1;
    GLint texel_step = -1;
    GLint radius = -1;
    GLint repeat_edge_pixels = -1;
    GLint blend_opacity = -1;
    GLint apply_blend_with_original = -1;
    GLint uv_transform = -1;

    void destroy() {
      shader.destroy();
      source_texture = -1;
      original_texture = -1;
      texel_step = -1;
      radius = -1;
      repeat_edge_pixels = -1;
      blend_opacity = -1;
      apply_blend_with_original = -1;
      uv_transform = -1;
    }
  };

  [[nodiscard]] bool ensureBuiltinResources();
  [[nodiscard]] bool loadBuiltinShaders();
  [[nodiscard]] bool ensureFallbackTextures();
  [[nodiscard]] bool ensureBuiltinScratchTarget(int width, int height);
  [[nodiscard]] bool executeBuiltinGaussianBlur(
      const EffectExecutionRequest& request);
  [[nodiscard]] bool executeShaderOp(const EffectExecutionRequest& request);

  FullscreenTriangle m_triangle;
  Framebuffer m_fallback_transparent_black;
  Framebuffer m_fallback_white;
  Framebuffer m_builtin_scratch;
  BuiltinBlurProgram m_builtin_blur;
};

}  // namespace AnimationAPP
