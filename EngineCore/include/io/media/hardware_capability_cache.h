#pragma once

#include "io/media/codec_capability_probe.h"

#include <filesystem>
#include <string>
#include <vector>

namespace AnimationAPP::media {

	struct HardwareCapsCacheLoadResult {
		bool loaded = false;
		HardwareCapabilities caps;
		std::string error;
	};

	struct HardwareCapsStartupResult {
		bool cache_used = false;
		bool reprobed = false;
		bool success = false;
		std::string reason;
		HardwareCapabilities caps;
	};

	std::filesystem::path hardware_caps_cache_path();

	HardwareCapsCacheLoadResult load_hardware_caps_cache();

	bool save_hardware_caps_cache(
		const HardwareCapabilities& caps,
		std::string* out_error);

	bool delete_hardware_caps_cache(std::string* out_error);

	HardwareCapsStartupResult load_or_probe_hardware_caps(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus,
		bool manual_reset_requested,
		const HardwareCapsProgressCallback& progress_callback = {});

} // namespace AnimationAPP::media
