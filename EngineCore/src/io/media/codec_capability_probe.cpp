#include "io/media/codec_capability_probe.h"

#include "io/media/ffmpeg_utils.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
#include <libavutil/pixfmt.h>
}

namespace AnimationAPP::media {

namespace {

using nlohmann::json;

// --- string labels for enums ---

constexpr const char* kBackendStrings[] = {
    "none",       // ProbeBackend::None
    "d3d11va",    // ProbeBackend::D3D11VA
    "d3d12va",    // ProbeBackend::D3D12VA
    "dxva2",      // ProbeBackend::DXVA2
    "qsv",        // ProbeBackend::QSV
    "cuda",       // ProbeBackend::CUDA
    "vulkan",     // ProbeBackend::Vulkan
};

const char* backend_label(ProbeBackend b) {
  const auto index = static_cast<std::size_t>(b);
  if (index >= sizeof(kBackendStrings) / sizeof(kBackendStrings[0])) {
    return "none";
  }
  return kBackendStrings[index];
}

bool backend_from_string(std::string_view s, ProbeBackend* out) {
  for (std::size_t i = 0; i < sizeof(kBackendStrings) / sizeof(kBackendStrings[0]); ++i) {
    if (s == kBackendStrings[i]) {
      *out = static_cast<ProbeBackend>(i);
      return true;
    }
  }
  return false;
}

constexpr const char* kStageStrings[] = {
    "none",                  // ProbeStage::None
    "codec_found",           // ProbeStage::CodecFound
    "hw_config_advertised",  // ProbeStage::HwConfigAdvertised
    "hw_device_created",     // ProbeStage::HwDeviceCreated
    "codec_opened",          // ProbeStage::CodecOpened
    "hw_frame_received",     // ProbeStage::HwFrameReceived
    "encoded_packet_produced", // ProbeStage::EncodedPacketProduced
};

const char* stage_label(ProbeStage s) {
  const auto index = static_cast<std::size_t>(s);
  if (index >= sizeof(kStageStrings) / sizeof(kStageStrings[0])) {
    return "none";
  }
  return kStageStrings[index];
}

bool stage_from_string(std::string_view s, ProbeStage* out) {
  for (std::size_t i = 0; i < sizeof(kStageStrings) / sizeof(kStageStrings[0]); ++i) {
    if (s == kStageStrings[i]) {
      *out = static_cast<ProbeStage>(i);
      return true;
    }
  }
  return false;
}

const char* probe_backend_to_string_impl(ProbeBackend b) { return backend_label(b); }
const char* probe_stage_to_string_impl(ProbeStage s) { return stage_label(s); }

// --- static pass: decode matrix ---

struct DecodeCandidate {
  std::string codec_id;
  AVCodecID codec_id_enum = AV_CODEC_ID_NONE;
  ProbeBackend backend = ProbeBackend::None;
  AVHWDeviceType device_type = AV_HWDEVICE_TYPE_NONE;
  std::string sample_asset;
};

const std::vector<DecodeCandidate>& decode_candidate_table() {
  static const std::vector<DecodeCandidate> table = {
      // h264
      {"h264", AV_CODEC_ID_H264, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_h264_8bit_420.mp4"},
      {"h264", AV_CODEC_ID_H264, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_h264_8bit_420.mp4"},
      {"h264", AV_CODEC_ID_H264, ProbeBackend::QSV, AV_HWDEVICE_TYPE_QSV,
       "probe_h264_8bit_420.mp4"},
      {"h264", AV_CODEC_ID_H264, ProbeBackend::DXVA2, AV_HWDEVICE_TYPE_DXVA2,
       "probe_h264_8bit_420.mp4"},
      // hevc 8-bit
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_hevc_main_8bit_420.mp4"},
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_hevc_main_8bit_420.mp4"},
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::QSV, AV_HWDEVICE_TYPE_QSV,
       "probe_hevc_main_8bit_420.mp4"},
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::DXVA2, AV_HWDEVICE_TYPE_DXVA2,
       "probe_hevc_main_8bit_420.mp4"},
      // hevc 10-bit
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_hevc_main10_10bit_420.mp4"},
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_hevc_main10_10bit_420.mp4"},
      {"hevc", AV_CODEC_ID_HEVC, ProbeBackend::QSV, AV_HWDEVICE_TYPE_QSV,
       "probe_hevc_main10_10bit_420.mp4"},
      // vp8
      {"vp8", AV_CODEC_ID_VP8, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_vp8_8bit_420.webm"},
      {"vp8", AV_CODEC_ID_VP8, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_vp8_8bit_420.webm"},
      // vp9 profile 0 (8-bit)
      {"vp9", AV_CODEC_ID_VP9, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_vp9_profile0_8bit_420.webm"},
      {"vp9", AV_CODEC_ID_VP9, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_vp9_profile0_8bit_420.webm"},
      {"vp9", AV_CODEC_ID_VP9, ProbeBackend::QSV, AV_HWDEVICE_TYPE_QSV,
       "probe_vp9_profile0_8bit_420.webm"},
      // vp9 profile 2 (10-bit)
      {"vp9", AV_CODEC_ID_VP9, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_vp9_profile2_10bit_420.webm"},
      {"vp9", AV_CODEC_ID_VP9, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_vp9_profile2_10bit_420.webm"},
      // av1 8-bit
      {"av1", AV_CODEC_ID_AV1, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_av1_main_8bit_420.mkv"},
      {"av1", AV_CODEC_ID_AV1, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_av1_main_8bit_420.mkv"},
      {"av1", AV_CODEC_ID_AV1, ProbeBackend::QSV, AV_HWDEVICE_TYPE_QSV,
       "probe_av1_main_8bit_420.mkv"},
      // av1 10-bit
      {"av1", AV_CODEC_ID_AV1, ProbeBackend::D3D11VA, AV_HWDEVICE_TYPE_D3D11VA,
       "probe_av1_main10_10bit_420.mkv"},
      {"av1", AV_CODEC_ID_AV1, ProbeBackend::CUDA, AV_HWDEVICE_TYPE_CUDA,
       "probe_av1_main10_10bit_420.mkv"},
  };
  return table;
}

// Find a hw config matching (device_type). Returns nullptr if the
// decoder does not advertise a matching hardware config.
const AVCodecHWConfig* find_hw_config(const AVCodec* codec, AVHWDeviceType device_type) {
  if (!codec || device_type == AV_HWDEVICE_TYPE_NONE) {
    return nullptr;
  }
  for (int index = 0;; ++index) {
    const AVCodecHWConfig* config = avcodec_get_hw_config(codec, index);
    if (!config) {
      return nullptr;
    }
    if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) != 0 &&
        config->device_type == device_type) {
      return config;
    }
  }
}

DecodeCapability probe_decode_candidate(const DecodeCandidate& c) {
  DecodeCapability cap;
  cap.codec_id = c.codec_id;
  cap.backend = c.backend;
  cap.sample_asset = c.sample_asset;
  cap.supported = std::nullopt;  // static pass leaves verdicts open
  cap.last_successful_stage = ProbeStage::None;
  cap.failure_reason.clear();
  cap.hw_pix_fmt.clear();

  const AVCodec* decoder = avcodec_find_decoder(c.codec_id_enum);
  if (!decoder) {
    cap.failure_reason = "decoder not found";
    return cap;
  }
  cap.last_successful_stage = ProbeStage::CodecFound;

  const AVCodecHWConfig* hw_config = find_hw_config(decoder, c.device_type);
  if (!hw_config) {
    cap.failure_reason = "no matching FFmpeg hardware config";
    return cap;
  }
  cap.last_successful_stage = ProbeStage::HwConfigAdvertised;
  const char* pix_name = av_get_pix_fmt_name(hw_config->pix_fmt);
  cap.hw_pix_fmt = pix_name ? pix_name : "";
  return cap;
}

// --- static pass: encode candidate list ---

struct EncodeCandidate {
  const char* encoder_id = nullptr;
  std::string codec_id;
  AVPixelFormat preferred_first_pix_fmt = AV_PIX_FMT_NONE;
};

const std::vector<EncodeCandidate>& encode_candidate_table() {
  static const std::vector<EncodeCandidate> table = {
      // h264
      {"h264_nvenc", "h264", AV_PIX_FMT_NV12},
      {"h264_qsv", "h264", AV_PIX_FMT_NV12},
      {"h264_amf", "h264", AV_PIX_FMT_NV12},
      {"h264_mf", "h264", AV_PIX_FMT_NV12},
      {"libopenh264", "h264", AV_PIX_FMT_YUV420P},
      // hevc
      {"hevc_nvenc", "hevc", AV_PIX_FMT_NV12},
      {"hevc_qsv", "hevc", AV_PIX_FMT_NV12},
      {"hevc_amf", "hevc", AV_PIX_FMT_NV12},
      {"hevc_mf", "hevc", AV_PIX_FMT_NV12},
      // av1
      {"av1_nvenc", "av1", AV_PIX_FMT_NV12},
      {"av1_qsv", "av1", AV_PIX_FMT_NV12},
      {"av1_amf", "av1", AV_PIX_FMT_NV12},
      {"libsvtav1", "av1", AV_PIX_FMT_YUV420P},
      {"libaom-av1", "av1", AV_PIX_FMT_YUV420P},
      // vp8
      {"libvpx", "vp8", AV_PIX_FMT_YUV420P},
      // vp9
      {"vp9_qsv", "vp9", AV_PIX_FMT_NV12},
      {"libvpx-vp9", "vp9", AV_PIX_FMT_YUV420P},
  };
  return table;
}

EncodeCapability probe_encode_candidate(const EncodeCandidate& c) {
  EncodeCapability cap;
  cap.encoder_id = c.encoder_id ? c.encoder_id : "";
  cap.codec_id = c.codec_id;
  cap.supported = std::nullopt;
  cap.last_successful_stage = ProbeStage::None;
  cap.failure_reason.clear();

  const AVCodec* encoder = c.encoder_id
      ? avcodec_find_encoder_by_name(c.encoder_id)
      : nullptr;
  if (!encoder) {
    cap.failure_reason = "encoder not found";
    return cap;
  }
  cap.last_successful_stage = ProbeStage::CodecFound;

  const char* pix_name = av_get_pix_fmt_name(c.preferred_first_pix_fmt);
  cap.chosen_pix_fmt = pix_name ? pix_name : "yuv420p";
  return cap;
}

// --- JSON (de)serialization ---

// nlohmann::json is std::map-backed by default -> keys are emitted
// in sorted order. The fields below are written in the same order
// they appear in the schema, but readers must not depend on order
// either way.

json verdict_to_json(const std::optional<bool>& v) {
  if (!v.has_value()) {
    return json(nullptr);
  }
  return json(*v);
}

bool verdict_from_json(const json& j, std::optional<bool>* out) {
  if (j.is_null()) {
    *out = std::nullopt;
    return true;
  }
  if (j.is_boolean()) {
    *out = j.get<bool>();
    return true;
  }
  return false;
}

json decode_capability_to_json(const DecodeCapability& c) {
  json j = json::object();
  j["codec_id"] = c.codec_id;
  j["backend"] = backend_label(c.backend);
  j["supported"] = verdict_to_json(c.supported);
  j["last_successful_stage"] = stage_label(c.last_successful_stage);
  j["failure_reason"] = c.failure_reason;
  j["hw_pix_fmt"] = c.hw_pix_fmt;
  j["sample_asset"] = c.sample_asset;
  return j;
}

bool decode_capability_from_json(const json& j, DecodeCapability* out) {
  if (!j.is_object() || !out) {
    return false;
  }
  out->codec_id = j.value("codec_id", std::string());
  std::string backend_str = j.value("backend", std::string("none"));
  if (!backend_from_string(backend_str, &out->backend)) {
    out->backend = ProbeBackend::None;
  }
  if (!verdict_from_json(j.at("supported"), &out->supported)) {
    return false;
  }
  std::string stage_str = j.value("last_successful_stage", std::string("none"));
  if (!stage_from_string(stage_str, &out->last_successful_stage)) {
    out->last_successful_stage = ProbeStage::None;
  }
  out->failure_reason = j.value("failure_reason", std::string());
  out->hw_pix_fmt = j.value("hw_pix_fmt", std::string());
  out->sample_asset = j.value("sample_asset", std::string());
  return true;
}

json encode_capability_to_json(const EncodeCapability& c) {
  json j = json::object();
  j["encoder_id"] = c.encoder_id;
  j["codec_id"] = c.codec_id;
  j["supported"] = verdict_to_json(c.supported);
  j["last_successful_stage"] = stage_label(c.last_successful_stage);
  j["failure_reason"] = c.failure_reason;
  j["chosen_pix_fmt"] = c.chosen_pix_fmt;
  return j;
}

bool encode_capability_from_json(const json& j, EncodeCapability* out) {
  if (!j.is_object() || !out) {
    return false;
  }
  out->encoder_id = j.value("encoder_id", std::string());
  out->codec_id = j.value("codec_id", std::string());
  if (!verdict_from_json(j.at("supported"), &out->supported)) {
    return false;
  }
  std::string stage_str = j.value("last_successful_stage", std::string("none"));
  if (!stage_from_string(stage_str, &out->last_successful_stage)) {
    out->last_successful_stage = ProbeStage::None;
  }
  out->failure_reason = j.value("failure_reason", std::string());
  out->chosen_pix_fmt = j.value("chosen_pix_fmt", std::string());
  return true;
}

json gpu_identity_to_json(const GpuIdentity& g) {
  json j = json::object();
  j["adapter_luid"] = g.adapter_luid;
  j["name"] = g.name;
  // Hex-formatted so the JSON is human-readable. The adapter_luid
  // string is already a hex fingerprint; the id fields follow the
  // same convention for consistency.
  char buffer[16] = {};
  std::snprintf(buffer, sizeof(buffer), "0x%04x", g.vendor_id);
  j["vendor_id"] = buffer;
  std::snprintf(buffer, sizeof(buffer), "0x%04x", g.device_id);
  j["device_id"] = buffer;
  std::snprintf(buffer, sizeof(buffer), "0x%04x", g.subsys_id);
  j["subsys_id"] = buffer;
  std::snprintf(buffer, sizeof(buffer), "0x%04x", g.revision);
  j["revision"] = buffer;
  j["dedicated_vram"] = g.dedicated_vram;
  j["driver_version"] = g.driver_version;
  j["d3d11_device_created"] = g.d3d11_device_created;
  return j;
}

bool gpu_identity_from_json(const json& j, GpuIdentity* out) {
  if (!j.is_object() || !out) {
    return false;
  }
  out->adapter_luid = j.value("adapter_luid", std::string());
  out->name = j.value("name", std::string());
  // The serialization layer formats these as `"0x1234"` so the JSON
  // is human-readable; parse the hex on read.
  auto parse_hex = [](const json& value, std::uint32_t fallback) {
    if (value.is_string()) {
      const std::string& s = value.get_ref<const std::string&>();
      // Skip the optional "0x" / "0X" prefix.
      const char* start = s.c_str();
      if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        start += 2;
      }
      try {
        return static_cast<std::uint32_t>(std::stoul(start, nullptr, 16));
      } catch (...) {
        return fallback;
      }
    }
    if (value.is_number_unsigned()) {
      return static_cast<std::uint32_t>(value.get<std::uint64_t>());
    }
    if (value.is_number_integer()) {
      return static_cast<std::uint32_t>(value.get<std::int64_t>());
    }
    return fallback;
  };
  out->vendor_id = parse_hex(j.value("vendor_id", json(0)), 0);
  out->device_id = parse_hex(j.value("device_id", json(0)), 0);
  out->subsys_id = parse_hex(j.value("subsys_id", json(0)), 0);
  out->revision = parse_hex(j.value("revision", json(0)), 0);
  out->dedicated_vram = j.value("dedicated_vram", std::uint64_t{0});
  out->driver_version = j.value("driver_version", std::string());
  out->d3d11_device_created = j.value("d3d11_device_created", false);
  return true;
}

}  // namespace

// --- public to_json / from_json ---

std::string to_json(const HardwareCapsSnapshot& snap) {
  json j = json::object();
  j["schema_version"] = snap.schema_version;
  json ffmpeg = json::object();
  ffmpeg["avcodec_version"] = snap.ffmpeg_avcodec_version;
  ffmpeg["avformat_version"] = snap.ffmpeg_avformat_version;
  ffmpeg["avutil_version"] = snap.ffmpeg_avutil_version;
  ffmpeg["configuration_hash"] = snap.ffmpeg_configuration_hash;
  j["ffmpeg"] = std::move(ffmpeg);
  json system = json::object();
  system["os"] = snap.os_name;
  system["os_version"] = snap.os_version;
  system["arch"] = snap.cpu_arch;
  j["system"] = std::move(system);
  j["probe_assets_hash"] = snap.probe_assets_hash;
  j["app_version"] = snap.app_version;

  json gpus = json::array();
  for (const GpuIdentity& g : snap.gpus) {
    gpus.push_back(gpu_identity_to_json(g));
  }
  j["gpus"] = std::move(gpus);

  json results = json::object();
  json decode = json::array();
  for (const DecodeCapability& c : snap.decode) {
    decode.push_back(decode_capability_to_json(c));
  }
  results["decode"] = std::move(decode);
  json encode = json::array();
  for (const EncodeCapability& c : snap.encode) {
    encode.push_back(encode_capability_to_json(c));
  }
  results["encode"] = std::move(encode);
  j["results"] = std::move(results);

  j["captured_at_unix_ms"] = snap.captured_at_unix_ms;
  return j.dump();
}

bool from_json(const std::string& text, HardwareCapsSnapshot* out) {
  if (!out) {
    return false;
  }
  json j;
  try {
    j = json::parse(text);
  } catch (const json::exception&) {
    return false;
  }
  if (!j.is_object()) {
    return false;
  }
  out->schema_version = j.value("schema_version", 0u);
  if (out->schema_version != 1u) {
    return false;
  }
  out->app_version = j.value("app_version", std::string());
  out->probe_assets_hash = j.value("probe_assets_hash", std::string());
  out->captured_at_unix_ms = j.value("captured_at_unix_ms", std::int64_t{0});

  if (j.contains("ffmpeg") && j["ffmpeg"].is_object()) {
    const json& ffmpeg = j["ffmpeg"];
    out->ffmpeg_avcodec_version = ffmpeg.value("avcodec_version", std::string());
    out->ffmpeg_avformat_version = ffmpeg.value("avformat_version", std::string());
    out->ffmpeg_avutil_version = ffmpeg.value("avutil_version", std::string());
    out->ffmpeg_configuration_hash = ffmpeg.value("configuration_hash", std::string());
  }

  if (j.contains("system") && j["system"].is_object()) {
    const json& system = j["system"];
    out->os_name = system.value("os", std::string());
    out->os_version = system.value("os_version", std::string());
    out->cpu_arch = system.value("arch", std::string());
  }

  out->gpus.clear();
  if (j.contains("gpus") && j["gpus"].is_array()) {
    for (const json& g : j["gpus"]) {
      GpuIdentity identity;
      if (gpu_identity_from_json(g, &identity)) {
        out->gpus.push_back(std::move(identity));
      }
    }
  }

  out->decode.clear();
  out->encode.clear();
  if (j.contains("results") && j["results"].is_object()) {
    const json& results = j["results"];
    if (results.contains("decode") && results["decode"].is_array()) {
      for (const json& c : results["decode"]) {
        DecodeCapability cap;
        if (decode_capability_from_json(c, &cap)) {
          out->decode.push_back(std::move(cap));
        }
      }
    }
    if (results.contains("encode") && results["encode"].is_array()) {
      for (const json& c : results["encode"]) {
        EncodeCapability cap;
        if (encode_capability_from_json(c, &cap)) {
          out->encode.push_back(std::move(cap));
        }
      }
    }
  }

  return true;
}

const char* probe_backend_to_string(ProbeBackend backend) {
  return probe_backend_to_string_impl(backend);
}

const char* probe_stage_to_string(ProbeStage stage) {
  return probe_stage_to_string_impl(stage);
}

// --- public static pass entry points ---

std::vector<DecodeCapability> run_decode_static_pass() {
  ffmpeg_utils::init_once();
  std::vector<DecodeCapability> results;
  results.reserve(decode_candidate_table().size());
  for (const DecodeCandidate& c : decode_candidate_table()) {
    results.push_back(probe_decode_candidate(c));
  }
  return results;
}

std::vector<EncodeCapability> run_encode_static_pass() {
  ffmpeg_utils::init_once();
  std::vector<EncodeCapability> results;
  results.reserve(encode_candidate_table().size());
  for (const EncodeCandidate& c : encode_candidate_table()) {
    results.push_back(probe_encode_candidate(c));
  }
  return results;
}

}  // namespace AnimationAPP::media
