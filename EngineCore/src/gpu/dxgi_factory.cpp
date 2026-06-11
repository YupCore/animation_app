#ifdef _WIN32

#include "gpu/dxgi_factory.h"

#include "common/log.h"
#include "common/utilities.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <combaseapi.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3d11.lib")

namespace AnimationAPP::gpu {

	namespace {

		using Microsoft::WRL::ComPtr;

		constexpr D3D_FEATURE_LEVEL kProbeFeatureLevels[] = {
			D3D_FEATURE_LEVEL_12_1,
			D3D_FEATURE_LEVEL_12_0,
			D3D_FEATURE_LEVEL_11_1,
			D3D_FEATURE_LEVEL_11_0,
		};

		struct ComScope {
			bool initialized_here = false;
			HRESULT init_result = E_FAIL;

			ComScope() {
				init_result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
				if (init_result == S_OK || init_result == S_FALSE) {
					initialized_here = true;
					return;
				}
				if (init_result == RPC_E_CHANGED_MODE) {
					// Caller already initialized COM in a different apartment. Per the
					// contract, the probe proceeds and we will not force-uninit later.
					init_result = S_OK;
					return;
				}
				ENGINE_LOG_WARN(
					"dxgi_factory: CoInitializeEx failed hr=0x%08lx",
					static_cast<unsigned long>(init_result));
			}

			~ComScope() {
				if (initialized_here) {
					CoUninitialize();
				}
			}

			ComScope(const ComScope&) = delete;
			ComScope& operator=(const ComScope&) = delete;
		};

		std::string umd_version_to_string(LARGE_INTEGER raw) {
			// Per ffmpeg_prober_guidance.md §5:
			//   "For driver version, IDXGIAdapter::CheckInterfaceSupport(
			//     __uuidof(IDXGIDevice), &umdVersion) can return the user-mode
			//     driver version. Use it as a version fingerprint, not as an
			//     interface-support test."
			// The returned value is a Windows-versioned 64-bit integer; we hash
			// the raw bytes into 16 lowercase hex digits for the cache key.
			if (raw.QuadPart == 0) {
				return std::string();
			}
			char buffer[20] = {};
			std::snprintf(
				buffer,
				sizeof(buffer),
				"%016llx",
				static_cast<unsigned long long>(raw.QuadPart));
			return std::string(buffer);
		}

		bool try_query_umd_driver_version(IDXGIAdapter* adapter, std::string* out) {
			if (!adapter || !out) {
				return false;
			}
			LARGE_INTEGER umd_version{};
			const HRESULT hr = adapter->CheckInterfaceSupport(
				__uuidof(IDXGIDevice),
				&umd_version);
			if (FAILED(hr)) {
				// DXGI_ERROR_UNSUPPORTED is expected on software / virtual adapters
				// and on drivers that have not registered a UMD interface for
				// IDXGIDevice. Treat any failure as "no fingerprint" rather than
				// a hard error.
				return false;
			}
			*out = umd_version_to_string(umd_version);
			return !out->empty();
		}

		bool try_create_d3d11_device(IDXGIAdapter1* adapter, D3D_FEATURE_LEVEL* out_level) {
			if (!adapter || !out_level) {
				return false;
			}
			ComPtr<ID3D11Device> device;
			ComPtr<ID3D11DeviceContext> context;
			D3D_FEATURE_LEVEL created_level = D3D_FEATURE_LEVEL_11_0;
			const HRESULT hr = D3D11CreateDevice(
				adapter,
				D3D_DRIVER_TYPE_UNKNOWN,
				nullptr,
				0,
				kProbeFeatureLevels,
				static_cast<UINT>(_countof(kProbeFeatureLevels)),
				D3D11_SDK_VERSION,
				&device,
				&created_level,
				&context);
			if (FAILED(hr)) {
				return false;
			}
			*out_level = created_level;
			return true;
		}

		bool is_software_adapter(IDXGIAdapter1* adapter) {
			if (!adapter) {
				return false;
			}
			DXGI_ADAPTER_DESC1 desc{};
			if (FAILED(adapter->GetDesc1(&desc))) {
				return false;
			}
			return (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
		}

		void read_adapter_descriptor(IDXGIAdapter1* adapter, GpuAdapter* out) {
			if (!adapter || !out) {
				return;
			}
			DXGI_ADAPTER_DESC1 desc{};
			if (SUCCEEDED(adapter->GetDesc1(&desc))) {
				out->name = AnimationAPP::Utilities::WideToUtf8(desc.Description);
				out->vendor_id = desc.VendorId;
				out->device_id = desc.DeviceId;
				out->subsys_id = desc.SubSysId;
				out->revision = desc.Revision;
				out->dedicated_video_memory =
					static_cast<std::uint64_t>(desc.DedicatedVideoMemory);
				out->adapter_luid = desc.AdapterLuid;
			}
		}

		void ingest_adapter(IDXGIAdapter1* adapter, std::vector<GpuAdapter>* out) {
			if (!adapter || !out) {
				return;
			}
			if (is_software_adapter(adapter)) {
				return;
			}

			GpuAdapter info{};
			read_adapter_descriptor(adapter, &info);
			if (info.name.empty()) {
				ENGINE_LOG_WARN("dxgi_factory: skipping adapter with empty description");
				return;
			}

			D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
			if (try_create_d3d11_device(adapter, &level)) {
				info.d3d11_device_created = true;
				info.feature_level = level;
			}
			else {
				ENGINE_LOG(
					"dxgi_factory: D3D11CreateDevice failed for adapter '%S' (vendor=0x%04x device=0x%04x)",
					info.name.c_str(),
					info.vendor_id,
					info.device_id);
			}

			// Driver version via IDXGIAdapter::CheckInterfaceSupport is only used
			// as a fingerprint, not as a feature gate. The cast through
			// IDXGIAdapter is safe: IDXGIAdapter1 inherits from IDXGIAdapter.
			try_query_umd_driver_version(adapter, &info.driver_version);

			out->push_back(std::move(info));
		}

		std::vector<GpuAdapter> enumerate_via_factory6() {
			ComPtr<IDXGIFactory6> factory;
			const HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
			if (FAILED(hr) || !factory) {
				ENGINE_LOG_WARN(
					"dxgi_factory: CreateDXGIFactory1(IDXGIFactory6) failed hr=0x%08lx",
					static_cast<unsigned long>(hr));
				return {};
			}

			std::vector<GpuAdapter> adapters;
			for (UINT index = 0;; ++index) {
				ComPtr<IDXGIAdapter1> adapter;
				const HRESULT enum_hr = factory->EnumAdapterByGpuPreference(
					index,
					DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
					IID_PPV_ARGS(&adapter));
				if (enum_hr == DXGI_ERROR_NOT_FOUND) {
					break;
				}
				if (FAILED(enum_hr) || !adapter) {
					continue;
				}
				ingest_adapter(adapter.Get(), &adapters);
			}
			return adapters;
		}

		std::vector<GpuAdapter> enumerate_via_factory1() {
			ComPtr<IDXGIFactory1> factory;
			const HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
			if (FAILED(hr) || !factory) {
				ENGINE_LOG_WARN(
					"dxgi_factory: CreateDXGIFactory1(IDXGIFactory1) failed hr=0x%08lx",
					static_cast<unsigned long>(hr));
				return {};
			}

			std::vector<GpuAdapter> adapters;
			for (UINT index = 0;; ++index) {
				ComPtr<IDXGIAdapter1> adapter;
				const HRESULT enum_hr = factory->EnumAdapters1(index, &adapter);
				if (enum_hr == DXGI_ERROR_NOT_FOUND) {
					break;
				}
				if (FAILED(enum_hr) || !adapter) {
					continue;
				}
				ingest_adapter(adapter.Get(), &adapters);
			}
			return adapters;
		}

	}  // namespace

	std::vector<GpuAdapter> enumerate_gpu_adapters() {
		ComScope com;
		if (FAILED(com.init_result)) {
			return {};
		}

		std::vector<GpuAdapter> adapters = enumerate_via_factory6();
		if (adapters.empty()) {
			adapters = enumerate_via_factory1();
		}
		return adapters;
	}

	std::string adapter_fingerprint(const GpuAdapter& adapter) {
		// Format: "vvvv:dddd:ssss:rrrr:vram:luidhigh:luidlow".
		// Width 56 chars max, well under the 128-byte buffer.
		char buffer[128] = {};
		std::snprintf(
			buffer,
			sizeof(buffer),
			"%04x:%04x:%04x:%04x:%016llx:%08llx:%08llx",
			static_cast<unsigned>(adapter.vendor_id),
			static_cast<unsigned>(adapter.device_id),
			static_cast<unsigned>(adapter.subsys_id),
			static_cast<unsigned>(adapter.revision),
			static_cast<unsigned long long>(adapter.dedicated_video_memory),
			static_cast<unsigned long long>(
				static_cast<std::uint32_t>(adapter.adapter_luid.HighPart)),
			static_cast<unsigned long long>(adapter.adapter_luid.LowPart));
		return std::string(buffer);
	}

}  // namespace AnimationAPP::gpu

#endif  // _WIN32
