#include "rendering/viewport_camera_controller.h"

#include <gtest/gtest.h>

namespace AnimationAPP {

TEST(ViewportCameraControllerTest, ContextBuildsValidSnapshotAndDirtyState) {
    ViewportCameraController camera;

    EngineViewportCameraSnapshot snapshot =
        engine_viewport_camera_snapshot_defaults_v1();
    ASSERT_TRUE(camera.getSnapshot(&snapshot));
    EXPECT_EQ(snapshot.valid, 0u);

    EngineViewportCameraContext context =
        engine_viewport_camera_context_defaults_v1();
    context.viewport_width = 100u;
    context.viewport_height = 80u;
    context.composition_width = 50u;
    context.composition_height = 40u;
    context.device_pixel_ratio = 2.0f;

    ASSERT_TRUE(camera.setContext(context));
    EXPECT_TRUE(camera.hasState());
    EXPECT_TRUE(camera.dirty());

    snapshot = engine_viewport_camera_snapshot_defaults_v1();
    ASSERT_TRUE(camera.getSnapshot(&snapshot));
    EXPECT_EQ(snapshot.valid, 1u);
    EXPECT_EQ(snapshot.viewport_width, 100u);
    EXPECT_EQ(snapshot.viewport_height, 80u);
    EXPECT_EQ(snapshot.composition_width, 50u);
    EXPECT_EQ(snapshot.composition_height, 40u);
    EXPECT_EQ(snapshot.presentation_width, 200u);
    EXPECT_EQ(snapshot.presentation_height, 160u);

    camera.clearDirty();
    ASSERT_TRUE(camera.setContext(context));
    EXPECT_FALSE(camera.dirty());
}

TEST(ViewportCameraControllerTest, OutputPanUsesCurrentPresentationScale) {
    ViewportCameraController camera;
    EngineViewportCameraContext context =
        engine_viewport_camera_context_defaults_v1();
    context.viewport_width = 100u;
    context.viewport_height = 100u;
    context.composition_width = 100u;
    context.composition_height = 100u;
    context.device_pixel_ratio = 1.0f;
    ASSERT_TRUE(camera.setContext(context));
    camera.clearDirty();

    ASSERT_TRUE(camera.panByOutput(10.0, 5.0, 200, 200));
    EXPECT_TRUE(camera.dirty());

    EngineViewportCameraSnapshot snapshot =
        engine_viewport_camera_snapshot_defaults_v1();
    ASSERT_TRUE(camera.getSnapshot(&snapshot));
    EXPECT_FLOAT_EQ(snapshot.pan_x, 5.0f);
    EXPECT_FLOAT_EQ(snapshot.pan_y, 2.5f);
}

TEST(ViewportCameraControllerTest, MapsCompositionPointToOutput) {
    ViewportCameraController camera;
    EngineViewportCameraContext context =
        engine_viewport_camera_context_defaults_v1();
    context.viewport_width = 100u;
    context.viewport_height = 100u;
    context.composition_width = 50u;
    context.composition_height = 50u;
    context.device_pixel_ratio = 2.0f;
    ASSERT_TRUE(camera.setContext(context));

    float output_x = 0.0f;
    float output_y = 0.0f;
    ASSERT_TRUE(camera.mapCompositionToOutput(
        25.0,
        25.0,
        50u,
        50u,
        200,
        200,
        &output_x,
        &output_y));
    EXPECT_FLOAT_EQ(output_x, 100.0f);
    EXPECT_FLOAT_EQ(output_y, 100.0f);
}

}  // namespace AnimationAPP
