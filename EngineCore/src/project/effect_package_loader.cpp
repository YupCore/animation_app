#include "project/effect_package_loader.h"

#include "common/utilities.h"

#include <fstream>
#include <set>

namespace AnimationAPP {

namespace {

struct ValidationContext {
  std::filesystem::path package_root;
  std::string effect_id;
  std::vector<EffectDiagnostic> diagnostics;
};

void add_diagnostic(
    ValidationContext& context,
    std::string category,
    std::string field_path,
    std::string message) {
  context.diagnostics.push_back(EffectDiagnostic{
      context.package_root,
      context.effect_id,
      std::move(category),
      std::move(field_path),
      std::move(message),
  });
}

std::pair<std::string, std::string> split_field_error_message(
    std::string message) {
  const std::size_t separator = message.find('|');
  if (separator == std::string::npos) {
    return {std::string("effect.json"), std::move(message)};
  }
  return {
      message.substr(0u, separator),
      message.substr(separator + 1u),
  };
}

bool path_has_parent_escape(const std::filesystem::path& path) {
  for (const auto& part : path) {
    if (part == "..") {
      return true;
    }
  }
  return false;
}

bool validate_relative_path(
    ValidationContext& context,
    const std::filesystem::path& path,
    std::string_view field_path,
    bool require_exists) {
  if (path.empty()) {
    add_diagnostic(
        context,
        "validation",
        std::string(field_path),
        "path must not be empty");
    return false;
  }
  if (path.is_absolute() || path.has_root_name() || path.has_root_directory() ||
      path_has_parent_escape(path)) {
    add_diagnostic(
        context,
        "path",
        std::string(field_path),
        "path escapes the package root");
    return false;
  }
  if (require_exists && !std::filesystem::is_regular_file(context.package_root / path)) {
    add_diagnostic(
        context,
        "path",
        std::string(field_path),
        "file does not exist");
    return false;
  }
  return true;
}

bool is_same_condition_value_type(
    const EffectConditionValue& value,
    const EffectParameterType type,
    const EffectParameter& parameter) {
  switch (type) {
    case EffectParameterType::Bool:
      return std::holds_alternative<bool>(value);
    case EffectParameterType::Enum:
      if (!std::holds_alternative<std::string>(value)) {
        return false;
      }
      return std::any_of(
          parameter.choices.begin(),
          parameter.choices.end(),
          [&](const EffectEnumChoice& choice) {
            return choice.value == std::get<std::string>(value);
          });
    case EffectParameterType::Int:
      return std::holds_alternative<std::int32_t>(value);
    case EffectParameterType::Float:
    case EffectParameterType::Angle:
    case EffectParameterType::Percent:
      return std::holds_alternative<std::int32_t>(value) ||
             std::holds_alternative<float>(value);
    case EffectParameterType::Color:
    case EffectParameterType::Vec2:
      return false;
  }
  return false;
}

const EffectParameter* find_parameter(
    const std::map<std::string, const EffectParameter*, std::less<>>& parameters,
    std::string_view id) {
  const auto it = parameters.find(std::string(id));
  if (it == parameters.end()) {
    return nullptr;
  }
  return it->second;
}

void validate_condition(
    ValidationContext& context,
    const EffectCondition& condition,
    const std::map<std::string, const EffectParameter*, std::less<>>& parameters,
    std::string_view field_path) {
  if (condition.kind == EffectConditionKind::All ||
      condition.kind == EffectConditionKind::Any) {
    if (condition.children.empty()) {
      add_diagnostic(
          context,
          "validation",
          std::string(field_path),
          "compound condition must not be empty");
      return;
    }
    for (std::size_t index = 0; index < condition.children.size(); ++index) {
      validate_condition(
          context,
          condition.children[index],
          parameters,
          std::string(field_path) + "[" + std::to_string(index) + "]");
    }
    return;
  }

  const EffectParameter* parameter = find_parameter(parameters, condition.param_id);
  if (parameter == nullptr) {
    add_diagnostic(
        context,
        "validation",
        std::string(field_path),
        "condition references unknown parameter '" + condition.param_id + "'");
    return;
  }
  if (condition.values.empty()) {
    add_diagnostic(
        context,
        "validation",
        std::string(field_path),
        "condition must include a comparison value");
    return;
  }
  if (is_numeric_condition_kind(condition.kind) &&
      !is_numeric_effect_parameter_type(parameter->type)) {
    add_diagnostic(
        context,
        "validation",
        std::string(field_path),
        "numeric operator is not compatible with parameter type");
  }
  for (const auto& value : condition.values) {
    if (!is_same_condition_value_type(value, parameter->type, *parameter)) {
      add_diagnostic(
          context,
          "validation",
          std::string(field_path),
          "condition value type is incompatible with parameter type");
      break;
    }
  }
}

bool is_known_sample_reference(
    const EffectPackage& package,
    std::string_view ref) {
  if (ref == "input" || ref == "backdrop" || ref == "mask" || ref == "previous") {
    return true;
  }
  if (ref.size() > 6u && ref.substr(0u, 6u) == "asset.") {
    const std::string asset_id(ref.substr(6u));
    return std::any_of(
        package.assets.begin(),
        package.assets.end(),
        [&](const EffectAsset& asset) { return asset.id == asset_id; });
  }
  if (ref.size() > 8u && ref.substr(0u, 8u) == "scratch.") {
    const std::string scratch_id(ref.substr(8u));
    return std::any_of(
        package.scratch_buffers.begin(),
        package.scratch_buffers.end(),
        [&](const EffectScratchBuffer& scratch) { return scratch.id == scratch_id; });
  }
  return false;
}

bool is_known_geometry_reference(
    const EffectPackage& package,
    std::string_view ref) {
  if (ref == "builtin.fullscreen" || ref == "builtin.grid") {
    return true;
  }
  constexpr std::string_view kMeshPrefix = "mesh.";
  if (ref.rfind(kMeshPrefix, 0u) != 0u) {
    return false;
  }
  const std::string mesh_id(ref.substr(kMeshPrefix.size()));
  return std::any_of(
      package.meshes.begin(),
      package.meshes.end(),
      [&](const EffectMesh& mesh) { return mesh.id == mesh_id; });
}

bool is_known_blend_mode(std::string_view blend) {
  return blend == "overwrite" || blend == "alphaOver" ||
         blend == "premultipliedAlphaOver" || blend == "additive" ||
         blend == "max";
}

bool is_known_clear_mode(std::string_view clear) {
  return clear == "none" || clear == "transparent" || clear == "black" ||
         clear == "white";
}

bool is_known_output_reference(
    const EffectPackage& package,
    std::string_view ref) {
  if (ref == "output") {
    return true;
  }
  return is_known_sample_reference(package, ref) &&
         ref.size() > 8u && ref.substr(0u, 8u) == "scratch.";
}

bool operation_is_copy_family(std::string_view op) {
  return op == "copy" || op == "downsample" || op == "upsample";
}

bool operation_uses_program(std::string_view op) {
  return op == "draw";
}

bool operation_supports_specialization(std::string_view op) {
  return op == "draw";
}

bool specialization_supports_parameter_type(EffectParameterType type) {
  return type == EffectParameterType::Bool || type == EffectParameterType::Int ||
         type == EffectParameterType::Float || type == EffectParameterType::Angle ||
         type == EffectParameterType::Percent || type == EffectParameterType::Enum;
}

bool geometry_setting_is_positive_integer(const EffectSettingValue& value) {
  if (const auto* integer = std::get_if<std::int32_t>(&value)) {
    return *integer > 0;
  }
  return false;
}

void validate_geometry_settings(
    ValidationContext& context,
    const EffectOperation& operation,
    std::string_view field_base) {
  if (operation.geometry_settings.empty()) {
    return;
  }
  if (operation.geometry == "builtin.fullscreen") {
    add_diagnostic(
        context,
        "validation",
        std::string(field_base) + ".geometrySettings",
        "builtin.fullscreen does not accept geometrySettings");
    return;
  }
  if (operation.geometry == "builtin.grid") {
    for (const auto& setting : operation.geometry_settings) {
      const std::string field_path =
          std::string(field_base) + ".geometrySettings." + setting.first;
      if (setting.first != "columns" && setting.first != "rows") {
        add_diagnostic(
            context,
            "validation",
            field_path,
            "unsupported builtin.grid geometry setting");
        continue;
      }
      if (!geometry_setting_is_positive_integer(setting.second)) {
        add_diagnostic(
            context,
            "validation",
            field_path,
            "builtin.grid geometry settings must be positive integers");
      }
    }
    return;
  }
  if (operation.geometry.rfind("mesh.", 0u) == 0u) {
    add_diagnostic(
        context,
        "validation",
        std::string(field_base) + ".geometrySettings",
        "mesh geometry does not accept geometrySettings");
  }
}

void validate_specialization(
    ValidationContext& context,
    const EffectOperation& operation,
    const std::map<std::string, const EffectParameter*, std::less<>>& parameters,
    std::string_view field_base) {
  for (const auto& entry : operation.specialization) {
    const std::string field_path =
        std::string(field_base) + ".specialization." + entry.first;
    if (!is_valid_glsl_identifier(entry.first)) {
      add_diagnostic(
          context,
          "validation",
          field_path,
          "specialization key must be a valid GLSL identifier");
    }
    if (const auto* ref = std::get_if<EffectParameterReference>(&entry.second);
        ref != nullptr) {
      const EffectParameter* parameter = find_parameter(parameters, ref->parameter_id);
      if (parameter == nullptr) {
        add_diagnostic(
            context,
            "validation",
            field_path,
            "references unknown parameter '" + ref->parameter_id + "'");
      } else if (!specialization_supports_parameter_type(parameter->type)) {
        add_diagnostic(
            context,
            "validation",
            field_path,
            "parameter type is not valid for specialization");
      }
    }
  }
}

void validate_operations(
    ValidationContext& context,
    const EffectPackage& package,
    const std::map<std::string, const EffectParameter*, std::less<>>& parameters) {
  std::set<std::string, std::less<>> operation_ids;
  for (std::size_t index = 0; index < package.implementation.operations.size(); ++index) {
    const EffectOperation& operation = package.implementation.operations[index];
    const std::string op_field =
        "implementation.operations[" + std::to_string(index) + "]";
    if (!operation_ids.insert(operation.id).second) {
      add_diagnostic(
          context,
          "validation",
          op_field + ".id",
          "duplicate operation id '" + operation.id + "'");
    }

    const bool is_draw = operation.op == "draw";
    const bool is_clear = operation.op == "clear";
    const bool is_copy_family = operation_is_copy_family(operation.op);
    if (!is_draw && !is_clear && !is_copy_family) {
      add_diagnostic(
          context,
          "validation",
          op_field + ".op",
          "unsupported operation '" + operation.op + "'");
    }
    if (operation.enabled_when.has_value()) {
      validate_condition(
          context,
          *operation.enabled_when,
          parameters,
          op_field + ".enabledWhen");
    }
    if (operation_uses_program(operation.op)) {
      if (!operation.program.has_value()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".program",
            "draw operation requires a program");
      } else if (package.programs.find(*operation.program) == package.programs.end()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".program",
            "references unknown program '" + *operation.program + "'");
      }
    } else if (operation.program.has_value()) {
      add_diagnostic(
          context,
          "validation",
          op_field + ".program",
          "program is only valid for draw operations");
    }
    if (is_draw) {
      if (!is_known_geometry_reference(package, operation.geometry)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".geometry",
            "references unknown geometry '" + operation.geometry + "'");
      }
      validate_geometry_settings(context, operation, op_field);
      if (!operation_supports_specialization(operation.op) &&
          !operation.specialization.empty()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".specialization",
            "specialization is not supported for this operation");
      } else {
        validate_specialization(context, operation, parameters, op_field);
      }
      if (!is_known_blend_mode(operation.blend)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".blend",
            "unsupported blend mode '" + operation.blend + "'");
      }
      if (!is_known_clear_mode(operation.clear)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".clear",
            "unsupported clear mode '" + operation.clear + "'");
      }
    } else {
      if (!operation.geometry_settings.empty()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".geometrySettings",
            "geometrySettings are only valid for draw operations");
      }
      if (!operation.specialization.empty()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".specialization",
            "specialization is only valid for draw operations");
      }
      if (!operation.settings.empty()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".settings",
            "settings are only valid for draw operations");
      }
      if (!is_known_blend_mode(operation.blend)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".blend",
            "unsupported blend mode '" + operation.blend + "'");
      }
      if (!is_known_clear_mode(operation.clear)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".clear",
            "unsupported clear mode '" + operation.clear + "'");
      }
      if (is_clear && operation.clear == "none") {
        add_diagnostic(
            context,
            "validation",
            op_field + ".clear",
            "clear operation requires a non-'none' clear mode");
      }
      if (is_clear && !operation.samples.empty()) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".samples",
            "clear operation does not accept samples");
      }
      if (is_copy_family) {
        const auto source_it = operation.samples.find("source");
        if (source_it == operation.samples.end()) {
          add_diagnostic(
              context,
              "validation",
              op_field + ".samples",
              "copy-style operations require samples.source");
        } else if (!is_known_sample_reference(package, source_it->second)) {
          add_diagnostic(
              context,
              "validation",
              op_field + ".samples.source",
              "references unknown image '" + source_it->second + "'");
        }
        if (operation.samples.size() != 1u) {
          add_diagnostic(
              context,
              "validation",
              op_field + ".samples",
              "copy-style operations only support samples.source");
        }
      }
    }
    for (const auto& sample_entry : operation.samples) {
      if (!is_draw && is_copy_family && sample_entry.first == "source") {
        continue;
      }
      const std::string sample_field =
          op_field + ".samples." + sample_entry.first;
      if (!is_known_sample_reference(package, sample_entry.second)) {
        add_diagnostic(
            context,
            "validation",
            sample_field,
            "references unknown image '" + sample_entry.second + "'");
      }
      const std::string uniform_name =
          make_effect_uniform_name(sample_entry.first);
      if (!is_valid_glsl_identifier(uniform_name)) {
        add_diagnostic(
            context,
            "validation",
            sample_field,
            "sample key does not produce a valid sampler uniform");
      }
    }
    for (const auto& setting_entry : operation.settings) {
      if (is_draw &&
          std::holds_alternative<std::string>(setting_entry.second)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".settings." + setting_entry.first,
            "draw operation setting must be a uniform-compatible value");
      }
      const std::string setting_uniform_name =
          make_effect_setting_uniform_name(setting_entry.first);
      if (!is_valid_glsl_identifier(setting_uniform_name)) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".settings." + setting_entry.first,
            "setting key does not produce a valid setting uniform");
      }
      if (const auto* ref =
              std::get_if<EffectParameterReference>(&setting_entry.second);
          ref != nullptr && find_parameter(parameters, ref->parameter_id) == nullptr) {
        add_diagnostic(
            context,
            "validation",
            op_field + ".settings." + setting_entry.first,
            "references unknown parameter '" + ref->parameter_id + "'");
      }
    }
    if (!is_known_output_reference(package, operation.output)) {
      add_diagnostic(
          context,
          "validation",
          op_field + ".output",
          "references unknown or unwritable output '" + operation.output + "'");
    }
  }
  if (!package.implementation.operations.empty() &&
      package.implementation.operations.back().output != "output") {
    add_diagnostic(
        context,
        "validation",
        "implementation.operations",
        "final operation must write to output");
  }
}

bool load_mesh_geometry(
    ValidationContext& context,
    const std::string& field_base,
    EffectMesh* mesh) {
  if (mesh == nullptr) {
    return false;
  }
  const std::filesystem::path absolute_path = context.package_root / mesh->file;
  nlohmann::json mesh_json;
  try {
    std::ifstream input(absolute_path);
    input >> mesh_json;
  } catch (const std::exception& ex) {
    add_diagnostic(
        context,
        "io",
        field_base + ".file",
        std::string("failed to parse mesh JSON: ") + ex.what());
    return false;
  }

  if (!mesh_json.is_object()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh file must be a JSON object");
    return false;
  }

  const auto positions_it = mesh_json.find("positions");
  const auto uv0_it = mesh_json.find("uv0");
  const auto indices_it = mesh_json.find("indices");
  if (positions_it == mesh_json.end() || !positions_it->is_array()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh file must contain positions array");
    return false;
  }
  if (uv0_it == mesh_json.end() || !uv0_it->is_array()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh file must contain uv0 array");
    return false;
  }
  if (indices_it == mesh_json.end() || !indices_it->is_array()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh file must contain indices array");
    return false;
  }

  mesh->positions.clear();
  mesh->uv0.clear();
  mesh->indices.clear();
  mesh->positions.reserve(positions_it->size());
  mesh->uv0.reserve(uv0_it->size());
  mesh->indices.reserve(indices_it->size());

  const auto load_vec2_array =
      [&context, &field_base](const nlohmann::json& json,
                              const char* key,
                              std::vector<glm::vec2>* out_values) -> bool {
    if (out_values == nullptr) {
      return false;
    }
    for (std::size_t index = 0; index < json.size(); ++index) {
      const nlohmann::json& entry = json[index];
      if (!entry.is_array() || entry.size() != 2u || !entry[0].is_number() ||
          !entry[1].is_number()) {
        add_diagnostic(
            context,
            "validation",
            field_base + ".file",
            std::string("mesh ") + key +
                " entries must be 2-number arrays");
        return false;
      }
      out_values->push_back(
          glm::vec2(entry[0].get<float>(), entry[1].get<float>()));
    }
    return true;
  };

  if (!load_vec2_array(*positions_it, "positions", &mesh->positions) ||
      !load_vec2_array(*uv0_it, "uv0", &mesh->uv0)) {
    return false;
  }
  if (mesh->positions.empty()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh must contain at least one vertex");
    return false;
  }
  if (mesh->positions.size() != mesh->uv0.size()) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh positions and uv0 arrays must have the same size");
    return false;
  }

  for (std::size_t index = 0; index < indices_it->size(); ++index) {
    const nlohmann::json& entry = (*indices_it)[index];
    if (!entry.is_number_integer()) {
      add_diagnostic(
          context,
          "validation",
          field_base + ".file",
          "mesh indices must be integers");
      return false;
    }
    const std::int64_t raw_index = entry.get<std::int64_t>();
    if (raw_index < 0 ||
        raw_index >= static_cast<std::int64_t>(mesh->positions.size())) {
      add_diagnostic(
          context,
          "validation",
          field_base + ".file",
          "mesh index is out of bounds");
      return false;
    }
    mesh->indices.push_back(static_cast<std::uint32_t>(raw_index));
  }
  if (mesh->indices.empty() || (mesh->indices.size() % 3u) != 0u) {
    add_diagnostic(
        context,
        "validation",
        field_base + ".file",
        "mesh indices must contain indexed triangles");
    return false;
  }
  return true;
}

void validate_parameter_defaults(
    ValidationContext& context,
    const EffectPackage& package,
    std::map<std::string, const EffectParameter*, std::less<>>& parameters) {
  std::set<std::string, std::less<>> parameter_ids;
  std::set<std::string, std::less<>> uniform_names;

  for (std::size_t group_index = 0; group_index < package.parameter_groups.size();
       ++group_index) {
    const EffectParameterGroup& group = package.parameter_groups[group_index];
    for (std::size_t parameter_index = 0; parameter_index < group.parameters.size();
         ++parameter_index) {
      const EffectParameter& parameter = group.parameters[parameter_index];
      const std::string field_base =
          "parameterGroups[" + std::to_string(group_index) + "].parameters[" +
          std::to_string(parameter_index) + "]";
      if (!parameter_ids.insert(parameter.id).second) {
        add_diagnostic(
            context,
            "validation",
            field_base + ".id",
            "duplicate parameter id '" + parameter.id + "'");
      }
      parameters.emplace(parameter.id, &parameter);
      if (parameter.min.has_value() && parameter.max.has_value() &&
          *parameter.min > *parameter.max) {
        add_diagnostic(
            context,
            "validation",
            field_base,
            "parameter min must be <= max");
      }
      const std::string uniform_name =
          parameter.uniform.empty() ? make_effect_uniform_name(parameter.id)
                                    : parameter.uniform;
      if (!is_valid_glsl_identifier(uniform_name)) {
        add_diagnostic(
            context,
            "validation",
            field_base + ".uniform",
            "uniform name is not a valid GLSL identifier");
      } else if (!uniform_names.insert(uniform_name).second) {
        add_diagnostic(
            context,
            "validation",
            field_base + ".uniform",
            "uniform name collision for '" + uniform_name + "'");
      }
      if (parameter.type == EffectParameterType::Enum) {
        std::set<std::string, std::less<>> choice_values;
        for (std::size_t choice_index = 0; choice_index < parameter.choices.size();
             ++choice_index) {
          const EffectEnumChoice& choice = parameter.choices[choice_index];
          if (!choice_values.insert(choice.value).second) {
            add_diagnostic(
                context,
                "validation",
                field_base + ".choices[" + std::to_string(choice_index) + "].value",
                "duplicate enum choice value '" + choice.value + "'");
          }
        }
      }
    }
  }

  for (std::size_t group_index = 0; group_index < package.parameter_groups.size();
       ++group_index) {
    const EffectParameterGroup& group = package.parameter_groups[group_index];
    for (std::size_t parameter_index = 0; parameter_index < group.parameters.size();
         ++parameter_index) {
      const EffectParameter& parameter = group.parameters[parameter_index];
      if (!parameter.enabled_when.has_value()) {
        continue;
      }
      validate_condition(
          context,
          *parameter.enabled_when,
          parameters,
          "parameterGroups[" + std::to_string(group_index) + "].parameters[" +
              std::to_string(parameter_index) + "].enabledWhen");
    }
  }
}

void validate_assets_and_programs(
    ValidationContext& context,
    EffectPackage* package) {
  if (package == nullptr) {
    return;
  }
  std::set<std::string, std::less<>> asset_ids;
  for (std::size_t index = 0; index < package->assets.size(); ++index) {
    const EffectAsset& asset = package->assets[index];
    if (!asset_ids.insert(asset.id).second) {
      add_diagnostic(
          context,
          "validation",
          "assets[" + std::to_string(index) + "].id",
          "duplicate asset id '" + asset.id + "'");
    }
    validate_relative_path(
        context,
        asset.file,
        "assets[" + std::to_string(index) + "].file",
        true);
  }

  std::set<std::string, std::less<>> mesh_ids;
  for (std::size_t index = 0; index < package->meshes.size(); ++index) {
    EffectMesh& mesh = package->meshes[index];
    const std::string field_base = "meshes[" + std::to_string(index) + "]";
    if (!mesh_ids.insert(mesh.id).second) {
      add_diagnostic(
          context,
          "validation",
          field_base + ".id",
          "duplicate mesh id '" + mesh.id + "'");
    }
    if (!validate_relative_path(context, mesh.file, field_base + ".file", true)) {
      continue;
    }
    load_mesh_geometry(context, field_base, &mesh);
  }

  std::set<std::string, std::less<>> scratch_ids;
  for (std::size_t index = 0; index < package->scratch_buffers.size(); ++index) {
    const EffectScratchBuffer& scratch = package->scratch_buffers[index];
    if (!scratch_ids.insert(scratch.id).second) {
      add_diagnostic(
          context,
          "validation",
          "scratch[" + std::to_string(index) + "].id",
          "duplicate scratch id '" + scratch.id + "'");
    }
    if (!(scratch.scale > 0.0f)) {
      add_diagnostic(
          context,
          "validation",
          "scratch[" + std::to_string(index) + "].scale",
          "scratch scale must be > 0");
    }
  }

  for (const auto& program_entry : package->programs) {
    const std::string field_base = "programs." + program_entry.first;
    const EffectProgram& program = program_entry.second;
    if (program.vertex.has_value()) {
      validate_relative_path(
          context, *program.vertex, field_base + ".vertex", true);
    }
    validate_relative_path(context, program.fragment, field_base + ".fragment", true);
  }

  if (!package->thumbnail.empty()) {
    validate_relative_path(context, package->thumbnail, "thumbnail", false);
  }
}

bool parse_include_name(
    const std::string& line,
    bool* out_is_app_include,
    std::string* out_include_path) {
  const std::size_t include_pos = line.find("#include");
  if (include_pos == std::string::npos) {
    return false;
  }

  const std::size_t quote_begin = line.find('"', include_pos);
  const std::size_t angle_begin = line.find('<', include_pos);
  if (quote_begin != std::string::npos &&
      (angle_begin == std::string::npos || quote_begin < angle_begin)) {
    const std::size_t quote_end = line.find('"', quote_begin + 1u);
    if (quote_end == std::string::npos) {
      return false;
    }
    if (out_is_app_include != nullptr) {
      *out_is_app_include = false;
    }
    *out_include_path =
        line.substr(quote_begin + 1u, quote_end - quote_begin - 1u);
    return true;
  }

  if (angle_begin == std::string::npos) {
    return false;
  }
  const std::size_t angle_end = line.find('>', angle_begin + 1u);
  if (angle_end == std::string::npos) {
    return false;
  }
  if (out_is_app_include != nullptr) {
    *out_is_app_include = true;
  }
  *out_include_path =
      line.substr(angle_begin + 1u, angle_end - angle_begin - 1u);
  return true;
}

void dfs_shader_includes(
    ValidationContext& context,
    const std::filesystem::path& source_path,
    std::set<std::filesystem::path>& active_stack,
    std::set<std::filesystem::path>& visited_paths,
    const std::string& field_path) {
  const std::filesystem::path normalized = source_path.lexically_normal();
  if (active_stack.find(normalized) != active_stack.end()) {
    add_diagnostic(
        context,
        "include",
        field_path,
        "include cycle detected at '" + normalized.generic_string() + "'");
    return;
  }
  if (!visited_paths.insert(normalized).second) {
    return;
  }

  active_stack.insert(normalized);
  std::ifstream input(normalized);
  std::string line;
  while (std::getline(input, line)) {
    bool is_app_include = false;
    std::string include_name;
    if (!parse_include_name(line, &is_app_include, &include_name)) {
      continue;
    }
    const std::filesystem::path include_path(include_name);
    if (is_app_include) {
      if (include_path.generic_string().rfind("app/", 0u) != 0u) {
        add_diagnostic(
            context,
            "include",
            field_path,
            "unsupported engine include '" + include_path.generic_string() +
                "'");
        continue;
      }
      const std::filesystem::path engine_include_path =
          (std::filesystem::path(Utilities::getAssetsBasePath()) / "shaders" /
           include_path)
              .lexically_normal();
      if (!std::filesystem::is_regular_file(engine_include_path)) {
        add_diagnostic(
            context,
            "include",
            field_path,
            "engine include file does not exist '" +
                include_path.generic_string() + "'");
      }
      continue;
    }
    if (!validate_relative_path(context, include_path, field_path, true)) {
      continue;
    }
    dfs_shader_includes(
        context,
        context.package_root / include_path,
        active_stack,
        visited_paths,
        field_path);
  }
  active_stack.erase(normalized);
}

void validate_include_graph(
    ValidationContext& context,
    const EffectPackage& package) {
  std::set<std::filesystem::path> visited_paths;
  std::set<std::filesystem::path> active_stack;
  for (const auto& program_entry : package.programs) {
    const std::string field_base = "programs." + program_entry.first;
    const EffectProgram& program = program_entry.second;
    if (program.vertex.has_value() &&
        std::filesystem::is_regular_file(context.package_root / *program.vertex)) {
      dfs_shader_includes(
          context,
          context.package_root / *program.vertex,
          active_stack,
          visited_paths,
          field_base + ".vertex");
    }
    if (std::filesystem::is_regular_file(context.package_root / program.fragment)) {
      dfs_shader_includes(
          context,
          context.package_root / program.fragment,
          active_stack,
          visited_paths,
          field_base + ".fragment");
    }
  }
}

}  // namespace

std::variant<EffectPackage, std::vector<EffectDiagnostic>>
load_package_from_directory(const std::filesystem::path& package_root) {
  ValidationContext context;
  context.package_root = package_root;

  const std::filesystem::path manifest_path = package_root / "effect.json";
  if (!std::filesystem::is_regular_file(manifest_path)) {
    add_diagnostic(
        context,
        "io",
        "effect.json",
        "manifest is missing");
    return std::variant<EffectPackage, std::vector<EffectDiagnostic>>(
        std::in_place_type<std::vector<EffectDiagnostic>>,
        std::move(context.diagnostics));
  }

  nlohmann::json manifest_json;
  try {
    std::ifstream input(manifest_path);
    input >> manifest_json;
  } catch (const std::exception& ex) {
    add_diagnostic(
        context,
        "io",
        "effect.json",
        std::string("failed to parse JSON: ") + ex.what());
    return std::variant<EffectPackage, std::vector<EffectDiagnostic>>(
        std::in_place_type<std::vector<EffectDiagnostic>>,
        std::move(context.diagnostics));
  }

  EffectPackage package;
  try {
    package = EffectPackage::from_json(manifest_json);
    context.effect_id = package.id;
  } catch (const std::exception& ex) {
    const auto [field_path, message] = split_field_error_message(ex.what());
    add_diagnostic(
        context, "validation", std::move(field_path), std::move(message));
    return std::variant<EffectPackage, std::vector<EffectDiagnostic>>(
        std::in_place_type<std::vector<EffectDiagnostic>>,
        std::move(context.diagnostics));
  }

  if (package.schema_version != 1) {
    add_diagnostic(
        context,
        "validation",
        "schemaVersion",
        "unsupported schemaVersion " + std::to_string(package.schema_version));
  }
  if (!is_valid_effect_identifier(package.id)) {
    add_diagnostic(
        context, "validation", "id", "effect id contains invalid characters");
  }
  if (package.version.empty()) {
    add_diagnostic(context, "validation", "version", "version must not be empty");
  }
  if (package.name.empty()) {
    add_diagnostic(context, "validation", "name", "name must not be empty");
  }
  if (package.bounds_expansion_px < 0.0f) {
    add_diagnostic(
        context,
        "validation",
        "boundsExpansionPx",
        "boundsExpansionPx must be non-negative");
  }

  std::map<std::string, const EffectParameter*, std::less<>> parameters;
  validate_parameter_defaults(context, package, parameters);
  validate_assets_and_programs(context, &package);
  validate_operations(context, package, parameters);
  validate_include_graph(context, package);

  if (!context.diagnostics.empty()) {
    return std::variant<EffectPackage, std::vector<EffectDiagnostic>>(
        std::in_place_type<std::vector<EffectDiagnostic>>,
        std::move(context.diagnostics));
  }

  return std::variant<EffectPackage, std::vector<EffectDiagnostic>>(
      std::in_place_type<EffectPackage>, std::move(package));
}

}  // namespace AnimationAPP
