#pragma once

#include "gpu/framebuffer.h"
#include "gpu/fullscreen_triangle.h"
#include "gpu/mesh.h"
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
  std::unordered_map<std::string, CompiledEffectProgram> operation_programs;
  std::unordered_map<std::string, std::shared_ptr<Texture>> assets;
  std::unordered_map<std::string, std::unique_ptr<Mesh>> meshes;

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

 [[nodiscard]] bool execute(const EffectExecutionRequest& request);
  GLuint debugTriangleVaoForTest() const { return m_triangle.id(); }

 private:
  [[nodiscard]] bool ensureSharedResources();
  [[nodiscard]] bool ensureFallbackTextures();
  [[nodiscard]] bool executeDrawOp(const EffectExecutionRequest& request);

  FullscreenTriangle m_triangle;
  Framebuffer m_fallback_transparent_black;
  Framebuffer m_fallback_white;
};

}  // namespace AnimationAPP
