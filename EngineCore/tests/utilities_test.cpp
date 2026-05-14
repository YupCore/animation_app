#include "utils/utilities.h"
#include "core/constants.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <glm.hpp>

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

TEST(UtilitiesTest, PrefDirLivesUnderAnimationAppAndKeepsTrailingSeparator)
{
    namespace fs = std::filesystem;

    const std::string previousAssets = AnimationAPP::Utilities::getAssetsBasePath();
    const std::string previousDocs = AnimationAPP::Utilities::getDocsBasePath();
    const fs::path root = fs::temp_directory_path() / "animation_app_pref_dir_test";
    fs::remove_all(root);

    AnimationAPP::Utilities::setBasePaths(previousAssets, root.string());

    std::string expected = (root / "AnimationAPP" / "brushes").string();
    std::replace(expected.begin(), expected.end(), '\\', '/');
    expected += '/';

    const std::string actual = AnimationAPP::Utilities::getPrefDir("brushes/");

    EXPECT_EQ(actual, expected);
    EXPECT_TRUE(fs::exists(root / "AnimationAPP" / "brushes"));

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}

TEST(UtilitiesTest, PackRgba8AndStampLayoutStayStable)
{
    const uint32_t packed = AnimationAPP::Utilities::packRgba8(1.0f, 0.5f, 0.0f, 0.25f);
    EXPECT_EQ((packed >> 24) & 0xFFu, 255u);
    EXPECT_EQ((packed >> 16) & 0xFFu, 128u);
    EXPECT_EQ((packed >> 8) & 0xFFu, 0u);
    EXPECT_EQ(packed & 0xFFu, 64u);

    std::vector<uint32_t> stamp;
    AnimationAPP::Utilities::pushPackedStamp(
        stamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        glm::vec4(0.1f, 0.2f, 0.3f, 1.0f),
        0.4f,
        0.5f,
        0.6f,
        0.3f,
        0.2f,
        0.8f,
        glm::vec2(1.0f, 0.0f),
        glm::vec2(-4.0f, 2.0f),
        0.25f,
        12.0f,
        123u);

    EXPECT_EQ(stamp.size(), AnimationAPP::PACKED_STAMP_SIZE);

    std::vector<uint32_t> coverageStamp;
    AnimationAPP::Utilities::pushPackedCoverageStamp(
        coverageStamp,
        glm::vec2(10.0f, 20.0f),
        32.0f,
        0.2f,
        0.1f,
        0.9f,
        0.7f,
        1.2f,
        1.0f,
        2.0f,
        1.0f,
        0.0f,
        1.0f,
        123u);

    EXPECT_EQ(coverageStamp.size(), AnimationAPP::PACKED_COVERAGE_STAMP_SIZE);
}
