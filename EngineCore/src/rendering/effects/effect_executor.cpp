#include "rendering/effects/effect_executor.h"

#include "common/log.h"
#include "common/utilities.h"
#include "gpu/gl_helpers.h"
#include "io/media/media_importer.h"
#include "rendering/render_debug.h"
#include "rendering/render_target_desc.h"
#include "rendering/render_target_utils.h"

#include <gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace AnimationAPP {
namespace {

constexpr char kBuiltinBlurVertexPath[] = "assets/shaders/composite.vert";
constexpr char kBuiltinBlurFragmentPath[] =
    "assets/shaders/effect_builtin_gaussian_blur.frag";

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

[[nodiscard]] std::optional<float> resolve_scalar_setting(
    const EffectSettingValue& setting,
    const Effect& effect) {
  return std::visit(
      [&effect](const auto& typed_value) -> std::optional<float> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          return typed_value ? 1.0f : 0.0f;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          return static_cast<float>(typed_value);
        } else if constexpr (std::is_same_v<T, float>) {
          return typed_value;
        } else if constexpr (std::is_same_v<T, EffectParameterReference>) {
          const auto effect_it = effect.parameters.find(typed_value.parameter_id);
          if (effect_it == effect.parameters.end()) {
            return std::nullopt;
          }
          return effect_parameter_scalar_value(effect_it->second);
        } else {
          return std::nullopt;
        }
      },
      setting);
}

[[nodiscard]] const EffectSettingValue* find_setting_value(
    const EffectOperation& operation,
    std::string_view key) {
  const auto it = operation.settings.find(std::string(key));
  if (it == operation.settings.end()) {
    return nullptr;
  }
  return &it->second;
}

struct BuiltinGaussianBlurSettings {
  float radius_x = 0.0f;
  float radius_y = 0.0f;
  bool repeat_edge_pixels = true;
  float blend_opacity = 1.0f;
};

[[nodiscard]] BuiltinGaussianBlurSettings resolve_builtin_blur_settings(
    const EffectExecutionRequest& request) {
  BuiltinGaussianBlurSettings settings;
  const EffectOperation& operation = *request.operation;
  const Effect& effect = *request.effect;

  if (const EffectSettingValue* radius = find_setting_value(operation, "radius");
      radius != nullptr) {
    const float resolved =
        resolve_scalar_setting(*radius, effect).value_or(0.0f);
    settings.radius_x = resolved;
    settings.radius_y = resolved;
  }
  if (const EffectSettingValue* radius_x =
          find_setting_value(operation, "radiusX");
      radius_x != nullptr) {
    settings.radius_x =
        resolve_scalar_setting(*radius_x, effect).value_or(settings.radius_x);
  }
  if (const EffectSettingValue* radius_y =
          find_setting_value(operation, "radiusY");
      radius_y != nullptr) {
    settings.radius_y =
        resolve_scalar_setting(*radius_y, effect).value_or(settings.radius_y);
  }
  if (const EffectSettingValue* repeat =
          find_setting_value(operation, "repeatEdgePixels");
      repeat != nullptr) {
    settings.repeat_edge_pixels =
        resolve_scalar_setting(*repeat, effect).value_or(1.0f) >= 0.5f;
  }
  if (const EffectSettingValue* blend =
          find_setting_value(operation, "blendOpacity");
      blend != nullptr) {
    settings.blend_opacity =
        resolve_scalar_setting(*blend, effect).value_or(1.0f);
  }

  settings.radius_x = std::max(0.0f, settings.radius_x);
  settings.radius_y = std::max(0.0f, settings.radius_y);
  settings.blend_opacity = std::clamp(settings.blend_opacity, 0.0f, 1.0f);
  return settings;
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
  return ensureBuiltinResources();
}

void EffectExecutor::shutdown() {
  m_builtin_scratch.destroy();
  m_fallback_transparent_black.destroy();
  m_fallback_white.destroy();
  m_builtin_blur.destroy();
  m_triangle.shutdown();
}

bool EffectExecutor::recreate() {
  if (!m_triangle.recreate()) {
    return false;
  }
  m_builtin_scratch.destroy();
  m_fallback_transparent_black.destroy();
  m_fallback_white.destroy();
  m_builtin_blur.destroy();
  return ensureBuiltinResources();
}

bool EffectExecutor::prepareRuntime(
    const EffectPackage& package,
    EffectPackageRuntime* runtime) {
  if (runtime == nullptr) {
    return false;
  }
  if (runtime->package == &package &&
      runtime->package_hash == package.last_known_package_hash &&
      !runtime->programs.empty()) {
    return true;
  }

  runtime->shutdown();

  const std::vector<const EffectParameter*> parameters = flatten_parameters(package);
  std::unordered_map<std::string, std::set<std::string, std::less<>>> samplers_by_program;
  for (const EffectOperation& operation : package.implementation.operations) {
    if (operation.op != "shader" || !operation.program.has_value()) {
      continue;
    }
    auto& sampler_keys = samplers_by_program[*operation.program];
    for (const auto& sample : operation.samples) {
      sampler_keys.insert(sample.first);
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

    EffectShaderCompileRequest compile_request;
    compile_request.package_root = package.package_root;
    compile_request.vertex_path = program.vertex;
    compile_request.fragment_path = program.fragment;
    compile_request.sampler_keys = std::move(sampler_keys);
    compile_request.parameter_bindings = parameter_bindings;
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
  if (request.operation->op == "builtin.gaussianBlur") {
    return executeBuiltinGaussianBlur(request);
  }

  ENGINE_LOG_ERROR(
      "EffectExecutor::execute - unsupported operation %s for %s",
      request.operation->op.c_str(),
      request.package->id.c_str());
  return false;
}

bool EffectExecutor::ensureBuiltinResources() {
  if (!m_triangle.isValid() && !m_triangle.initialize()) {
    return false;
  }
  return loadBuiltinShaders() && ensureFallbackTextures();
}

bool EffectExecutor::loadBuiltinShaders() {
  m_builtin_blur.destroy();

  std::string vertex_source;
  if (!Utilities::LoadString(kBuiltinBlurVertexPath, vertex_source)) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::loadBuiltinShaders - failed to load %s",
        kBuiltinBlurVertexPath);
    return false;
  }

  std::string fragment_source;
  if (!Utilities::LoadString(kBuiltinBlurFragmentPath, fragment_source)) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::loadBuiltinShaders - failed to load %s",
        kBuiltinBlurFragmentPath);
    return false;
  }

  m_builtin_blur.shader.setName("EffectBuiltinGaussianBlur");
  m_builtin_blur.shader.setSourceNames(
      kBuiltinBlurVertexPath,
      kBuiltinBlurFragmentPath);
  if (!m_builtin_blur.shader.loadFromSource(vertex_source, fragment_source)) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::loadBuiltinShaders - failed to compile builtin blur shader");
    m_builtin_blur.destroy();
    return false;
  }

  m_builtin_blur.source_texture =
      m_builtin_blur.shader.getUniformLocation("uSourceTexture");
  m_builtin_blur.original_texture =
      m_builtin_blur.shader.getUniformLocation("uOriginalTexture");
  m_builtin_blur.texel_step =
      m_builtin_blur.shader.getUniformLocation("uTexelStep");
  m_builtin_blur.radius =
      m_builtin_blur.shader.getUniformLocation("uRadius");
  m_builtin_blur.repeat_edge_pixels =
      m_builtin_blur.shader.getUniformLocation("uRepeatEdgePixels");
  m_builtin_blur.blend_opacity =
      m_builtin_blur.shader.getUniformLocation("uBlendOpacity");
  m_builtin_blur.apply_blend_with_original =
      m_builtin_blur.shader.getUniformLocation("uApplyBlendWithOriginal");
  m_builtin_blur.uv_transform =
      m_builtin_blur.shader.getUniformLocation("uUvTransform");
  return true;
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

bool EffectExecutor::ensureBuiltinScratchTarget(int width, int height) {
  return ensure_framebuffer_target(
      m_builtin_scratch,
      "EffectBuiltinScratch",
      make_effect_scratch_desc(width, height, EffectScratchFormat::Rgba16f));
}

bool EffectExecutor::executeBuiltinGaussianBlur(
    const EffectExecutionRequest& request) {
  if (!ensureFallbackTextures() ||
      !m_builtin_blur.shader.isValid() ||
      !request.output ||
      !request.output->isValid()) {
    return false;
  }

  const auto source_it = request.operation->samples.find("source");
  if (source_it == request.operation->samples.end()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeBuiltinGaussianBlur - missing source sample for %s",
        request.package->id.c_str());
    return false;
  }

  const Texture* source_texture = nullptr;
  if (!resolve_sample_texture(request, source_it->second, &source_texture) ||
      source_texture == nullptr ||
      !source_texture->isValid()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeBuiltinGaussianBlur - unresolved source sample %s for %s",
        source_it->second.c_str(),
        request.package->id.c_str());
    return false;
  }

  const BuiltinGaussianBlurSettings settings =
      resolve_builtin_blur_settings(request);
  if (!ensureBuiltinScratchTarget(
          request.output->getWidth(),
          request.output->getHeight())) {
    return false;
  }

  const Texture* original_texture = source_texture;
  const float horizontal_texel =
      source_texture->getWidth() > 0
          ? 1.0f / static_cast<float>(source_texture->getWidth())
          : 0.0f;
  const float vertical_texel =
      m_builtin_scratch.getHeight() > 0
          ? 1.0f / static_cast<float>(m_builtin_scratch.getHeight())
          : 0.0f;
  constexpr float kIdentityUvTransform[16] = {
      1.0f, 0.0f, 0.0f, 0.0f,
      0.0f, 1.0f, 0.0f, 0.0f,
      0.0f, 0.0f, 1.0f, 0.0f,
      0.0f, 0.0f, 0.0f, 1.0f,
  };

  const auto run_pass =
      [&](const Texture* pass_source,
          Framebuffer* pass_output,
          float texel_x,
          float texel_y,
          float radius,
          bool apply_blend_with_original) {
        const GlHelpers::FullscreenTextureBinding bindings[] = {
            {0u, pass_source->getID()},
            {1u, original_texture->getID()},
        };
        return GlHelpers::runFullscreenPass(
            m_triangle,
            *pass_output,
            GlHelpers::BlendMode::Overwrite,
            bindings,
            2u,
            [&]() {
              m_builtin_blur.shader.use();
              m_builtin_blur.shader.setInt(
                  m_builtin_blur.source_texture,
                  0);
              m_builtin_blur.shader.setInt(
                  m_builtin_blur.original_texture,
                  1);
              m_builtin_blur.shader.setVec2(
                  m_builtin_blur.texel_step,
                  texel_x,
                  texel_y);
              m_builtin_blur.shader.setFloat(
                  m_builtin_blur.radius,
                  radius);
              m_builtin_blur.shader.setFloat(
                  m_builtin_blur.repeat_edge_pixels,
                  settings.repeat_edge_pixels ? 1.0f : 0.0f);
              m_builtin_blur.shader.setFloat(
                  m_builtin_blur.blend_opacity,
                  settings.blend_opacity);
              m_builtin_blur.shader.setInt(
                  m_builtin_blur.apply_blend_with_original,
                  apply_blend_with_original ? 1 : 0);
              m_builtin_blur.shader.setMat4(
                  m_builtin_blur.uv_transform,
                  kIdentityUvTransform);
            });
      };

  if (!run_pass(
          source_texture,
          &m_builtin_scratch,
          horizontal_texel,
          0.0f,
          settings.radius_x,
          false)) {
    return false;
  }

  return run_pass(
      m_builtin_scratch.getColorTexture(),
      request.output,
      0.0f,
      vertical_texel,
      settings.radius_y,
      true);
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
          std::visit(
              [&](const auto& typed_value) {
                using T = std::decay_t<decltype(typed_value)>;
                if constexpr (std::is_same_v<T, bool>) {
                  program.shader.setInt(uniform_it->second, typed_value ? 1 : 0);
                } else if constexpr (std::is_same_v<T, std::int32_t>) {
                  program.shader.setInt(uniform_it->second, typed_value);
                } else if constexpr (std::is_same_v<T, float>) {
                  program.shader.setFloat(uniform_it->second, typed_value);
                } else if constexpr (std::is_same_v<T, std::string>) {
                  program.shader.setInt(uniform_it->second, 0);
                } else if constexpr (std::is_same_v<T, glm::vec2>) {
                  program.shader.setVec2(
                      uniform_it->second,
                      typed_value.x,
                      typed_value.y);
                } else if constexpr (std::is_same_v<T, glm::vec4>) {
                  program.shader.setVec4(
                      uniform_it->second,
                      typed_value.x,
                      typed_value.y,
                      typed_value.z,
                      typed_value.w);
                } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
                  program.shader.setInt(uniform_it->second, typed_value.value);
                } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
                  program.shader.setFloat(uniform_it->second, typed_value.value);
                }
              },
              *parameter_value);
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
