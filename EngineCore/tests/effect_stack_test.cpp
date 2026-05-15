#include "project/effect.h"

#include <gtest/gtest.h>

TEST(EffectStackTest, RevisionIncrementsOnMutations) {
  AnimationAPP::EffectStack stack;
  EXPECT_EQ(stack.revision, 0u);

  AnimationAPP::Effect effect;
  const std::size_t index = stack.add(effect);
  EXPECT_EQ(index, 0u);
  EXPECT_EQ(stack.revision, 1u);

  EXPECT_TRUE(stack.set_enabled(index, false));
  EXPECT_EQ(stack.revision, 2u);
  EXPECT_TRUE(stack.set_enabled(index, false));
  EXPECT_EQ(stack.revision, 2u);

  EXPECT_TRUE(stack.set_params(index, 1.0f, 1.0f, 1.0f, 1.0f));
  EXPECT_EQ(stack.revision, 2u);
  EXPECT_TRUE(stack.set_params(index, 0.5f, 1.0f, 1.0f, 1.0f));
  EXPECT_EQ(stack.revision, 3u);

  EXPECT_TRUE(stack.remove(index));
  EXPECT_EQ(stack.revision, 4u);
}

TEST(EffectStackTest, HasEnabledEffectsTracksEnabledState) {
  AnimationAPP::EffectStack stack;
  EXPECT_FALSE(stack.has_enabled_effects());

  AnimationAPP::Effect disabled_effect;
  disabled_effect.enabled = false;
  stack.add(disabled_effect);
  EXPECT_FALSE(stack.has_enabled_effects());

  AnimationAPP::Effect enabled_effect;
  enabled_effect.enabled = true;
  stack.add(enabled_effect);
  EXPECT_TRUE(stack.has_enabled_effects());
}
