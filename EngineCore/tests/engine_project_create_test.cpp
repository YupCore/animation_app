#include "engine_api.h"
#include "common/engine_defaults.h"

#include <gtest/gtest.h>

#include <cstdint>

TEST(EngineProjectCreateTest, DefaultsProvideVersionedStructContract) {
    const EngineCompositionSettingsParams params =
        engine_composition_settings_params_defaults_v1();

    EXPECT_EQ(params.struct_size, sizeof(EngineCompositionSettingsParams));
    EXPECT_EQ(params.version, ENGINE_COMPOSITION_SETTINGS_PARAMS_VERSION_1);
    EXPECT_GT(params.width, 0u);
    EXPECT_GT(params.height, 0u);
    EXPECT_GT(params.fps_numerator, 0u);
    EXPECT_GT(params.fps_denominator, 0u);
    EXPECT_GT(params.duration_frames, 0u);
    EXPECT_FLOAT_EQ(params.background_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[3], 0.0f);
}

TEST(EngineProjectCreateTest, PresentationPumpDefaultsProvideVersionedContract) {
    const EnginePresentationPumpParams params =
        engine_presentation_pump_params_defaults();

    EXPECT_EQ(params.struct_size, sizeof(EnginePresentationPumpParams));
    EXPECT_EQ(params.playback_active, 0);
    EXPECT_EQ(params.force_present, 0);
    EXPECT_EQ(params.playback_advance_frames, 0u);
    EXPECT_EQ(params.allow_frame_drop, 1);
    EXPECT_EQ(params.reserved0, 0u);
    EXPECT_EQ(params.reserved1, 0u);

    EnginePresentationPumpResult result{};
    result.struct_size =
        static_cast<std::uint32_t>(sizeof(EnginePresentationPumpResult));
    EXPECT_EQ(result.struct_size, sizeof(EnginePresentationPumpResult));
    EXPECT_EQ(result.rendered, 0);
    EXPECT_EQ(result.readback_queued, 0);
    EXPECT_EQ(result.readback_published, 0);
    EXPECT_EQ(result.playback_frame_advanced, 0);
}

TEST(EngineProjectCreateTest, AbiDefaultsMatchNativeDefaultsContract) {
    const EngineCompositionSettingsParams composition =
        engine_composition_settings_params_defaults_v1();
    const EngineOnionSkinSettingsParams onion =
        engine_onion_skin_settings_defaults_v1();
    const EngineRasterLayerTimeline raster =
        engine_raster_layer_timeline_defaults_v1();
    const EnginePaintLayerExposureOptionsParams exposure =
        engine_paint_layer_exposure_options_defaults_v1();
    const auto& defaults = AnimationAPP::EngineDefaults::kDefaultsV2;

    EXPECT_EQ(defaults.version, AnimationAPP::EngineDefaults::kContractVersion);
    EXPECT_EQ(defaults.new_project_composition.width,
              AnimationAPP::EngineDefaults::kCompositionWidth);
    EXPECT_EQ(defaults.new_project_composition.height,
              AnimationAPP::EngineDefaults::kCompositionHeight);
    EXPECT_EQ(composition.width, defaults.new_project_composition.width);
    EXPECT_EQ(composition.height, defaults.new_project_composition.height);
    EXPECT_EQ(composition.fps_numerator,
              defaults.new_project_composition.fps_numerator);
    EXPECT_EQ(composition.fps_denominator,
              defaults.new_project_composition.fps_denominator);
    EXPECT_EQ(composition.duration_frames,
              defaults.new_project_composition.duration_frames);
    EXPECT_FLOAT_EQ(composition.background_rgba[0],
                    defaults.new_project_composition.background_rgba[0]);
    EXPECT_FLOAT_EQ(composition.background_rgba[1],
                    defaults.new_project_composition.background_rgba[1]);
    EXPECT_FLOAT_EQ(composition.background_rgba[2],
                    defaults.new_project_composition.background_rgba[2]);
    EXPECT_FLOAT_EQ(composition.background_rgba[3],
                    defaults.new_project_composition.background_rgba[3]);

    EXPECT_EQ(onion.enabled, defaults.onion_skin.enabled);
    EXPECT_EQ(onion.previous_count, defaults.onion_skin.previous_count);
    EXPECT_EQ(onion.next_count, defaults.onion_skin.next_count);
    EXPECT_EQ(onion.sampling, defaults.onion_skin.sampling);
    EXPECT_EQ(onion.color_mode, defaults.onion_skin.color_mode);
    EXPECT_EQ(onion.opacity_levels_enabled,
              defaults.onion_skin.opacity_levels_enabled);
    EXPECT_FLOAT_EQ(onion.opacity_start, defaults.onion_skin.opacity_start);
    EXPECT_FLOAT_EQ(onion.opacity_step, defaults.onion_skin.opacity_step);

    EXPECT_EQ(raster.creation_mode, defaults.exposure.creation_mode);
    EXPECT_EQ(raster.fixed_exposure_length, defaults.exposure.fixed_exposure_length);
    EXPECT_EQ(raster.pre_behavior, defaults.exposure.pre_behavior);
    EXPECT_EQ(raster.post_behavior, defaults.exposure.post_behavior);
    EXPECT_EQ(exposure.creation_mode, defaults.exposure.creation_mode);
    EXPECT_EQ(exposure.fixed_exposure_length, defaults.exposure.fixed_exposure_length);
    EXPECT_EQ(exposure.pre_behavior, defaults.exposure.pre_behavior);
    EXPECT_EQ(exposure.post_behavior, defaults.exposure.post_behavior);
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
    EXPECT_FLOAT_EQ(params.background_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(params.background_rgba[3], 0.0f);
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
    EXPECT_EQ(params.label_slot, 0u);
    EXPECT_EQ(params.reserved1, 0u);
    EXPECT_EQ(params.reserved2, 0u);
}
