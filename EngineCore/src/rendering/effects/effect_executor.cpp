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

#include <gtc/type_ptr.hpp>

namespace AnimationAPP {
namespace {

struct EffectMeshVertex {
  glm::vec2 position;
  glm::vec2 uv0;
};

struct EffectContextUniformData {
  glm::vec2 input_resolution = glm::vec2(0.0f);
  glm::vec2 input_texel_size = glm::vec2(0.0f);
  glm::vec2 output_resolution = glm::vec2(0.0f);
  glm::vec2 output_texel_size = glm::vec2(0.0f);
  glm::vec2 composition_resolution = glm::vec2(0.0f);
  glm::vec2 composition_texel_size = glm::vec2(0.0f);
  glm::vec2 layer_resolution = glm::vec2(0.0f);
  glm::vec2 layer_texel_size = glm::vec2(0.0f);
  glm::vec2 source_texture_resolution = glm::vec2(0.0f);
  glm::vec2 source_texture_texel_size = glm::vec2(0.0f);
  glm::vec2 source_origin = glm::vec2(0.0f);
  glm::vec4 source_full_rect = glm::vec4(0.0f);
  glm::vec4 source_visible_rect = glm::vec4(0.0f);
  glm::vec4 source_sample_rect = glm::vec4(0.0f);
  glm::vec4 source_clip_rect = glm::vec4(0.0f);
  glm::mat3 layer_to_composition = glm::mat3(1.0f);
  glm::mat3 composition_to_layer = glm::mat3(1.0f);
  glm::mat3 layer_to_source = glm::mat3(1.0f);
  glm::mat3 source_to_layer = glm::mat3(1.0f);
};

constexpr char kCopyVertexSource[] =
    "#version 330 core\n"
    "out vec2 fragmentUv;\n"
    "void main() {\n"
    "  fragmentUv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
    "  gl_Position = vec4(fragmentUv * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

constexpr char kCopyFragmentSource[] =
    "#version 330 core\n"
    "in vec2 fragmentUv;\n"
    "layout(location = 0) out vec4 FragColor;\n"
    "uniform sampler2D uSource;\n"
    "void main() {\n"
    "  FragColor = texture(uSource, fragmentUv);\n"
    "}\n";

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

[[nodiscard]] glm::vec2 make_texel_size(glm::vec2 resolution) {
  return glm::vec2(
      resolution.x > 0.0f ? 1.0f / resolution.x : 0.0f,
      resolution.y > 0.0f ? 1.0f / resolution.y : 0.0f);
}

[[nodiscard]] glm::vec4 rect_to_vec4(const RasterIntRect& rect) {
  return glm::vec4(
      static_cast<float>(rect.x),
      static_cast<float>(rect.y),
      static_cast<float>(rect.width),
      static_cast<float>(rect.height));
}

[[nodiscard]] glm::mat3 make_translation_matrix(float x, float y) {
  glm::mat3 matrix(1.0f);
  matrix[2][0] = x;
  matrix[2][1] = y;
  return matrix;
}

[[nodiscard]] EffectContextUniformData build_effect_context_uniform_data(
    const EffectExecutionRequest& request) {
  EffectContextUniformData data;
  data.input_resolution = glm::vec2(
      request.images.input && request.images.input->isValid()
          ? static_cast<float>(request.images.input->getWidth())
          : 0.0f,
      request.images.input && request.images.input->isValid()
          ? static_cast<float>(request.images.input->getHeight())
          : 0.0f);
  data.output_resolution = glm::vec2(
      request.output && request.output->isValid()
          ? static_cast<float>(request.output->getWidth())
          : 0.0f,
      request.output && request.output->isValid()
          ? static_cast<float>(request.output->getHeight())
          : 0.0f);
  data.input_texel_size = make_texel_size(data.input_resolution);
  data.output_texel_size = make_texel_size(data.output_resolution);
  data.composition_resolution = glm::vec2(
      static_cast<float>(request.composition_width),
      static_cast<float>(request.composition_height));
  if (data.composition_resolution.x <= 0.0f || data.composition_resolution.y <= 0.0f) {
    data.composition_resolution = data.output_resolution;
  }
  data.composition_texel_size = make_texel_size(data.composition_resolution);

  RasterIntRect full_rect{
      0,
      0,
      static_cast<int>(data.input_resolution.x),
      static_cast<int>(data.input_resolution.y),
  };
  RasterIntRect visible_rect = full_rect;
  RasterIntRect sample_rect = full_rect;
  RasterIntRect clip_rect{0, 0, 0, 0};
  glm::vec2 source_origin(0.0f);
  glm::vec2 layer_resolution = data.input_resolution;
  glm::vec2 source_texture_resolution = data.input_resolution;

  if (request.render_transform != nullptr) {
    const ResolvedSourceGeometry& geometry = request.render_transform->source_geometry;
    full_rect = geometry.full_local_rect;
    visible_rect = resolved_geometry_visible_rect(geometry);
    sample_rect = resolved_geometry_sample_rect(geometry);
    clip_rect = geometry.clip_local_rect;
    source_origin = glm::vec2(
        static_cast<float>(sample_rect.x),
        static_cast<float>(sample_rect.y));
    layer_resolution = glm::vec2(
        static_cast<float>(resolved_geometry_full_width(geometry)),
        static_cast<float>(resolved_geometry_full_height(geometry)));
    source_texture_resolution = glm::vec2(
        static_cast<float>(resolved_geometry_texture_width(geometry)),
        static_cast<float>(resolved_geometry_texture_height(geometry)));
    data.layer_to_composition = request.render_transform->local_to_composition;
    data.composition_to_layer = request.render_transform->composition_to_local;
    data.layer_to_source =
        make_translation_matrix(-source_origin.x, -source_origin.y);
    data.source_to_layer =
        make_translation_matrix(source_origin.x, source_origin.y);
  }

  data.layer_resolution = layer_resolution;
  data.layer_texel_size = make_texel_size(layer_resolution);
  data.source_texture_resolution = source_texture_resolution;
  data.source_texture_texel_size = make_texel_size(source_texture_resolution);
  data.source_origin = source_origin;
  data.source_full_rect = rect_to_vec4(full_rect);
  data.source_visible_rect = rect_to_vec4(visible_rect);
  data.source_sample_rect = rect_to_vec4(sample_rect);
  data.source_clip_rect = rect_to_vec4(clip_rect);
  return data;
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

[[nodiscard]] std::string generated_mesh_id_for_operation(
    const EffectOperation& operation) {
  return operation.id + "@generated";
}

[[nodiscard]] std::string_view mesh_id_from_geometry(
    std::string_view geometry) {
  constexpr std::string_view kMeshPrefix = "mesh.";
  if (geometry.rfind(kMeshPrefix, 0u) != 0u) {
    return {};
  }
  return geometry.substr(kMeshPrefix.size());
}

[[nodiscard]] bool geometry_is_builtin_grid(std::string_view geometry) {
  return geometry == "builtin.grid";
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

[[nodiscard]] std::map<std::string, std::string, std::less<>> resolve_specialization_defines(
    const EffectPackage& package,
    const Effect& effect,
    const EffectOperation& operation) {
  std::map<std::string, std::string, std::less<>> defines;
  for (const auto& entry : operation.specialization) {
    const std::optional<std::string> value =
        resolve_effect_specialization_value(package, effect, entry.second);
    if (value.has_value()) {
      defines.emplace(entry.first, *value);
    }
  }
  return defines;
}

[[nodiscard]] std::uint64_t hash_specialization_defines(
    const std::map<std::string, std::string, std::less<>>& defines) {
  std::uint64_t hash = kHashSeed64;
  for (const auto& entry : defines) {
    hash = hash_combine_string(hash, entry.first);
    hash = hash_combine_string(hash, entry.second);
  }
  return hash;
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

[[nodiscard]] int geometry_setting_integer(
    const EffectOperation& operation,
    std::string_view key,
    int fallback) {
  const auto it = operation.geometry_settings.find(std::string(key));
  if (it == operation.geometry_settings.end()) {
    return fallback;
  }
  if (const auto* integer = std::get_if<std::int32_t>(&it->second)) {
    return *integer;
  }
  return fallback;
}

[[nodiscard]] bool upload_builtin_grid_mesh(
    const EffectPackage& package,
    const EffectOperation& operation,
    std::unique_ptr<Mesh>* out_mesh) {
  if (out_mesh == nullptr) {
    return false;
  }
  const int columns = std::max(1, geometry_setting_integer(operation, "columns", 1));
  const int rows = std::max(1, geometry_setting_integer(operation, "rows", 1));

  std::vector<EffectMeshVertex> vertices;
  vertices.reserve(static_cast<std::size_t>((columns + 1) * (rows + 1)));
  for (int row = 0; row <= rows; ++row) {
    const float v = rows > 0 ? static_cast<float>(row) / static_cast<float>(rows)
                             : 0.0f;
    for (int column = 0; column <= columns; ++column) {
      const float u = columns > 0
                          ? static_cast<float>(column) / static_cast<float>(columns)
                          : 0.0f;
      vertices.push_back(EffectMeshVertex{
          glm::vec2(u, v),
          glm::vec2(u, v),
      });
    }
  }

  std::vector<std::uint32_t> indices;
  indices.reserve(static_cast<std::size_t>(columns * rows * 6));
  const auto vertex_index = [columns](int column, int row) {
    return static_cast<std::uint32_t>(row * (columns + 1) + column);
  };
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const std::uint32_t top_left = vertex_index(column, row);
      const std::uint32_t top_right = vertex_index(column + 1, row);
      const std::uint32_t bottom_left = vertex_index(column, row + 1);
      const std::uint32_t bottom_right = vertex_index(column + 1, row + 1);
      indices.push_back(top_left);
      indices.push_back(bottom_left);
      indices.push_back(top_right);
      indices.push_back(top_right);
      indices.push_back(bottom_left);
      indices.push_back(bottom_right);
    }
  }

  auto mesh = std::make_unique<Mesh>();
  if (!mesh->isValid()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::prepareRuntime - failed to create builtin grid mesh for %s operation=%s",
        package.id.c_str(),
        operation.id.c_str());
    return false;
  }
  mesh->setName(package.id + ":" + operation.id + ":builtin.grid");
  mesh->setRestorePolicy(GpuResourceRestorePolicy::CpuPayload);
  mesh->setVertexData(
      vertices.data(),
      vertices.size() * sizeof(EffectMeshVertex),
      effect_mesh_layout(),
      GL_STATIC_DRAW);
  mesh->setIndexData(
      indices.data(),
      static_cast<GLsizei>(indices.size()),
      GL_UNSIGNED_INT,
      GL_STATIC_DRAW);
  *out_mesh = std::move(mesh);
  return true;
}

class ScopedTextureSamplingOverride {
 public:
  ScopedTextureSamplingOverride(const Texture* texture, GLenum filter)
      : m_texture(const_cast<Texture*>(texture)) {
    if (m_texture == nullptr || !m_texture->isValid()) {
      m_texture = nullptr;
      return;
    }
    const TextureDesc& desc = m_texture->getDesc();
    m_prev_min_filter = desc.sampler.min_filter;
    m_prev_mag_filter = desc.sampler.mag_filter;
    m_prev_wrap_s = desc.sampler.wrap_s;
    m_prev_wrap_t = desc.sampler.wrap_t;
    m_active = (m_prev_min_filter != filter || m_prev_mag_filter != filter);
    if (m_active) {
      m_texture->setParameters(filter, filter, m_prev_wrap_s, m_prev_wrap_t);
    }
  }

  ~ScopedTextureSamplingOverride() {
    if (m_active && m_texture != nullptr) {
      m_texture->setParameters(
          m_prev_min_filter,
          m_prev_mag_filter,
          m_prev_wrap_s,
          m_prev_wrap_t);
    }
  }

  ScopedTextureSamplingOverride(const ScopedTextureSamplingOverride&) = delete;
  ScopedTextureSamplingOverride& operator=(const ScopedTextureSamplingOverride&) = delete;

 private:
  Texture* m_texture = nullptr;
  GLenum m_prev_min_filter = GL_LINEAR;
  GLenum m_prev_mag_filter = GL_LINEAR;
  GLenum m_prev_wrap_s = GL_CLAMP_TO_EDGE;
  GLenum m_prev_wrap_t = GL_CLAMP_TO_EDGE;
  bool m_active = false;
};

void set_standard_uniforms(
    CompiledEffectProgram& program,
    const EffectExecutionRequest& request) {
  const EffectContextUniformData data = build_effect_context_uniform_data(request);
  if (program.uniforms.input_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.input_resolution,
        data.input_resolution.x,
        data.input_resolution.y);
  }
  if (program.uniforms.input_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.input_texel_size,
        data.input_texel_size.x,
        data.input_texel_size.y);
  }
  if (program.uniforms.output_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.output_resolution,
        data.output_resolution.x,
        data.output_resolution.y);
  }
  if (program.uniforms.output_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.output_texel_size,
        data.output_texel_size.x,
        data.output_texel_size.y);
  }
  if (program.uniforms.composition_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.composition_resolution,
        data.composition_resolution.x,
        data.composition_resolution.y);
  }
  if (program.uniforms.composition_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.composition_texel_size,
        data.composition_texel_size.x,
        data.composition_texel_size.y);
  }
  if (program.uniforms.layer_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.layer_resolution,
        data.layer_resolution.x,
        data.layer_resolution.y);
  }
  if (program.uniforms.layer_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.layer_texel_size,
        data.layer_texel_size.x,
        data.layer_texel_size.y);
  }
  if (program.uniforms.source_texture_resolution >= 0) {
    program.shader.setVec2(
        program.uniforms.source_texture_resolution,
        data.source_texture_resolution.x,
        data.source_texture_resolution.y);
  }
  if (program.uniforms.source_texture_texel_size >= 0) {
    program.shader.setVec2(
        program.uniforms.source_texture_texel_size,
        data.source_texture_texel_size.x,
        data.source_texture_texel_size.y);
  }
  if (program.uniforms.source_origin >= 0) {
    program.shader.setVec2(
        program.uniforms.source_origin,
        data.source_origin.x,
        data.source_origin.y);
  }
  if (program.uniforms.source_full_rect >= 0) {
    program.shader.setVec4(
        program.uniforms.source_full_rect,
        data.source_full_rect.x,
        data.source_full_rect.y,
        data.source_full_rect.z,
        data.source_full_rect.w);
  }
  if (program.uniforms.source_visible_rect >= 0) {
    program.shader.setVec4(
        program.uniforms.source_visible_rect,
        data.source_visible_rect.x,
        data.source_visible_rect.y,
        data.source_visible_rect.z,
        data.source_visible_rect.w);
  }
  if (program.uniforms.source_sample_rect >= 0) {
    program.shader.setVec4(
        program.uniforms.source_sample_rect,
        data.source_sample_rect.x,
        data.source_sample_rect.y,
        data.source_sample_rect.z,
        data.source_sample_rect.w);
  }
  if (program.uniforms.source_clip_rect >= 0) {
    program.shader.setVec4(
        program.uniforms.source_clip_rect,
        data.source_clip_rect.x,
        data.source_clip_rect.y,
        data.source_clip_rect.z,
        data.source_clip_rect.w);
  }
  if (program.uniforms.layer_to_composition >= 0) {
    program.shader.setMat3(
        program.uniforms.layer_to_composition,
        glm::value_ptr(data.layer_to_composition));
  }
  if (program.uniforms.composition_to_layer >= 0) {
    program.shader.setMat3(
        program.uniforms.composition_to_layer,
        glm::value_ptr(data.composition_to_layer));
  }
  if (program.uniforms.layer_to_source >= 0) {
    program.shader.setMat3(
        program.uniforms.layer_to_source,
        glm::value_ptr(data.layer_to_source));
  }
  if (program.uniforms.source_to_layer >= 0) {
    program.shader.setMat3(
        program.uniforms.source_to_layer,
        glm::value_ptr(data.source_to_layer));
  }
}

[[nodiscard]] const Texture* effect_sample_fallback_texture(
    const EffectExecutionRequest& request,
    const Framebuffer& fallback_transparent_black,
    const Framebuffer& fallback_white,
    std::string_view sample_ref) {
  const Texture* sample_texture = nullptr;
  if (resolve_sample_texture(request, sample_ref, &sample_texture)) {
    return sample_texture;
  }
  if (sample_ref == "mask") {
    return fallback_white.getColorTexture();
  }
  if (sample_ref == "backdrop" || sample_ref == "previous") {
    return fallback_transparent_black.getColorTexture();
  }
  return nullptr;
}

[[nodiscard]] EffectPackageRuntime::ProgramVariant* find_program_variant(
    EffectPackageRuntime* runtime,
    const EffectOperation& operation,
    const std::map<std::string, std::string, std::less<>>& resolved_defines,
    std::uint64_t specialization_hash) {
  if (runtime == nullptr) {
    return nullptr;
  }
  auto runtime_it = runtime->operation_programs.find(operation.id);
  if (runtime_it == runtime->operation_programs.end()) {
    return nullptr;
  }
  for (auto& variant : runtime_it->second) {
    if (variant.specialization_hash == specialization_hash &&
        variant.resolved_defines == resolved_defines) {
      return &variant;
    }
  }
  return nullptr;
}

[[nodiscard]] bool compile_program_variant(
    const EffectPackage& package,
    const EffectOperation& operation,
    const std::map<std::string, std::string, std::less<>>& resolved_defines,
    EffectPackageRuntime::ProgramVariant* out_variant) {
  if (out_variant == nullptr || !operation.program.has_value()) {
    return false;
  }
  const auto package_program_it = package.programs.find(*operation.program);
  if (package_program_it == package.programs.end()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeDrawOp - missing program %s for %s operation=%s",
        operation.program->c_str(),
        package.id.c_str(),
        operation.id.c_str());
    return false;
  }

  const std::vector<const EffectParameter*> parameters = flatten_parameters(package);
  std::vector<EffectShaderParameterBinding> parameter_bindings;
  parameter_bindings.reserve(parameters.size());
  for (const EffectParameter* parameter : parameters) {
    parameter_bindings.push_back(make_parameter_binding(*parameter));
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
  for (const auto& define : resolved_defines) {
    compile_request.preprocessor_defines.push_back({define.first, define.second});
  }
  compile_request.parameter_bindings = std::move(parameter_bindings);
  compile_request.setting_bindings = std::move(setting_bindings);
  compile_request.time_dependent = package.time_dependent;
  compile_request.debug_name = package.id + ":" + operation.id;

  auto compiled_result = compile_effect_program(compile_request);
  if (std::holds_alternative<EffectShaderCompileError>(compiled_result)) {
    const EffectShaderCompileError& error =
        std::get<EffectShaderCompileError>(compiled_result);
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeDrawOp - failed to compile %s operation=%s file=%s message=%s",
        package.id.c_str(),
        operation.id.c_str(),
        error.source_path.string().c_str(),
        error.message.c_str());
    return false;
  }

  out_variant->specialization_hash = hash_specialization_defines(resolved_defines);
  out_variant->resolved_defines = resolved_defines;
  out_variant->program =
      std::get<CompiledEffectProgram>(std::move(compiled_result));
  return true;
}

}  // namespace

void EffectPackageRuntime::shutdown() {
  for (auto& entry : operation_programs) {
    for (auto& variant : entry.second) {
      variant.program.shader.destroy();
    }
  }
  operation_programs.clear();
  assets.clear();
  meshes.clear();
  generated_meshes.clear();
  package = nullptr;
  package_hash.clear();
}

bool EffectExecutor::initialize() {
  return ensureSharedResources();
}

void EffectExecutor::shutdown() {
  m_copy_program.shader.destroy();
  m_copy_program.source_sampler = -1;
  m_fallback_transparent_black.destroy();
  m_fallback_white.destroy();
  m_triangle.shutdown();
}

bool EffectExecutor::recreate() {
  if (!m_triangle.recreate()) {
    return false;
  }
  if (m_copy_program.shader.isValid() && !m_copy_program.shader.recreate()) {
    return false;
  }
  m_copy_program.source_sampler =
      m_copy_program.shader.isValid()
          ? m_copy_program.shader.getUniformLocation("uSource")
          : -1;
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

  for (const EffectOperation& operation : package.implementation.operations) {
    if (operation.op != "draw") {
      continue;
    }
    if (geometry_is_builtin_grid(operation.geometry)) {
      std::unique_ptr<Mesh> runtime_mesh;
      if (!upload_builtin_grid_mesh(package, operation, &runtime_mesh)) {
        runtime->shutdown();
        return false;
      }
      runtime->generated_meshes.emplace(
          generated_mesh_id_for_operation(operation),
          std::move(runtime_mesh));
    }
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

  if (request.operation->op == "clear") {
    return executeClearOp(request);
  }
  if (request.operation->op == "copy" || request.operation->op == "downsample" ||
      request.operation->op == "upsample") {
    return executeCopyOp(request);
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

bool EffectExecutor::executeClearOp(const EffectExecutionRequest& request) {
  GlHelpers::bindFramebuffer(*request.output, true);
  clear_bound_effect_target(
      request.operation->clear,
      request.output->getDesc().with_depth);
  return true;
}

bool EffectExecutor::executeCopyOp(const EffectExecutionRequest& request) {
  if (!ensureFallbackTextures() || !ensureCopyProgram()) {
    return false;
  }
  const auto source_it = request.operation->samples.find("source");
  if (source_it == request.operation->samples.end()) {
    return false;
  }
  const Texture* source_texture = effect_sample_fallback_texture(
      request,
      m_fallback_transparent_black,
      m_fallback_white,
      source_it->second);
  if (source_texture == nullptr || !source_texture->isValid()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeCopyOp - unresolved sample %s for %s",
        source_it->second.c_str(),
        request.package->id.c_str());
    return false;
  }

  GlHelpers::bindFramebuffer(*request.output, true);
  if (request.operation->clear != "none") {
    clear_bound_effect_target(
        request.operation->clear,
        request.output->getDesc().with_depth);
  }

  const ScopedBlendState blend_state(
      blend_mode_from_string(request.operation->blend));
  const GLenum filter = request.operation->op == "copy" ? GL_NEAREST : GL_LINEAR;
  const ScopedTextureSamplingOverride sampling_override(source_texture, filter);

  GlHelpers::bindTexture2D(0u, source_texture->getID());
  m_copy_program.shader.use();
  m_copy_program.shader.setInt(m_copy_program.source_sampler, 0);
  m_triangle.draw();
  return true;
}

bool EffectExecutor::ensureSharedResources() {
  if (!m_triangle.isValid() && !m_triangle.initialize()) {
    return false;
  }
  return ensureFallbackTextures() && ensureCopyProgram();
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

bool EffectExecutor::ensureCopyProgram() {
  if (!m_copy_program.shader.isValid()) {
    m_copy_program.shader.setName("EffectBuiltinCopy");
    if (!m_copy_program.shader.loadFromSource(
            kCopyVertexSource,
            kCopyFragmentSource)) {
      return false;
    }
  }
  m_copy_program.source_sampler = m_copy_program.shader.getUniformLocation("uSource");
  return m_copy_program.source_sampler >= 0;
}

bool EffectExecutor::executeDrawOp(const EffectExecutionRequest& request) {
  if (!ensureFallbackTextures()) {
    return false;
  }

  const std::map<std::string, std::string, std::less<>> resolved_defines =
      resolve_specialization_defines(
          *request.package,
          *request.effect,
          *request.operation);
  if (resolved_defines.size() != request.operation->specialization.size()) {
    ENGINE_LOG_ERROR(
        "EffectExecutor::executeDrawOp - failed to resolve specialization for %s operation=%s",
        request.package->id.c_str(),
        request.operation->id.c_str());
    return false;
  }
  const std::uint64_t specialization_hash =
      hash_specialization_defines(resolved_defines);
  EffectPackageRuntime::ProgramVariant* variant = find_program_variant(
      request.runtime,
      *request.operation,
      resolved_defines,
      specialization_hash);
  if (variant == nullptr) {
    EffectPackageRuntime::ProgramVariant compiled_variant;
    if (!compile_program_variant(
            *request.package,
            *request.operation,
            resolved_defines,
            &compiled_variant)) {
      return false;
    }
    auto& variants = request.runtime->operation_programs[request.operation->id];
    variants.push_back(std::move(compiled_variant));
    variant = &variants.back();
  }

  CompiledEffectProgram& program = variant->program;
  std::vector<std::pair<GLuint, const Texture*>> bindings;
  bindings.reserve(request.operation->samples.size());

  std::vector<std::pair<GLint, GLint>> sampler_locations;
  sampler_locations.reserve(request.operation->samples.size());
  GLuint texture_unit = 0u;
  for (const auto& sample : request.operation->samples) {
    const Texture* sample_texture = effect_sample_fallback_texture(
        request,
        m_fallback_transparent_black,
        m_fallback_white,
        sample.second);
    if (sample_texture == nullptr || !sample_texture->isValid()) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::executeDrawOp - unresolved sample %s -> %s for %s",
          sample.first.c_str(),
          sample.second.c_str(),
          request.package->id.c_str());
      return false;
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

  set_standard_uniforms(program, request);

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
  } else if (geometry_is_builtin_grid(request.operation->geometry)) {
    const auto mesh_it = request.runtime->generated_meshes.find(
        generated_mesh_id_for_operation(*request.operation));
    if (mesh_it == request.runtime->generated_meshes.end() || !mesh_it->second ||
        !mesh_it->second->isValid()) {
      ENGINE_LOG_ERROR(
          "EffectExecutor::executeDrawOp - missing generated mesh for %s geometry=%s",
          request.package->id.c_str(),
          request.operation->geometry.c_str());
      return false;
    }
    mesh_it->second->draw(GL_TRIANGLES);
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
