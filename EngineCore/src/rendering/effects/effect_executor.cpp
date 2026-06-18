#include "rendering/effects/effect_executor.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "gpu/texture.h"
#include "io/media/media_importer.h"
#include "project/effect_instance_utils.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace AnimationAPP {
namespace {

struct EffectMeshVertex {
  glm::vec2 position;
  glm::vec2 uv0;
};

[[nodiscard]] std::vector<const EffectParameter*> flatten_parameters(
    const EffectPackage& package) {
  std::vector<const EffectParameter*> parameters;
  for (const EffectParameterGroup& group : package.parameter_groups) {
    for (const EffectParameter& parameter : group.parameters) {
      parameters.push_back(&parameter);
    }
  }
  return parameters;
}

[[nodiscard]] GLint wrap_mode_from_string(std::string_view wrap) {
  if (wrap == "repeat") {
    return GL_REPEAT;
  }
  if (wrap == "mirror") {
    return GL_MIRRORED_REPEAT;
  }
  return GL_CLAMP_TO_EDGE;
}

[[nodiscard]] GLint base_filter_from_string(std::string_view filter) {
  return filter == "nearest" ? GL_NEAREST : GL_LINEAR;
}

[[nodiscard]] GLenum internal_format_for_asset(const EffectAsset& asset) {
  if (asset.color_space == "srgb") {
    return GL_SRGB8_ALPHA8;
  }
  return GL_RGBA8;
}

[[nodiscard]] bool resolve_sample_texture(
    const EffectExecutionRequest& request,
    std::string_view sample_ref,
    const Texture** out_texture) {
  if (out_texture == nullptr) {
    return false;
  }
  *out_texture = nullptr;

  const auto resolve_framebuffer_texture =
      [out_texture](const Framebuffer* framebuffer) {
        if (!framebuffer || !framebuffer->isValid()) {
          return false;
        }
        const Texture* texture = framebuffer->getColorTexture();
        if (!texture || !texture->isValid()) {
          return false;
        }
        *out_texture = texture;
        return true;
      };

  if (sample_ref == "input") {
    return resolve_framebuffer_texture(request.images.input);
  }
  if (sample_ref == "backdrop") {
    return resolve_framebuffer_texture(request.images.backdrop);
  }
  if (sample_ref == "mask") {
    return resolve_framebuffer_texture(request.images.mask);
  }
  if (sample_ref == "previous") {
    return resolve_framebuffer_texture(request.images.previous);
  }

  constexpr std::string_view kAssetPrefix = "asset.";
  if (sample_ref.rfind(kAssetPrefix, 0u) == 0u) {
    if (!request.runtime) {
      return false;
    }
    const std::string asset_id(sample_ref.substr(kAssetPrefix.size()));
    const auto it = request.runtime->assets.find(asset_id);
    if (it == request.runtime->assets.end() || !it->second ||
        !it->second->isValid()) {
      return false;
    }
    *out_texture = it->second.get();
    return true;
  }

  constexpr std::string_view kScratchPrefix = "scratch.";
  if (sample_ref.rfind(kScratchPrefix, 0u) == 0u) {
    if (!request.images.scratch_buffers) {
      return false;
    }
    const std::string scratch_id(sample_ref.substr(kScratchPrefix.size()));
    const auto it = request.images.scratch_buffers->find(scratch_id);
    if (it == request.images.scratch_buffers->end()) {
      return false;
    }
    return resolve_framebuffer_texture(&it->second);
  }

  if (sample_ref == "output") {
    return resolve_framebuffer_texture(request.output);
  }

  return false;
}

[[nodiscard]] EffectShaderParameterBinding make_parameter_binding(
    const EffectParameter& parameter) {
  EffectShaderParameterBinding binding;
  binding.uniform_name =
      parameter.uniform.empty() ? make_effect_uniform_name(parameter.id)
                                : parameter.uniform;
  binding.type = parameter.type;
  return binding;
}

[[nodiscard]] EffectParameterType canonical_uniform_type(
    EffectParameterType type) {
  switch (type) {
    case EffectParameterType::Angle:
    case EffectParameterType::Percent:
      return EffectParameterType::Float;
    case EffectParameterType::Enum:
      return EffectParameterType::Int;
    case EffectParameterType::Float:
    case EffectParameterType::Int:
    case EffectParameterType::Bool:
    case EffectParameterType::Color:
    case EffectParameterType::Vec2:
      return type;
  }
  return EffectParameterType::Float;
}

[[nodiscard]] std::optional<EffectParameterType> setting_uniform_type(
    const EffectSettingValue& value,
    const EffectPackage& package) {
  return std::visit(
      [&package](const auto& typed_value) -> std::optional<EffectParameterType> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          return EffectParameterType::Bool;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          return EffectParameterType::Int;
        } else if constexpr (std::is_same_v<T, float>) {
          return EffectParameterType::Float;
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          return EffectParameterType::Vec2;
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          return EffectParameterType::Color;
        } else if constexpr (std::is_same_v<T, EffectParameterReference>) {
          const EffectParameter* parameter =
              find_effect_parameter(package, typed_value.parameter_id);
          if (parameter == nullptr) {
            return std::nullopt;
          }
          return canonical_uniform_type(parameter->type);
        } else {
          return std::nullopt;
        }
      },
      value);
}

void set_parameter_uniform(
    Shader& shader,
    GLint location,
    const EffectParameterValue& value) {
  if (location < 0) {
    return;
  }
  std::visit(
      [&](const auto& typed_value) {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          shader.setInt(location, typed_value ? 1 : 0);
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          shader.setInt(location, typed_value);
        } else if constexpr (std::is_same_v<T, float>) {
          shader.setFloat(location, typed_value);
        } else if constexpr (std::is_same_v<T, std::string>) {
          shader.setInt(location, 0);
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          shader.setVec2(location, typed_value.x, typed_value.y);
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          shader.setVec4(
              location,
              typed_value.x,
              typed_value.y,
              typed_value.z,
              typed_value.w);
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          shader.setInt(location, typed_value.value);
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          shader.setFloat(location, typed_value.value);
        }
      },
      value);
}

[[nodiscard]] std::optional<EffectParameterValue> resolve_setting_uniform_value(
    const EffectSettingValue& value,
    const EffectPackage& package,
    const Effect& effect) {
  return std::visit(
      [&](const auto& typed_value) -> std::optional<EffectParameterValue> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, EffectParameterReference>) {
          if (const EffectParameterValue* parameter_value =
                  resolve_effect_parameter_value(
                      package,
                      effect,
                      typed_value.parameter_id)) {
            return *parameter_value;
          }
          return std::nullopt;
        } else {
          return EffectParameterValue{typed_value};
        }
      },
      value);
}

[[nodiscard]] std::vector<VertexAttribute> effect_mesh_layout() {
  return {
      VertexAttribute{
          0u,
          2,
          GL_FLOAT,
          GL_FALSE,
          static_cast<GLsizei>(sizeof(EffectMeshVertex)),
          reinterpret_cast<const void*>(offsetof(EffectMeshVertex, position)),
          0u,
      },
      VertexAttribute{
          1u,
          2,
          GL_FLOAT,
          GL_FALSE,
          static_cast<GLsizei>(sizeof(EffectMeshVertex)),
          reinterpret_cast<const void*>(offsetof(EffectMeshVertex, uv0)),
          0u,
      },
  };
}

[[nodiscard]] EffectShaderGeometryKind resolve_operation_geometry_kind(
    const EffectOperation& operation) {
  return operation.geometry == "builtin.fullscreen"
             ? EffectShaderGeometryKind::Fullscreen
             : EffectShaderGeometryKind::Mesh2d;
}

[[nodiscard]] std::string_view mesh_id_from_geometry(
    std::string_view geometry) {
  constexpr std::string_view kMeshPrefix = "mesh.";
  if (geometry.rfind(kMeshPrefix, 0u) != 0u) {
    return {};
  }
  return geometry.substr(kMeshPrefix.size());
}

[[nodiscard]] GlHelpers::BlendMode blend_mode_from_string(
    std::string_view blend) {
  if (blend == "alphaOver") {
    return GlHelpers::BlendMode::AlphaOver;
  }
  if (blend == "premultipliedAlphaOver") {
    return GlHelpers::BlendMode::PremultipliedAlphaOver;
  }
  if (blend == "additive") {
    return GlHelpers::BlendMode::Additive;
  }
  if (blend == "max") {
    return GlHelpers::BlendMode::Max;
  }
  return GlHelpers::BlendMode::Overwrite;
}

void clear_bound_effect_target(std::string_view clear_mode, bool clear_depth) {
  if (clear_mode == "transparent") {
    GlHelpers::clearBoundBuffers(0.0f, 0.0f, 0.0f, 0.0f, clear_depth);
    return;
  }
  if (clear_mode == "black") {
    GlHelpers::clearBoundBuffers(0.0f, 0.0f, 0.0f, 1.0f, clear_depth);
    return;
  }
  if (clear_mode == "white") {
    GlHelpers::clearBoundBuffers(1.0f, 1.0f, 1.0f, 1.0f, clear_depth);
  }
}

[[nodiscard]] bool upload_runtime_mesh(
    const EffectPackage& package,
    const EffectMesh& package_mesh,
    std::unique_ptr<Mesh>* out_mesh) {
  if (out_mesh == nullptr) {
    return false;
  }

  std::vector<EffectMeshVertex> vertices;
  vertices.reserve(package_mesh.positions.size());
  for (std::size_t index = 0u; index < package_mesh.positions.size(); ++index) {
    vertices.push_back(EffectMeshVertex{
        package_mesh.positions[index],
        package_mesh.uv0[index],
    });
  }

  auto mesh = std::make_unique<Mesh>();
  if (!mesh->isValid()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::prepareRuntime - failed to create mesh VAO for %s mesh=%s",
        package.id.c_str(),
        package_mesh.id.c_str());
    return false;
  }
  mesh->setName(package.id + ":" + package_mesh.id);
  mesh->setRestorePolicy(GpuResourceRestorePolicy::CpuPayload);
  mesh->setVertexData(
      vertices.data(),
      vertices.size() * sizeof(EffectMeshVertex),
      effect_mesh_layout(),
      GL_STATIC_DRAW);
  mesh->setIndexData(
      package_mesh.indices.data(),
      static_cast<GLsizei>(package_mesh.indices.size()),
      GL_UNSIGNED_INT,
      GL_STATIC_DRAW);
  *out_mesh = std::move(mesh);
  return true;
}

void set_resolution_uniforms(
    CompiledEffectProgram& program,
    const EffectExecutionRequest& request) {
  const float input_width =
      request.images.input && request.images.input->isValid()
          ? static_cast<float>(request.images.input->getWidth())
          : 0.0f;
  const float input_height =
      request.images.input && request.images.input->isValid()
          ? static_cast<float>(request.images.input->getHeight())
          : 0.0f;
  const float output_width =
      request.output && request.output->isValid()
          ? static_cast<float>(request.output->getWidth())
          : 0.0f;
  const float output_height =
      request.output && request.output->isValid()
          ? static_cast<float>(request.output->getHeight())
          : 0.0f;

  if (program.uniforms.input_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.input_resolution,
        input_width,
        input_height);
  }
  if (program.uniforms.input_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.input_texel_size,
        input_width > 0.0f ? 1.0f / input_width : 0.0f,
        input_height > 0.0f ? 1.0f / input_height : 0.0f);
  }
  if (program.uniforms.output_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.output_resolution,
        output_width,
        output_height);
  }
  if (program.uniforms.output_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.output_texel_size,
        output_width > 0.0f ? 1.0f / output_width : 0.0f,
        output_height > 0.0f ? 1.0f / output_height : 0.0f);
  }
}

}  // namespace

void EffectPackageRuntime::shutdown() {
  for (auto& entry : operation_programs) {
    entry.second.shader.destroy();
  }
  operation_programs.clear();
  assets.clear();
  meshes.clear();
  package = nullptr;
  package_hash.clear();
}

bool EffectExecutor::initialize() {
  return ensureSharedResources();
}

void EffectExecutor::shutdown() {
  m_fallback_transparent_black.destroy();
  m_fallback_white.destroy();
  m_triangle.shutdown();
}

bool EffectExecutor::recreate() {
  if (!m_triangle.recreate()) {
    return false;
  }
  m_fallback_transparent_black.destroy();
  m_fallback_white.destroy();
  return ensureSharedResources();
}

bool EffectExecutor::prepareRuntime(
    const EffectPackage& package,
    EffectPackageRuntime* runtime) {
  if (runtime == nullptr) {
    return false;
  }
  if (runtime->package == &package &&
      runtime->package_hash == package.last_known_package_hash) {
    return true;
  }
  if (!ensureSharedResources()) {
    return false;
  }

  runtime->shutdown();

  const std::vector<const EffectParameter*> parameters =
      flatten_parameters(package);
  std::vector<EffectShaderParameterBinding> parameter_bindings;
  parameter_bindings.reserve(parameters.size());
  for (const EffectParameter* parameter : parameters) {
    parameter_bindings.push_back(make_parameter_binding(*parameter));
  }

  for (const EffectOperation& operation : package.implementation.operations) {
    if (operation.op != "draw" || !operation.program.has_value()) {
      continue;
    }

    const auto package_program_it = package.programs.find(*operation.program);
    if (package_program_it == package.programs.end()) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::prepareRuntime - missing program %s for %s operation=%s",
          operation.program->c_str(),
          package.id.c_str(),
          operation.id.c_str());
      runtime->shutdown();
      return false;
    }

    std::vector<std::string> sampler_keys;
    sampler_keys.reserve(operation.samples.size());
    for (const auto& sample : operation.samples) {
      sampler_keys.push_back(sample.first);
    }

    std::vector<EffectShaderSettingBinding> setting_bindings;
    setting_bindings.reserve(operation.settings.size());
    for (const auto& setting : operation.settings) {
      const std::optional<EffectParameterType> type =
          setting_uniform_type(setting.second, package);
      if (!type.has_value()) {
        continue;
      }
      EffectShaderSettingBinding binding;
      binding.uniform_name = make_effect_setting_uniform_name(setting.first);
      binding.type = *type;
      setting_bindings.push_back(std::move(binding));
    }

    EffectShaderCompileRequest compile_request;
    compile_request.package_root = package.package_root;
    compile_request.vertex_path = package_program_it->second.vertex;
    compile_request.fragment_path = package_program_it->second.fragment;
    compile_request.geometry_kind = resolve_operation_geometry_kind(operation);
    compile_request.sampler_keys = std::move(sampler_keys);
    compile_request.parameter_bindings = parameter_bindings;
    compile_request.setting_bindings = std::move(setting_bindings);
    compile_request.time_dependent = package.time_dependent;
    compile_request.debug_name = package.id + ":" + operation.id;

    auto compiled_result = compile_effect_program(compile_request);
    if (std::holds_alternative<EffectShaderCompileError>(compiled_result)) {
      const EffectShaderCompileError& error =
          std::get<EffectShaderCompileError>(compiled_result);
      ENGINE_LOG_ERROR(
          "EffectExecutor::prepareRuntime - failed to compile %s operation=%s file=%s message=%s",
          package.id.c_str(),
          operation.id.c_str(),
          error.source_path.string().c_str(),
          error.message.c_str());
      runtime->shutdown();
      return false;
    }

    runtime->operation_programs.emplace(
        operation.id,
        std::get<CompiledEffectProgram>(std::move(compiled_result)));
  }

  for (const EffectAsset& asset : package.assets) {
    const std::filesystem::path asset_path = package.package_root / asset.file;
    ImageRgba8 decoded;
    if (!read_image_rgba8(asset_path.string().c_str(), &decoded)) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::prepareRuntime - failed to decode asset %s for %s",
          asset_path.string().c_str(),
          package.id.c_str());
      runtime->shutdown();
      return false;
    }

    auto texture = std::make_shared<Texture>();
    TextureDesc desc;
    desc.target = GL_TEXTURE_2D;
    desc.width = decoded.width;
    desc.height = decoded.height;
    desc.internal_format = internal_format_for_asset(asset);
    desc.format = GL_RGBA;
    desc.type = GL_UNSIGNED_BYTE;
    desc.usage_intent = ResourceUsageIntent::SourceTexture;
    desc.restore_policy = GpuResourceRestorePolicy::Rebuildable;
    desc.sampler.wrap_s = wrap_mode_from_string(asset.wrap);
    desc.sampler.wrap_t = wrap_mode_from_string(asset.wrap);
    desc.sampler.mag_filter = base_filter_from_string(asset.filter);
    desc.sampler.min_filter =
        asset.mipmaps
            ? (asset.filter == "nearest" ? GL_NEAREST_MIPMAP_NEAREST
                                         : GL_LINEAR_MIPMAP_LINEAR)
            : base_filter_from_string(asset.filter);

    if (!texture->create(asset.id, desc, decoded.pixels.data())) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::prepareRuntime - failed to upload asset %s for %s",
          asset.id.c_str(),
          package.id.c_str());
      runtime->shutdown();
      return false;
    }
    texture->setParameters(
        desc.sampler.min_filter,
        desc.sampler.mag_filter,
        desc.sampler.wrap_s,
        desc.sampler.wrap_t);
    if (asset.mipmaps) {
      texture->bind(0);
      glGenerateMipmap(GL_TEXTURE_2D);
    }
    runtime->assets.emplace(asset.id, std::move(texture));
  }

  for (const EffectMesh& mesh : package.meshes) {
    std::unique_ptr<Mesh> runtime_mesh;
    if (!upload_runtime_mesh(package, mesh, &runtime_mesh)) {
      runtime->shutdown();
      return false;
    }
    runtime->meshes.emplace(mesh.id, std::move(runtime_mesh));
  }

  runtime->package = &package;
  runtime->package_hash = package.last_known_package_hash;
  return true;
}

bool EffectExecutor::execute(const EffectExecutionRequest& request) {
  if (!request.package || !request.effect || !request.operation ||
      !request.runtime || !request.output || !request.output->isValid()) {
    return false;
  }
  if (request.runtime->package != request.package ||
      request.runtime->package_hash != request.package->last_known_package_hash) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::execute - runtime not prepared for %s (runtime_package=%s runtime_hash=%s expected_hash=%s)",
        request.package->id.c_str(),
        request.runtime->package ? request.runtime->package->id.c_str()
                                 : "<null>",
        request.runtime->package_hash.c_str(),
        request.package->last_known_package_hash.c_str());
    return false;
  }

  if (request.operation->op == "draw") {
    return executeDrawOp(request);
  }

  ENGINE_LOG_ERROR(
      "EffectExecutor::execute - unsupported operation %s for %s",
      request.operation->op.c_str(),
      request.package->id.c_str());
  return false;
}

bool EffectExecutor::ensureSharedResources() {
  if (!m_triangle.isValid() && !m_triangle.initialize()) {
    return false;
  }
  return ensureFallbackTextures();
}

bool EffectExecutor::ensureFallbackTextures() {
  if (!m_fallback_transparent_black.isValid()) {
    if (!ensure_framebuffer_target(
            m_fallback_transparent_black,
            "EffectFallbackTransparent",
            make_composition_output_desc(1, 1))) {
      return false;
    }
    GlHelpers::clearFramebuffer(
        m_fallback_transparent_black,
        0.0f,
        0.0f,
        0.0f,
        0.0f);
  }
  if (!m_fallback_white.isValid()) {
    if (!ensure_framebuffer_target(
            m_fallback_white,
            "EffectFallbackWhite",
            make_composition_output_desc(1, 1))) {
      return false;
    }
    GlHelpers::clearFramebuffer(m_fallback_white, 1.0f, 1.0f, 1.0f, 1.0f);
  }
  return true;
}

bool EffectExecutor::executeDrawOp(const EffectExecutionRequest& request) {
  const auto program_it =
      request.runtime->operation_programs.find(request.operation->id);
  if (program_it == request.runtime->operation_programs.end()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeDrawOp - missing compiled program for %s operation=%s",
        request.package->id.c_str(),
        request.operation->id.c_str());
    return false;
  }
  if (!ensureFallbackTextures()) {
    return false;
  }

  CompiledEffectProgram& program =
      const_cast<CompiledEffectProgram&>(program_it->second);
  std::vector<std::pair<GLuint, const Texture*>> bindings;
  bindings.reserve(request.operation->samples.size());

  std::vector<std::pair<GLint, GLint>> sampler_locations;
  sampler_locations.reserve(request.operation->samples.size());
  GLuint texture_unit = 0u;
  for (const auto& sample : request.operation->samples) {
    const Texture* sample_texture = nullptr;
    if (!resolve_sample_texture(request, sample.second, &sample_texture)) {
      if (sample.second == "mask") {
        sample_texture = m_fallback_white.getColorTexture();
      } else if (sample.second == "backdrop" || sample.second == "previous") {
        sample_texture = m_fallback_transparent_black.getColorTexture();
      } else {
        ENGINE_LOG_ERROR(
            "EffectExecutor::executeDrawOp - unresolved sample %s -> %s for %s",
            sample.first.c_str(),
            sample.second.c_str(),
            request.package->id.c_str());
        return false;
      }
    }
    const std::string uniform_name = make_effect_uniform_name(sample.first);
    const auto uniform_it =
        program.uniforms.sampler_uniforms.find(uniform_name);
    const GLint location =
        uniform_it != program.uniforms.sampler_uniforms.end()
            ? uniform_it->second
            : -1;
    bindings.push_back({texture_unit, sample_texture});
    sampler_locations.push_back(
        {location, static_cast<GLint>(texture_unit)});
    ++texture_unit;
  }

  GlHelpers::bindFramebuffer(*request.output, true);
  if (request.operation->clear != "none") {
    clear_bound_effect_target(
        request.operation->clear,
        request.output->getDesc().with_depth);
  }
  const ScopedBlendState blend_state(
      blend_mode_from_string(request.operation->blend));
  for (const auto& binding : bindings) {
    GlHelpers::bindTexture2D(binding.first, binding.second->getID());
  }

  program.shader.use();
  for (const auto& sampler_location : sampler_locations) {
    if (sampler_location.first >= 0) {
      program.shader.setInt(sampler_location.first, sampler_location.second);
    }
  }

  const std::vector<const EffectParameter*> parameters =
      flatten_parameters(*request.package);
  for (const EffectParameter* parameter : parameters) {
    const std::string uniform_name =
        parameter->uniform.empty() ? make_effect_uniform_name(parameter->id)
                                   : parameter->uniform;
    const auto uniform_it =
        program.uniforms.parameter_uniforms.find(uniform_name);
    if (uniform_it == program.uniforms.parameter_uniforms.end() ||
        uniform_it->second < 0) {
      continue;
    }

    const EffectParameterValue* parameter_value = resolve_effect_parameter_value(
        *request.package,
        *request.effect,
        parameter->id);
    if (parameter_value == nullptr) {
      continue;
    }
    set_parameter_uniform(program.shader, uniform_it->second, *parameter_value);
  }

  for (const auto& setting : request.operation->settings) {
    const std::string uniform_name =
        make_effect_setting_uniform_name(setting.first);
    const auto uniform_it = program.uniforms.setting_uniforms.find(uniform_name);
    if (uniform_it == program.uniforms.setting_uniforms.end() ||
        uniform_it->second < 0) {
      continue;
    }
    const std::optional<EffectParameterValue> resolved_value =
        resolve_setting_uniform_value(
            setting.second,
            *request.package,
            *request.effect);
    if (!resolved_value.has_value()) {
      continue;
    }
    set_parameter_uniform(program.shader, uniform_it->second, *resolved_value);
  }

  set_resolution_uniforms(program, request);

  if (program.uniforms.time_seconds >= 0) {
    program.shader.setFloat(
        program.uniforms.time_seconds,
        request.time.time_seconds);
  }
  if (program.uniforms.frame_index >= 0) {
    program.shader.setInt(program.uniforms.frame_index, request.time.frame_index);
  }
  if (program.uniforms.frame_rate >= 0) {
    program.shader.setFloat(program.uniforms.frame_rate, request.time.frame_rate);
  }

  if (request.operation->geometry == "builtin.fullscreen") {
    m_triangle.draw();
  } else {
    const std::string_view mesh_id =
        mesh_id_from_geometry(request.operation->geometry);
    const auto mesh_it = request.runtime->meshes.find(std::string(mesh_id));
    if (mesh_it == request.runtime->meshes.end() || !mesh_it->second ||
        !mesh_it->second->isValid()) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::executeDrawOp - missing runtime mesh for %s geometry=%s",
          request.package->id.c_str(),
          request.operation->geometry.c_str());
      return false;
    }
    mesh_it->second->draw(GL_TRIANGLES);
  }

  if (render_debug_texture_summary_enabled()) {
    if (request.images.input != nullptr) {
      if (const Texture* input_texture = request.images.input->getColorTexture();
          input_texture && input_texture->isValid()) {
        render_debug_log_texture_summary(
            "EffectExecutor::executeDrawOp input",
            input_texture->getID(),
            request.images.input->getWidth(),
            request.images.input->getHeight());
      }
    }
    if (const Texture* output_texture = request.output->getColorTexture();
        output_texture && output_texture->isValid()) {
      render_debug_log_texture_summary(
          "EffectExecutor::executeDrawOp output",
          output_texture->getID(),
          request.output->getWidth(),
          request.output->getHeight());
    }
  }
  return true;
}

}  // namespace AnimationAPP
