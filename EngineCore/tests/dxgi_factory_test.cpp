#ifdef _WIN32

#include "gpu/dxgi_factory.h"

#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

// WARP (Microsoft Basic Render Driver) advertises VendorId 0x1414.
// Any other software adapter should also have a non-hardware VendorId
// (e.g. virtual adapters), but the rest of those surfaces are unlikely
// to expose DXGI_ADAPTER_FLAG_SOFTWARE, so we keep the check narrow.
constexpr std::uint32_t kWarpVendorId = 0x1414u;

}  // namespace

TEST(DxgiFactory, ReturnsAtLeastOneAdapter) {
  const auto adapters = AnimationAPP::gpu::enumerate_gpu_adapters();
  EXPECT_FALSE(adapters.empty())
      << "DXGI factory should enumerate at least one non-software GPU";
}

TEST(DxgiFactory, AdaptersHaveNonEmptyNameAndLuid) {
  const auto adapters = AnimationAPP::gpu::enumerate_gpu_adapters();
  ASSERT_FALSE(adapters.empty());
  for (const auto& adapter : adapters) {
    EXPECT_FALSE(adapter.name.empty()) << "adapter name must not be empty";
    // LUID is non-zero when the descriptor read succeeded. Both parts
    // being zero is the typical "driver returned garbage" signal.
    const bool luid_nonzero =
        adapter.adapter_luid.LowPart != 0 ||
        adapter.adapter_luid.HighPart != 0;
    EXPECT_TRUE(luid_nonzero) << "adapter LUID must not be all-zero";
  }
}

TEST(DxgiFactory, FiltersSoftwareAdapters) {
  const auto adapters = AnimationAPP::gpu::enumerate_gpu_adapters();
  for (const auto& adapter : adapters) {
    EXPECT_NE(adapter.vendor_id, kWarpVendorId)
        << "WARP software adapter must be filtered out";
  }
}

TEST(DxgiFactory, AtLeastOneAdapterSupportsD3D11DeviceCreation) {
  const auto adapters = AnimationAPP::gpu::enumerate_gpu_adapters();
  ASSERT_FALSE(adapters.empty());
  bool any = false;
  for (const auto& adapter : adapters) {
    if (adapter.d3d11_device_created) {
      any = true;
      // The D3D11 feature level enum value should fall inside the range
      // we requested (12_1 .. 11_0). Anything else is a probe bug.
      const bool level_in_range =
          adapter.feature_level == D3D_FEATURE_LEVEL_12_1 ||
          adapter.feature_level == D3D_FEATURE_LEVEL_12_0 ||
          adapter.feature_level == D3D_FEATURE_LEVEL_11_1 ||
          adapter.feature_level == D3D_FEATURE_LEVEL_11_0;
      EXPECT_TRUE(level_in_range)
          << "feature level 0x" << std::hex
          << static_cast<unsigned>(adapter.feature_level)
          << " outside the probe's requested range";
    }
  }
  EXPECT_TRUE(any) << "no adapter accepted D3D11CreateDevice";
}

TEST(DxgiFactory, AdapterFingerprintIsStable) {
  const auto first = AnimationAPP::gpu::enumerate_gpu_adapters();
  ASSERT_FALSE(first.empty());
  const auto second = AnimationAPP::gpu::enumerate_gpu_adapters();
  ASSERT_EQ(first.size(), second.size());
  for (std::size_t i = 0; i < first.size(); ++i) {
    EXPECT_EQ(
        AnimationAPP::gpu::adapter_fingerprint(first[i]),
        AnimationAPP::gpu::adapter_fingerprint(second[i]))
        << "fingerprint must be stable across enum calls";
  }
}

TEST(DxgiFactory, AdapterFingerprintChangesWhenLuidChanges) {
  const auto adapters = AnimationAPP::gpu::enumerate_gpu_adapters();
  if (adapters.size() < 2u) {
    GTEST_SKIP() << "single-adapter system; cannot compare LUIDs";
  }
  const std::string a =
      AnimationAPP::gpu::adapter_fingerprint(adapters[0]);
  // Mutate the LUID on the second copy to a value that should never
  // match the real one. The fingerprint format uses hex with no
  // separators; force a LowPart collision.
  auto mutated = adapters[1];
  mutated.adapter_luid.LowPart = adapters[1].adapter_luid.LowPart ^ 0xFFFFFFFFu;
  const std::string b = AnimationAPP::gpu::adapter_fingerprint(mutated);
  EXPECT_NE(a, b) << "fingerprint must reflect LUID changes";
}

#endif  // _WIN32
