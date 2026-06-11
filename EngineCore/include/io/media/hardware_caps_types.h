#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Pure data model for the FFmpeg hardware capabilities snapshot. This
// header MUST NOT include any FFmpeg headers — it stays portable so the
// snapshot can be moved across translation units without dragging in
// libav*. The probe code (codec_capability_probe.cpp, hardware_caps_prober.cpp)
// converts FFmpeg enums into the string labels declared here.
//
// JSON serialization uses nlohmann::json. The on-disk shape is locked in
// by `to_json` / `from_json` and may be evolved by adding fields, never
// by renaming or reordering existing ones.

namespace AnimationAPP::media {

// The hardware decode/encode backend the probe attempted. `None` marks
// the software fallback path and is always present in the decode result
// list once phase 3 ships.
enum class ProbeBackend : std::uint8_t {
  None = 0,
  D3D11VA = 1,
  D3D12VA = 2,
  DXVA2 = 3,
  QSV = 4,
  CUDA = 5,
  Vulkan = 6,
};

const char* probe_backend_to_string(ProbeBackend backend);

// `None` is the initial state. `CodecFound` means the FFmpeg static
// lookup succeeded. `HwConfigAdvertised` means a matching hw config
// exists. `HwDeviceCreated` / `CodecOpened` mean runtime objects
// exist. `HwFrameReceived` (decode) / `EncodedPacketProduced` (encode)
// are the only stages that imply `supported == true` when reached.
enum class ProbeStage : std::uint8_t {
  None = 0,
  CodecFound = 1,
  HwConfigAdvertised = 2,
  HwDeviceCreated = 3,
  CodecOpened = 4,
  HwFrameReceived = 5,
  EncodedPacketProduced = 6,
};

const char* probe_stage_to_string(ProbeStage stage);

// One row of the decode capability matrix (codec × backend). The
// `sample_asset` field is the relative filename inside
// `assets/test_media/` that phase 3 uses to drive a real decode test.
struct DecodeCapability {
  std::string codec_id;       // e.g. "h264", "hevc", "vp9", "av1"
  ProbeBackend backend = ProbeBackend::None;
  // Tri-state verdict:
  //   std::nullopt  = static pass only, not yet tested
  //   false         = tested, did not work
  //   true          = tested, works
  std::optional<bool> supported;
  ProbeStage last_successful_stage = ProbeStage::None;
  std::string failure_reason;
  std::string hw_pix_fmt;     // e.g. "d3d11", "cuda", "qsv", "vaapi"
  std::string sample_asset;
};

// One row of the encode candidate list. The `chosen_pix_fmt` is the
// probe's preferred format for this candidate (NV12 for NVENC, YUV420P
// for libsvtav1, etc.); phase 3 confirms it is accepted.
struct EncodeCapability {
  std::string encoder_id;     // e.g. "h264_nvenc", "libsvtav1"
  std::string codec_id;       // e.g. "h264", "av1"
  std::optional<bool> supported;
  ProbeStage last_successful_stage = ProbeStage::None;
  std::string failure_reason;
  std::string chosen_pix_fmt;
};

// GPU identity used as a cache key. `driver_version` is the UMD version
// hex from IDXGIAdapter::CheckInterfaceSupport(__uuidof(IDXGIDevice)).
struct GpuIdentity {
  std::string adapter_luid;   // 16-char lowercase hex
  std::string name;
  std::uint32_t vendor_id = 0;
  std::uint32_t device_id = 0;
  std::uint32_t subsys_id = 0;
  std::uint32_t revision = 0;
  std::uint64_t dedicated_vram = 0;  // bytes
  std::string driver_version;
  bool d3d11_device_created = false;
};

struct HardwareCapsSnapshot {
  std::uint32_t schema_version = 1;
  std::string app_version;
  std::string ffmpeg_avcodec_version;
  std::string ffmpeg_avformat_version;
  std::string ffmpeg_avutil_version;
  std::string ffmpeg_configuration_hash;  // 64-char hex
  std::string os_name;            // e.g. "windows"
  std::string os_version;         // e.g. "10.0.26200"
  std::string cpu_arch;           // e.g. "x86_64"
  std::string probe_assets_hash;  // 64-char hex
  std::vector<GpuIdentity> gpus;
  std::vector<DecodeCapability> decode;
  std::vector<EncodeCapability> encode;
  std::int64_t captured_at_unix_ms = 0;
};

// Stable-key JSON serialization. Both functions are total — they never
// throw on a well-formed input. `from_json` returns false on parse
// failure or schema_version mismatch; the caller should treat that as
// "no usable cache".
std::string to_json(const HardwareCapsSnapshot& snap);
bool from_json(const std::string& text, HardwareCapsSnapshot* out);

}  // namespace AnimationAPP::media
