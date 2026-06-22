#include "brush_engine/brush_preset.h"
#include "brush_engine/brush_preset_store.h"

#include "common/utilities.h"

#include <cstring>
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

TEST(BrushPresetStoreTest, OnDiskFormatIsBrshV6Uncompressed) {
    // The on-disk .abp format is BRSH v6: magic + version + payload size
    // (9-byte header) followed by the raw zpp::serializer payload, no
    // compression. The test verifies the header layout and that the file is
    // exactly header + payload (no trailing bytes).
    namespace fs = std::filesystem;

    const std::string previousAssets = AnimationAPP::Utilities::getAssetsBasePath();
    const std::string previousDocs = AnimationAPP::Utilities::getDocsBasePath();
    const fs::path root = fs::temp_directory_path() /
        "animation_app_brush_preset_format_test";
    fs::remove_all(root);
    AnimationAPP::Utilities::setBasePaths(previousAssets, root.string());

    AnimationAPP::BrushSettings settings = AnimationAPP::make_default_brush_settings();
    settings.name = "Format Check";
    settings.size.baseValue = 7.5f;
    ASSERT_TRUE(AnimationAPP::save_brush_preset_to_preferences(
        "Format", settings));

    const fs::path abp_path = root / "AnimationAPP" / "brushes" / "Format.abp";
    ASSERT_TRUE(fs::exists(abp_path));
    const std::size_t file_size = fs::file_size(abp_path);
    ASSERT_GE(file_size, AnimationAPP::BrushPreset::HEADER_SIZE);

    FILE* fp = std::fopen(abp_path.string().c_str(), "rb");
    ASSERT_NE(fp, nullptr);
    std::vector<std::uint8_t> bytes(file_size);
    ASSERT_EQ(std::fread(bytes.data(), 1u, file_size, fp), file_size);
    std::fclose(fp);

    // Magic "BRSH" + version 6 + payload size (u32 LE).
    EXPECT_EQ(bytes[0], 'B');
    EXPECT_EQ(bytes[1], 'R');
    EXPECT_EQ(bytes[2], 'S');
    EXPECT_EQ(bytes[3], 'H');
    EXPECT_EQ(bytes[4], AnimationAPP::BrushPreset::VERSION);
    EXPECT_EQ(bytes[4], 6u);

    std::uint32_t payload_size = 0;
    std::memcpy(&payload_size, bytes.data() + 5, sizeof(payload_size));
    EXPECT_EQ(static_cast<std::size_t>(payload_size),
              file_size - AnimationAPP::BrushPreset::HEADER_SIZE);

    // The full byte sequence is exactly the header followed by the payload —
    // no extra compression wrapper, no trailing bytes.
    EXPECT_EQ(file_size,
              AnimationAPP::BrushPreset::HEADER_SIZE + payload_size);

    AnimationAPP::Utilities::setBasePaths(previousAssets, previousDocs);
    fs::remove_all(root);
}
