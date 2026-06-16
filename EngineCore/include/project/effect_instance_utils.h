#pragma once

#include "project/effect.h"

#include <optional>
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
  effect.time_dependent = package.time_dependent;
  effect.samples_previous = effect_package_uses_previous_frame(package);
  effect.parameters = make_default_effect_parameter_map(package);
  for (const auto& entry : overrides) {
    effect.parameters[entry.first] = entry.second;
  }
  return effect;
}

}  // namespace AnimationAPP
