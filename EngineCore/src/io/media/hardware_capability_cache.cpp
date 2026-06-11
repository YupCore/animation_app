#include "io/media/hardware_capability_cache.h"

#include "common/utilities.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace AnimationAPP::media {
	namespace fs = std::filesystem;

	namespace {
		constexpr const char* kHardwareCapsCacheFilename = "hardware_caps.json";

		bool replace_file(const fs::path& source, const fs::path& destination, std::string* out_error)
		{
#ifdef _WIN32
			if (MoveFileExW(
				source.c_str(),
				destination.c_str(),
				MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
				return true;
			}

			if (out_error) {
				*out_error =
					"failed to replace hardware caps cache: GetLastError=" +
					std::to_string(GetLastError());
			}
			return false;
#else
			std::error_code ec;
			fs::rename(source, destination, ec);
			if (!ec) {
				return true;
			}
			if (out_error) {
				*out_error = "failed to replace hardware caps cache: " + ec.message();
			}
			return false;
#endif
		}
	}

	fs::path hardware_caps_cache_path()
	{
		const std::string pref_dir = AnimationAPP::Utilities::getPrefDir();
		if (pref_dir.empty()) {
			return {};
		}
		return fs::path(pref_dir) / kHardwareCapsCacheFilename;
	}

	HardwareCapsCacheLoadResult load_hardware_caps_cache()
	{
		HardwareCapsCacheLoadResult result;

		const fs::path path = hardware_caps_cache_path();
		if (path.empty()) {
			result.error = "preference directory is not configured";
			return result;
		}

		std::ifstream file(path, std::ios::binary);
		if (!file) {
			return result;
		}

		std::ostringstream buffer;
		buffer << file.rdbuf();
		if (file.bad()) {
			result.error = "failed to read hardware caps cache: " + path.string();
			return result;
		}

		if (!from_json(buffer.str(), &result.caps)) {
			result.error = "invalid hardware caps cache JSON: " + path.string();
			return result;
		}

		result.loaded = true;
		return result;
	}

	bool save_hardware_caps_cache(
		const HardwareCapabilities& caps,
		std::string* out_error)
	{
		const fs::path path = hardware_caps_cache_path();
		if (path.empty()) {
			if (out_error) {
				*out_error = "preference directory is not configured";
			}
			return false;
		}

		std::error_code ec;
		fs::create_directories(path.parent_path(), ec);
		if (ec) {
			if (out_error) {
				*out_error =
					"failed to create hardware caps cache directory: " +
					path.parent_path().string() + ": " + ec.message();
			}
			return false;
		}

		const fs::path temp_path = path.string() + ".tmp";
		{
			std::ofstream file(
				temp_path,
				std::ios::binary | std::ios::trunc);
			if (!file) {
				if (out_error) {
					*out_error = "failed to open hardware caps cache temp file: " + temp_path.string();
				}
				return false;
			}

			const std::string text = to_json(caps);
			file.write(text.data(), static_cast<std::streamsize>(text.size()));
			file.flush();

			if (!file) {
				if (out_error) {
					*out_error = "failed to write hardware caps cache temp file: " + temp_path.string();
				}
				return false;
			}
		}

		if (!replace_file(temp_path, path, out_error)) {
			std::error_code cleanup_ec;
			fs::remove(temp_path, cleanup_ec);
			return false;
		}

		if (out_error) {
			out_error->clear();
		}
		return true;
	}

	bool delete_hardware_caps_cache(std::string* out_error)
	{
		const fs::path path = hardware_caps_cache_path();
		if (path.empty()) {
			if (out_error) {
				*out_error = "preference directory is not configured";
			}
			return false;
		}

		std::error_code ec;
		fs::remove(path, ec);
		if (ec) {
			if (out_error) {
				*out_error = "failed to delete hardware caps cache: " + path.string() + ": " + ec.message();
			}
			return false;
		}

		if (out_error) {
			out_error->clear();
		}
		return true;
	}

	HardwareCapsStartupResult load_or_probe_hardware_caps(
		const std::string& test_media_dir,
		const std::vector<GpuIdentity>& gpus,
		bool manual_reset_requested,
		const HardwareCapsProgressCallback& progress_callback)
	{
		HardwareCapsStartupResult result;
		HardwareCapsProbeProgress last_progress;
		const auto report_progress =
			[&](const HardwareCapsProbeProgress& progress) {
				last_progress = progress;
				if (progress_callback) {
					progress_callback(progress);
				}
			};

		report_progress(HardwareCapsProbeProgress{
			true,
			0u,
			0u,
			"Preparing probe",
			"Collecting hardware capability fingerprint",
		});

		const HardwareCapsFingerprint fingerprint =
			collect_hardware_caps_fingerprint(test_media_dir, gpus);

		report_progress(HardwareCapsProbeProgress{
			true,
			0u,
			0u,
			"Checking cache",
			"Reading saved hardware capabilities",
		});

		HardwareCapsCacheLoadResult cache = load_hardware_caps_cache();
		const HardwareCapabilities* cached_caps = cache.loaded ? &cache.caps : nullptr;

		HardwareCapsCacheDecision decision = decide_hardware_caps_cache(
			cached_caps,
			fingerprint,
			manual_reset_requested);
		if (!cache.loaded && !cache.error.empty()) {
			decision.reason = cache.error;
		}

		if (decision.kind == HardwareCapsCacheDecisionKind::UseCache) {
			result.cache_used = true;
			result.success = true;
			result.reason = decision.reason;
			result.caps = std::move(cache.caps);
			report_progress(HardwareCapsProbeProgress{
				false,
				1u,
				1u,
				"Complete",
				decision.reason,
			});
			return result;
		}

		result.reprobed = true;
		result.caps = probe_hardware_caps(test_media_dir, gpus, report_progress);
		result.success = true;
		result.reason = decision.reason;

		std::string save_error;
		if (!save_hardware_caps_cache(result.caps, &save_error) && !save_error.empty()) {
			result.reason += "; cache save failed: " + save_error;
		}

		const std::uint32_t total_steps =
			last_progress.total_steps == 0u ? 1u : last_progress.total_steps;
		report_progress(HardwareCapsProbeProgress{
			false,
			total_steps,
			total_steps,
			"Complete",
			result.reason,
		});

		return result;
	}

} // namespace AnimationAPP::media
