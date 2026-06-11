#include "io/media/codec_capability_probe.h"
#include <common/utilities.h>
#include <winternl.h>

#include "io/media/ffmpeg_memory_format.h"
#include "io/media/ffmpeg_utils.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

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

	WinVerInfo query_windows_version()
	{
		using RtlGetVersionFn = NTSTATUS(WINAPI*)(PRTL_OSVERSIONINFOW);

		HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
		if (!ntdll) {
			return WinVerInfo{ 0, 0, 0, "unknown" };
		}

		auto rtl_get_version = reinterpret_cast<RtlGetVersionFn>(
			GetProcAddress(ntdll, "RtlGetVersion")
			);

		if (!rtl_get_version) {
			return WinVerInfo{ 0, 0, 0, "unknown" };
		}

		RTL_OSVERSIONINFOW info{};
		info.dwOSVersionInfoSize = sizeof(info);

		NTSTATUS status = rtl_get_version(&info);
		if (!NT_SUCCESS(status)) {
			return WinVerInfo{ 0, 0, 0, "unknown" };
		}

		return WinVerInfo{
			info.dwMajorVersion,
			info.dwMinorVersion,
			info.dwBuildNumber,
			AnimationAPP::Utilities::WideToUtf8(info.szCSDVersion)
		};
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
		if (const char* s = avutil_configuration()) {
			combined.append("|avutil:");
			combined.append(s);
		}
		return AnimationAPP::hash_string(std::string_view(combined.data(), combined.size()));
	}

	std::uint64_t query_probe_assets_hash(
		const fs::path& test_media_dir) {
		std::uint64_t hash = AnimationAPP::kHashSeed64;

		// Version the hash layout so future changes invalidate old cache entries.
		hash = AnimationAPP::hash_combine(hash, 1u);

		for (const char* name : kAssetFilenames) {
			const fs::path asset_path = test_media_dir / name;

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
		add(CodecId::H264, DecodeBackend::Vulkan, "h264", "vulkan", "probe_h264_8bit_420.mp4");

		// HEVC Main 8-bit 4:2:0
		add(CodecId::HEVC, DecodeBackend::D3D11VA, "hevc", "d3d11", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::D3D12VA, "hevc", "d3d12", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::DXVA2, "hevc", "dxva2_vld", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::QSV, "hevc_qsv", "qsv", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc", "cuda", "probe_hevc_main_8bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::Vulkan, "hevc", "vulkan", "probe_hevc_main_8bit_420.mp4");

		// HEVC Main10 10-bit 4:2:0
		add(CodecId::HEVC, DecodeBackend::D3D11VA, "hevc", "d3d11", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::D3D12VA, "hevc", "d3d12", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::DXVA2, "hevc", "dxva2_vld", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::QSV, "hevc_qsv", "qsv", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::CUDA, "hevc", "cuda", "probe_hevc_main10_10bit_420.mp4");
		add(CodecId::HEVC, DecodeBackend::Vulkan, "hevc", "vulkan", "probe_hevc_main10_10bit_420.mp4");

		// VP8 8-bit 4:2:0
		add(CodecId::VP8, DecodeBackend::CUDA, "vp8", "cuda", "probe_vp8_8bit_420.webm");

		// VP9 Profile 0, 8-bit 4:2:0
		add(CodecId::VP9, DecodeBackend::D3D11VA, "vp9", "d3d11", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::D3D12VA, "vp9", "d3d12", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::DXVA2, "vp9", "dxva2_vld", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::QSV, "vp9_qsv", "qsv", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9", "cuda", "probe_vp9_profile0_8bit_420.webm");
		add(CodecId::VP9, DecodeBackend::Vulkan, "vp9", "vulkan", "probe_vp9_profile0_8bit_420.webm");

		// VP9 Profile 2, 10-bit 4:2:0
		add(CodecId::VP9, DecodeBackend::D3D11VA, "vp9", "d3d11", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::D3D12VA, "vp9", "d3d12", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::DXVA2, "vp9", "dxva2_vld", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::QSV, "vp9_qsv", "qsv", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::CUDA, "vp9", "cuda", "probe_vp9_profile2_10bit_420.webm");
		add(CodecId::VP9, DecodeBackend::Vulkan, "vp9", "vulkan", "probe_vp9_profile2_10bit_420.webm");

		// AV1 Main 8-bit 4:2:0
		add(CodecId::AV1, DecodeBackend::D3D11VA, "av1", "d3d11", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::D3D12VA, "av1", "d3d12", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::QSV, "av1_qsv", "qsv", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1", "cuda", "probe_av1_main_8bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::Vulkan, "av1", "vulkan", "probe_av1_main_8bit_420.mkv");

		// AV1 Main10 10-bit 4:2:0
		add(CodecId::AV1, DecodeBackend::D3D11VA, "av1", "d3d11", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::D3D12VA, "av1", "d3d12", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::QSV, "av1_qsv", "qsv", "probe_av1_main10_10bit_420.mkv");
		add(CodecId::AV1, DecodeBackend::CUDA, "av1", "cuda", "probe_av1_main10_10bit_420.mkv");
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

#pragma region ffmpeg_boilerplate
	namespace {
		constexpr int kMaxDecodeProbePackets = 192;

		struct DecodeProbeFormatState {
			AVPixelFormat wanted_pix_fmt = AV_PIX_FMT_NONE;
		};

		const char* codec_name(CodecId codec) {
			switch (codec) {
			case CodecId::H264: return "h264";
			case CodecId::HEVC: return "hevc";
			case CodecId::VP8:  return "vp8";
			case CodecId::VP9:  return "vp9";
			case CodecId::AV1:  return "av1";
			default:            return "unknown";
			}
		}

		AVCodecID to_av_codec_id(CodecId codec) {
			switch (codec) {
			case CodecId::H264: return AV_CODEC_ID_H264;
			case CodecId::HEVC: return AV_CODEC_ID_HEVC;
			case CodecId::VP8:  return AV_CODEC_ID_VP8;
			case CodecId::VP9:  return AV_CODEC_ID_VP9;
			case CodecId::AV1:  return AV_CODEC_ID_AV1;
			default:            return AV_CODEC_ID_NONE;
			}
		}

		AVHWDeviceType to_av_hwdevice_type(DecodeBackend backend) {
			switch (backend) {
			case DecodeBackend::D3D11VA: return AV_HWDEVICE_TYPE_D3D11VA;
			case DecodeBackend::D3D12VA: return AV_HWDEVICE_TYPE_D3D12VA;
			case DecodeBackend::DXVA2:   return AV_HWDEVICE_TYPE_DXVA2;
			case DecodeBackend::QSV:     return AV_HWDEVICE_TYPE_QSV;
			case DecodeBackend::CUDA:    return AV_HWDEVICE_TYPE_CUDA;
			case DecodeBackend::Vulkan:  return AV_HWDEVICE_TYPE_VULKAN;
			default:                     return AV_HWDEVICE_TYPE_NONE;
			}
		}

		const char* backend_name(DecodeBackend backend) {
			switch (backend) {
			case DecodeBackend::D3D11VA: return "d3d11va";
			case DecodeBackend::D3D12VA: return "d3d12va";
			case DecodeBackend::DXVA2:   return "dxva2";
			case DecodeBackend::QSV:     return "qsv";
			case DecodeBackend::CUDA:    return "cuda";
			case DecodeBackend::Vulkan:  return "vulkan";
			default:                     return "none";
			}
		}

		const char* hwdevice_type_name(AVHWDeviceType type) {
			const char* name = av_hwdevice_get_type_name(type);
			return name ? name : "unknown";
		}

		void report_progress(
			const HardwareCapsProgressCallback& callback,
			bool active,
			std::uint32_t completed_steps,
			std::uint32_t total_steps,
			std::string phase,
			std::string detail) {
			if (!callback) {
				return;
			}

			HardwareCapsProbeProgress progress;
			progress.active = active;
			progress.completed_steps = completed_steps;
			progress.total_steps = total_steps;
			progress.phase = std::move(phase);
			progress.detail = std::move(detail);
			callback(progress);
		}

		std::string describe_decode_progress(const DecodeCapability& cap) {
			return std::string(codec_name(cap.codec_id)) + " / " +
				backend_name(cap.backend);
		}

		std::string describe_encode_progress(const EncodeCapability& cap) {
			return cap.encoder_id.empty()
				? std::string(codec_name(cap.codec_id))
				: cap.encoder_id;
		}

		bool is_hwdevice_type_available(AVHWDeviceType wanted) {
			if (wanted == AV_HWDEVICE_TYPE_NONE) {
				return false;
			}

			AVHWDeviceType current = AV_HWDEVICE_TYPE_NONE;
			while ((current = av_hwdevice_iterate_types(current)) != AV_HWDEVICE_TYPE_NONE) {
				if (current == wanted) {
					return true;
				}
			}

			return false;
		}

		bool is_generic_decoder_row(const DecodeCapability& cap) {
			return cap.decoder_id.empty() || cap.decoder_id == codec_name(cap.codec_id);
		}

		const char* cuvid_decoder_name(CodecId codec) {
			switch (codec) {
			case CodecId::H264: return "h264_cuvid";
			case CodecId::HEVC: return "hevc_cuvid";
			case CodecId::VP8:  return "vp8_cuvid";
			case CodecId::VP9:  return "vp9_cuvid";
			case CodecId::AV1:  return "av1_cuvid";
			default:            return nullptr;
			}
		}

		bool should_try_cuvid_fallback(const DecodeCapability& cap) {
			return cap.backend == DecodeBackend::CUDA && is_generic_decoder_row(cap);
		}

		const AVCodec* find_decoder(const DecodeCapability& cap) {
			if (!cap.decoder_id.empty()) {
				return avcodec_find_decoder_by_name(cap.decoder_id.c_str());
			}
			return avcodec_find_decoder(to_av_codec_id(cap.codec_id));
		}

		const AVCodecHWConfig* find_hw_device_config(
			const AVCodec* decoder,
			AVHWDeviceType wanted_type) {
			if (!decoder || wanted_type == AV_HWDEVICE_TYPE_NONE) {
				return nullptr;
			}

			for (int i = 0;; ++i) {
				const AVCodecHWConfig* config = avcodec_get_hw_config(decoder, i);
				if (!config) {
					return nullptr;
				}

				const bool device_type_matches = config->device_type == wanted_type;
				const bool supports_hw_device_ctx =
					(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) != 0;

				if (device_type_matches && supports_hw_device_ctx) {
					return config;
				}
			}
		}

		AVPixelFormat get_decode_probe_hw_format(
			AVCodecContext* ctx,
			const AVPixelFormat* pix_fmts) {
			const auto* state =
				static_cast<const DecodeProbeFormatState*>(ctx ? ctx->opaque : nullptr);

			if (!state || state->wanted_pix_fmt == AV_PIX_FMT_NONE) {
				return AV_PIX_FMT_NONE;
			}

			for (const AVPixelFormat* p = pix_fmts; p && *p != AV_PIX_FMT_NONE; ++p) {
				if (*p == state->wanted_pix_fmt) {
					return *p;
				}
			}

			return AV_PIX_FMT_NONE;
		}

		bool load_probe_asset(
			const std::filesystem::path& test_media_dir,
			const std::string& sample_asset,
			std::vector<std::uint8_t>* out,
			std::string* out_error) {
			if (!out) {
				if (out_error) {
					*out_error = "internal error: missing output buffer";
				}
				return false;
			}

			out->clear();

			if (sample_asset.empty()) {
				if (out_error) {
					*out_error = "empty probe asset name";
				}
				return false;
			}

			const std::filesystem::path path = test_media_dir / sample_asset;

			std::ifstream file(path, std::ios::binary | std::ios::ate);
			if (!file) {
				if (out_error) {
					*out_error = "failed to open probe asset: " + sample_asset;
				}
				return false;
			}

			const std::streamsize size = file.tellg();
			if (size <= 0) {
				if (out_error) {
					*out_error = "empty probe asset: " + sample_asset;
				}
				return false;
			}

			file.seekg(0, std::ios::beg);
			out->resize(static_cast<std::size_t>(size));

			if (!file.read(
				reinterpret_cast<char*>(out->data()),
				static_cast<std::streamsize>(out->size()))) {
				if (out_error) {
					*out_error = "failed to read probe asset: " + sample_asset;
				}
				out->clear();
				return false;
			}

			return true;
		}

		int find_video_stream_index(AVFormatContext* fmt) {
			if (!fmt) {
				return AVERROR(EINVAL);
			}

			return av_find_best_stream(
				fmt,
				AVMEDIA_TYPE_VIDEO,
				-1,
				-1,
				nullptr,
				0);
		}

		bool receive_probe_frames(
			AVCodecContext* codec,
			AVFrame* frame,
			DecodeCapability& cap,
			AVPixelFormat wanted_pix_fmt,
			bool& saw_any_frame,
			std::string& first_frame_format,
			std::string& out_error) {
			for (;;) {
				const int ret = avcodec_receive_frame(codec, frame);

				if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
					return true;
				}

				if (ret < 0) {
					out_error =
						"avcodec_receive_frame failed: " +
						ffmpeg_utils::error_string(ret);
					return false;
				}

				saw_any_frame = true;

				const auto frame_pix_fmt = static_cast<AVPixelFormat>(frame->format);
				const char* frame_pix_fmt_name = av_get_pix_fmt_name(frame_pix_fmt);

				if (first_frame_format.empty()) {
					first_frame_format =
						frame_pix_fmt_name ? frame_pix_fmt_name : std::to_string(frame->format);
				}

				if (frame_pix_fmt == wanted_pix_fmt) {
					cap.supported = true;
					cap.failure_reason.clear();

					if (frame_pix_fmt_name) {
						cap.hw_pix_fmt = frame_pix_fmt_name;
					}

					av_frame_unref(frame);
					return true;
				}

				av_frame_unref(frame);
			}
		}

		void run_static_decode_check(DecodeCapability& cap) {
			cap.supported = false;
			cap.failure_reason.clear();

			if (cap.codec_id == CodecId::None) {
				cap.failure_reason = "invalid codec id";
				return;
			}

			if (cap.backend == DecodeBackend::None) {
				cap.failure_reason = "invalid decode backend";
				return;
			}

			if (cap.sample_asset.empty()) {
				cap.failure_reason = "missing probe sample asset name";
				return;
			}

			const AVCodec* decoder = find_decoder(cap);
			if (!decoder) {
				cap.failure_reason =
					!cap.decoder_id.empty()
					? "FFmpeg decoder missing: " + cap.decoder_id
					: std::string("FFmpeg decoder missing for codec: ") + codec_name(cap.codec_id);
				return;
			}

			const AVHWDeviceType hw_type = to_av_hwdevice_type(cap.backend);
			if (hw_type == AV_HWDEVICE_TYPE_NONE) {
				cap.failure_reason =
					std::string("no AVHWDeviceType mapping for backend: ") +
					backend_name(cap.backend);
				return;
			}

			if (!is_hwdevice_type_available(hw_type)) {
				cap.failure_reason =
					std::string("FFmpeg build does not expose hardware device type: ") +
					hwdevice_type_name(hw_type);
				return;
			}

			if (const AVCodecHWConfig* hw_config = find_hw_device_config(decoder, hw_type)) {
				if (const char* pix_fmt_name = av_get_pix_fmt_name(hw_config->pix_fmt)) {
					cap.hw_pix_fmt = pix_fmt_name;
				}
			}
			else if (is_generic_decoder_row(cap)) {
				cap.failure_reason =
					std::string("decoder does not advertise HW_DEVICE_CTX config for ") +
					codec_name(cap.codec_id) + " + " + backend_name(cap.backend);
				return;
			}

			cap.failure_reason = "dynamic probe pending";
		}

		void run_dynamic_decode_check(
			const std::filesystem::path& test_media_dir,
			DecodeCapability& cap) {
			if (cap.failure_reason != "dynamic probe pending") {
				return;
			}

			cap.supported = false;

			const AVPixelFormat wanted_pix_fmt = av_get_pix_fmt(cap.hw_pix_fmt.c_str());
			if (wanted_pix_fmt == AV_PIX_FMT_NONE) {
				cap.failure_reason =
					"unknown expected hardware pixel format: " + cap.hw_pix_fmt;
				return;
			}

			const AVHWDeviceType hw_type = to_av_hwdevice_type(cap.backend);
			if (hw_type == AV_HWDEVICE_TYPE_NONE) {
				cap.failure_reason =
					std::string("missing AVHWDeviceType for backend: ") +
					backend_name(cap.backend);
				return;
			}

			const AVCodec* decoder = find_decoder(cap);
			if (!decoder) {
				cap.failure_reason =
					"decoder disappeared after static pass: " + cap.decoder_id;
				return;
			}

			std::vector<std::uint8_t> sample_bytes;
			std::string load_error;
			if (!load_probe_asset(test_media_dir, cap.sample_asset, &sample_bytes, &load_error)) {
				cap.failure_reason = load_error;
				return;
			}

			FfmpegMemoryFormat input;
			std::string input_error;

			if (!input.open(
				sample_bytes.data(),
				sample_bytes.size(),
				cap.sample_asset.c_str(),
				&input_error)) {
				cap.failure_reason =
					"failed to open probe asset through FFmpeg: " + input_error;
				return;
			}

			AVFormatContext* fmt = input.context();
			const int stream_index = find_video_stream_index(fmt);

			if (stream_index < 0) {
				cap.failure_reason =
					"probe asset has no video stream: " + cap.sample_asset;
				return;
			}

			AVStream* stream = fmt->streams[stream_index];
			if (!stream || !stream->codecpar) {
				cap.failure_reason =
					"probe asset has invalid video stream: " + cap.sample_asset;
				return;
			}

			AVBufferRef* raw_device = nullptr;
			int ret = av_hwdevice_ctx_create(&raw_device, hw_type, nullptr, nullptr, 0);
			ffmpeg_utils::FfmpegBufferRef hw_device(raw_device);

			if (ret < 0) {
				cap.failure_reason =
					std::string("failed to create HW device ") +
					hwdevice_type_name(hw_type) + ": " +
					ffmpeg_utils::error_string(ret);
				return;
			}

			ffmpeg_utils::FfmpegCodecContext codec_ctx(avcodec_alloc_context3(decoder));
			if (!codec_ctx.ctx) {
				cap.failure_reason = "avcodec_alloc_context3 failed";
				return;
			}

			ret = avcodec_parameters_to_context(codec_ctx.ctx, stream->codecpar);
			if (ret < 0) {
				cap.failure_reason =
					"avcodec_parameters_to_context failed: " +
					ffmpeg_utils::error_string(ret);
				return;
			}

			DecodeProbeFormatState format_state;
			format_state.wanted_pix_fmt = wanted_pix_fmt;

			codec_ctx.ctx->pkt_timebase = stream->time_base;
			codec_ctx.ctx->opaque = &format_state;
			codec_ctx.ctx->get_format = get_decode_probe_hw_format;
			codec_ctx.ctx->hw_device_ctx = av_buffer_ref(hw_device.ref);

			if (!codec_ctx.ctx->hw_device_ctx) {
				cap.failure_reason = "failed to reference HW device context";
				return;
			}

			ret = avcodec_open2(codec_ctx.ctx, decoder, nullptr);
			if (ret < 0) {
				cap.failure_reason =
					std::string("avcodec_open2 failed for decoder ") +
					(cap.decoder_id.empty() ? decoder->name : cap.decoder_id) +
					": " + ffmpeg_utils::error_string(ret);
				return;
			}

			ffmpeg_utils::FfmpegPacket packet(av_packet_alloc());
			ffmpeg_utils::FfmpegFrame frame(av_frame_alloc());

			if (!packet.packet || !frame.frame) {
				cap.failure_reason = "failed to allocate AVPacket or AVFrame";
				return;
			}

			bool saw_any_frame = false;
			std::string first_frame_format;
			std::string decode_error;

			for (int packets_read = 0; packets_read < kMaxDecodeProbePackets && !cap.supported;) {
				ret = av_read_frame(fmt, packet.packet);
				if (ret < 0) {
					break;
				}

				if (packet.packet->stream_index != stream_index) {
					av_packet_unref(packet.packet);
					continue;
				}

				++packets_read;

				int send_ret = avcodec_send_packet(codec_ctx.ctx, packet.packet);

				if (send_ret == AVERROR(EAGAIN)) {
					if (!receive_probe_frames(
						codec_ctx.ctx,
						frame.frame,
						cap,
						wanted_pix_fmt,
						saw_any_frame,
						first_frame_format,
						decode_error)) {
						cap.failure_reason = decode_error;
						av_packet_unref(packet.packet);
						return;
					}

					if (!cap.supported) {
						send_ret = avcodec_send_packet(codec_ctx.ctx, packet.packet);
					}
				}

				av_packet_unref(packet.packet);

				if (cap.supported) {
					return;
				}

				if (send_ret < 0) {
					cap.failure_reason =
						"avcodec_send_packet failed: " +
						ffmpeg_utils::error_string(send_ret);
					return;
				}

				if (!receive_probe_frames(
					codec_ctx.ctx,
					frame.frame,
					cap,
					wanted_pix_fmt,
					saw_any_frame,
					first_frame_format,
					decode_error)) {
					cap.failure_reason = decode_error;
					return;
				}
			}

			if (!cap.supported) {
				const int flush_ret = avcodec_send_packet(codec_ctx.ctx, nullptr);
				if (flush_ret < 0 && flush_ret != AVERROR_EOF) {
					cap.failure_reason =
						"decoder flush failed: " +
						ffmpeg_utils::error_string(flush_ret);
					return;
				}

				if (!receive_probe_frames(
					codec_ctx.ctx,
					frame.frame,
					cap,
					wanted_pix_fmt,
					saw_any_frame,
					first_frame_format,
					decode_error)) {
					cap.failure_reason = decode_error;
					return;
				}
			}

			if (cap.supported) {
				return;
			}

			if (!saw_any_frame) {
				cap.failure_reason =
					"decoder opened but produced no frames from probe asset";
				return;
			}

			cap.failure_reason =
				"decoded frames, but first frame format was " +
				(first_frame_format.empty() ? std::string("unknown") : first_frame_format) +
				"; expected hardware format " + cap.hw_pix_fmt;
		}

		bool try_cuvid_fallback_static(DecodeCapability& cap) {
			if (!should_try_cuvid_fallback(cap)) {
				return false;
			}

			const char* fallback_decoder = cuvid_decoder_name(cap.codec_id);
			if (!fallback_decoder) {
				return false;
			}

			DecodeCapability fallback = cap;
			fallback.decoder_id = fallback_decoder;
			run_static_decode_check(fallback);
			if (fallback.failure_reason == "dynamic probe pending") {
				cap = std::move(fallback);
				return true;
			}

			return false;
		}

		void try_cuvid_fallback_dynamic(
			const std::filesystem::path& test_media_dir,
			DecodeCapability& cap) {
			if (!should_try_cuvid_fallback(cap) || cap.supported) {
				return;
			}

			const char* fallback_decoder = cuvid_decoder_name(cap.codec_id);
			if (!fallback_decoder) {
				return;
			}

			DecodeCapability fallback = cap;
			fallback.decoder_id = fallback_decoder;
			run_static_decode_check(fallback);
			if (fallback.failure_reason != "dynamic probe pending") {
				return;
			}

			run_dynamic_decode_check(test_media_dir, fallback);
			if (fallback.supported) {
				cap = std::move(fallback);
			}
		}

		constexpr int kEncodeProbeFrames = 8;

		bool string_ends_with(std::string_view value, std::string_view suffix) {
			return value.size() >= suffix.size() &&
				value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
		}

		bool is_software_encoder_id(std::string_view encoder_id) {
			return encoder_id == "libopenh264" ||
				encoder_id == "libvpx" ||
				encoder_id == "libvpx-vp9" ||
				encoder_id == "libaom-av1" ||
				encoder_id == "libsvtav1";
		}

		bool should_dynamic_probe_encoder(const EncodeCapability& cap) {
			return !is_software_encoder_id(cap.encoder_id);
		}

		const AVCodec* find_encoder(const EncodeCapability& cap) {
			if (cap.encoder_id.empty()) {
				return nullptr;
			}
			return avcodec_find_encoder_by_name(cap.encoder_id.c_str());
		}

		bool encoder_supports_pix_fmt(
			const AVCodec* encoder,
			AVPixelFormat wanted_pix_fmt,
			std::string* out_error) {
			if (!encoder || wanted_pix_fmt == AV_PIX_FMT_NONE) {
				if (out_error) {
					*out_error = "invalid encoder or pixel format";
				}
				return false;
			}

			const void* configs = nullptr;
			int num_configs = 0;

			const int ret = avcodec_get_supported_config(
				nullptr,
				encoder,
				AV_CODEC_CONFIG_PIX_FORMAT,
				0,
				&configs,
				&num_configs);

			if (ret < 0) {
				if (out_error) {
					*out_error =
						"avcodec_get_supported_config(PIX_FORMAT) failed: " +
						ffmpeg_utils::error_string(ret);
				}
				return false;
			}

			// FFmpeg API meaning: NULL config list means all values are supported.
			if (!configs) {
				return true;
			}

			const auto* pix_fmts = static_cast<const AVPixelFormat*>(configs);

			if (num_configs > 0) {
				for (int i = 0; i < num_configs; ++i) {
					if (pix_fmts[i] == wanted_pix_fmt) {
						return true;
					}
				}
			}
			else {
				for (const AVPixelFormat* p = pix_fmts;
					p && *p != AV_PIX_FMT_NONE;
					++p) {
					if (*p == wanted_pix_fmt) {
						return true;
					}
				}
			}

			if (out_error) {
				const char* wanted_name = av_get_pix_fmt_name(wanted_pix_fmt);
				*out_error =
					std::string("encoder does not advertise chosen pixel format: ") +
					(wanted_name ? wanted_name : "unknown");
			}
			return false;
		}

		void fill_nv12_probe_frame(AVFrame* frame, int frame_index) {
			const int width = frame->width;
			const int height = frame->height;

			std::uint8_t* y = frame->data[0];
			std::uint8_t* uv = frame->data[1];

			const int y_stride = frame->linesize[0];
			const int uv_stride = frame->linesize[1];

			for (int row = 0; row < height; ++row) {
				for (int col = 0; col < width; ++col) {
					y[row * y_stride + col] =
						static_cast<std::uint8_t>((col + row + frame_index * 3) & 0xff);
				}
			}

			for (int row = 0; row < height / 2; ++row) {
				for (int col = 0; col < width; col += 2) {
					uv[row * uv_stride + col + 0] =
						static_cast<std::uint8_t>(96 + ((row + frame_index) & 31));
					uv[row * uv_stride + col + 1] =
						static_cast<std::uint8_t>(144 + (((col / 2) + frame_index) & 31));
				}
			}
		}

		void fill_yuv420p_probe_frame(AVFrame* frame, int frame_index) {
			const int width = frame->width;
			const int height = frame->height;

			std::uint8_t* y = frame->data[0];
			std::uint8_t* u = frame->data[1];
			std::uint8_t* v = frame->data[2];

			const int y_stride = frame->linesize[0];
			const int u_stride = frame->linesize[1];
			const int v_stride = frame->linesize[2];

			for (int row = 0; row < height; ++row) {
				for (int col = 0; col < width; ++col) {
					y[row * y_stride + col] =
						static_cast<std::uint8_t>((col + row + frame_index * 3) & 0xff);
				}
			}

			for (int row = 0; row < height / 2; ++row) {
				for (int col = 0; col < width / 2; ++col) {
					u[row * u_stride + col] =
						static_cast<std::uint8_t>(96 + ((row + frame_index) & 31));
					v[row * v_stride + col] =
						static_cast<std::uint8_t>(144 + ((col + frame_index) & 31));
				}
			}
		}

		bool fill_encode_probe_frame(AVFrame* frame, int frame_index, std::string* out_error) {
			if (!frame) {
				if (out_error) {
					*out_error = "internal error: null encode probe frame";
				}
				return false;
			}

			const auto pix_fmt = static_cast<AVPixelFormat>(frame->format);

			switch (pix_fmt) {
			case AV_PIX_FMT_NV12:
				fill_nv12_probe_frame(frame, frame_index);
				return true;

			case AV_PIX_FMT_YUV420P:
				fill_yuv420p_probe_frame(frame, frame_index);
				return true;

			default:
				if (out_error) {
					const char* name = av_get_pix_fmt_name(pix_fmt);
					*out_error =
						std::string("encode probe frame filler does not support pixel format: ") +
						(name ? name : std::to_string(frame->format));
				}
				return false;
			}
		}

		bool receive_encode_packets(
			AVCodecContext* codec,
			AVPacket* packet,
			bool& produced_packet,
			std::string& out_error) {
			for (;;) {
				const int ret = avcodec_receive_packet(codec, packet);

				if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
					return true;
				}

				if (ret < 0) {
					out_error =
						"avcodec_receive_packet failed: " +
						ffmpeg_utils::error_string(ret);
					return false;
				}

				produced_packet = true;
				av_packet_unref(packet);
			}
		}

		void run_static_encode_check(EncodeCapability& cap) {
			cap.supported = false;
			cap.failure_reason.clear();

			if (cap.encoder_id.empty()) {
				cap.failure_reason = "missing encoder id";
				return;
			}

			if (cap.codec_id == CodecId::None) {
				cap.failure_reason = "invalid codec id";
				return;
			}

			const AVCodec* encoder = find_encoder(cap);
			if (!encoder) {
				cap.failure_reason =
					"FFmpeg encoder missing: " + cap.encoder_id;
				return;
			}

			const AVPixelFormat chosen_pix_fmt =
				av_get_pix_fmt(cap.chosen_pix_fmt.c_str());

			if (chosen_pix_fmt == AV_PIX_FMT_NONE) {
				cap.failure_reason =
					"unknown chosen encode pixel format: " + cap.chosen_pix_fmt;
				return;
			}

			std::string pix_fmt_error;
			if (!encoder_supports_pix_fmt(encoder, chosen_pix_fmt, &pix_fmt_error)) {
				cap.failure_reason = pix_fmt_error;
				return;
			}

			if (!should_dynamic_probe_encoder(cap)) {
				// Software encoders are treated as build-available.
				// Do not waste startup time running libaom/libsvt/libvpx probes.
				cap.supported = true;
				cap.failure_reason.clear();
				return;
			}

			cap.failure_reason = "dynamic probe pending";
		}

		void apply_encoder_probe_options(AVCodecContext* ctx, const EncodeCapability& cap) {
			if (!ctx) {
				return;
			}

			ctx->width = ffmpeg_utils::kProbeWidth;
			ctx->height = ffmpeg_utils::kProbeHeight;
			ctx->time_base = AVRational{ 1, ffmpeg_utils::kProbeFps };
			ctx->framerate = AVRational{ ffmpeg_utils::kProbeFps, 1 };
			ctx->sample_aspect_ratio = AVRational{ 1, 1 };

			ctx->bit_rate = 1'000'000;
			ctx->gop_size = ffmpeg_utils::kProbeFps;
			ctx->max_b_frames = 0;
			ctx->pix_fmt = av_get_pix_fmt(cap.chosen_pix_fmt.c_str());

			ctx->color_range = AVCOL_RANGE_MPEG;
			ctx->colorspace = AVCOL_SPC_BT709;
			ctx->color_primaries = AVCOL_PRI_BT709;
			ctx->color_trc = AVCOL_TRC_BT709;

			// Keep the startup probe small and deterministic.
			// Export-time settings can still fail later and should be validated there.
			ctx->thread_count = 1;
		}

		void run_dynamic_encode_check(EncodeCapability& cap) {
			if (cap.failure_reason != "dynamic probe pending") {
				return;
			}

			cap.supported = false;

			const AVCodec* encoder = find_encoder(cap);
			if (!encoder) {
				cap.failure_reason =
					"encoder disappeared after static pass: " + cap.encoder_id;
				return;
			}

			ffmpeg_utils::FfmpegCodecContext codec_ctx(avcodec_alloc_context3(encoder));
			if (!codec_ctx.ctx) {
				cap.failure_reason = "avcodec_alloc_context3 failed";
				return;
			}

			apply_encoder_probe_options(codec_ctx.ctx, cap);

			if (codec_ctx.ctx->pix_fmt == AV_PIX_FMT_NONE) {
				cap.failure_reason =
					"unknown chosen encode pixel format: " + cap.chosen_pix_fmt;
				return;
			}

			const int open_ret = avcodec_open2(codec_ctx.ctx, encoder, nullptr);
			if (open_ret < 0) {
				cap.failure_reason =
					"avcodec_open2 failed for encoder " + cap.encoder_id +
					": " + ffmpeg_utils::error_string(open_ret);
				return;
			}

			ffmpeg_utils::FfmpegFrame frame(av_frame_alloc());
			ffmpeg_utils::FfmpegPacket packet(av_packet_alloc());

			if (!frame.frame || !packet.packet) {
				cap.failure_reason = "failed to allocate AVFrame or AVPacket";
				return;
			}

			frame.frame->format = codec_ctx.ctx->pix_fmt;
			frame.frame->width = codec_ctx.ctx->width;
			frame.frame->height = codec_ctx.ctx->height;
			frame.frame->sample_aspect_ratio = codec_ctx.ctx->sample_aspect_ratio;
			frame.frame->color_range = codec_ctx.ctx->color_range;
			frame.frame->colorspace = codec_ctx.ctx->colorspace;
			frame.frame->color_primaries = codec_ctx.ctx->color_primaries;
			frame.frame->color_trc = codec_ctx.ctx->color_trc;

			int ret = av_frame_get_buffer(frame.frame, 32);
			if (ret < 0) {
				cap.failure_reason =
					"av_frame_get_buffer failed: " +
					ffmpeg_utils::error_string(ret);
				return;
			}

			bool accepted_frame = false;
			bool produced_packet = false;
			std::string packet_error;

			for (int i = 0; i < kEncodeProbeFrames; ++i) {
				ret = av_frame_make_writable(frame.frame);
				if (ret < 0) {
					cap.failure_reason =
						"av_frame_make_writable failed: " +
						ffmpeg_utils::error_string(ret);
					return;
				}

				std::string fill_error;
				if (!fill_encode_probe_frame(frame.frame, i, &fill_error)) {
					cap.failure_reason = fill_error;
					return;
				}

				frame.frame->pts = i;

				int send_ret = avcodec_send_frame(codec_ctx.ctx, frame.frame);

				if (send_ret == AVERROR(EAGAIN)) {
					if (!receive_encode_packets(
						codec_ctx.ctx,
						packet.packet,
						produced_packet,
						packet_error)) {
						cap.failure_reason = packet_error;
						return;
					}

					send_ret = avcodec_send_frame(codec_ctx.ctx, frame.frame);
				}

				if (send_ret < 0) {
					cap.failure_reason =
						"avcodec_send_frame failed: " +
						ffmpeg_utils::error_string(send_ret);
					return;
				}

				accepted_frame = true;

				if (!receive_encode_packets(
					codec_ctx.ctx,
					packet.packet,
					produced_packet,
					packet_error)) {
					cap.failure_reason = packet_error;
					return;
				}
			}

			const int flush_ret = avcodec_send_frame(codec_ctx.ctx, nullptr);
			if (flush_ret < 0 && flush_ret != AVERROR_EOF) {
				cap.failure_reason =
					"encoder flush failed: " +
					ffmpeg_utils::error_string(flush_ret);
				return;
			}

			if (!receive_encode_packets(
				codec_ctx.ctx,
				packet.packet,
				produced_packet,
				packet_error)) {
				cap.failure_reason = packet_error;
				return;
			}

			if (!accepted_frame) {
				cap.failure_reason = "encoder opened but accepted no probe frames";
				return;
			}

			if (!produced_packet) {
				cap.failure_reason = "encoder opened but produced no packets";
				return;
			}

			cap.supported = true;
			cap.failure_reason.clear();

			if (const char* pix_fmt_name = av_get_pix_fmt_name(codec_ctx.ctx->pix_fmt)) {
				cap.chosen_pix_fmt = pix_fmt_name;
			}
		}

	}  // namespace
#pragma endregion ffmpeg_boilerplate

	[[nodiscard]] std::vector<DecodeCapability> run_decode_pass(
		const std::string& test_media_dir,
		const HardwareCapsProgressCallback& progress_callback,
		std::uint32_t* completed_steps,
		std::uint32_t total_steps) {
		std::vector<DecodeCapability> dec_caps_arr = make_default_decode_capabilities();

		for (DecodeCapability& cap : dec_caps_arr) {
			report_progress(
				progress_callback,
				true,
				*completed_steps,
				total_steps,
				"Decode probe",
				"Static check: " + describe_decode_progress(cap));
			run_static_decode_check(cap);
			try_cuvid_fallback_static(cap);
			++(*completed_steps);
		}

		const std::filesystem::path media_dir(test_media_dir);

		for (DecodeCapability& cap : dec_caps_arr) {
			report_progress(
				progress_callback,
				true,
				*completed_steps,
				total_steps,
				"Decode probe",
				"Dynamic check: " + describe_decode_progress(cap));
			run_dynamic_decode_check(media_dir, cap);
			try_cuvid_fallback_dynamic(media_dir, cap);
			++(*completed_steps);
		}

		return dec_caps_arr;
	}

	[[nodiscard]] std::vector<EncodeCapability> run_encode_pass() {
		std::vector<EncodeCapability> enc_caps_arr = make_default_encode_capabilities();

		for (EncodeCapability& cap : enc_caps_arr) {
			run_static_encode_check(cap);
		}

		for (EncodeCapability& cap : enc_caps_arr) {
			run_dynamic_encode_check(cap);
		}

		return enc_caps_arr;
	}

	[[nodiscard]] std::vector<EncodeCapability> run_encode_pass(
		const HardwareCapsProgressCallback& progress_callback,
		std::uint32_t* completed_steps,
		std::uint32_t total_steps) {
		std::vector<EncodeCapability> enc_caps_arr = make_default_encode_capabilities();

		for (EncodeCapability& cap : enc_caps_arr) {
			report_progress(
				progress_callback,
				true,
				*completed_steps,
				total_steps,
				"Encode probe",
				"Static check: " + describe_encode_progress(cap));
			run_static_encode_check(cap);
			++(*completed_steps);
		}

		for (EncodeCapability& cap : enc_caps_arr) {
			report_progress(
				progress_callback,
				true,
				*completed_steps,
				total_steps,
				"Encode probe",
				"Dynamic check: " + describe_encode_progress(cap));
			run_dynamic_encode_check(cap);
			++(*completed_steps);
		}

		return enc_caps_arr;
	}

	HardwareCapabilities probe_hardware_caps(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus,
		const HardwareCapsProgressCallback& progress_callback) {

		const std::uint32_t decode_rows =
			static_cast<std::uint32_t>(make_default_decode_capabilities().size());
		const std::uint32_t encode_rows =
			static_cast<std::uint32_t>(make_default_encode_capabilities().size());
		const std::uint32_t total_steps = 1u + (decode_rows * 2u) + (encode_rows * 2u) + 1u;
		std::uint32_t completed_steps = 0u;

		report_progress(
			progress_callback,
			true,
			completed_steps,
			total_steps,
			"Preparing probe",
			"Collecting hardware capability inputs");

		HardwareCapabilities snap;
		const HardwareCapsFingerprint fingerprint =
			collect_hardware_caps_fingerprint(test_media_dir, gpus);

		snap.schema_version = fingerprint.schema_version;
		snap.probe_version = fingerprint.probe_version;
		snap.ffmpeg_configuration_hash = fingerprint.ffmpeg_configuration_hash;
		snap.os_version = fingerprint.windows_version;
		snap.cpu_arch = fingerprint.cpu_arch;
		snap.probe_assets_hash = fingerprint.probe_assets_hash;
		snap.gpus = fingerprint.gpus;
		snap.captured_at_unix_ms = query_unix_ms_now();

		++completed_steps;
		snap.decode = run_decode_pass(
			test_media_dir,
			progress_callback,
			&completed_steps,
			total_steps);

		snap.encode = run_encode_pass(
			progress_callback,
			&completed_steps,
			total_steps);

		report_progress(
			progress_callback,
			true,
			total_steps - 1u,
			total_steps,
			"Saving results",
			"Writing hardware capability cache");

		return snap;
	}

	HardwareCapsFingerprint collect_hardware_caps_fingerprint(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus) {

		ffmpeg_utils::init_once();

		HardwareCapsFingerprint fingerprint;
		fingerprint.schema_version = 1u;
		fingerprint.probe_version = 2u;
		fingerprint.ffmpeg_configuration_hash = query_ffmpeg_config_hash();
		fingerprint.probe_assets_hash = query_probe_assets_hash(fs::path(test_media_dir));
		fingerprint.windows_version = query_windows_version();
		fingerprint.cpu_arch = query_cpu_arch();
		fingerprint.gpus = gpus;

		return fingerprint;
	}

	namespace {
		std::string gpu_identity_key(const GpuIdentity& gpu) {
			return
				std::to_string(gpu.vendor_id) + ":" +
				std::to_string(gpu.device_id) + ":" +
				std::to_string(gpu.subsys_id) + ":" +
				std::to_string(gpu.revision);
		}

		std::string gpu_driver_key(const GpuIdentity& gpu) {
			return gpu_identity_key(gpu) + ":" + gpu.driver_version;
		}

		std::vector<std::string> sorted_gpu_keys(
			const std::vector<GpuIdentity>& gpus,
			bool include_driver) {
			std::vector<std::string> keys;
			keys.reserve(gpus.size());
			for (const GpuIdentity& gpu : gpus) {
				keys.push_back(include_driver ? gpu_driver_key(gpu) : gpu_identity_key(gpu));
			}
			std::sort(keys.begin(), keys.end());
			return keys;
		}

		HardwareCapsCacheDecision use_cache_decision() {
			return HardwareCapsCacheDecision{
				HardwareCapsCacheDecisionKind::UseCache,
				"cache valid"
			};
		}

		HardwareCapsCacheDecision reprobe_decision(std::string reason) {
			return HardwareCapsCacheDecision{
				HardwareCapsCacheDecisionKind::Reprobe,
				std::move(reason)
			};
		}
	}

	HardwareCapsCacheDecision decide_hardware_caps_cache(
		const HardwareCapabilities* cached_caps,
		const HardwareCapsFingerprint& current,
		bool manual_reset_requested) {

		if (manual_reset_requested) {
			return reprobe_decision("manual reset requested");
		}

		if (!cached_caps) {
			return reprobe_decision("cache missing");
		}

		if (cached_caps->schema_version != current.schema_version) {
			return reprobe_decision("schema version changed");
		}

		if (cached_caps->probe_version != current.probe_version) {
			return reprobe_decision("probe version changed");
		}

		if (cached_caps->ffmpeg_configuration_hash != current.ffmpeg_configuration_hash) {
			return reprobe_decision("FFmpeg configuration hash changed");
		}

		if (cached_caps->probe_assets_hash != current.probe_assets_hash) {
			return reprobe_decision("probe assets hash changed");
		}

		if (cached_caps->gpus.size() != current.gpus.size()) {
			return reprobe_decision("GPU count changed");
		}

		if (sorted_gpu_keys(cached_caps->gpus, false) != sorted_gpu_keys(current.gpus, false)) {
			return reprobe_decision("GPU identity changed");
		}

		if (sorted_gpu_keys(cached_caps->gpus, true) != sorted_gpu_keys(current.gpus, true)) {
			return reprobe_decision("GPU driver version changed");
		}

		return use_cache_decision();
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

	void to_json(nlohmann::json& j, const DecodeCapability& d) {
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

	void from_json(const nlohmann::json& j, DecodeCapability& d) {
		j.at("codec_id").get_to(d.codec_id);
		j.at("backend").get_to(d.backend);
		j.at("decoder_id").get_to(d.decoder_id);
		j.at("supported").get_to(d.supported);
		j.at("failure_reason").get_to(d.failure_reason);
		j.at("hw_pix_fmt").get_to(d.hw_pix_fmt);
		j.at("sample_asset").get_to(d.sample_asset);
	}

	// ---------------------------------------------------------------------------
	void to_json(nlohmann::json& j, const EncodeCapability& e) {
		j = nlohmann::json{
			{"encoder_id",     e.encoder_id},
			{"codec_id",       e.codec_id},
			{"supported",      e.supported},
			{"failure_reason", e.failure_reason},
			{"chosen_pix_fmt", e.chosen_pix_fmt}
		};
	}

	void from_json(const nlohmann::json& j, EncodeCapability& e) {
		j.at("encoder_id").get_to(e.encoder_id);
		j.at("codec_id").get_to(e.codec_id);
		j.at("supported").get_to(e.supported);
		j.at("failure_reason").get_to(e.failure_reason);
		j.at("chosen_pix_fmt").get_to(e.chosen_pix_fmt);
	}

	// ---------------------------------------------------------------------------
	void to_json(nlohmann::json& j, const GpuIdentity& g) {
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

	void from_json(const nlohmann::json& j, GpuIdentity& g) {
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

	void to_json(nlohmann::json& j, const WinVerInfo& v) {
		j = nlohmann::json{
			{"major", v.major},
			{"minor", v.minor},
			{"build", v.build},
			{"szCSDVersion", v.szCSDVersion}
		};
	}

	void from_json(const nlohmann::json& j, WinVerInfo& v) {
		j.at("major").get_to(v.major);
		j.at("minor").get_to(v.minor);
		j.at("build").get_to(v.build);
		j.at("szCSDVersion").get_to(v.szCSDVersion);
	}

	// ---------------------------------------------------------------------------
	void to_json(nlohmann::json& j, const HardwareCapabilities& h) {
		j = nlohmann::json{
			{"schema_version",            h.schema_version},
			{"probe_version",             h.probe_version},
			{"ffmpeg_configuration_hash", h.ffmpeg_configuration_hash},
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
		j.at("probe_version").get_to(h.probe_version);
		j.at("ffmpeg_configuration_hash").get_to(h.ffmpeg_configuration_hash);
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
