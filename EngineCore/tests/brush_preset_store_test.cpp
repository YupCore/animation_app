#include "brush_engine/brush_preset_store.h"

#include "utils/utilities.h"

#include <filesystem>
#include <gtest/gtest.h>

TEST(BrushPresetStoreTest, EnsureDefaultsRefreshesHiddenSmudgeToolPreset)
{
    namespace fs = std::filesystem;

    const std::string previousAssets = AnimationAPP::Utilities::getAssetsBasePath();
    const std::string previousDocs = AnimationAPP::Utilities::getDocsBasePath();
    const fs::path root = fs::temp_directory_path() / "animation_app_brush_preset_store_test";
    fs::remove_all(root);
    AnimationAPP::Utilities::setBasePaths(previousAssets, root.string());

    AnimationAPP::BrushSettings stale = AnimationAPP::make_smudge_tool_brush_settings();
    stale.name = "Stale Smudge";
    stale.smudge.mode = AnimationAPP::SmudgeMode::Smear;
    stale.smudge.pickup = AnimationAPP::ParameterSettings(
        0.01f,
        AnimationAPP::InputSource::Constant);
    stale.smudge.length = AnimationAPP::ParameterSettings(
        0.02f,
        AnimationAPP::InputSource::Constant);
    ASSERT_TRUE(AnimationAPP::save_brush_preset_to_preferences("Smudge", stale));

    AnimationAPP::ensure_default_brush_presets_in_preferences();

    AnimationAPP::BrushSettings loaded;
    ASSERT_TRUE(AnimationAPP::load_brush_preset_from_preferences(
        "Smudge",
        AnimationAPP::BrushSettings(),
        &loaded));
    EXPECT_EQ(loaded.name, "Smudge");
    EXPECT_EQ(loaded.type, AnimationAPP::BrushType::Smudge);
    EXPECT_EQ(loaded.smudge.mode, AnimationAPP::SmudgeMode::Blender);
    EXPECT_NEAR(loaded.smudge.pickup.baseValue, 0.82f, 0.0001f);
    EXPECT_EQ(loaded.smudge.pickup.source, AnimationAPP::InputSource::Pressure);
    EXPECT_NEAR(loaded.smudge.length.baseValue, 0.45f, 0.0001f);
    EXPECT_EQ(loaded.smudge.length.source, AnimationAPP::InputSource::Pressure);
    EXPECT_NEAR(loaded.smudge.radius.baseValue, 0.5f, 0.0001f);
    EXPECT_NEAR(loaded.smudge.colorBlend.baseValue, 0.0f, 0.0001f);

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}
