#pragma once

#ifdef _WIN32

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <dxgi.h>  // LUID, D3D_FEATURE_LEVEL is in d3d11.h below
#include <d3d11.h>

namespace AnimationAPP::gpu {

// Physical GPU adapter identity and a soft D3D11 readiness flag.
//
// `d3d11_device_created` only records whether `D3D11CreateDevice` succeeded
// on this adapter with a 12_1..11_0 feature level list. It is not a
// capability guarantee for any specific FFmpeg D3D11VA backend.
struct GpuAdapter {
  std::string name;
  std::uint32_t vendor_id = 0;
  std::uint32_t device_id = 0;
  std::uint32_t subsys_id = 0;
  std::uint32_t revision = 0;
  std::uint64_t dedicated_video_memory = 0;  // bytes
  LUID adapter_luid{};
  bool d3d11_device_created = false;
  D3D_FEATURE_LEVEL feature_level{};
  // Hex-encoded `DXGI_ADAPTER_DESC3::DriverVersion` (UINT64) when
  // `IDXGIAdapter4` is available; empty otherwise. The format is not
  // user-facing; it is a fingerprint for the hardware_caps cache key.
  std::string driver_version;
};

// Enumerates physical GPU adapters via DXGI and probes D3D11 device
// creation on each. The factory tries `IDXGIFactory6` with
// `HIGH_PERFORMANCE` preference first and falls back to
// `IDXGIFactory1::EnumAdapters1`. Software adapters (WARP / Microsoft
// Basic Render Driver) are filtered.
//
// `IDXGIAdapter::CheckInterfaceSupport` is intentionally NOT used to gate
// capability; the helper only uses it as a fallback for the user-mode
// driver version. D3D11 device creation is the only readiness signal.
//
// COM is initialized for `COINIT_MULTITHREADED` inside the call when not
// already initialized on this thread. `RPC_E_CHANGED_MODE` is treated as
// non-fatal: the enum proceeds with the caller's existing COM apartment.
//
// Returns an empty vector on catastrophic factory-creation failure. Never
// throws.
std::vector<GpuAdapter> enumerate_gpu_adapters();

// Stable, lowercase-hex fingerprint for hardware-capability hard invalidation.
// Format: "vvvv:dddd:ssss:rrrr:driver_version".
// Adapter LUID, display name, order, and VRAM are intentionally excluded.
// Two calls with the same adapter identity return equal strings.
std::string adapter_fingerprint(const GpuAdapter& adapter);

}  // namespace AnimationAPP::gpu

#endif  // _WIN32
