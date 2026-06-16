#include "rendering/effects/effect_executor.h"

#include "common/log.h"
#include "gpu/gl_helpers.h"
#include "io/media/media_importer.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace AnimationAPP {
namespace {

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

[[nodiscard]] std::optional<const EffectParameter*> find_parameter(
    const EffectPackage& package,
    std::string_view parameter_id) {
  for (const EffectParameterGroup& group : package.parameter_groups) {
    for (const EffectParameter& parameter : group.parameters) {
      if (parameter.id == parameter_id) {
        return &parameter;
      }
    }
  }
  return std::nullopt;
}

[[nodiscard]] bool package_uses_previous_frame(const EffectPackage& package) {
  for (const EffectOperation& operation : package.implementation.operations) {
    for (const auto& sample : operation.samples) {
      if (sample.second == "previous") {
        return true;
      }
    }
  }
  return false;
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
      parameter.uniform.empty()
          ? make_effect_uniform_name(parameter.id)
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
          const std::optional<const EffectParameter*> parameter =
              find_parameter(package, typed_value.parameter_id);
          if (!parameter.has_value() || *parameter == nullptr) {
            return std::nullopt;
          }
          return canonical_uniform_type((*parameter)->type);
        } else {
          return std::nullopt;
        }
      },
      value);
}

[[nodiscard]] const EffectParameterValue* resolve_parameter_value(
    const EffectPackage& package,
    const Effect& effect,
    std::string_view parameter_id) {
  const auto effect_value_it = effect.parameters.find(std::string(parameter_id));
  if (effect_value_it != effect.parameters.end()) {
    return &effect_value_it->second;
  }
  const std::optional<const EffectParameter*> parameter =
      find_parameter(package, parameter_id);
  if (!parameter.has_value() || *parameter == nullptr) {
    return nullptr;
  }
  return &(*parameter)->default_value;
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

void set_setting_uniform(
    Shader& shader,
    GLint location,
    const EffectSettingValue& value,
    const EffectPackage& package,
    const Effect& effect) {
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
        } else if constexpr (std::is_same_v<T, EffectParameterReference>) {
          if (const EffectParameterValue* parameter_value =
                  resolve_parameter_value(
                      package,
                      effect,
                      typed_value.parameter_id)) {
            set_parameter_uniform(shader, location, *parameter_value);
          }
        }
      },
      value);
}

}  // namespace

void EffectPackageRuntime::shutdown() {
  for (auto& entry : programs) {
    entry.second.shader.destroy();
  }
  programs.clear();
  assets.clear();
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

  runtime->shutdown();

  const std::vector<const EffectParameter*> parameters = flatten_parameters(package);
  std::unordered_map<std::string, std::set<std::string, std::less<>>> samplers_by_program;
  std::unordered_map<std::string, std::map<std::string, EffectParameterType, std::less<>>>
      settings_by_program;
  for (const EffectOperation& operation : package.implementation.operations) {
    if (operation.op != "shader" || !operation.program.has_value()) {
      continue;
    }
    auto& sampler_keys = samplers_by_program[*operation.program];
    for (const auto& sample : operation.samples) {
      sampler_keys.insert(sample.first);
    }
    auto& setting_types = settings_by_program[*operation.program];
    for (const auto& setting : operation.settings) {
      const std::optional<EffectParameterType> type =
          setting_uniform_type(setting.second, package);
      if (!type.has_value()) {
        continue;
      }
      const std::string uniform_name =
          make_effect_setting_uniform_name(setting.first);
      const auto existing = setting_types.find(uniform_name);
      if (existing != setting_types.end() && existing->second != *type) {
        ENGINE_LOG_ERROR(
            "EffectExecutor::prepareRuntime - setting %s uses incompatible uniform types in %s program=%s",
            setting.first.c_str(),
            package.id.c_str(),
            operation.program->c_str());
        runtime->shutdown();
        return false;
      }
      setting_types.emplace(uniform_name, *type);
    }
  }

  std::vector<EffectShaderParameterBinding> parameter_bindings;
  parameter_bindings.reserve(parameters.size());
  for (const EffectParameter* parameter : parameters) {
    parameter_bindings.push_back(make_parameter_binding(*parameter));
  }

  for (const auto& program_entry : package.programs) {
    const std::string& program_id = program_entry.first;
    const EffectProgram& program = program_entry.second;
    std::vector<std::string> sampler_keys;
    const auto sampler_it = samplers_by_program.find(program_id);
    if (sampler_it != samplers_by_program.end()) {
      sampler_keys.assign(
          sampler_it->second.begin(),
          sampler_it->second.end());
    }
    std::vector<EffectShaderSettingBinding> setting_bindings;
    const auto settings_it = settings_by_program.find(program_id);
    if (settings_it != settings_by_program.end()) {
      setting_bindings.reserve(settings_it->second.size());
      for (const auto& setting : settings_it->second) {
        EffectShaderSettingBinding binding;
        binding.uniform_name = setting.first;
        binding.type = setting.second;
        setting_bindings.push_back(std::move(binding));
      }
    }

    EffectShaderCompileRequest compile_request;
    compile_request.package_root = package.package_root;
    compile_request.vertex_path = program.vertex;
    compile_request.fragment_path = program.fragment;
    compile_request.sampler_keys = std::move(sampler_keys);
    compile_request.parameter_bindings = parameter_bindings;
    compile_request.setting_bindings = std::move(setting_bindings);
    compile_request.time_dependent = package.time_dependent;
    compile_request.debug_name = package.id + ":" + program_id;

    auto compiled_result = compile_effect_program(compile_request);
    if (std::holds_alternative<EffectShaderCompileError>(compiled_result)) {
      const EffectShaderCompileError& error =
          std::get<EffectShaderCompileError>(compiled_result);
      ENGINE_LOG_ERROR(
          "EffectExecutor::prepareRuntime - failed to compile %s program=%s file=%s message=%s",
          package.id.c_str(),
          program_id.c_str(),
          error.source_path.string().c_str(),
          error.message.c_str());
      runtime->shutdown();
      return false;
    }

    runtime->programs.emplace(
        program_id,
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
            ? (asset.filter == "nearest"
                   ? GL_NEAREST_MIPMAP_NEAREST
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

  runtime->package = &package;
  runtime->package_hash = package.last_known_package_hash;
  return true;
}

void EffectExecutor::invalidateRuntime(EffectPackageRuntime* runtime) {
  if (runtime != nullptr) {
    runtime->shutdown();
  }
}

bool EffectExecutor::execute(const EffectExecutionRequest& request) {
  if (!request.package || !request.effect || !request.operation ||
      !request.runtime || !request.output || !request.output->isValid()) {
    return false;
  }
  if (!prepareRuntime(*request.package, request.runtime)) {
    return false;
  }

  if (request.operation->op == "shader") {
    return executeShaderOp(request);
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
    GlHelpers::clearFramebuffer(m_fallback_transparent_black, 0.0f, 0.0f, 0.0f, 0.0f);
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

bool EffectExecutor::executeShaderOp(const EffectExecutionRequest& request) {
  if (!request.operation->program.has_value()) {
    return false;
  }
  const auto program_it = request.runtime->programs.find(*request.operation->program);
  if (program_it == request.runtime->programs.end()) {
    return false;
  }
  if (!ensureFallbackTextures()) {
    return false;
  }

  CompiledEffectProgram& program =
      const_cast<CompiledEffectProgram&>(program_it->second);
  std::vector<GlHelpers::FullscreenTextureBinding> bindings;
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
            "EffectExecutor::executeShaderOp - unresolved sample %s -> %s for %s",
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
    bindings.push_back({texture_unit, sample_texture->getID()});
    sampler_locations.push_back(
        {location, static_cast<GLint>(texture_unit)});
    ++texture_unit;
  }

  const bool ok = GlHelpers::runFullscreenPass(
      m_triangle,
      *request.output,
      GlHelpers::BlendMode::Overwrite,
      bindings.data(),
      bindings.size(),
      [&]() {
        program.shader.use();
        for (const auto& sampler_location : sampler_locations) {
          if (sampler_location.first >= 0) {
            program.shader.setInt(
                sampler_location.first,
                sampler_location.second);
          }
        }

        const std::vector<const EffectParameter*> parameters =
            flatten_parameters(*request.package);
        for (const EffectParameter* parameter : parameters) {
          const std::string uniform_name =
              parameter->uniform.empty()
                  ? make_effect_uniform_name(parameter->id)
                  : parameter->uniform;
          const auto uniform_it =
              program.uniforms.parameter_uniforms.find(uniform_name);
          if (uniform_it == program.uniforms.parameter_uniforms.end() ||
              uniform_it->second < 0) {
            continue;
          }

          const auto effect_value_it =
              request.effect->parameters.find(parameter->id);
          const EffectParameterValue* parameter_value =
              effect_value_it != request.effect->parameters.end()
                  ? &effect_value_it->second
                  : &parameter->default_value;
          set_parameter_uniform(program.shader, uniform_it->second, *parameter_value);
        }

        for (const auto& setting : request.operation->settings) {
          const std::string uniform_name =
              make_effect_setting_uniform_name(setting.first);
          const auto uniform_it =
              program.uniforms.setting_uniforms.find(uniform_name);
          if (uniform_it == program.uniforms.setting_uniforms.end() ||
              uniform_it->second < 0) {
            continue;
          }
          set_setting_uniform(
              program.shader,
              uniform_it->second,
              setting.second,
              *request.package,
              *request.effect);
        }

        if (program.uniforms.time_seconds >= 0) {
          program.shader.setFloat(
              program.uniforms.time_seconds,
              request.time.time_seconds);
        }
        if (program.uniforms.frame_index >= 0) {
          program.shader.setInt(
              program.uniforms.frame_index,
              request.time.frame_index);
        }
        if (program.uniforms.frame_rate >= 0) {
          program.shader.setFloat(
              program.uniforms.frame_rate,
              request.time.frame_rate);
        }
      });
  if (ok && render_debug_texture_summary_enabled()) {
    if (const Texture* input_texture = request.images.input->getColorTexture();
        input_texture && input_texture->isValid()) {
      render_debug_log_texture_summary(
          "EffectExecutor::executeShaderOp input",
          input_texture->getID(),
          request.images.input->getWidth(),
          request.images.input->getHeight());
    }
    if (const Texture* output_texture = request.output->getColorTexture();
        output_texture && output_texture->isValid()) {
      render_debug_log_texture_summary(
          "EffectExecutor::executeShaderOp output",
          output_texture->getID(),
          request.output->getWidth(),
          request.output->getHeight());
    }
  }
  return ok;
}

}  // namespace AnimationAPP
