#pragma once

#include "project/effect.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string_view>

namespace AnimationAPP {

[[nodiscard]] inline bool effect_package_uses_previous_frame(
    const EffectPackage& package) {
  for (const EffectOperation& operation : package.implementation.operations) {
    for (const auto& sample : operation.samples) {
      if (sample.second == "previous") {
        return true;
      }
    }
  }
  return false;
}

[[nodiscard]] inline const EffectParameter* find_effect_parameter(
    const EffectPackage& package,
    std::string_view parameter_id) {
  for (const EffectParameterGroup& group : package.parameter_groups) {
    for (const EffectParameter& parameter : group.parameters) {
      if (parameter.id == parameter_id) {
        return &parameter;
      }
    }
  }
  return nullptr;
}

[[nodiscard]] inline const EffectParameterValue* resolve_effect_parameter_value(
    const EffectPackage& package,
    const Effect& effect,
    std::string_view parameter_id) {
  const auto effect_value_it = effect.parameters.find(std::string(parameter_id));
  if (effect_value_it != effect.parameters.end()) {
    return &effect_value_it->second;
  }
  const EffectParameter* parameter = find_effect_parameter(package, parameter_id);
  if (parameter == nullptr) {
    return nullptr;
  }
  return &parameter->default_value;
}

[[nodiscard]] inline std::optional<float> effect_condition_numeric_value(
    const EffectParameterValue& value) {
  return std::visit(
      [](const auto& typed_value) -> std::optional<float> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, std::int32_t>) {
          return static_cast<float>(typed_value);
        } else if constexpr (std::is_same_v<T, float>) {
          return typed_value;
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          return static_cast<float>(typed_value.value);
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          return typed_value.value;
        } else {
          return std::nullopt;
        }
      },
      value);
}

[[nodiscard]] inline bool effect_condition_value_equals_parameter(
    const EffectParameter& parameter,
    const EffectParameterValue& parameter_value,
    const EffectConditionValue& condition_value) {
  switch (parameter.type) {
    case EffectParameterType::Bool:
      return std::holds_alternative<bool>(parameter_value) &&
             std::holds_alternative<bool>(condition_value) &&
             std::get<bool>(parameter_value) == std::get<bool>(condition_value);
    case EffectParameterType::Enum:
      if (!std::holds_alternative<EffectEnumValue>(parameter_value) ||
          !std::holds_alternative<std::string>(condition_value)) {
        return false;
      }
      if (const std::int32_t enum_index = std::get<EffectEnumValue>(parameter_value).value;
          enum_index >= 0 &&
          enum_index < static_cast<std::int32_t>(parameter.choices.size())) {
        return parameter.choices[static_cast<std::size_t>(enum_index)].value ==
               std::get<std::string>(condition_value);
      }
      return false;
    case EffectParameterType::Int:
    case EffectParameterType::Float:
    case EffectParameterType::Angle:
    case EffectParameterType::Percent: {
      const std::optional<float> lhs = effect_condition_numeric_value(parameter_value);
      const std::optional<float> rhs = std::visit(
          [](const auto& typed_value) -> std::optional<float> {
            using T = std::decay_t<decltype(typed_value)>;
            if constexpr (std::is_same_v<T, std::int32_t>) {
              return static_cast<float>(typed_value);
            } else if constexpr (std::is_same_v<T, float>) {
              return typed_value;
            } else {
              return std::nullopt;
            }
          },
          condition_value);
      return lhs.has_value() && rhs.has_value() &&
             std::abs(*lhs - *rhs) <= 1.0e-6f;
    }
    case EffectParameterType::Color:
    case EffectParameterType::Vec2:
      return false;
  }
  return false;
}

[[nodiscard]] inline bool evaluate_effect_condition(
    const EffectPackage& package,
    const Effect& effect,
    const EffectCondition& condition) {
  if (condition.kind == EffectConditionKind::All) {
    for (const EffectCondition& child : condition.children) {
      if (!evaluate_effect_condition(package, effect, child)) {
        return false;
      }
    }
    return true;
  }
  if (condition.kind == EffectConditionKind::Any) {
    for (const EffectCondition& child : condition.children) {
      if (evaluate_effect_condition(package, effect, child)) {
        return true;
      }
    }
    return false;
  }

  const EffectParameter* parameter = find_effect_parameter(package, condition.param_id);
  const EffectParameterValue* parameter_value =
      resolve_effect_parameter_value(package, effect, condition.param_id);
  if (parameter == nullptr || parameter_value == nullptr) {
    return false;
  }

  if (condition.kind == EffectConditionKind::Eq ||
      condition.kind == EffectConditionKind::Neq ||
      condition.kind == EffectConditionKind::In ||
      condition.kind == EffectConditionKind::NotIn) {
    bool matched = false;
    for (const EffectConditionValue& value : condition.values) {
      if (effect_condition_value_equals_parameter(*parameter, *parameter_value, value)) {
        matched = true;
        break;
      }
    }
    return condition.kind == EffectConditionKind::Eq ||
                   condition.kind == EffectConditionKind::In
               ? matched
               : !matched;
  }

  const std::optional<float> lhs = effect_condition_numeric_value(*parameter_value);
  const std::optional<float> rhs = condition.values.empty()
                                       ? std::nullopt
                                       : std::visit(
                                             [](const auto& typed_value)
                                                 -> std::optional<float> {
                                               using T =
                                                   std::decay_t<decltype(typed_value)>;
                                               if constexpr (std::is_same_v<T, std::int32_t>) {
                                                 return static_cast<float>(typed_value);
                                               } else if constexpr (std::is_same_v<T, float>) {
                                                 return typed_value;
                                               } else {
                                                 return std::nullopt;
                                               }
                                             },
                                             condition.values.front());
  if (!lhs.has_value() || !rhs.has_value()) {
    return false;
  }
  switch (condition.kind) {
    case EffectConditionKind::Gt:
      return *lhs > *rhs;
    case EffectConditionKind::Gte:
      return *lhs >= *rhs;
    case EffectConditionKind::Lt:
      return *lhs < *rhs;
    case EffectConditionKind::Lte:
      return *lhs <= *rhs;
    case EffectConditionKind::Eq:
    case EffectConditionKind::Neq:
    case EffectConditionKind::In:
    case EffectConditionKind::NotIn:
    case EffectConditionKind::All:
    case EffectConditionKind::Any:
      break;
  }
  return false;
}

[[nodiscard]] inline bool effect_operation_is_enabled(
    const EffectPackage& package,
    const Effect& effect,
    const EffectOperation& operation) {
  return !operation.enabled_when.has_value() ||
         evaluate_effect_condition(package, effect, *operation.enabled_when);
}

[[nodiscard]] inline std::optional<std::string> resolve_effect_specialization_value(
    const EffectPackage& package,
    const Effect& effect,
    const EffectSpecializationValue& value) {
  const auto format_float = [](float scalar) {
    std::ostringstream stream;
    stream << std::setprecision(std::numeric_limits<float>::max_digits10)
           << scalar;
    const std::string formatted = stream.str();
    return formatted.find_first_of(".eE") == std::string::npos
               ? formatted + ".0"
               : formatted;
  };
  return std::visit(
      [&](const auto& typed_value) -> std::optional<std::string> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          return typed_value ? std::string("1") : std::string("0");
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          return std::to_string(typed_value);
        } else if constexpr (std::is_same_v<T, float>) {
          return format_float(typed_value);
        } else if constexpr (std::is_same_v<T, EffectParameterReference>) {
          const EffectParameterValue* parameter_value =
              resolve_effect_parameter_value(package, effect, typed_value.parameter_id);
          if (parameter_value == nullptr) {
            return std::nullopt;
          }
          return std::visit(
              [&](const auto& resolved_value) -> std::optional<std::string> {
                using R = std::decay_t<decltype(resolved_value)>;
                if constexpr (std::is_same_v<R, bool>) {
                  return resolved_value ? std::string("1") : std::string("0");
                } else if constexpr (std::is_same_v<R, std::int32_t>) {
                  return std::to_string(resolved_value);
                } else if constexpr (std::is_same_v<R, float>) {
                  return format_float(resolved_value);
                } else if constexpr (std::is_same_v<R, EffectEnumValue>) {
                  return std::to_string(resolved_value.value);
                } else if constexpr (std::is_same_v<R, EffectPercentValue>) {
                  return format_float(resolved_value.value);
                } else {
                  return std::nullopt;
                }
              },
              *parameter_value);
        } else {
          return std::nullopt;
        }
      },
      value);
}

[[nodiscard]] inline EffectParameterMap make_default_effect_parameter_map(
    const EffectPackage& package) {
  EffectParameterMap parameters;
  for (const EffectParameterGroup& group : package.parameter_groups) {
    for (const EffectParameter& parameter : group.parameters) {
      parameters.emplace(parameter.id, parameter.default_value);
    }
  }
  return parameters;
}

[[nodiscard]] inline Effect instantiate_effect_from_package(
    const EffectPackage& package,
    const EffectParameterMap& overrides = {},
    bool enabled = true,
    const std::optional<std::string>& version_override = std::nullopt) {
  Effect effect;
  effect.effect_id = package.id;
  effect.version = version_override.has_value() ? *version_override : package.version;
  effect.package_hash = package.last_known_package_hash;
  effect.enabled = enabled;
  effect.parameters = make_default_effect_parameter_map(package);
  for (const auto& entry : overrides) {
    effect.parameters[entry.first] = entry.second;
  }
  return effect;
}

}  // namespace AnimationAPP
