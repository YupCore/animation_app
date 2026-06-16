#pragma once

#include "common/numeric_utils.h"
#include "project/effect_package.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

using EffectParameterMap = std::map<std::string, EffectParameterValue, std::less<>>;

inline bool operator==(const EffectEnumValue& lhs, const EffectEnumValue& rhs) {
  return lhs.value == rhs.value;
}

inline bool operator==(const EffectPercentValue& lhs, const EffectPercentValue& rhs) {
  return lhs.value == rhs.value;
}

[[nodiscard]] inline nlohmann::json serialize_effect_parameter_value(
    const EffectParameterValue& value) {
  nlohmann::json json;
  std::visit(
      [&json](const auto& typed_value) {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          json = {{"type", "bool"}, {"value", typed_value}};
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          json = {{"type", "int"}, {"value", typed_value}};
        } else if constexpr (std::is_same_v<T, float>) {
          json = {{"type", "float"}, {"value", typed_value}};
        } else if constexpr (std::is_same_v<T, std::string>) {
          json = {{"type", "string"}, {"value", typed_value}};
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          json = {{"type", "vec2"},
                  {"value", nlohmann::json::array({typed_value.x, typed_value.y})}};
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          json = {{"type", "vec4"},
                  {"value",
                   nlohmann::json::array(
                       {typed_value.x, typed_value.y, typed_value.z, typed_value.w})}};
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          json = {{"type", "enum"}, {"value", typed_value.value}};
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          json = {{"type", "percent"}, {"value", typed_value.value}};
        }
      },
      value);
  return json;
}

[[nodiscard]] inline bool deserialize_effect_parameter_value(
    const nlohmann::json& json,
    EffectParameterValue* out_value) {
  if (out_value == nullptr || !json.is_object()) {
    return false;
  }
  const auto type_it = json.find("type");
  const auto value_it = json.find("value");
  if (type_it == json.end() || value_it == json.end() || !type_it->is_string()) {
    return false;
  }

  const std::string type = type_it->get<std::string>();
  if (type == "bool" && value_it->is_boolean()) {
    *out_value = value_it->get<bool>();
    return true;
  }
  if (type == "int" && value_it->is_number_integer()) {
    *out_value = value_it->get<std::int32_t>();
    return true;
  }
  if (type == "float" && value_it->is_number()) {
    *out_value = value_it->get<float>();
    return true;
  }
  if (type == "string" && value_it->is_string()) {
    *out_value = value_it->get<std::string>();
    return true;
  }
  if (type == "vec2" && value_it->is_array() && value_it->size() == 2u) {
    *out_value = glm::vec2(
        (*value_it)[0].get<float>(),
        (*value_it)[1].get<float>());
    return true;
  }
  if (type == "vec4" && value_it->is_array() && value_it->size() == 4u) {
    *out_value = glm::vec4(
        (*value_it)[0].get<float>(),
        (*value_it)[1].get<float>(),
        (*value_it)[2].get<float>(),
        (*value_it)[3].get<float>());
    return true;
  }
  if (type == "enum" && value_it->is_number_integer()) {
    *out_value = EffectEnumValue{value_it->get<std::int32_t>()};
    return true;
  }
  if (type == "percent" && value_it->is_number()) {
    *out_value = EffectPercentValue{value_it->get<float>()};
    return true;
  }
  return false;
}

[[nodiscard]] inline bool effect_parameter_values_equal(
    const EffectParameterValue& lhs,
    const EffectParameterValue& rhs) {
  return serialize_effect_parameter_value(lhs) == serialize_effect_parameter_value(rhs);
}

[[nodiscard]] inline std::uint64_t hash_effect_parameter_value(
    const EffectParameterValue& value) {
  std::uint64_t hash = kHashSeed64;
  hash = hash_combine(hash, static_cast<std::uint64_t>(value.index()));
  std::visit(
      [&hash](const auto& typed_value) {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          hash = hash_combine(hash, typed_value ? 1u : 0u);
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          hash = hash_combine(hash, static_cast<std::uint64_t>(typed_value));
        } else if constexpr (std::is_same_v<T, float>) {
          hash = hash_combine(hash, float_bits(typed_value));
        } else if constexpr (std::is_same_v<T, std::string>) {
          hash = hash_combine_string(hash, typed_value);
        } else if constexpr (std::is_same_v<T, glm::vec2>) {
          hash = hash_combine(hash, float_bits(typed_value.x));
          hash = hash_combine(hash, float_bits(typed_value.y));
        } else if constexpr (std::is_same_v<T, glm::vec4>) {
          hash = hash_combine(hash, float_bits(typed_value.x));
          hash = hash_combine(hash, float_bits(typed_value.y));
          hash = hash_combine(hash, float_bits(typed_value.z));
          hash = hash_combine(hash, float_bits(typed_value.w));
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          hash = hash_combine(hash, static_cast<std::uint64_t>(typed_value.value));
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          hash = hash_combine(hash, float_bits(typed_value.value));
        }
      },
      value);
  return hash;
}

[[nodiscard]] inline std::optional<float> effect_parameter_scalar_value(
    const EffectParameterValue& value) {
  return std::visit(
      [](const auto& typed_value) -> std::optional<float> {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          return typed_value ? 1.0f : 0.0f;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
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

inline bool set_effect_parameter_scalar_value(
    EffectParameterValue* value,
    float scalar) {
  if (value == nullptr) {
    return false;
  }
  return std::visit(
      [scalar](auto& typed_value) {
        using T = std::decay_t<decltype(typed_value)>;
        if constexpr (std::is_same_v<T, bool>) {
          typed_value = scalar >= 0.5f;
          return true;
        } else if constexpr (std::is_same_v<T, std::int32_t>) {
          typed_value = static_cast<std::int32_t>(scalar);
          return true;
        } else if constexpr (std::is_same_v<T, float>) {
          typed_value = scalar;
          return true;
        } else if constexpr (std::is_same_v<T, EffectEnumValue>) {
          typed_value.value = static_cast<std::int32_t>(scalar);
          return true;
        } else if constexpr (std::is_same_v<T, EffectPercentValue>) {
          typed_value.value = scalar;
          return true;
        } else {
          return false;
        }
      },
      *value);
}

[[nodiscard]] inline bool effect_parameter_maps_equal(
    const EffectParameterMap& lhs,
    const EffectParameterMap& rhs) {
  if (lhs.size() != rhs.size()) {
    return false;
  }
  auto left = lhs.begin();
  auto right = rhs.begin();
  for (; left != lhs.end() && right != rhs.end(); ++left, ++right) {
    if (left->first != right->first ||
        !effect_parameter_values_equal(left->second, right->second)) {
      return false;
    }
  }
  return true;
}

struct Effect {
  friend zpp::serializer::access;

  std::uint64_t instance_id = 0u;
  std::string effect_id;
  std::string version;
  std::string package_hash;
  bool enabled = true;
  EffectParameterMap parameters;
  bool time_dependent = false;
  bool samples_previous = false;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::string parameters_json;
    if constexpr (std::is_const_v<std::remove_reference_t<Self>>) {
      nlohmann::json parameter_object = nlohmann::json::object();
      for (const auto& entry : self.parameters) {
        parameter_object[entry.first] =
            serialize_effect_parameter_value(entry.second);
      }
      parameters_json = parameter_object.dump();
    }

    std::uint8_t enabled = self.enabled ? 1u : 0u;
    std::uint8_t time_dependent = self.time_dependent ? 1u : 0u;
    std::uint8_t samples_previous = self.samples_previous ? 1u : 0u;
    archive(self.instance_id,
            self.effect_id,
            self.version,
            self.package_hash,
            enabled,
            parameters_json,
            time_dependent,
            samples_previous);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.enabled = enabled != 0u;
      self.time_dependent = time_dependent != 0u;
      self.samples_previous = samples_previous != 0u;
      self.parameters.clear();
      if (!parameters_json.empty()) {
        const nlohmann::json parameter_object =
            nlohmann::json::parse(parameters_json, nullptr, false);
        if (parameter_object.is_object()) {
          for (auto it = parameter_object.begin();
               it != parameter_object.end();
               ++it) {
            EffectParameterValue value;
            if (deserialize_effect_parameter_value(it.value(), &value)) {
              self.parameters.emplace(it.key(), std::move(value));
            }
          }
        }
      }
    }
  }
};

struct EffectStack {
  friend zpp::serializer::access;

  std::vector<Effect> effects;
  std::uint64_t revision = 0u;

  std::size_t add(const Effect& effect) {
    effects.push_back(effect);
    ++revision;
    return effects.size() - 1u;
  }

  bool remove(std::size_t index) {
    if (index >= effects.size()) {
      return false;
    }
    effects.erase(effects.begin() + static_cast<std::ptrdiff_t>(index));
    ++revision;
    return true;
  }

  bool reorder(std::size_t index, std::size_t to_index) {
    if (index >= effects.size() || to_index >= effects.size()) {
      return false;
    }
    if (index == to_index) {
      return true;
    }
    Effect moved = std::move(effects[index]);
    effects.erase(effects.begin() + static_cast<std::ptrdiff_t>(index));
    effects.insert(effects.begin() + static_cast<std::ptrdiff_t>(to_index),
                   std::move(moved));
    ++revision;
    return true;
  }

  bool set_enabled(std::size_t index, bool enabled) {
    if (index >= effects.size()) {
      return false;
    }
    if (effects[index].enabled == enabled) {
      return true;
    }
    effects[index].enabled = enabled;
    ++revision;
    return true;
  }

  bool set_params(std::size_t index, const EffectParameterMap& parameters) {
    if (index >= effects.size()) {
      return false;
    }
    Effect& effect = effects[index];
    if (effect_parameter_maps_equal(effect.parameters, parameters)) {
      return true;
    }
    effect.parameters = parameters;
    ++revision;
    return true;
  }

  std::size_t find_index_by_instance_id(std::uint64_t instance_id) const {
    if (instance_id == 0u) {
      return effects.size();
    }
    for (std::size_t index = 0u; index < effects.size(); ++index) {
      if (effects[index].instance_id == instance_id) {
        return index;
      }
    }
    return effects.size();
  }

  const Effect* find_by_instance_id(std::uint64_t instance_id) const {
    const std::size_t index = find_index_by_instance_id(instance_id);
    return index < effects.size() ? &effects[index] : nullptr;
  }

  Effect* find_by_instance_id(std::uint64_t instance_id) {
    const std::size_t index = find_index_by_instance_id(instance_id);
    return index < effects.size() ? &effects[index] : nullptr;
  }

  bool has_enabled_effects() const {
    return std::any_of(
        effects.begin(),
        effects.end(),
        [](const Effect& effect) { return effect.enabled; });
  }

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    archive(self.effects, self.revision);
  }
};

}  // namespace AnimationAPP
