#include "io/media/codec_capability_probe.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

using AnimationAPP::media::DecodeCapability;
using AnimationAPP::media::EncodeCapability;
using AnimationAPP::media::ProbeBackend;
using AnimationAPP::media::ProbeStage;
using AnimationAPP::media::run_decode_static_pass;
using AnimationAPP::media::run_encode_static_pass;

fs::path test_media_root() {
  // Mirror engine_core_root() in media_probe_test.cpp. __FILE__ lives
  // in the EngineCore source tree, so its grandparent is the source
  // root. cwd-based path resolution is fragile because ctest changes
  // the working directory per test.
  return fs::path(__FILE__).parent_path().parent_path() / "assets" / "test_media";
}

bool sample_assets_present(const std::vector<std::string>& names) {
  const fs::path root = test_media_root();
  if (!fs::exists(root)) {
    return false;
  }
  for (const std::string& name : names) {
    if (!fs::exists(root / name)) {
      return false;
    }
  }
  return true;
}

}  // namespace

TEST(CodecCapabilityProbe, DecodeStaticPassReturnsExpectedCoverage) {
  const auto decode = run_decode_static_pass();
  // The plan §2 calls for at least one row per (codec, backend) in the
  // guidance matrix. That is at least: h264/d3d11va, h264/cuda,
  // h264/qsv, h264/dxva2, hevc/d3d11va, vp8/d3d11va, vp9/d3d11va,
  // av1/d3d11va — eight minimum. We require >= 8 with one row per codec
  // and a healthy margin above.
  EXPECT_GE(decode.size(), 8u)
      << "decode matrix should cover all (codec, backend) pairs in the guidance";

  // At least one entry per codec family the static pass promises.
  const std::set<std::string> required_codecs = {"h264", "hevc", "vp8", "vp9", "av1"};
  std::set<std::string> seen_codecs;
  for (const DecodeCapability& c : decode) {
    seen_codecs.insert(c.codec_id);
  }
  for (const std::string& required : required_codecs) {
    EXPECT_TRUE(seen_codecs.count(required) > 0u)
        << "decode matrix missing codec " << required;
  }

  // At least one D3D11VA entry per codec, since that is the most
  // common Windows path and the one the test media targets first.
  for (const std::string& required : required_codecs) {
    bool has_d3d11va = false;
    for (const DecodeCapability& c : decode) {
      if (c.codec_id == required && c.backend == ProbeBackend::D3D11VA) {
        has_d3d11va = true;
        break;
      }
    }
    EXPECT_TRUE(has_d3d11va)
        << "decode matrix missing D3D11VA entry for " << required;
  }
}

TEST(CodecCapabilityProbe, DecodeStaticPassSampleAssetsAreOnDisk) {
  // Only assert when the source tree is sitting next to the build
  // (typical for this repo). When the assets are absent we skip rather
  // than fail the test in a packaged build.
  const auto decode = run_decode_static_pass();
  std::vector<std::string> unique_assets;
  for (const DecodeCapability& c : decode) {
    if (c.sample_asset.empty()) {
      continue;
    }
    if (std::find(unique_assets.begin(), unique_assets.end(), c.sample_asset) ==
        unique_assets.end()) {
      unique_assets.push_back(c.sample_asset);
    }
  }
  if (!sample_assets_present(unique_assets)) {
    GTEST_SKIP() << "assets/test_media not on disk relative to build dir";
  }
  const fs::path root = test_media_root();
  for (const std::string& name : unique_assets) {
    EXPECT_TRUE(fs::exists(root / name))
        << "sample asset " << name << " missing from " << root;
  }
}

TEST(CodecCapabilityProbe, DecodeStaticPassPopulatesStageAndFailureReason) {
  const auto decode = run_decode_static_pass();
  for (const DecodeCapability& c : decode) {
    // Every entry must declare a sample asset and a non-empty backend.
    EXPECT_FALSE(c.sample_asset.empty());
    EXPECT_NE(c.backend, ProbeBackend::None)
        << "decode static pass must produce a concrete backend per row";
    // The static pass leaves `failure_reason` populated only when the
    // entry actually failed the static lookup:
    //   last_successful_stage == None           -> decoder not found
    //   last_successful_stage == CodecFound     -> no matching hw config
    // Reaching HwConfigAdvertised or further is the success frontier
    // and the static pass leaves failure_reason empty.
    if (c.last_successful_stage < ProbeStage::HwConfigAdvertised) {
      EXPECT_FALSE(c.failure_reason.empty())
          << "static pass did not reach HwConfigAdvertised for "
          << c.codec_id << "/"
          << AnimationAPP::media::probe_backend_to_string(c.backend)
          << " but left failure_reason empty";
    } else {
      EXPECT_TRUE(c.failure_reason.empty())
          << "static pass reached HwConfigAdvertised for "
          << c.codec_id << "/"
          << AnimationAPP::media::probe_backend_to_string(c.backend)
          << " but failure_reason is non-empty: " << c.failure_reason;
    }
    // All static-pass verdicts are untested by design.
    EXPECT_FALSE(c.supported.has_value());
  }
}

TEST(CodecCapabilityProbe, DecodeStaticPassLeavesVerdictUntested) {
  // Phase 2 only. Phase 3 fills in `supported` via the dynamic pass.
  const auto decode = run_decode_static_pass();
  for (const DecodeCapability& c : decode) {
    EXPECT_FALSE(c.supported.has_value())
        << "static pass must not assign a supported verdict";
  }
}

TEST(CodecCapabilityProbe, DecodeStaticPassHwPixFmtSetWhenConfigAdvertised) {
  const auto decode = run_decode_static_pass();
  for (const DecodeCapability& c : decode) {
    if (c.last_successful_stage >= ProbeStage::HwConfigAdvertised) {
      EXPECT_FALSE(c.hw_pix_fmt.empty())
          << "hw_pix_fmt should be populated for entries that reached "
             "HwConfigAdvertised; got empty for "
          << c.codec_id << "/"
          << AnimationAPP::media::probe_backend_to_string(c.backend);
    }
  }
}

TEST(CodecCapabilityProbe, EncodeStaticPassReturnsExpectedCandidates) {
  const auto encode = run_encode_static_pass();
  // Plan §2 requires at least 5 candidates. The full table is
  // significantly larger; assert the floor here.
  EXPECT_GE(encode.size(), 5u);

  // Required-by-guidance entries. The matrix includes both hardware
  // and software candidates.
  const std::set<std::string> required_encoders = {
      "h264_nvenc", "hevc_nvenc", "av1_nvenc",
      "libopenh264", "libsvtav1", "libaom-av1",
      "libvpx", "libvpx-vp9",
  };
  std::set<std::string> seen;
  for (const EncodeCapability& c : encode) {
    seen.insert(c.encoder_id);
  }
  for (const std::string& required : required_encoders) {
    EXPECT_TRUE(seen.count(required) > 0u)
        << "encode candidate list missing " << required;
  }
}

TEST(CodecCapabilityProbe, EncodeStaticPassChosenPixFmtAlwaysSet) {
  const auto encode = run_encode_static_pass();
  for (const EncodeCapability& c : encode) {
    EXPECT_FALSE(c.encoder_id.empty());
    EXPECT_FALSE(c.codec_id.empty());
    EXPECT_FALSE(c.chosen_pix_fmt.empty())
        << "encode candidate " << c.encoder_id
        << " has empty chosen_pix_fmt";
  }
}

TEST(CodecCapabilityProbe, EncodeStaticPassFailureReasonWhenEncoderMissing) {
  // Static pass verdict is still untested, but failure_reason is
  // populated when the encoder is not registered with FFmpeg.
  const auto encode = run_encode_static_pass();
  for (const EncodeCapability& c : encode) {
    if (c.last_successful_stage == ProbeStage::None) {
      EXPECT_FALSE(c.failure_reason.empty())
          << "static pass must record why an encoder was not found";
    }
  }
}

TEST(CodecCapabilityProbe, EncodeStaticPassLeavesVerdictUntested) {
  const auto encode = run_encode_static_pass();
  for (const EncodeCapability& c : encode) {
    EXPECT_FALSE(c.supported.has_value())
        << "static pass must not assign a supported verdict";
  }
}

TEST(CodecCapabilityProbe, ProbeBackendStringCoverage) {
  // Every declared backend has a non-empty label.
  for (const auto backend : {
           ProbeBackend::None, ProbeBackend::D3D11VA, ProbeBackend::D3D12VA,
           ProbeBackend::DXVA2, ProbeBackend::QSV, ProbeBackend::CUDA,
           ProbeBackend::Vulkan}) {
    const char* label = AnimationAPP::media::probe_backend_to_string(backend);
    ASSERT_NE(label, nullptr);
    EXPECT_GT(std::string(label).size(), 0u);
  }
}
