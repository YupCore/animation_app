#include "io/media/codec_capability_probe.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>

namespace fs = std::filesystem;

namespace {
	AnimationAPP::media::GpuIdentity make_gpu()
	{
		AnimationAPP::media::GpuIdentity gpu;
		gpu.adapter_luid = "0000000000000001";
		gpu.name = "Test GPU";
		gpu.vendor_id = 0x1002;
		gpu.device_id = 0x744c;
		gpu.subsys_id = 0x0001;
		gpu.revision = 2u;
		gpu.dedicated_vram = 16ull * 1024ull * 1024ull * 1024ull;
		gpu.driver_version = "0000000001234567";
		gpu.d3d11_device_created = true;
		return gpu;
	}

	AnimationAPP::media::GpuIdentity make_second_gpu()
	{
		AnimationAPP::media::GpuIdentity gpu = make_gpu();
		gpu.adapter_luid = "0000000000000002";
		gpu.name = "Second GPU";
		gpu.vendor_id = 0x10de;
		gpu.device_id = 0x2504;
		gpu.driver_version = "0000000007654321";
		return gpu;
	}

	AnimationAPP::media::HardwareCapsFingerprint make_fingerprint()
	{
		AnimationAPP::media::HardwareCapsFingerprint fingerprint;
		fingerprint.schema_version = 1u;
		fingerprint.probe_version = 2u;
		fingerprint.ffmpeg_configuration_hash = 100u;
		fingerprint.probe_assets_hash = 200u;
		fingerprint.windows_version =
			AnimationAPP::media::WinVerInfo{ 10u, 0u, 26100u, "" };
		fingerprint.cpu_arch = "x86_64";
		fingerprint.gpus = { make_gpu(), make_second_gpu() };
		return fingerprint;
	}

	AnimationAPP::media::HardwareCapabilities make_caps(
		const AnimationAPP::media::HardwareCapsFingerprint& fingerprint)
	{
		AnimationAPP::media::HardwareCapabilities caps;
		caps.schema_version = fingerprint.schema_version;
		caps.probe_version = fingerprint.probe_version;
		caps.ffmpeg_configuration_hash = fingerprint.ffmpeg_configuration_hash;
		caps.os_version = fingerprint.windows_version;
		caps.cpu_arch = fingerprint.cpu_arch;
		caps.probe_assets_hash = fingerprint.probe_assets_hash;
		caps.gpus = fingerprint.gpus;
		return caps;
	}

	bool uses_cache(const AnimationAPP::media::HardwareCapsCacheDecision& decision)
	{
		return decision.kind == AnimationAPP::media::HardwareCapsCacheDecisionKind::UseCache;
	}
}

TEST(CodecCapabilityFingerprintTest, CollectsCheapMetadataAndGpuIdentity)
{
	const fs::path media_dir =
		fs::temp_directory_path() / "animation_app_codec_fingerprint_test";
	fs::remove_all(media_dir);
	fs::create_directories(media_dir);

	const std::vector<AnimationAPP::media::GpuIdentity> gpus{ make_gpu() };

	const AnimationAPP::media::HardwareCapsFingerprint fingerprint =
		AnimationAPP::media::collect_hardware_caps_fingerprint(
			media_dir.string(),
			gpus);

	EXPECT_EQ(fingerprint.schema_version, 1u);
	EXPECT_EQ(fingerprint.probe_version, 2u);
	EXPECT_NE(fingerprint.ffmpeg_configuration_hash, 0u);
	EXPECT_NE(fingerprint.probe_assets_hash, 0u);
	EXPECT_FALSE(fingerprint.cpu_arch.empty());
	ASSERT_EQ(fingerprint.gpus.size(), 1u);
	EXPECT_EQ(fingerprint.gpus[0].vendor_id, 0x1002u);
	EXPECT_EQ(fingerprint.gpus[0].driver_version, "0000000001234567");

	fs::remove_all(media_dir);
}

TEST(CodecCapabilityFingerprintTest, ProbeAssetHashChangesWhenProbeAssetChanges)
{
	const fs::path media_dir =
		fs::temp_directory_path() / "animation_app_codec_fingerprint_asset_test";
	fs::remove_all(media_dir);
	fs::create_directories(media_dir);

	const std::vector<AnimationAPP::media::GpuIdentity> gpus{ make_gpu() };
	const AnimationAPP::media::HardwareCapsFingerprint before =
		AnimationAPP::media::collect_hardware_caps_fingerprint(
			media_dir.string(),
			gpus);

	{
		std::ofstream file(
			media_dir / AnimationAPP::media::kAssetFilenames[0],
			std::ios::binary | std::ios::trunc);
		file << "changed asset bytes";
	}

	const AnimationAPP::media::HardwareCapsFingerprint after =
		AnimationAPP::media::collect_hardware_caps_fingerprint(
			media_dir.string(),
			gpus);

	EXPECT_NE(before.probe_assets_hash, after.probe_assets_hash);

	fs::remove_all(media_dir);
}

TEST(CodecCapabilityFingerprintTest, UsesDirectTestMediaDirectoryContract)
{
	const fs::path media_dir =
		fs::temp_directory_path() / "animation_app_codec_fingerprint_direct_media_dir_test";
	fs::remove_all(media_dir);
	fs::create_directories(media_dir);

	const std::vector<AnimationAPP::media::GpuIdentity> gpus{ make_gpu() };
	const AnimationAPP::media::HardwareCapsFingerprint before =
		AnimationAPP::media::collect_hardware_caps_fingerprint(
			media_dir.string(),
			gpus);

	{
		std::ofstream file(
			media_dir / AnimationAPP::media::kAssetFilenames[0],
			std::ios::binary | std::ios::trunc);
		file << "nested asset bytes";
	}

	const AnimationAPP::media::HardwareCapsFingerprint after =
		AnimationAPP::media::collect_hardware_caps_fingerprint(
			media_dir.string(),
			gpus);

	EXPECT_NE(before.probe_assets_hash, after.probe_assets_hash);

	fs::remove_all(media_dir);
}

TEST(CodecCapabilityCacheDecisionTest, ReprobesWhenCacheMissing)
{
	const AnimationAPP::media::HardwareCapsFingerprint fingerprint = make_fingerprint();

	const AnimationAPP::media::HardwareCapsCacheDecision decision =
		AnimationAPP::media::decide_hardware_caps_cache(nullptr, fingerprint, false);

	EXPECT_FALSE(uses_cache(decision));
	EXPECT_EQ(decision.reason, "cache missing");
}

TEST(CodecCapabilityCacheDecisionTest, ReprobesWhenManualResetRequested)
{
	const AnimationAPP::media::HardwareCapsFingerprint fingerprint = make_fingerprint();
	const AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);

	const AnimationAPP::media::HardwareCapsCacheDecision decision =
		AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, true);

	EXPECT_FALSE(uses_cache(decision));
	EXPECT_EQ(decision.reason, "manual reset requested");
}

TEST(CodecCapabilityCacheDecisionTest, UsesCacheWhenHardInvalidatorsMatch)
{
	AnimationAPP::media::HardwareCapsFingerprint fingerprint = make_fingerprint();
	AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);

	fingerprint.windows_version.major += 1u;
	fingerprint.windows_version.build += 10u;
	fingerprint.gpus[0].adapter_luid = "ffffffffffffffff";
	fingerprint.gpus[0].name = "Renamed GPU";
	fingerprint.gpus[0].dedicated_vram += 1024u;
	std::reverse(fingerprint.gpus.begin(), fingerprint.gpus.end());

	const AnimationAPP::media::HardwareCapsCacheDecision decision =
		AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);

	EXPECT_TRUE(uses_cache(decision));
	EXPECT_EQ(decision.reason, "cache valid");
}

TEST(CodecCapabilityCacheDecisionTest, ReprobesWhenSchemaProbeFfmpegOrAssetsChange)
{
	const AnimationAPP::media::HardwareCapsFingerprint fingerprint = make_fingerprint();

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.schema_version += 1u;
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "schema version changed");
	}

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.probe_version += 1u;
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "probe version changed");
	}

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.ffmpeg_configuration_hash += 1u;
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "FFmpeg configuration hash changed");
	}

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.probe_assets_hash += 1u;
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "probe assets hash changed");
	}
}

TEST(CodecCapabilityCacheDecisionTest, ReprobesWhenGpuHardIdentityChanges)
{
	const AnimationAPP::media::HardwareCapsFingerprint fingerprint = make_fingerprint();

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.gpus.pop_back();
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "GPU count changed");
	}

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.gpus[0].device_id += 1u;
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_FALSE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "GPU identity changed");
	}

	{
		AnimationAPP::media::HardwareCapabilities caps = make_caps(fingerprint);
		caps.gpus[0].driver_version = "changed";
		const auto decision =
			AnimationAPP::media::decide_hardware_caps_cache(&caps, fingerprint, false);
		EXPECT_TRUE(uses_cache(decision));
		EXPECT_EQ(decision.reason, "cache valid; GPU driver version changed");
	}
}
