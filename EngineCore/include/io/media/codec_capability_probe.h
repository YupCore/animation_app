#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace AnimationAPP::media {
	// we assume this list will not change or change so rarely this assumption might be acceptable
	static constexpr const char* kAssetFilenames[] = {
	  "probe_h264_8bit_420.mp4",
	  "probe_hevc_main_8bit_420.mp4",
	  "probe_hevc_main10_10bit_420.mp4",
	  "probe_vp8_8bit_420.webm",
	  "probe_vp9_profile0_8bit_420.webm",
	  "probe_vp9_profile2_10bit_420.webm",
	  "probe_av1_main_8bit_420.mkv",
	  "probe_av1_main10_10bit_420.mkv",
	};

	enum class DecodeBackend : std::uint8_t {
		None = 0,
		D3D11VA = 1,
		D3D12VA = 2,
		DXVA2 = 3,
		QSV = 4,
		CUDA = 5,
		Vulkan = 6,
	};

	enum class CodecId : std::uint8_t {
		None = 0,
		H264 = 1,
		HEVC = 2,
		VP8 = 3,
		VP9 = 4,
		AV1 = 5,
	};

	enum class EncodeBackend : std::uint8_t {
		None = 0,
		Software = 1,
		NVENC = 2,
		QSV = 3,
		AMF = 4,
		MediaFoundation = 5,
	};

	enum class EncoderId : std::uint8_t {
		None = 0,

		// Software
		LibOpenH264,
		LibVpxVp8,
		LibVpxVp9,
		LibAomAv1,
		LibSvtAv1,

		// NVIDIA
		H264Nvenc,
		HevcNvenc,
		Av1Nvenc,

		// Intel
		H264Qsv,
		HevcQsv,
		Vp9Qsv,
		Av1Qsv,

		// AMD
		H264Amf,
		HevcAmf,
		Av1Amf,

		// Windows Media Foundation
		H264Mf,
		HevcMf,
		Av1Mf,
	};

	// One row of the decode capability matrix (codec x backend). The
	// `sample_asset` field is the relative filename inside
	struct DecodeCapability {
		CodecId codec_id = CodecId::None;
		DecodeBackend backend = DecodeBackend::None;

		// Empty means "use generic decoder from AVCodecID".
		// Non-empty means "use avcodec_find_decoder_by_name(decoder_id.c_str())".
		std::string decoder_id;

		bool supported = false;
		std::string failure_reason;
		std::string hw_pix_fmt;
		std::string sample_asset;
	};

	struct EncodeCapability {
		std::string encoder_id; // e.g. "h264_nvenc", "libsvtav1"
		CodecId codec_id = CodecId::None; // e.g. "h264", "av1"
		bool supported = false;
		std::string failure_reason;
		std::string chosen_pix_fmt;
	};

	// GPU identity used as a cache key. `driver_version` is the UMD version
	// hex from IDXGIAdapter::CheckInterfaceSupport(__uuidof(IDXGIDevice)).
	struct GpuIdentity {
		std::string adapter_luid; // 16-char lowercase hex
		std::string name;
		std::uint32_t vendor_id = 0;
		std::uint32_t device_id = 0;
		std::uint32_t subsys_id = 0;
		std::uint32_t revision = 0;
		std::uint64_t dedicated_vram = 0; // bytes
		std::string driver_version;
		bool d3d11_device_created = false;
	};

	struct WinVerInfo {
		std::uint32_t major = 0;
		std::uint32_t minor = 0;
		std::uint32_t build = 0;
		std::string szCSDVersion;
	};

	struct HardwareCapsFingerprint {
		std::uint32_t schema_version = 1;
		std::uint32_t probe_version = 2;

		std::uint64_t ffmpeg_configuration_hash = 0;
		std::uint64_t probe_assets_hash = 0;

		WinVerInfo windows_version;
		std::string cpu_arch;

		std::vector<GpuIdentity> gpus;
	};

	// Snapshot of the FFmpeg hardware capabilities. This is the single data structure that the prober produces and the engine consumes. It contains
	// all the static + dynamic probe results, plus system info and the GPU list for cache key purposes. 
	struct HardwareCapabilities {
		std::uint32_t schema_version = 1;
		std::uint32_t probe_version = 2;
		std::uint64_t ffmpeg_configuration_hash = 0;
		WinVerInfo os_version;
		std::string cpu_arch; // e.g. "x86_64"
		std::uint64_t probe_assets_hash = 0;
		std::vector <GpuIdentity> gpus;
		std::vector <DecodeCapability> decode;
		std::vector <EncodeCapability> encode;
		std::int64_t captured_at_unix_ms = 0;
	};

	enum class HardwareCapsCacheDecisionKind : std::uint8_t {
		UseCache,
		Reprobe,
	};

	struct HardwareCapsCacheDecision {
		HardwareCapsCacheDecisionKind kind = HardwareCapsCacheDecisionKind::Reprobe;
		std::string reason;
	};

	struct HardwareCapsProbeProgress {
		bool active = false;
		std::uint32_t completed_steps = 0;
		std::uint32_t total_steps = 0;
		std::string phase;
		std::string detail;
	};

	using HardwareCapsProgressCallback =
		std::function<void(const HardwareCapsProbeProgress&)>;

	std::string to_json(const HardwareCapabilities& caps);
	bool from_json(const std::string& text, HardwareCapabilities* out);

	HardwareCapabilities probe_hardware_caps(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus,
		const HardwareCapsProgressCallback& progress_callback = {});

	HardwareCapsFingerprint collect_hardware_caps_fingerprint(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus);

	HardwareCapsCacheDecision decide_hardware_caps_cache(
		const HardwareCapabilities* cached_caps,
		const HardwareCapsFingerprint& current,
		bool manual_reset_requested);

} // namespace AnimationAPP::media
