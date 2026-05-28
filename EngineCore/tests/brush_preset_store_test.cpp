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

    AnimationAPP::BrushSettings stale_liquify =
        AnimationAPP::make_liquify_tool_brush_settings();
    stale_liquify.name = "Stale Liquify";
    stale_liquify.liquify.mode = AnimationAPP::LiquifyMode::TwirlClockwise;
    stale_liquify.liquify.strength = AnimationAPP::ParameterSettings(
        0.11f,
        AnimationAPP::InputSource::Constant);
    stale_liquify.liquify.radius = AnimationAPP::ParameterSettings(
        0.22f,
        AnimationAPP::InputSource::Constant);
    ASSERT_TRUE(AnimationAPP::save_brush_preset_to_preferences_overwrite(
        "Liquify",
        stale_liquify));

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

    ASSERT_TRUE(AnimationAPP::load_brush_preset_from_preferences(
        "Liquify",
        AnimationAPP::BrushSettings(),
        &loaded));
    EXPECT_EQ(loaded.name, "Liquify");
    EXPECT_EQ(loaded.type, AnimationAPP::BrushType::Liquify);
    EXPECT_EQ(loaded.liquify.mode, AnimationAPP::LiquifyMode::Push);
    EXPECT_NEAR(loaded.liquify.strength.baseValue, 0.75f, 0.0001f);
    EXPECT_NEAR(loaded.liquify.radius.baseValue, 0.45f, 0.0001f);

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}

TEST(BrushPresetStoreTest, PresetCrudOverwritesRenamesDeletesAndRejectsInvalidNames)
{
    namespace fs = std::filesystem;

    const std::string previousAssets = AnimationAPP::Utilities::getAssetsBasePath();
    const std::string previousDocs = AnimationAPP::Utilities::getDocsBasePath();
    const fs::path root = fs::temp_directory_path() / "animation_app_brush_preset_crud_test";
    fs::remove_all(root);
    AnimationAPP::Utilities::setBasePaths(previousAssets, root.string());

    AnimationAPP::BrushSettings first = AnimationAPP::make_default_brush_settings();
    first.name = "My Brush";
    first.size.baseValue = 12.0f;
    ASSERT_TRUE(AnimationAPP::save_brush_preset_to_preferences_overwrite("My Brush", first));

    AnimationAPP::BrushSettings second = first;
    second.size.baseValue = 42.0f;
    ASSERT_TRUE(AnimationAPP::save_brush_preset_to_preferences_overwrite("My Brush", second));

    AnimationAPP::BrushSettings loaded;
    ASSERT_TRUE(AnimationAPP::load_brush_preset_from_preferences(
        "My Brush",
        AnimationAPP::BrushSettings(),
        &loaded));
    EXPECT_EQ(loaded.name, "My Brush");
    EXPECT_NEAR(loaded.size.baseValue, 42.0f, 0.0001f);

    ASSERT_TRUE(AnimationAPP::rename_brush_preset_in_preferences("My Brush", "Renamed Brush"));
    EXPECT_FALSE(AnimationAPP::load_brush_preset_from_preferences(
        "My Brush",
        AnimationAPP::BrushSettings(),
        &loaded));
    ASSERT_TRUE(AnimationAPP::load_brush_preset_from_preferences(
        "Renamed Brush",
        AnimationAPP::BrushSettings(),
        &loaded));
    EXPECT_EQ(loaded.name, "Renamed Brush");

    EXPECT_FALSE(AnimationAPP::save_brush_preset_to_preferences_overwrite("../Bad", loaded));
    EXPECT_FALSE(AnimationAPP::rename_brush_preset_in_preferences("Renamed Brush", "../Bad"));

    ASSERT_TRUE(AnimationAPP::delete_brush_preset_from_preferences("Renamed Brush"));
    EXPECT_FALSE(AnimationAPP::load_brush_preset_from_preferences(
        "Renamed Brush",
        AnimationAPP::BrushSettings(),
        &loaded));

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}
