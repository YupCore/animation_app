#include "project/effect_instance_utils.h"

#include <gtest/gtest.h>

namespace {

AnimationAPP::EffectPackage make_test_package() {
  AnimationAPP::EffectPackage package;
  package.id = "app.effects.test";
  package.version = "1.0.0";

  AnimationAPP::EffectParameter enabled;
  enabled.id = "enabled";
  enabled.type = AnimationAPP::EffectParameterType::Bool;
  enabled.label = "Enabled";
  enabled.default_value = true;

  AnimationAPP::EffectParameter taps;
  taps.id = "taps";
  taps.type = AnimationAPP::EffectParameterType::Int;
  taps.label = "Taps";
  taps.default_value = std::int32_t{8};

  AnimationAPP::EffectParameter mode;
  mode.id = "mode";
  mode.type = AnimationAPP::EffectParameterType::Enum;
  mode.label = "Mode";
  mode.choices = {
      {"Soft", "soft"},
      {"Hard", "hard"},
  };
  mode.default_value = AnimationAPP::EffectEnumValue{1};

  AnimationAPP::EffectParameterGroup group;
  group.label = "Main";
  group.parameters = {enabled, taps, mode};
  package.parameter_groups = {group};
  return package;
}

}  // namespace

TEST(EffectInstanceUtilsTest, OperationConditionUsesResolvedParameters) {
  const AnimationAPP::EffectPackage package = make_test_package();
  AnimationAPP::Effect effect =
      AnimationAPP::instantiate_effect_from_package(package);
  effect.parameters["enabled"] = false;

  AnimationAPP::EffectOperation operation;
  operation.id = "conditional";
  operation.enabled_when = AnimationAPP::EffectCondition{
      AnimationAPP::EffectConditionKind::Eq,
      "enabled",
      {AnimationAPP::EffectConditionValue{true}},
      {},
  };

  EXPECT_FALSE(AnimationAPP::effect_operation_is_enabled(package, effect, operation));
  effect.parameters["enabled"] = true;
  EXPECT_TRUE(AnimationAPP::effect_operation_is_enabled(package, effect, operation));
}

TEST(EffectInstanceUtilsTest, SpecializationResolutionFormatsScalarAndEnumValues) {
  const AnimationAPP::EffectPackage package = make_test_package();
  AnimationAPP::Effect effect =
      AnimationAPP::instantiate_effect_from_package(package);
  effect.parameters["taps"] = std::int32_t{12};
  effect.parameters["mode"] = AnimationAPP::EffectEnumValue{0};

  const std::optional<std::string> taps =
      AnimationAPP::resolve_effect_specialization_value(
          package,
          effect,
          AnimationAPP::EffectSpecializationValue{
              AnimationAPP::EffectParameterReference{"taps"}});
  const std::optional<std::string> mode =
      AnimationAPP::resolve_effect_specialization_value(
          package,
          effect,
          AnimationAPP::EffectSpecializationValue{
              AnimationAPP::EffectParameterReference{"mode"}});

  ASSERT_TRUE(taps.has_value());
  ASSERT_TRUE(mode.has_value());
  EXPECT_EQ(*taps, "12");
  EXPECT_EQ(*mode, "0");
}
