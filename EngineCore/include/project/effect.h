#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace zpp::serializer {
class access;
}

namespace AnimationAPP {

enum class EffectType : std::uint8_t {
  kColorMultiply = 0u,
  kFastBlur = 1u,
};

struct Effect {
  friend zpp::serializer::access;

  EffectType type = EffectType::kColorMultiply;
  bool enabled = true;
  float param0 = 1.0f;
  float param1 = 1.0f;
  float param2 = 1.0f;
  float param3 = 1.0f;

  template <typename Archive, typename Self>
  static void serialize(Archive& archive, Self& self) {
    std::uint8_t type = static_cast<std::uint8_t>(self.type);
    std::uint8_t enabled = self.enabled ? 1u : 0u;
    archive(
        type,
        enabled,
        self.param0,
        self.param1,
        self.param2,
        self.param3);
    if constexpr (!std::is_const_v<std::remove_reference_t<Self>>) {
      self.type = static_cast<EffectType>(type);
      self.enabled = enabled != 0u;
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

  bool set_params(
      std::size_t index,
      float param0,
      float param1,
      float param2,
      float param3) {
    if (index >= effects.size()) {
      return false;
    }
    Effect& effect = effects[index];
    if (effect.param0 == param0 &&
        effect.param1 == param1 &&
        effect.param2 == param2 &&
        effect.param3 == param3) {
      return true;
    }
    effect.param0 = param0;
    effect.param1 = param1;
    effect.param2 = param2;
    effect.param3 = param3;
    ++revision;
    return true;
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
