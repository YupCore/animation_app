#include "engine_api.h"

#include <gtest/gtest.h>

TEST(EngineStatusTest, NamesExposeStableBridgeCodes) {
    EXPECT_EQ(ENGINE_STATUS_OK, 0);
    EXPECT_EQ(ENGINE_STATUS_INVALID_ARGUMENT, 1);
    EXPECT_EQ(ENGINE_STATUS_INVALID_HANDLE, 2);
    EXPECT_EQ(ENGINE_STATUS_ENGINE_FAILURE, 3);
    EXPECT_EQ(ENGINE_STATUS_UNSUPPORTED, 4);
}

TEST(EngineStatusTest, PointerEventAbiDefaultsMatchVersionedStruct) {
    const EnginePointerEvent event = engine_pointer_event_v1_defaults();
    EXPECT_EQ(event.size, sizeof(EnginePointerEvent));
    EXPECT_EQ(event.version, ENGINE_POINTER_EVENT_VERSION_1);
    EXPECT_EQ(event.reserved0, 0);
    EXPECT_EQ(event.reserved1, 0);
    EXPECT_EQ(event.reserved2, 0u);
    EXPECT_EQ(
        event.coordinate_space,
        static_cast<uint16_t>(ENGINE_POINTER_SPACE_CANVAS_DOCUMENT_PIXELS));
    EXPECT_FLOAT_EQ(event.pressure, 1.0f);
}
