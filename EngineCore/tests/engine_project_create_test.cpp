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
