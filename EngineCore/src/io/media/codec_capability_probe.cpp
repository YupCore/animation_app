#include "io/media/codec_capability_probe.h"

#include "io/media/ffmpeg_memory_format.h"
#include "io/media/ffmpeg_utils.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/pixfmt.h>
}

namespace AnimationAPP::media {

	using nlohmann::json;

	// --- system info gathering ---

#ifdef _WIN32
#include <common/utilities.h>
#include <winternl.h>
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

	std::string query_windows_version()
	{
		using RtlGetVersionFn = NTSTATUS(WINAPI*)(PRTL_OSVERSIONINFOW);

		HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
		if (!ntdll) {
			return "unknown";
		}

		auto rtl_get_version = reinterpret_cast<RtlGetVersionFn>(
			GetProcAddress(ntdll, "RtlGetVersion")
			);

		if (!rtl_get_version) {
			return "unknown";
		}

		RTL_OSVERSIONINFOW info{};
		info.dwOSVersionInfoSize = sizeof(info);

		NTSTATUS status = rtl_get_version(&info);
		if (!NT_SUCCESS(status)) {
			return "unknown";
		}

		return std::to_string(info.dwMajorVersion) + "." +
			std::to_string(info.dwMinorVersion) + "." +
			std::to_string(info.dwBuildNumber) + " " +
			AnimationAPP::Utilities::WideToUtf8(info.szCSDVersion);
	}

#endif

	std::string query_os_name() {
#ifdef _WIN32
		return "windows";
#else
		return "unknown";
#endif
	}

	std::string query_os_version() {
#ifdef _WIN32
		return query_windows_version();
#else
		return "unknown";
#endif
	}

	std::string query_cpu_arch() {
#if defined(_M_X64) || defined(__x86_64__) || defined(__amd64__)
		return "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__)
		return "arm64";
#elif defined(_M_IX86) || defined(__i386__)
		return "x86";
#else
		return "unknown";
#endif
	}

	std::int64_t query_unix_ms_now() {
		using namespace std::chrono;
		return duration_cast<milliseconds>(
			system_clock::now().time_since_epoch())
			.count();
	}

	std::uint64_t query_ffmpeg_config_hash() {
		// Hash over a concatenation of the three FFmpeg configuration
		// strings. The 64-char hex digest is part of the cache key, so a
		// rebuild of FFmpeg itself invalidates the cache.
		std::string combined;
		combined.reserve(1024);
		if (const char* s = avformat_configuration()) {
			combined.append("avformat:");
			combined.append(s);
		}
		if (const char* s = avcodec_configuration()) {
			combined.append("|avcodec:");
			combined.append(s);
		}
		if (const char* s = av_version_info()) {
			combined.append("|avutil:");
			combined.append(s);
		}
		return AnimationAPP::hash_string(std::string_view(combined.data(), combined.size()));
	}

	std::uint64_t query_probe_assets_hash(
		const std::filesystem::path& test_media_dir) {
		std::uint64_t hash = AnimationAPP::kHashSeed64;

		// Version the hash layout so future changes invalidate old cache entries.
		hash = AnimationAPP::hash_combine(hash, 1u);

		for (const char* name : kAssetFilenames) {
			const std::filesystem::path asset_path = test_media_dir / name;

			// Keep asset identity/order explicit instead of hashing one ambiguous
			// concatenated byte stream.
			hash = AnimationAPP::hash_combine_string(hash, name);

			std::ifstream file(asset_path, std::ios::binary);
			if (!file) {
				// Missing/unreadable asset participates in the hash.
				hash = AnimationAPP::hash_combine(hash, 0u);
				continue;
			}

			hash = AnimationAPP::hash_combine(hash, 1u);

			constexpr std::size_t kChunk = 64 * 1024;
			std::array<std::uint8_t, kChunk> buffer{};

			std::uint64_t total_bytes = 0;

			while (file) {
				file.read(
					reinterpret_cast<char*>(buffer.data()),
					static_cast<std::streamsize>(buffer.size()));

				const std::streamsize got = file.gcount();
				if (got > 0) {
					const auto got_size = static_cast<std::size_t>(got);

					hash = AnimationAPP::hash_bytes(buffer.data(), got_size, hash);
					total_bytes += static_cast<std::uint64_t>(got_size);
				}
			}

			// Boundary marker. Prevents accidental ambiguity between differently
			// split asset contents.
			hash = AnimationAPP::hash_combine(hash, total_bytes);
		}

		return hash;
	}

	std::vector<DecodeCapability> make_default_decode_capabilities() {
		std::vector<DecodeCapability> dec_caps_arr;

		auto add = [&](CodecId codec,
			DecodeBackend backend,
			const char* decoder_id,
			const char* hw_pix_fmt,
			const char* sample_asset) {
				DecodeCapability cap;
				cap.codec_id = codec;
				cap.backend = backend;
				cap.decoder_id = decoder_id ? decoder_id : "";
				cap.supported = false;
				cap.failure_reason = "not probed yet";
				cap.hw_pix_fmt = hw_pix_fmt ? hw_pix_fmt : "";
				cap.sample_asset = sample_asset ? sample_asset : "";
				dec_caps_arr.push_back(std::move(cap));
			};

		// H.264 8-bit 4:2:0
		add(CodecId::H264, DecodeBackend::D3D11VA, "h264", "d3d11", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::D3D12VA, "h264", "d3d12", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::DXVA2, "h264", "dxva2_vld", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::QSV, "h264_qsv", "qsv", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::CUDA, "h264", "cuda", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::CUDA, "h264_cuvid", "cuda", "probe_h264_8bit_420.mp4");
		add(CodecId::H264, DecodeBackend::Vulkan, "h264", "vulkan", "probe_h264_8bit_420.mp4");

		// HEVC Main 8-bit 4:2:0
		add(CodecId::HEVC, DecodeBackend::D3D11VA, "hevc", "d3d11", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::D3D12VA, "hevc", "d3d12", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::DXVA2, "hevc", "dxva2_vld", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::QSV, "hevc_qsv", "qsv", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc", "cuda", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc_cuvid", "cuda", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::Vulkan, "hevc", "vulkan", "probe_hevc_main_8bit_420.mp4");

		// HEVC Main10 10-bit 4:2:0
		add(CodecId::HEVC, DecodeBackend::D3D11VA, "hevc", "d3d11", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::D3D12VA, "hevc", "d3d12", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::DXVA2, "hevc", "dxva2_vld", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::QSV, "hevc_qsv", "qsv", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc", "cuda", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc_cuvid", "cuda", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::Vulkan, "hevc", "vulkan", "probe_hevc_main10_10bit_420.mp4");

		// VP8 8-bit 4:2:0
		add(CodecId::VP8, DecodeBackend::D3D11VA, "vp8", "d3d11", "probe_vp8_8bit_420.webm");
		add(CodecId::VP8, DecodeBackend::D3D12VA, "vp8", "d3d12", "probe_vp8_8bit_420.webm");
		add(CodecId::VP8, DecodeBackend::DXVA2, "vp8", "dxva2_vld", "probe_vp8_8bit_420.webm");
		add(CodecId::VP8, DecodeBackend::CUDA, "vp8", "cuda", "probe_vp8_8bit_420.webm");
		add(CodecId::VP8, DecodeBackend::CUDA, "vp8_cuvid", "cuda", "probe_vp8_8bit_420.webm");
		add(CodecId::VP8, DecodeBackend::Vulkan, "vp8", "vulkan", "probe_vp8_8bit_420.webm");

		// VP9 Profile 0, 8-bit 4:2:0
		add(CodecId::VP9, DecodeBackend::D3D11VA, "vp9", "d3d11", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::D3D12VA, "vp9", "d3d12", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::DXVA2, "vp9", "dxva2_vld", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::QSV, "vp9_qsv", "qsv", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9", "cuda", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9_cuvid", "cuda", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::Vulkan, "vp9", "vulkan", "probe_vp9_profile0_8bit_420.webm");

		// VP9 Profile 2, 10-bit 4:2:0
		add(CodecId::VP9, DecodeBackend::D3D11VA, "vp9", "d3d11", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::D3D12VA, "vp9", "d3d12", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::DXVA2, "vp9", "dxva2_vld", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::QSV, "vp9_qsv", "qsv", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9", "cuda", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9_cuvid", "cuda", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::Vulkan, "vp9", "vulkan", "probe_vp9_profile2_10bit_420.webm");

		// AV1 Main 8-bit 4:2:0
		add(CodecId::AV1, DecodeBackend::D3D11VA, "av1", "d3d11", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::D3D12VA, "av1", "d3d12", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::QSV, "av1_qsv", "qsv", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1", "cuda", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1_cuvid", "cuda", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::Vulkan, "av1", "vulkan", "probe_av1_main_8bit_420.mkv");

		// AV1 Main10 10-bit 4:2:0
		add(CodecId::AV1, DecodeBackend::D3D11VA, "av1", "d3d11", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::D3D12VA, "av1", "d3d12", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::QSV, "av1_qsv", "qsv", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1", "cuda", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1_cuvid", "cuda", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::Vulkan, "av1", "vulkan", "probe_av1_main10_10bit_420.mkv");

		return dec_caps_arr;
	}

	std::vector<EncodeCapability> make_default_encode_capabilities() {
		std::vector<EncodeCapability> enc_caps_arr;

		auto add = [&](const char* encoder_id,
			CodecId codec,
			const char* chosen_pix_fmt) {
				EncodeCapability cap;
				cap.encoder_id = encoder_id ? encoder_id : "";
				cap.codec_id = codec;
				cap.supported = false;
				cap.failure_reason = "not probed yet";
				cap.chosen_pix_fmt = chosen_pix_fmt ? chosen_pix_fmt : "";
				enc_caps_arr.push_back(std::move(cap));
			};

		// NVIDIA NVENC
		add("h264_nvenc", CodecId::H264, "nv12");
		add("hevc_nvenc", CodecId::HEVC, "nv12");
		add("av1_nvenc", CodecId::AV1, "nv12");

		// Intel QSV
		add("h264_qsv", CodecId::H264, "nv12");
		add("hevc_qsv", CodecId::HEVC, "nv12");
		add("vp9_qsv", CodecId::VP9, "nv12");
		add("av1_qsv", CodecId::AV1, "nv12");

		// AMD AMF
		add("h264_amf", CodecId::H264, "nv12");
		add("hevc_amf", CodecId::HEVC, "nv12");
		add("av1_amf", CodecId::AV1, "nv12");

		// Windows Media Foundation
		add("h264_mf", CodecId::H264, "nv12");
		add("hevc_mf", CodecId::HEVC, "nv12");
		add("av1_mf", CodecId::AV1, "nv12");

		// Software encoders: static availability only, no startup dynamic probe needed.
		add("libopenh264", CodecId::H264, "yuv420p");
		add("libvpx", CodecId::VP8, "yuv420p");
		add("libvpx-vp9", CodecId::VP9, "yuv420p");
		add("libaom-av1", CodecId::AV1, "yuv420p");
		add("libsvtav1", CodecId::AV1, "yuv420p");

		return enc_caps_arr;
	}


	std::vector<DecodeCapability> run_decode_pass() {

	}

	std::vector<EncodeCapability> run_encode_pass() {

	}


	HardwareCapabilities probe_hardware_caps(
		const std::filesystem::path& test_media_dir,
		const std::vector<GpuIdentity>& gpus) {

		ffmpeg_utils::init_once();
		HardwareCapabilities snap;
		snap.schema_version = 1u;
		snap.ffmpeg_configuration_hash = query_ffmpeg_config_hash();
		snap.os_name = query_os_name();
		snap.os_version = query_os_version();
		snap.cpu_arch = query_cpu_arch();
		snap.probe_assets_hash = query_probe_assets_hash(test_media_dir);
		snap.gpus = gpus;
		snap.captured_at_unix_ms = query_unix_ms_now();

		snap.decode = run_decode_pass();

		snap.encode = run_encode_pass();

		return snap;
	}


#pragma region JSON
	NLOHMANN_JSON_SERIALIZE_ENUM(DecodeBackend, {
		{DecodeBackend::None,    "None"},
		{DecodeBackend::D3D11VA, "D3D11VA"},
		{DecodeBackend::D3D12VA, "D3D12VA"},
		{DecodeBackend::DXVA2,   "DXVA2"},
		{DecodeBackend::QSV,     "QSV"},
		{DecodeBackend::CUDA,    "CUDA"},
		{DecodeBackend::Vulkan,  "Vulkan"},
		});

	NLOHMANN_JSON_SERIALIZE_ENUM(CodecId, {
		{CodecId::None, "None"},
		{CodecId::H264, "H264"},
		{CodecId::HEVC, "HEVC"},
		{CodecId::VP8,  "VP8"},
		{CodecId::VP9,  "VP9"},
		{CodecId::AV1,  "AV1"},
		});

	NLOHMANN_JSON_SERIALIZE_ENUM(EncodeBackend, {
		{EncodeBackend::None,             "None"},
		{EncodeBackend::Software,         "Software"},
		{EncodeBackend::NVENC,            "NVENC"},
		{EncodeBackend::QSV,              "QSV"},
		{EncodeBackend::AMF,              "AMF"},
		{EncodeBackend::MediaFoundation,  "MediaFoundation"},
		});

	NLOHMANN_JSON_SERIALIZE_ENUM(EncoderId, {
		{EncoderId::None,        "None"},
		{EncoderId::LibOpenH264, "LibOpenH264"},
		{EncoderId::LibVpxVp8,   "LibVpxVp8"},
		{EncoderId::LibVpxVp9,   "LibVpxVp9"},
		{EncoderId::LibAomAv1,   "LibAomAv1"},
		{EncoderId::LibSvtAv1,   "LibSvtAv1"},
		{EncoderId::H264Nvenc,   "H264Nvenc"},
		{EncoderId::HevcNvenc,   "HevcNvenc"},
		{EncoderId::Av1Nvenc,    "Av1Nvenc"},
		{EncoderId::H264Qsv,     "H264Qsv"},
		{EncoderId::HevcQsv,     "HevcQsv"},
		{EncoderId::Vp9Qsv,      "Vp9Qsv"},
		{EncoderId::Av1Qsv,      "Av1Qsv"},
		{EncoderId::H264Amf,     "H264Amf"},
		{EncoderId::HevcAmf,     "HevcAmf"},
		{EncoderId::Av1Amf,      "Av1Amf"},
		{EncoderId::H264Mf,      "H264Mf"},
		{EncoderId::HevcMf,      "HevcMf"},
		{EncoderId::Av1Mf,       "Av1Mf"},
		});

	// ---------------------------------------------------------------------------
	// 2. Struct serialization (plain free functions)
	// ---------------------------------------------------------------------------

	inline void to_json(nlohmann::json& j, const DecodeCapability& d) {
		j = nlohmann::json{
			{"codec_id",       d.codec_id},
			{"backend",        d.backend},
			{"decoder_id",     d.decoder_id},
			{"supported",      d.supported},
			{"failure_reason", d.failure_reason},
			{"hw_pix_fmt",     d.hw_pix_fmt},
			{"sample_asset",   d.sample_asset}
		};
	}

	inline void from_json(const nlohmann::json& j, DecodeCapability& d) {
		j.at("codec_id").get_to(d.codec_id);
		j.at("backend").get_to(d.backend);
		j.at("decoder_id").get_to(d.decoder_id);
		j.at("supported").get_to(d.supported);
		j.at("failure_reason").get_to(d.failure_reason);
		j.at("hw_pix_fmt").get_to(d.hw_pix_fmt);
		j.at("sample_asset").get_to(d.sample_asset);
	}

	// ---------------------------------------------------------------------------
	inline void to_json(nlohmann::json& j, const EncodeCapability& e) {
		j = nlohmann::json{
			{"encoder_id",     e.encoder_id},
			{"codec_id",       e.codec_id},
			{"supported",      e.supported},
			{"failure_reason", e.failure_reason},
			{"chosen_pix_fmt", e.chosen_pix_fmt}
		};
	}

	inline void from_json(const nlohmann::json& j, EncodeCapability& e) {
		j.at("encoder_id").get_to(e.encoder_id);
		j.at("codec_id").get_to(e.codec_id);
		j.at("supported").get_to(e.supported);
		j.at("failure_reason").get_to(e.failure_reason);
		j.at("chosen_pix_fmt").get_to(e.chosen_pix_fmt);
	}

	// ---------------------------------------------------------------------------
	inline void to_json(nlohmann::json& j, const GpuIdentity& g) {
		j = nlohmann::json{
			{"adapter_luid",          g.adapter_luid},
			{"name",                  g.name},
			{"vendor_id",             g.vendor_id},
			{"device_id",             g.device_id},
			{"subsys_id",             g.subsys_id},
			{"revision",              g.revision},
			{"dedicated_vram",        g.dedicated_vram},
			{"driver_version",        g.driver_version},
			{"d3d11_device_created",  g.d3d11_device_created}
		};
	}

	inline void from_json(const nlohmann::json& j, GpuIdentity& g) {
		j.at("adapter_luid").get_to(g.adapter_luid);
		j.at("name").get_to(g.name);
		j.at("vendor_id").get_to(g.vendor_id);
		j.at("device_id").get_to(g.device_id);
		j.at("subsys_id").get_to(g.subsys_id);
		j.at("revision").get_to(g.revision);
		j.at("dedicated_vram").get_to(g.dedicated_vram);
		j.at("driver_version").get_to(g.driver_version);
		j.at("d3d11_device_created").get_to(g.d3d11_device_created);
	}

	// ---------------------------------------------------------------------------
	void to_json(nlohmann::json& j, const HardwareCapabilities& h) {
		j = nlohmann::json{
			{"schema_version",            h.schema_version},
			{"ffmpeg_configuration_hash", h.ffmpeg_configuration_hash},
			{"os_name",                   h.os_name},
			{"os_version",                h.os_version},
			{"cpu_arch",                  h.cpu_arch},
			{"probe_assets_hash",         h.probe_assets_hash},
			{"gpus",                      h.gpus},
			{"decode",                    h.decode},
			{"encode",                    h.encode},
			{"captured_at_unix_ms",       h.captured_at_unix_ms}
		};
	}

	void from_json(const nlohmann::json& j, HardwareCapabilities& h) {
		j.at("schema_version").get_to(h.schema_version);
		j.at("ffmpeg_configuration_hash").get_to(h.ffmpeg_configuration_hash);
		j.at("os_name").get_to(h.os_name);
		j.at("os_version").get_to(h.os_version);
		j.at("cpu_arch").get_to(h.cpu_arch);
		j.at("probe_assets_hash").get_to(h.probe_assets_hash);
		j.at("gpus").get_to(h.gpus);
		j.at("decode").get_to(h.decode);
		j.at("encode").get_to(h.encode);
		j.at("captured_at_unix_ms").get_to(h.captured_at_unix_ms);
	}


	std::string to_json(const HardwareCapabilities& caps)
	{
		nlohmann::json j = caps;
		std::string json_str = j.dump();
		return json_str;
	}

	bool from_json(const std::string& text, HardwareCapabilities* out)
	{
		try {
			nlohmann::json j = nlohmann::json::parse(text);
			*out = j.get<HardwareCapabilities>();
			return true;
		}
		catch (const std::exception& e) {
			// Handle parsing errors if necessary
			return false;
		}
	}
#pragma endregion JSON

}  // namespace AnimationAPP::media
