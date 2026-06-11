#include "io/media/codec_capability_probe.h"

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
	EXPECT_EQ(fingerprint.probe_version, 1u);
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
