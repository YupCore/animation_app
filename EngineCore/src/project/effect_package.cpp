#include "project/effect_package.h"
#include "common/constants.h"

#include <algorithm>
#include <stdexcept>

namespace AnimationAPP {

namespace {

[[noreturn]] void throw_field_error(
    std::string_view field_path,
    std::string_view message) {
  throw std::invalid_argument(
      std::string(field_path) + "|" + std::string(message));
}

std::optional<float> optional_number_field(
    const nlohmann::json& json,
    std::string_view key) {
  const auto it = json.find(std::string(key));
  if (it == json.end() || it->is_null()) {
    return std::nullopt;
  }
  if (!it->is_number()) {
    throw_field_error(key, "must be a number");
  }
  return it->get<float>();
}

std::string required_string_field(
    const nlohmann::json& json,
    std::string_view key) {
  const auto it = json.find(std::string(key));
  if (it == json.end() || !it->is_string()) {
    throw_field_error(key, "must be a string");
  }
  return it->get<std::string>();
}

std::optional<std::string> optional_string_field(
    const nlohmann::json& json,
    std::string_view key) {
  const auto it = json.find(std::string(key));
  if (it == json.end() || it->is_null()) {
    return std::nullopt;
  }
  if (!it->is_string()) {
    throw_field_error(key, "must be a string");
  }
  return it->get<std::string>();
}

bool optional_bool_field(
    const nlohmann::json& json,
    std::string_view key,
    bool fallback) {
  const auto it = json.find(std::string(key));
  if (it == json.end() || it->is_null()) {
    return fallback;
  }
  if (!it->is_boolean()) {
    throw_field_error(key, "must be a boolean");
  }
  return it->get<bool>();
}

template <typename TValue>
const TValue& required_object_field(
    const nlohmann::json& json,
    std::string_view key,
    nlohmann::json::value_t expected_type) {
  const auto it = json.find(std::string(key));
  if (it == json.end() || it->type() != expected_type) {
    throw_field_error(key, "has wrong JSON type");
  }
  return it->template get_ref<const TValue&>();
}

glm::vec2 parse_vec2(const nlohmann::json& json, std::string_view field_path) {
  if (!json.is_array() || json.size() != 2u || !json[0].is_number() ||
      !json[1].is_number()) {
    throw_field_error(field_path, "must be a 2-number array");
  }
  return glm::vec2(json[0].get<float>(), json[1].get<float>());
}

glm::vec4 parse_vec4(const nlohmann::json& json, std::string_view field_path) {
  if (!json.is_array() || json.size() != 4u || !json[0].is_number() ||
      !json[1].is_number() || !json[2].is_number() || !json[3].is_number()) {
    throw_field_error(field_path, "must be a 4-number array");
  }
  return glm::vec4(
      json[0].get<float>(),
      json[1].get<float>(),
      json[2].get<float>(),
      json[3].get<float>());
}

EffectConditionValue parse_condition_value(
    const nlohmann::json& json,
    std::string_view field_path) {
  if (json.is_boolean()) {
    return json.get<bool>();
  }
  if (json.is_number_integer()) {
    return static_cast<std::int32_t>(json.get<std::int32_t>());
  }
  if (json.is_number()) {
    return json.get<float>();
  }
  if (json.is_string()) {
    return json.get<std::string>();
  }
  throw_field_error(field_path, "must be bool, number, or string");
}

EffectSettingValue parse_setting_value(
    const nlohmann::json& json,
    std::string_view field_path) {
  if (json.is_boolean()) {
    return json.get<bool>();
  }
  if (json.is_number_integer()) {
    return static_cast<std::int32_t>(json.get<std::int32_t>());
  }
  if (json.is_number()) {
    return json.get<float>();
  }
  if (json.is_string()) {
    const std::string value = json.get<std::string>();
    if (!value.empty() && value.front() == '$') {
      return EffectParameterReference{value.substr(1u)};
    }
    return value;
  }
  if (json.is_array() && json.size() == 2u) {
    return parse_vec2(json, field_path);
  }
  if (json.is_array() && json.size() == 4u) {
    return parse_vec4(json, field_path);
  }
  throw_field_error(field_path, "has unsupported setting value");
}

EffectSpecializationValue parse_specialization_value(
    const nlohmann::json& json,
    std::string_view field_path) {
  if (json.is_boolean()) {
    return json.get<bool>();
  }
  if (json.is_number_integer()) {
    return static_cast<std::int32_t>(json.get<std::int32_t>());
  }
  if (json.is_number()) {
    return json.get<float>();
  }
  if (json.is_string()) {
    const std::string value = json.get<std::string>();
    if (!value.empty() && value.front() == '$') {
      return EffectParameterReference{value.substr(1u)};
    }
  }
  throw_field_error(
      field_path,
      "specialization values must be bool, number, or parameter reference");
}

void write_setting_json_value(
    nlohmann::json* json,
    std::string_view key,
    const EffectSettingValue& value) {
  if (json == nullptr) {
    return;
  }
  std::visit(
      [&](const auto& typed_value) {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, glm::vec2>) {
          (*json)[std::string(key)] =
              nlohmann::json::array({typed_value.x, typed_value.y});
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          (*json)[std::string(key)] = nlohmann::json::array(
              {typed_value.x, typed_value.y, typed_value.z, typed_value.w});
        } else {
          (*json)[std::string(key)] = typed_value;
        }
      },
      value);
}

EffectParameterValue parse_parameter_value(
    EffectParameterType type,
    const nlohmann::json& json,
    std::string_view field_path,
    const std::vector<EffectEnumChoice>& choices) {
  switch (type) {
    case EffectParameterType::Float:
      if (!json.is_number()) {
        throw_field_error(field_path, "must be a number");
      }
      return json.get<float>();
    case EffectParameterType::Int:
      if (!json.is_number_integer()) {
        throw_field_error(field_path, "must be an integer");
      }
      return static_cast<std::int32_t>(json.get<std::int32_t>());
    case EffectParameterType::Bool:
      if (!json.is_boolean()) {
        throw_field_error(field_path, "must be a boolean");
      }
      return json.get<bool>();
    case EffectParameterType::Enum: {
      if (!json.is_string()) {
        throw_field_error(field_path, "must be a string");
      }
      const std::string raw_value = json.get<std::string>();
      for (std::size_t index = 0; index < choices.size(); ++index) {
        if (choices[index].value == raw_value) {
          return EffectEnumValue{static_cast<std::int32_t>(index)};
        }
      }
      throw_field_error(field_path, "does not match any enum choice");
    }
    case EffectParameterType::Color:
      return parse_vec4(json, field_path);
    case EffectParameterType::Vec2:
      return parse_vec2(json, field_path);
    case EffectParameterType::Angle:
      if (!json.is_number()) {
        throw_field_error(field_path, "must be a number");
      }
      return json.get<float>() * (PI_F / 180.0f);
    case EffectParameterType::Percent:
      if (!json.is_number()) {
        throw_field_error(field_path, "must be a number");
      }
      return EffectPercentValue{json.get<float>()};
  }
  throw_field_error(field_path, "has unsupported parameter type");
}

}  // namespace

std::string to_string(EffectScratchFormat format) {
  switch (format) {
    case EffectScratchFormat::Rgba8:
      return "rgba8";
    case EffectScratchFormat::Rgba16f:
      return "rgba16f";
    case EffectScratchFormat::R8:
      return "r8";
    case EffectScratchFormat::R16f:
      return "r16f";
  }
  return "rgba16f";
}

bool from_string(std::string_view text, EffectScratchFormat* out_format) {
  if (out_format == nullptr) {
    return false;
  }
  if (text == "rgba8") {
    *out_format = EffectScratchFormat::Rgba8;
    return true;
  }
  if (text == "rgba16f") {
    *out_format = EffectScratchFormat::Rgba16f;
    return true;
  }
  if (text == "r8") {
    *out_format = EffectScratchFormat::R8;
    return true;
  }
  if (text == "r16f") {
    *out_format = EffectScratchFormat::R16f;
    return true;
  }
  return false;
}

std::string to_string(EffectParameterType type) {
  switch (type) {
    case EffectParameterType::Float:
      return "float";
    case EffectParameterType::Int:
      return "int";
    case EffectParameterType::Bool:
      return "bool";
    case EffectParameterType::Enum:
      return "enum";
    case EffectParameterType::Color:
      return "color";
    case EffectParameterType::Vec2:
      return "vec2";
    case EffectParameterType::Angle:
      return "angle";
    case EffectParameterType::Percent:
      return "percent";
  }
  return "float";
}

bool from_string(std::string_view text, EffectParameterType* out_type) {
  if (out_type == nullptr) {
    return false;
  }
  if (text == "float") {
    *out_type = EffectParameterType::Float;
    return true;
  }
  if (text == "int") {
    *out_type = EffectParameterType::Int;
    return true;
  }
  if (text == "bool") {
    *out_type = EffectParameterType::Bool;
    return true;
  }
  if (text == "enum") {
    *out_type = EffectParameterType::Enum;
    return true;
  }
  if (text == "color") {
    *out_type = EffectParameterType::Color;
    return true;
  }
  if (text == "vec2") {
    *out_type = EffectParameterType::Vec2;
    return true;
  }
  if (text == "angle") {
    *out_type = EffectParameterType::Angle;
    return true;
  }
  if (text == "percent") {
    *out_type = EffectParameterType::Percent;
    return true;
  }
  return false;
}

std::string to_string(EffectConditionKind kind) {
  switch (kind) {
    case EffectConditionKind::Eq:
      return "eq";
    case EffectConditionKind::Neq:
      return "neq";
    case EffectConditionKind::In:
      return "in";
    case EffectConditionKind::NotIn:
      return "notIn";
    case EffectConditionKind::Gt:
      return "gt";
    case EffectConditionKind::Gte:
      return "gte";
    case EffectConditionKind::Lt:
      return "lt";
    case EffectConditionKind::Lte:
      return "lte";
    case EffectConditionKind::All:
      return "all";
    case EffectConditionKind::Any:
      return "any";
  }
  return "eq";
}

bool from_string(std::string_view text, EffectConditionKind* out_kind) {
  if (out_kind == nullptr) {
    return false;
  }
  if (text == "eq") {
    *out_kind = EffectConditionKind::Eq;
    return true;
  }
  if (text == "neq") {
    *out_kind = EffectConditionKind::Neq;
    return true;
  }
  if (text == "in") {
    *out_kind = EffectConditionKind::In;
    return true;
  }
  if (text == "notIn") {
    *out_kind = EffectConditionKind::NotIn;
    return true;
  }
  if (text == "gt") {
    *out_kind = EffectConditionKind::Gt;
    return true;
  }
  if (text == "gte") {
    *out_kind = EffectConditionKind::Gte;
    return true;
  }
  if (text == "lt") {
    *out_kind = EffectConditionKind::Lt;
    return true;
  }
  if (text == "lte") {
    *out_kind = EffectConditionKind::Lte;
    return true;
  }
  if (text == "all") {
    *out_kind = EffectConditionKind::All;
    return true;
  }
  if (text == "any") {
    *out_kind = EffectConditionKind::Any;
    return true;
  }
  return false;
}

std::string make_effect_uniform_name(std::string_view id) {
  std::string uniform("u_");
  uniform.reserve(id.size() + 2u);
  for (char ch : id) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '_') {
      uniform.push_back(ch);
      continue;
    }
    if (ch == '.' || ch == '-') {
      uniform.push_back('_');
      continue;
    }
    uniform.push_back('_');
  }
  return uniform;
}

std::string make_effect_setting_uniform_name(std::string_view id) {
  std::string uniform("u_setting_");
  uniform.reserve(id.size() + 10u);
  for (char ch : id) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '_') {
      uniform.push_back(ch);
      continue;
    }
    if (ch == '.' || ch == '-') {
      uniform.push_back('_');
      continue;
    }
    uniform.push_back('_');
  }
  return uniform;
}

bool is_valid_effect_identifier(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  return std::all_of(text.begin(), text.end(), [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' ||
           ch == '-' || ch == '_';
  });
}

bool is_valid_glsl_identifier(std::string_view text) {
  if (text.empty()) {
    return false;
  }
  const auto is_alpha = [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
  };
  const auto is_alnum = [&](char ch) {
    return is_alpha(ch) || (ch >= '0' && ch <= '9');
  };
  if (!(is_alpha(text.front()) || text.front() == '_')) {
    return false;
  }
  return std::all_of(text.begin() + 1, text.end(), [&](char ch) {
    return is_alnum(ch) || ch == '_';
  });
}

bool is_numeric_effect_parameter_type(EffectParameterType type) {
  return type == EffectParameterType::Float || type == EffectParameterType::Int ||
         type == EffectParameterType::Angle ||
         type == EffectParameterType::Percent;
}

bool is_numeric_condition_kind(EffectConditionKind kind) {
  return kind == EffectConditionKind::Gt || kind == EffectConditionKind::Gte ||
         kind == EffectConditionKind::Lt || kind == EffectConditionKind::Lte;
}

void to_json(nlohmann::json& json, const EffectEnumValue& value) {
  json = value.value;
}

void from_json(const nlohmann::json& json, EffectEnumValue& value) {
  if (!json.is_number_integer()) {
    throw_field_error("value", "must be an integer");
  }
  value.value = json.get<std::int32_t>();
}

void to_json(nlohmann::json& json, const EffectPercentValue& value) {
  json = value.value;
}

void from_json(const nlohmann::json& json, EffectPercentValue& value) {
  if (!json.is_number()) {
    throw_field_error("value", "must be a number");
  }
  value.value = json.get<float>();
}

void to_json(nlohmann::json& json, const EffectParameterReference& ref) {
  json = "$" + ref.parameter_id;
}

void from_json(const nlohmann::json& json, EffectParameterReference& ref) {
  if (!json.is_string()) {
    throw_field_error("value", "must be a string");
  }
  const std::string value = json.get<std::string>();
  if (value.empty() || value.front() != '$') {
    throw_field_error("value", "must start with '$'");
  }
  ref.parameter_id = value.substr(1u);
}

void to_json(nlohmann::json& json, const EffectCondition& condition) {
  json = nlohmann::json::object();
  if (condition.kind == EffectConditionKind::All ||
      condition.kind == EffectConditionKind::Any) {
    json[to_string(condition.kind)] = condition.children;
    return;
  }
  json["param"] = condition.param_id;
  const std::string op = to_string(condition.kind);
  if (condition.kind == EffectConditionKind::In ||
      condition.kind == EffectConditionKind::NotIn) {
    nlohmann::json values = nlohmann::json::array();
    for (const auto& value : condition.values) {
      std::visit([&](const auto& item) { values.push_back(item); }, value);
    }
    json[op] = std::move(values);
  } else if (!condition.values.empty()) {
    std::visit(
        [&](const auto& item) { json[op] = item; }, condition.values.front());
  }
}

void from_json(const nlohmann::json& json, EffectCondition& condition) {
  if (!json.is_object()) {
    throw_field_error("enabledWhen", "must be an object");
  }

  if (const auto it = json.find("all"); it != json.end()) {
    if (!it->is_array()) {
      throw_field_error("enabledWhen.all", "must be an array");
    }
    condition.kind = EffectConditionKind::All;
    condition.children = it->get<std::vector<EffectCondition>>();
    return;
  }
  if (const auto it = json.find("any"); it != json.end()) {
    if (!it->is_array()) {
      throw_field_error("enabledWhen.any", "must be an array");
    }
    condition.kind = EffectConditionKind::Any;
    condition.children = it->get<std::vector<EffectCondition>>();
    return;
  }

  condition.param_id = required_string_field(json, "param");
  static constexpr std::string_view kOps[] = {
      "eq", "neq", "in", "notIn", "gt", "gte", "lt", "lte"};
  bool found_op = false;
  for (std::string_view op : kOps) {
    const auto it = json.find(std::string(op));
    if (it == json.end()) {
      continue;
    }
    if (found_op) {
      throw_field_error("enabledWhen", "must contain exactly one operator");
    }
    found_op = true;
    const bool parsed_kind = from_string(op, &condition.kind);
    (void)parsed_kind;
    if (condition.kind == EffectConditionKind::In ||
        condition.kind == EffectConditionKind::NotIn) {
      if (!it->is_array()) {
        throw_field_error(
            std::string("enabledWhen.") + std::string(op),
            "must be an array");
      }
      for (const auto& entry : *it) {
        condition.values.push_back(
            parse_condition_value(
                entry, std::string("enabledWhen.") + std::string(op)));
      }
    } else {
      condition.values.push_back(
          parse_condition_value(
              *it, std::string("enabledWhen.") + std::string(op)));
    }
  }
  if (!found_op) {
    throw_field_error("enabledWhen", "must contain an operator");
  }
}

void to_json(nlohmann::json& json, const EffectEnumChoice& choice) {
  json = nlohmann::json{
      {"label", choice.label},
      {"value", choice.value},
  };
}

void from_json(const nlohmann::json& json, EffectEnumChoice& choice) {
  if (!json.is_object()) {
    throw_field_error("choices[]", "must be an object");
  }
  choice.label = required_string_field(json, "label");
  choice.value = required_string_field(json, "value");
}

void to_json(nlohmann::json& json, const EffectParameter& parameter) {
  json = nlohmann::json::object();
  json["id"] = parameter.id;
  json["type"] = to_string(parameter.type);
  json["label"] = parameter.label;
  std::visit(
      [&](const auto& value) {
        if constexpr (std::is_same_v<std::decay_t<decltype(value)>, glm::vec2>) {
          json["default"] = nlohmann::json::array({value.x, value.y});
        } else if constexpr (std::is_same_v<
                                 std::decay_t<decltype(value)>, glm::vec4>) {
          json["default"] =
              nlohmann::json::array({value.x, value.y, value.z, value.w});
        } else {
          json["default"] = value;
        }
      },
      parameter.default_value);
  if (parameter.min.has_value()) {
    json["min"] = *parameter.min;
  }
  if (parameter.max.has_value()) {
    json["max"] = *parameter.max;
  }
  if (parameter.step.has_value()) {
    json["step"] = *parameter.step;
  }
  if (!parameter.choices.empty()) {
    json["choices"] = parameter.choices;
  }
  json["animatable"] = parameter.animatable;
  if (!parameter.uniform.empty()) {
    json["uniform"] = parameter.uniform;
  }
  if (parameter.enabled_when.has_value()) {
    json["enabledWhen"] = *parameter.enabled_when;
  }
}

void from_json(const nlohmann::json& json, EffectParameter& parameter) {
  if (!json.is_object()) {
    throw_field_error("parameter", "must be an object");
  }
  parameter.id = required_string_field(json, "id");
  parameter.label = required_string_field(json, "label");
  const std::string type_text = required_string_field(json, "type");
  if (!from_string(type_text, &parameter.type)) {
    throw_field_error("type", "is not supported");
  }
  parameter.animatable = optional_bool_field(json, "animatable", true);
  parameter.uniform = optional_string_field(json, "uniform").value_or("");
  parameter.min = optional_number_field(json, "min");
  parameter.max = optional_number_field(json, "max");
  parameter.step = optional_number_field(json, "step");

  if (parameter.type == EffectParameterType::Enum) {
    const auto it = json.find("choices");
    if (it == json.end() || !it->is_array()) {
      throw_field_error("choices", "must be an array for enum");
    }
    parameter.choices = it->get<std::vector<EffectEnumChoice>>();
  }
  if (const auto it = json.find("enabledWhen");
      it != json.end() && !it->is_null()) {
    parameter.enabled_when = it->get<EffectCondition>();
  }
  const auto default_it = json.find("default");
  if (default_it == json.end()) {
    throw_field_error("default", "is required");
  }
  parameter.default_value = parse_parameter_value(
      parameter.type, *default_it, "default", parameter.choices);
}

void to_json(nlohmann::json& json, const EffectParameterGroup& group) {
  json = nlohmann::json{
      {"label", group.label},
      {"parameters", group.parameters},
  };
  if (group.id.has_value()) {
    json["id"] = *group.id;
  }
}

void from_json(const nlohmann::json& json, EffectParameterGroup& group) {
  if (!json.is_object()) {
    throw_field_error("parameterGroup", "must be an object");
  }
  group.id = optional_string_field(json, "id");
  group.label = required_string_field(json, "label");
  const auto it = json.find("parameters");
  if (it == json.end() || !it->is_array()) {
    throw_field_error("parameters", "must be an array");
  }
  group.parameters = it->get<std::vector<EffectParameter>>();
}

void to_json(nlohmann::json& json, const EffectAsset& asset) {
  json = nlohmann::json{
      {"id", asset.id},
      {"type", asset.type},
      {"file", asset.file.generic_string()},
      {"colorSpace", asset.color_space},
      {"wrap", asset.wrap},
      {"filter", asset.filter},
      {"mipmaps", asset.mipmaps},
  };
}

void from_json(const nlohmann::json& json, EffectAsset& asset) {
  if (!json.is_object()) {
    throw_field_error("asset", "must be an object");
  }
  asset.id = required_string_field(json, "id");
  asset.type = optional_string_field(json, "type").value_or("texture2d");
  asset.file = required_string_field(json, "file");
  asset.color_space =
      optional_string_field(json, "colorSpace").value_or("linear");
  asset.wrap = optional_string_field(json, "wrap").value_or("clamp");
  asset.filter = optional_string_field(json, "filter").value_or("linear");
  asset.mipmaps = optional_bool_field(json, "mipmaps", false);
}

void to_json(nlohmann::json& json, const EffectMesh& mesh) {
  json = nlohmann::json{
      {"id", mesh.id},
      {"file", mesh.file.generic_string()},
  };
}

void from_json(const nlohmann::json& json, EffectMesh& mesh) {
  if (!json.is_object()) {
    throw_field_error("mesh", "must be an object");
  }
  mesh.id = required_string_field(json, "id");
  mesh.file = required_string_field(json, "file");
  mesh.positions.clear();
  mesh.uv0.clear();
  mesh.indices.clear();
}

void to_json(nlohmann::json& json, const EffectScratchBuffer& scratch) {
  json = nlohmann::json{
      {"id", scratch.id},
      {"format", to_string(scratch.format)},
      {"scale", scratch.scale},
      {"clear", scratch.clear},
  };
}

void from_json(const nlohmann::json& json, EffectScratchBuffer& scratch) {
  if (!json.is_object()) {
    throw_field_error("scratch", "must be an object");
  }
  scratch.id = required_string_field(json, "id");
  const std::string format_text =
      optional_string_field(json, "format").value_or("rgba16f");
  if (!from_string(format_text, &scratch.format)) {
    throw_field_error("format", "is not supported");
  }
  scratch.scale = optional_number_field(json, "scale").value_or(1.0f);
  scratch.clear = optional_string_field(json, "clear").value_or("transparent");
}

void to_json(nlohmann::json& json, const EffectProgram& program) {
  json = nlohmann::json{{"fragment", program.fragment.generic_string()}};
  if (program.vertex.has_value()) {
    json["vertex"] = program.vertex->generic_string();
  }
}

void from_json(const nlohmann::json& json, EffectProgram& program) {
  if (!json.is_object()) {
    throw_field_error("program", "must be an object");
  }
  if (const auto vertex = optional_string_field(json, "vertex");
      vertex.has_value()) {
    program.vertex = std::filesystem::path(*vertex);
  }
  program.fragment = required_string_field(json, "fragment");
}

void to_json(nlohmann::json& json, const EffectOperation& operation) {
  json = nlohmann::json::object();
  json["id"] = operation.id;
  json["op"] = operation.op;
  json["geometry"] = operation.geometry;
  json["samples"] = operation.samples;
  json["blend"] = operation.blend;
  json["clear"] = operation.clear;
  json["output"] = operation.output;
  if (operation.program.has_value()) {
    json["program"] = *operation.program;
  }
  if (operation.enabled_when.has_value()) {
    json["enabledWhen"] = *operation.enabled_when;
  }
  nlohmann::json geometry_settings = nlohmann::json::object();
  for (const auto& setting_entry : operation.geometry_settings) {
    write_setting_json_value(
        &geometry_settings,
        setting_entry.first,
        setting_entry.second);
  }
  if (!geometry_settings.empty()) {
    json["geometrySettings"] = std::move(geometry_settings);
  }
  nlohmann::json specialization = nlohmann::json::object();
  for (const auto& specialization_entry : operation.specialization) {
    std::visit(
        [&](const auto& value) {
          specialization[specialization_entry.first] = value;
        },
        specialization_entry.second);
  }
  if (!specialization.empty()) {
    json["specialization"] = std::move(specialization);
  }
  nlohmann::json settings = nlohmann::json::object();
  for (const auto& setting_entry : operation.settings) {
    write_setting_json_value(&settings, setting_entry.first, setting_entry.second);
  }
  if (!settings.empty()) {
    json["settings"] = std::move(settings);
  }
}

void from_json(const nlohmann::json& json, EffectOperation& operation) {
  if (!json.is_object()) {
    throw_field_error("operation", "must be an object");
  }
  operation.id = required_string_field(json, "id");
  operation.op = required_string_field(json, "op");
  operation.program = optional_string_field(json, "program");
  operation.enabled_when.reset();
  operation.geometry =
      optional_string_field(json, "geometry").value_or("builtin.fullscreen");
  operation.blend =
      optional_string_field(json, "blend").value_or("overwrite");
  operation.clear = optional_string_field(json, "clear").value_or("none");
  operation.output = required_string_field(json, "output");
  operation.geometry_settings.clear();
  operation.samples.clear();
  operation.specialization.clear();
  operation.settings.clear();

  if (const auto it = json.find("enabledWhen"); it != json.end() && !it->is_null()) {
    operation.enabled_when = it->get<EffectCondition>();
  }

  if (const auto it = json.find("geometrySettings"); it != json.end()) {
    if (!it->is_object()) {
      throw_field_error("geometrySettings", "must be an object");
    }
    for (const auto& setting_entry : it->items()) {
      operation.geometry_settings.emplace(
          setting_entry.key(),
          parse_setting_value(setting_entry.value(), "geometrySettings"));
    }
  }

  if (const auto it = json.find("samples"); it != json.end()) {
    if (!it->is_object()) {
      throw_field_error("samples", "must be an object");
    }
    for (const auto& sample_entry : it->items()) {
      if (!sample_entry.value().is_string()) {
        throw_field_error("samples", "values must be strings");
      }
      operation.samples.emplace(
          sample_entry.key(), sample_entry.value().get<std::string>());
    }
  }

  if (const auto it = json.find("specialization"); it != json.end()) {
    if (!it->is_object()) {
      throw_field_error("specialization", "must be an object");
    }
    for (const auto& specialization_entry : it->items()) {
      operation.specialization.emplace(
          specialization_entry.key(),
          parse_specialization_value(
              specialization_entry.value(),
              "specialization"));
    }
  }

  if (const auto it = json.find("settings"); it != json.end()) {
    if (!it->is_object()) {
      throw_field_error("settings", "must be an object");
    }
    for (const auto& setting_entry : it->items()) {
      operation.settings.emplace(
          setting_entry.key(),
          parse_setting_value(setting_entry.value(), "settings"));
    }
  }
}

void to_json(nlohmann::json& json, const EffectImplementation& implementation) {
  json = nlohmann::json{{"operations", implementation.operations}};
}

void from_json(
    const nlohmann::json& json,
    EffectImplementation& implementation) {
  if (!json.is_object()) {
    throw_field_error("implementation", "must be an object");
  }
  const auto it = json.find("operations");
  if (it == json.end() || !it->is_array()) {
    throw_field_error("implementation.operations", "must be an array");
  }
  implementation.operations = it->get<std::vector<EffectOperation>>();
}

void to_json(nlohmann::json& json, const EffectDiagnostic& diagnostic) {
  json = nlohmann::json{
      {"packagePath", diagnostic.package_path.generic_string()},
      {"effectId", diagnostic.effect_id},
      {"category", diagnostic.category},
      {"fieldPath", diagnostic.field_path},
      {"message", diagnostic.message},
  };
}

void from_json(const nlohmann::json& json, EffectDiagnostic& diagnostic) {
  if (!json.is_object()) {
    throw_field_error("diagnostic", "must be an object");
  }
  diagnostic.package_path = required_string_field(json, "packagePath");
  diagnostic.effect_id = required_string_field(json, "effectId");
  diagnostic.category = required_string_field(json, "category");
  diagnostic.field_path = required_string_field(json, "fieldPath");
  diagnostic.message = required_string_field(json, "message");
}

EffectPackage EffectPackage::from_json(const nlohmann::json& json) {
  if (!json.is_object()) {
    throw_field_error("effect.json", "must be a JSON object");
  }

  EffectPackage package;
  bool has_schema = false;
  bool has_id = false;
  bool has_version = false;
  bool has_name = false;
  bool has_parameter_groups = false;
  bool has_programs = false;
  bool has_implementation = false;

  for (const auto& entry : json.items()) {
    const std::string_view key(entry.key());
    if (key == "schemaVersion") {
      if (!entry.value().is_number_integer()) {
        throw_field_error("schemaVersion", "must be an integer");
      }
      package.schema_version = entry.value().get<std::int32_t>();
      has_schema = true;
      continue;
    }
    if (key == "id") {
      package.id = required_string_field(json, key);
      has_id = true;
      continue;
    }
    if (key == "version") {
      package.version = required_string_field(json, key);
      has_version = true;
      continue;
    }
    if (key == "name") {
      package.name = required_string_field(json, key);
      has_name = true;
      continue;
    }
    if (key == "description") {
      package.description = optional_string_field(json, key);
      continue;
    }
    if (key == "category") {
      package.category = optional_string_field(json, key);
      continue;
    }
    if (key == "tags") {
      if (!entry.value().is_array()) {
        throw_field_error("tags", "must be an array");
      }
      package.tags = entry.value().get<std::vector<std::string>>();
      continue;
    }
    if (key == "thumbnail") {
      package.thumbnail = required_string_field(json, key);
      continue;
    }
    if (key == "boundsExpansionPx") {
      if (!entry.value().is_number()) {
        throw_field_error("boundsExpansionPx", "must be a number");
      }
      package.bounds_expansion_px = entry.value().get<float>();
      continue;
    }
    if (key == "timeDependent") {
      if (!entry.value().is_boolean()) {
        throw_field_error("timeDependent", "must be a boolean");
      }
      package.time_dependent = entry.value().get<bool>();
      continue;
    }
    if (key == "parameterGroups") {
      if (!entry.value().is_array()) {
        throw_field_error("parameterGroups", "must be an array");
      }
      package.parameter_groups =
          entry.value().get<std::vector<EffectParameterGroup>>();
      has_parameter_groups = true;
      continue;
    }
    if (key == "assets") {
      if (!entry.value().is_array()) {
        throw_field_error("assets", "must be an array");
      }
      package.assets = entry.value().get<std::vector<EffectAsset>>();
      continue;
    }
    if (key == "meshes") {
      if (!entry.value().is_array()) {
        throw_field_error("meshes", "must be an array");
      }
      package.meshes = entry.value().get<std::vector<EffectMesh>>();
      continue;
    }
    if (key == "scratch") {
      if (!entry.value().is_array()) {
        throw_field_error("scratch", "must be an array");
      }
      package.scratch_buffers =
          entry.value().get<std::vector<EffectScratchBuffer>>();
      continue;
    }
    if (key == "programs") {
      if (!entry.value().is_object()) {
        throw_field_error("programs", "must be an object");
      }
      package.programs.clear();
      for (const auto& program_entry : entry.value().items()) {
        package.programs.emplace(
            program_entry.key(), program_entry.value().get<EffectProgram>());
      }
      has_programs = true;
      continue;
    }
    if (key == "implementation") {
      package.implementation = entry.value().get<EffectImplementation>();
      has_implementation = true;
      continue;
    }
  }

  if (!has_schema) {
    throw_field_error("schemaVersion", "is required");
  }
  if (!has_id) {
    throw_field_error("id", "is required");
  }
  if (!has_version) {
    throw_field_error("version", "is required");
  }
  if (!has_name) {
    throw_field_error("name", "is required");
  }
  if (!has_parameter_groups) {
    throw_field_error("parameterGroups", "is required");
  }
  if (!has_programs) {
    throw_field_error("programs", "is required");
  }
  if (!has_implementation) {
    throw_field_error("implementation", "is required");
  }
  return package;
}

void to_json(nlohmann::json& json, const EffectPackage& package) {
  json = nlohmann::json{
      {"schemaVersion", package.schema_version},
      {"id", package.id},
      {"version", package.version},
      {"name", package.name},
      {"boundsExpansionPx", package.bounds_expansion_px},
      {"timeDependent", package.time_dependent},
      {"parameterGroups", package.parameter_groups},
      {"assets", package.assets},
      {"meshes", package.meshes},
      {"scratch", package.scratch_buffers},
      {"programs", package.programs},
      {"implementation", package.implementation},
  };
  if (package.description.has_value()) {
    json["description"] = *package.description;
  }
  if (package.category.has_value()) {
    json["category"] = *package.category;
  }
  if (!package.tags.empty()) {
    json["tags"] = package.tags;
  }
  if (!package.thumbnail.empty()) {
    json["thumbnail"] = package.thumbnail.generic_string();
  }
}

void from_json(const nlohmann::json& json, EffectPackage& package) {
  package = EffectPackage::from_json(json);
}

}  // namespace AnimationAPP
