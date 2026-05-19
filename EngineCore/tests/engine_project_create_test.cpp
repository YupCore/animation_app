#include "engine_api.h"

#include <gtest/gtest.h>

TEST(EngineProjectCreateTest, DefaultsProvideVersionedStructContract) {
    const EngineProjectCreateParams params =
        engine_project_create_params_defaults_v1();

    EXPECT_EQ(params.struct_size, sizeof(EngineProjectCreateParams));
    EXPECT_EQ(params.version, ENGINE_PROJECT_CREATE_PARAMS_VERSION_1);
    EXPECT_GT(params.width, 0u);
    EXPECT_GT(params.height, 0u);
    EXPECT_GT(params.fps_numerator, 0u);
    EXPECT_GT(params.fps_denominator, 0u);
    EXPECT_GT(params.duration_frames, 0u);
    EXPECT_FLOAT_EQ(params.background_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[1], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[2], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[3], 1.0f);
}

TEST(EngineProjectCreateTest, CompositionCreateDefaultsProvideVersionedStructContract) {
    const EngineCompositionCreateParams params =
        engine_composition_create_params_defaults_v1();

    EXPECT_EQ(params.struct_size, sizeof(EngineCompositionCreateParams));
    EXPECT_EQ(params.version, ENGINE_COMPOSITION_CREATE_PARAMS_VERSION_1);
    EXPECT_GT(params.width, 0u);
    EXPECT_GT(params.height, 0u);
    EXPECT_GT(params.duration_frames, 0u);
    EXPECT_EQ(params.reserved0, 0u);
    EXPECT_EQ(params.reserved1, 0u);
    EXPECT_EQ(params.reserved2, 0u);
}

TEST(EngineProjectCreateTest, CompositionSettingsDefaultsProvideVersionedStructContract) {
    const EngineCompositionSettingsParams params =
        engine_composition_settings_params_defaults_v1();

    EXPECT_EQ(params.struct_size, sizeof(EngineCompositionSettingsParams));
    EXPECT_EQ(params.version, ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1);
    EXPECT_EQ(params.composition_id, 0u);
    EXPECT_GT(params.width, 0u);
    EXPECT_GT(params.height, 0u);
    EXPECT_GT(params.fps_numerator, 0u);
    EXPECT_GT(params.fps_denominator, 0u);
    EXPECT_GT(params.duration_frames, 0u);
    EXPECT_FLOAT_EQ(params.background_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[1], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[2], 1.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[3], 1.0f);
    EXPECT_EQ(params.reserved0, 0u);
    EXPECT_EQ(params.reserved1, 0u);
    EXPECT_EQ(params.reserved2, 0u);
}

TEST(EngineProjectCreateTest, ProjectSnapshotDefaultsProvideVersionedStructContract) {
    const EngineProjectSnapshot snapshot =
        engine_project_snapshot_defaults_v1();

    EXPECT_EQ(snapshot.struct_size, sizeof(EngineProjectSnapshot));
    EXPECT_EQ(snapshot.version, ENGINE_PROJECT_SNAPSHOT_VERSION_1);
    EXPECT_EQ(snapshot.default_composition_id, 0u);
    EXPECT_EQ(snapshot.active_composition_id, 0u);
    EXPECT_EQ(snapshot.composition_count, 0u);
    EXPECT_EQ(snapshot.reserved0, 0u);
    EXPECT_EQ(snapshot.reserved1, 0u);
    EXPECT_EQ(snapshot.reserved2, 0u);
}

TEST(EngineProjectCreateTest, CompositionSummaryDefaultsProvideVersionedStructContract) {
    const EngineCompositionSummary summary =
        engine_composition_summary_defaults_v1();

    EXPECT_EQ(summary.struct_size, sizeof(EngineCompositionSummary));
    EXPECT_EQ(summary.version, ENGINE_COMPOSITION_SUMMARY_VERSION_1);
    EXPECT_EQ(summary.composition_id, 0u);
    EXPECT_EQ(summary.width, 0u);
    EXPECT_EQ(summary.height, 0u);
    EXPECT_EQ(summary.fps_numerator, 0u);
    EXPECT_EQ(summary.fps_denominator, 0u);
    EXPECT_EQ(summary.duration_frames, 0u);
    EXPECT_EQ(summary.name[0], '\0');
    EXPECT_EQ(summary.reserved0, 0u);
    EXPECT_EQ(summary.reserved1, 0u);
    EXPECT_EQ(summary.reserved2, 0u);
}

TEST(EngineProjectCreateTest, LayerCreateDefaultsProvideVersionedStructContract) {
    const EngineLayerCreateParams params =
        engine_layer_create_params_defaults_v1();

    EXPECT_EQ(params.struct_size, sizeof(EngineLayerCreateParams));
    EXPECT_EQ(params.version, ENGINE_LAYER_CREATE_PARAMS_VERSION_1);
    EXPECT_EQ(params.composition_id, 0u);
    EXPECT_EQ(params.source_composition_id, 0u);
    EXPECT_EQ(
        params.creation_mode,
        static_cast<uint32_t>(ENGINE_EXPOSURE_CREATION_HOLD_UNTIL_NEXT));
    EXPECT_EQ(params.reserved0, 0u);
    EXPECT_EQ(params.reserved1, 0u);
    EXPECT_EQ(params.reserved2, 0u);
}
