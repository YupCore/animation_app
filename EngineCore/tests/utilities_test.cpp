#include "common/utilities.h"
#include <filesystem>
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

TEST(UtilitiesTest, PrefDirLivesUnderInjectedAppDataAndKeepsTrailingSeparator)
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

    std::string expected_cache = (root / "AnimationAPP" / "brush_cache").string();
    std::replace(expected_cache.begin(), expected_cache.end(), '\\', '/');
    expected_cache += '/';

    const std::string actual_cache =
        AnimationAPP::Utilities::getPrefDir("brush_cache/");

    EXPECT_EQ(actual_cache, expected_cache);
    EXPECT_TRUE(fs::exists(root / "AnimationAPP" / "brush_cache"));

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}

TEST(UtilitiesTest, PackRgba8StaysStable)
{
    const uint32_t packed = AnimationAPP::Utilities::packRgba8(1.0f, 0.5f, 0.0f, 0.25f);
    EXPECT_EQ((packed >> 24) & 0xFFu, 255u);
    EXPECT_EQ((packed >> 16) & 0xFFu, 128u);
    EXPECT_EQ((packed >> 8) & 0xFFu, 0u);
    EXPECT_EQ(packed & 0xFFu, 64u);
}
