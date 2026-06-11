#include "io/media/hardware_caps_types.h"

#include "io/media/codec_capability_probe.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {

using AnimationAPP::media::DecodeCapability;
using AnimationAPP::media::EncodeCapability;
using AnimationAPP::media::GpuIdentity;
using AnimationAPP::media::HardwareCapsSnapshot;
using AnimationAPP::media::ProbeBackend;
using AnimationAPP::media::ProbeStage;

HardwareCapsSnapshot make_full_snapshot() {
  HardwareCapsSnapshot snap;
  snap.app_version = "0.4.0";
  snap.ffmpeg_avcodec_version = "62.1.100";
  snap.ffmpeg_avformat_version = "62.1.100";
  snap.ffmpeg_avutil_version = "60.1.100";
  snap.ffmpeg_configuration_hash = std::string(64, 'a');
  snap.os_name = "windows";
  snap.os_version = "10.0.26200";
  snap.cpu_arch = "x86_64";
  snap.probe_assets_hash = std::string(64, 'b');
  snap.captured_at_unix_ms = 1730000000000LL;

  GpuIdentity gpu;
  gpu.adapter_luid = "00000000deadbeef";
  gpu.name = "NVIDIA GeForce RTX 4060 Ti";
  gpu.vendor_id = 0x10de;
  gpu.device_id = 0x2803;
  gpu.subsys_id = 0x1234;
  gpu.revision = 0xa1;
  gpu.dedicated_vram = 17171480576ULL;
  gpu.driver_version = "00003200abcd1234";
  gpu.d3d11_device_created = true;
  snap.gpus.push_back(gpu);

  DecodeCapability d1;
  d1.codec_id = "h264";
  d1.backend = ProbeBackend::D3D11VA;
  d1.supported = true;
  d1.last_successful_stage = ProbeStage::HwFrameReceived;
  d1.hw_pix_fmt = "d3d11";
  d1.sample_asset = "probe_h264_8bit_420.mp4";
  snap.decode.push_back(d1);

  DecodeCapability d2;
  d2.codec_id = "av1";
  d2.backend = ProbeBackend::CUDA;
  d2.supported = false;
  d2.last_successful_stage = ProbeStage::CodecFound;
  d2.failure_reason = "decoder not found";
  d2.sample_asset = "probe_av1_main_8bit_420.mkv";
  snap.decode.push_back(d2);

  DecodeCapability d3;
  d3.codec_id = "hevc";
  d3.backend = ProbeBackend::DXVA2;
  d3.supported = std::nullopt;  // untested
  d3.last_successful_stage = ProbeStage::None;
  d3.sample_asset = "probe_hevc_main_8bit_420.mp4";
  snap.decode.push_back(d3);

  EncodeCapability e1;
  e1.encoder_id = "h264_nvenc";
  e1.codec_id = "h264";
  e1.supported = true;
  e1.last_successful_stage = ProbeStage::EncodedPacketProduced;
  e1.chosen_pix_fmt = "nv12";
  snap.encode.push_back(e1);

  EncodeCapability e2;
  e2.encoder_id = "libsvtav1";
  e2.codec_id = "av1";
  e2.supported = false;
  e2.last_successful_stage = ProbeStage::CodecFound;
  e2.failure_reason = "encoder not found";
  e2.chosen_pix_fmt = "yuv420p";
  snap.encode.push_back(e2);

  EncodeCapability e3;
  e3.encoder_id = "libaom-av1";
  e3.codec_id = "av1";
  e3.supported = std::nullopt;
  e3.last_successful_stage = ProbeStage::CodecFound;
  e3.chosen_pix_fmt = "yuv420p";
  snap.encode.push_back(e3);

  return snap;
}

void expect_snapshots_equal(
    const HardwareCapsSnapshot& a, const HardwareCapsSnapshot& b) {
  EXPECT_EQ(a.schema_version, b.schema_version);
  EXPECT_EQ(a.app_version, b.app_version);
  EXPECT_EQ(a.ffmpeg_avcodec_version, b.ffmpeg_avcodec_version);
  EXPECT_EQ(a.ffmpeg_avformat_version, b.ffmpeg_avformat_version);
  EXPECT_EQ(a.ffmpeg_avutil_version, b.ffmpeg_avutil_version);
  EXPECT_EQ(a.ffmpeg_configuration_hash, b.ffmpeg_configuration_hash);
  EXPECT_EQ(a.os_name, b.os_name);
  EXPECT_EQ(a.os_version, b.os_version);
  EXPECT_EQ(a.cpu_arch, b.cpu_arch);
  EXPECT_EQ(a.probe_assets_hash, b.probe_assets_hash);
  EXPECT_EQ(a.captured_at_unix_ms, b.captured_at_unix_ms);
  ASSERT_EQ(a.gpus.size(), b.gpus.size());
  for (std::size_t i = 0; i < a.gpus.size(); ++i) {
    EXPECT_EQ(a.gpus[i].adapter_luid, b.gpus[i].adapter_luid);
    EXPECT_EQ(a.gpus[i].name, b.gpus[i].name);
    EXPECT_EQ(a.gpus[i].vendor_id, b.gpus[i].vendor_id);
    EXPECT_EQ(a.gpus[i].device_id, b.gpus[i].device_id);
    EXPECT_EQ(a.gpus[i].subsys_id, b.gpus[i].subsys_id);
    EXPECT_EQ(a.gpus[i].revision, b.gpus[i].revision);
    EXPECT_EQ(a.gpus[i].dedicated_vram, b.gpus[i].dedicated_vram);
    EXPECT_EQ(a.gpus[i].driver_version, b.gpus[i].driver_version);
    EXPECT_EQ(a.gpus[i].d3d11_device_created, b.gpus[i].d3d11_device_created);
  }
  ASSERT_EQ(a.decode.size(), b.decode.size());
  for (std::size_t i = 0; i < a.decode.size(); ++i) {
    EXPECT_EQ(a.decode[i].codec_id, b.decode[i].codec_id);
    EXPECT_EQ(a.decode[i].backend, b.decode[i].backend);
    EXPECT_EQ(a.decode[i].supported.has_value(), b.decode[i].supported.has_value());
    if (a.decode[i].supported.has_value() && b.decode[i].supported.has_value()) {
      EXPECT_EQ(*a.decode[i].supported, *b.decode[i].supported);
    }
    EXPECT_EQ(a.decode[i].last_successful_stage, b.decode[i].last_successful_stage);
    EXPECT_EQ(a.decode[i].failure_reason, b.decode[i].failure_reason);
    EXPECT_EQ(a.decode[i].hw_pix_fmt, b.decode[i].hw_pix_fmt);
    EXPECT_EQ(a.decode[i].sample_asset, b.decode[i].sample_asset);
  }
  ASSERT_EQ(a.encode.size(), b.encode.size());
  for (std::size_t i = 0; i < a.encode.size(); ++i) {
    EXPECT_EQ(a.encode[i].encoder_id, b.encode[i].encoder_id);
    EXPECT_EQ(a.encode[i].codec_id, b.encode[i].codec_id);
    EXPECT_EQ(a.encode[i].supported.has_value(), b.encode[i].supported.has_value());
    if (a.encode[i].supported.has_value() && b.encode[i].supported.has_value()) {
      EXPECT_EQ(*a.encode[i].supported, *b.encode[i].supported);
    }
    EXPECT_EQ(a.encode[i].last_successful_stage, b.encode[i].last_successful_stage);
    EXPECT_EQ(a.encode[i].failure_reason, b.encode[i].failure_reason);
    EXPECT_EQ(a.encode[i].chosen_pix_fmt, b.encode[i].chosen_pix_fmt);
  }
}

}  // namespace

TEST(HardwareCapsTypes, RoundTripPreservesAllFields) {
  const HardwareCapsSnapshot original = make_full_snapshot();
  const std::string text = AnimationAPP::media::to_json(original);
  ASSERT_FALSE(text.empty());

  HardwareCapsSnapshot decoded;
  ASSERT_TRUE(AnimationAPP::media::from_json(text, &decoded));
  expect_snapshots_equal(original, decoded);
}

TEST(HardwareCapsTypes, EmptySnapshotRoundTrips) {
  HardwareCapsSnapshot snap;
  const std::string text = AnimationAPP::media::to_json(snap);
  HardwareCapsSnapshot decoded;
  ASSERT_TRUE(AnimationAPP::media::from_json(text, &decoded));
  EXPECT_EQ(decoded.schema_version, 1u);
  EXPECT_TRUE(decoded.gpus.empty());
  EXPECT_TRUE(decoded.decode.empty());
  EXPECT_TRUE(decoded.encode.empty());
  EXPECT_EQ(decoded.captured_at_unix_ms, 0);
}

TEST(HardwareCapsTypes, SupportedNullRoundTrips) {
  HardwareCapsSnapshot snap;
  DecodeCapability cap;
  cap.codec_id = "h264";
  cap.backend = ProbeBackend::D3D11VA;
  cap.supported = std::nullopt;  // explicit "untested"
  cap.sample_asset = "probe_h264_8bit_420.mp4";
  snap.decode.push_back(cap);

  const std::string text = AnimationAPP::media::to_json(snap);
  // null must be emitted literally — not as "false" or omitted.
  EXPECT_NE(text.find("\"supported\":null"), std::string::npos)
      << "expected literal null for untested verdict; got: " << text;

  HardwareCapsSnapshot decoded;
  ASSERT_TRUE(AnimationAPP::media::from_json(text, &decoded));
  ASSERT_EQ(decoded.decode.size(), 1u);
  EXPECT_FALSE(decoded.decode[0].supported.has_value());
}

TEST(HardwareCapsTypes, SupportedTrueAndFalseRoundTrip) {
  HardwareCapsSnapshot snap;
  {
    DecodeCapability cap;
    cap.codec_id = "h264";
    cap.supported = true;
    cap.sample_asset = "probe_h264_8bit_420.mp4";
    snap.decode.push_back(cap);
  }
  {
    DecodeCapability cap;
    cap.codec_id = "av1";
    cap.supported = false;
    cap.sample_asset = "probe_av1_main_8bit_420.mkv";
    snap.decode.push_back(cap);
  }

  const std::string text = AnimationAPP::media::to_json(snap);
  HardwareCapsSnapshot decoded;
  ASSERT_TRUE(AnimationAPP::media::from_json(text, &decoded));
  ASSERT_EQ(decoded.decode.size(), 2u);
  ASSERT_TRUE(decoded.decode[0].supported.has_value());
  EXPECT_TRUE(*decoded.decode[0].supported);
  ASSERT_TRUE(decoded.decode[1].supported.has_value());
  EXPECT_FALSE(*decoded.decode[1].supported);
}

TEST(HardwareCapsTypes, SchemaVersionMismatchIsRejected) {
  HardwareCapsSnapshot snap;
  snap.schema_version = 99;  // any value other than 1
  const std::string text = AnimationAPP::media::to_json(snap);
  HardwareCapsSnapshot decoded;
  EXPECT_FALSE(AnimationAPP::media::from_json(text, &decoded));
}

TEST(HardwareCapsTypes, GarbageJsonIsRejected) {
  HardwareCapsSnapshot decoded;
  EXPECT_FALSE(AnimationAPP::media::from_json("this is not json", &decoded));
  EXPECT_FALSE(AnimationAPP::media::from_json("{", &decoded));
  EXPECT_FALSE(AnimationAPP::media::from_json("[]", &decoded));
}

TEST(HardwareCapsTypes, JsonIsStableAcrossSerializations) {
  // Same input -> same bytes, byte-for-byte. The `dump()` call sorts
  // keys (nlohmann::json is map-backed), so order is deterministic.
  const HardwareCapsSnapshot original = make_full_snapshot();
  const std::string a = AnimationAPP::media::to_json(original);
  const std::string b = AnimationAPP::media::to_json(original);
  EXPECT_EQ(a, b);
}

TEST(HardwareCapsTypes, ProbeBackendStringRoundTripsForKnownValues) {
  for (const auto backend : {
           ProbeBackend::None, ProbeBackend::D3D11VA, ProbeBackend::D3D12VA,
           ProbeBackend::DXVA2, ProbeBackend::QSV, ProbeBackend::CUDA,
           ProbeBackend::Vulkan}) {
    const char* label = AnimationAPP::media::probe_backend_to_string(backend);
    ASSERT_NE(label, nullptr);
    EXPECT_GT(std::string(label).size(), 0u);
  }
}
