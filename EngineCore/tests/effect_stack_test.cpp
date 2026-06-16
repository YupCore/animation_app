#include "project/effect.h"

#include <gtest/gtest.h>

TEST(EffectStackTest, RevisionIncrementsOnMutations) {
  AnimationAPP::EffectStack stack;
  EXPECT_EQ(stack.revision, 0u);

  AnimationAPP::Effect effect;
  effect.effect_id = "app.effects.test";
  effect.parameters.emplace("amount", 1.0f);
  effect.parameter_slots = {"amount"};
  const std::size_t index = stack.add(effect);
  EXPECT_EQ(index, 0u);
  EXPECT_EQ(stack.revision, 1u);

  EXPECT_TRUE(stack.set_enabled(index, false));
  EXPECT_EQ(stack.revision, 2u);
  EXPECT_TRUE(stack.set_enabled(index, false));
  EXPECT_EQ(stack.revision, 2u);

  AnimationAPP::EffectParameterMap same_parameters = {
      {"amount", 1.0f},
  };
  EXPECT_TRUE(stack.set_params(index, same_parameters));
  EXPECT_EQ(stack.revision, 2u);
  AnimationAPP::EffectParameterMap changed_parameters = {
      {"amount", 0.5f},
  };
  EXPECT_TRUE(stack.set_params(index, changed_parameters));
  EXPECT_EQ(stack.revision, 3u);

  EXPECT_TRUE(stack.remove(index));
  EXPECT_EQ(stack.revision, 4u);
}

TEST(EffectStackTest, HasEnabledEffectsTracksEnabledState) {
  AnimationAPP::EffectStack stack;
  EXPECT_FALSE(stack.has_enabled_effects());

  AnimationAPP::Effect disabled_effect;
  disabled_effect.effect_id = "app.effects.test";
  disabled_effect.enabled = false;
  stack.add(disabled_effect);
  EXPECT_FALSE(stack.has_enabled_effects());

  AnimationAPP::Effect enabled_effect;
  enabled_effect.effect_id = "app.effects.test";
  enabled_effect.enabled = true;
  stack.add(enabled_effect);
  EXPECT_TRUE(stack.has_enabled_effects());
}
