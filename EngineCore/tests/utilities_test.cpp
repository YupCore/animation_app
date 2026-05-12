#include "utils/utilities.h"

#include <gtest/gtest.h>

TEST(UtilitiesTest, PackRotationWrapsAnglesInsteadOfClamping)
{
    constexpr float pi = 3.14159265f;
    constexpr float halfPi = 1.57079632f;

    EXPECT_EQ(
        AnimationAPP::Utilities::packRotation(pi + halfPi),
        AnimationAPP::Utilities::packRotation(-halfPi));

    EXPECT_EQ(
        AnimationAPP::Utilities::packRotation(0.25f + 2.0f * pi),
        AnimationAPP::Utilities::packRotation(0.25f));
}
