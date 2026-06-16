#include "project/effect.h"

#include <gtest/gtest.h>

TEST(EffectStackTest, RevisionIncrementsOnMutations) {
  AnimationAPP::EffectStack stack;
  EXPECT_EQ(stack.revision, 0u);

  AnimationAPP::Effect effect;
  effect.instance_id = 1u;
  effect.effect_id = "app.effects.test";
  effect.parameters.emplace("amount", 1.0f);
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
  disabled_effect.instance_id = 1u;
  disabled_effect.effect_id = "app.effects.test";
  disabled_effect.enabled = false;
  stack.add(disabled_effect);
  EXPECT_FALSE(stack.has_enabled_effects());

  AnimationAPP::Effect enabled_effect;
  enabled_effect.instance_id = 2u;
  enabled_effect.effect_id = "app.effects.test";
  enabled_effect.enabled = true;
  stack.add(enabled_effect);
  EXPECT_TRUE(stack.has_enabled_effects());
}

TEST(EffectStackTest, StableInstanceIdsSurviveReorderAndMutation) {
  AnimationAPP::EffectStack stack;

  AnimationAPP::Effect first_effect;
  first_effect.instance_id = 11u;
  first_effect.effect_id = "app.effects.first";
  first_effect.parameters.emplace("amount", 1.0f);
  stack.add(first_effect);

  AnimationAPP::Effect second_effect;
  second_effect.instance_id = 22u;
  second_effect.effect_id = "app.effects.second";
  second_effect.parameters.emplace("amount", 2.0f);
  stack.add(second_effect);

  ASSERT_TRUE(stack.reorder(0u, 1u));
  ASSERT_EQ(stack.effects.size(), 2u);
  EXPECT_EQ(stack.effects[0].instance_id, 22u);
  EXPECT_EQ(stack.effects[1].instance_id, 11u);
  EXPECT_EQ(stack.find_index_by_instance_id(22u), 0u);
  EXPECT_EQ(stack.find_index_by_instance_id(11u), 1u);

  const AnimationAPP::Effect* reordered = stack.find_by_instance_id(22u);
  ASSERT_NE(reordered, nullptr);
  EXPECT_EQ(reordered->effect_id, "app.effects.second");

  AnimationAPP::EffectParameterMap updated_parameters = {
      {"amount", 3.0f},
  };
  ASSERT_TRUE(stack.set_params(0u, updated_parameters));
  EXPECT_EQ(stack.effects[0].instance_id, 22u);
  EXPECT_EQ(stack.effects[0].parameters, updated_parameters);

  ASSERT_TRUE(stack.set_enabled(0u, false));
  EXPECT_EQ(stack.effects[0].instance_id, 22u);
  EXPECT_FALSE(stack.effects[0].enabled);
}
