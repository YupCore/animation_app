#include "engine_api.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace {

std::vector<std::uint8_t> BuildBatch(
    const std::vector<EnginePointerEvent>& events) {
    EngineInputBatchHeaderV2 header{};
    header.magic = ENGINE_INPUT_BATCH_MAGIC_V2;
    header.version = ENGINE_INPUT_BATCH_VERSION_2;
    header.event_size = static_cast<std::uint16_t>(sizeof(EnginePointerEvent));
    header.event_count = static_cast<std::uint32_t>(events.size());

    std::vector<std::uint8_t> payload;
    payload.resize(
        sizeof(EngineInputBatchHeaderV2) +
        events.size() * sizeof(EnginePointerEvent));
    std::memcpy(payload.data(), &header, sizeof(header));
    if (!events.empty()) {
      std::memcpy(
          payload.data() + sizeof(EngineInputBatchHeaderV2),
          events.data(),
          events.size() * sizeof(EnginePointerEvent));
    }
    return payload;
}

}  // namespace

TEST(EngineInputBatchTest, DecodeAcceptsValidSingleEventBatch) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_MOVE);
  event.pointer_id = 7;
  event.timestamp_seconds = 123.5;
  event.x = 12.0f;
  event.y = 34.0f;
  event.buttons = 1u;

  const auto payload = BuildBatch({event});
  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_OK);
  EXPECT_EQ(view.header.magic, ENGINE_INPUT_BATCH_MAGIC_V2);
  EXPECT_EQ(view.header.version, ENGINE_INPUT_BATCH_VERSION_2);
  EXPECT_EQ(view.header.event_count, 1u);
  ASSERT_NE(view.events_bytes, nullptr);

  EnginePointerEvent decoded{};
  std::memcpy(&decoded, view.events_bytes, sizeof(decoded));
  EXPECT_EQ(decoded.size, sizeof(EnginePointerEvent));
  EXPECT_EQ(decoded.version, ENGINE_POINTER_EVENT_VERSION_2);
  EXPECT_EQ(decoded.pointer_id, 7);
  EXPECT_DOUBLE_EQ(decoded.timestamp_seconds, 123.5);
  EXPECT_FLOAT_EQ(decoded.x, 12.0f);
  EXPECT_FLOAT_EQ(decoded.y, 34.0f);
  EXPECT_EQ(decoded.buttons, 1u);
}

TEST(EngineInputBatchTest, DecodeAcceptsLayerLocalCoordinateSpace) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.coordinate_space = static_cast<std::uint16_t>(
      ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS);

  const auto payload = BuildBatch({event});
  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_OK);
}

TEST(EngineInputBatchTest, DecodeRejectsInvalidMagic) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  auto payload = BuildBatch({event});
  payload[0] = 0x00;

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsPayloadSizeMismatch) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  auto payload = BuildBatch({event});
  payload.pop_back();

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsInvalidEventVersion) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.version = 999;
  const auto payload = BuildBatch({event});

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_UNSUPPORTED);
}

TEST(EngineInputBatchTest, DecodeRejectsNullOutputView) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  const auto payload = BuildBatch({event});

  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), nullptr);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsNullPayload) {
  EngineInputBatchViewV2 view{};
  const EngineStatus status = engine_validate_input_batch_v2(nullptr, 0, &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeAcceptsEmptyEventBatch) {
  const auto payload = BuildBatch({});
  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_OK);
  EXPECT_EQ(view.header.event_count, 0u);
}

TEST(EngineInputBatchTest, DecodeRejectsUnsupportedBatchVersion) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  auto payload = BuildBatch({event});
  auto* header = reinterpret_cast<EngineInputBatchHeaderV2*>(payload.data());
  header->version = 999;

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_UNSUPPORTED);
}

TEST(EngineInputBatchTest, DecodeRejectsUnexpectedEventSize) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  auto payload = BuildBatch({event});
  auto* header = reinterpret_cast<EngineInputBatchHeaderV2*>(payload.data());
  header->event_size = sizeof(EnginePointerEvent) - 1;

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsNonZeroLayoutPadding) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.layout_padding0 = 1u;
  const auto payload = BuildBatch({event});

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsInvalidPointerPhase) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.phase = static_cast<std::uint16_t>(ENGINE_POINTER_HOVER + 1);
  const auto payload = BuildBatch({event});

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsInvalidPointerKind) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.kind = static_cast<std::uint16_t>(ENGINE_POINTER_KIND_STYLUS + 1);
  const auto payload = BuildBatch({event});

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}

TEST(EngineInputBatchTest, DecodeRejectsInvalidCoordinateSpace) {
  EnginePointerEvent event = engine_pointer_event_v2_defaults();
  event.coordinate_space = static_cast<std::uint16_t>(
      ENGINE_POINTER_SPACE_LAYER_LOCAL_PIXELS + 1);
  const auto payload = BuildBatch({event});

  EngineInputBatchViewV2 view{};
  const EngineStatus status =
      engine_validate_input_batch_v2(payload.data(), payload.size(), &view);

  EXPECT_EQ(status, ENGINE_STATUS_INVALID_ARGUMENT);
}
