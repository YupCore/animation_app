# FFmpeg Hardware Capabilities Prober — Implementation Plan

Prober scope: real per-GPU/per-backend decode + encode tests, cached to disk, exposed to Flutter for export-pipeline routing.

Reference doc: `docs/ffmpeg_prober_guidance.md` (read first if any step feels vague).

## Existing infra to lean on (do not rebuild)

- `EngineCore/include/io/media/ffmpeg_utils.h` — RAII wrappers for `AVFormatContext`, `AVCodecContext`, `AVPacket`, `AVFrame`, `AVBufferRef` (HW device), `AVIOContext`. `init_once()` + `error_string()` helpers.
- `EngineCore/src/io/media/media_decode_session.cpp` — already has `hw_backend_candidates()` and `find_hw_config_for_device()`. The prober will reuse these patterns, not duplicate.
- `EngineCore/src/io/media/media_export_session.cpp` — `probe_encoder_candidate()` already does a real open+send+receive test for a fixed candidate list. Prober will broaden that to a true matrix and persist results.
- `EngineCore/vendor/json` — nlohmann/json, already linked by `CMakeLists.txt` (`nlohmann_json::nlohmann_json`).
- `EngineCore/assets/test_media/` — 8 probe assets (h264 8-bit, hevc 8-bit, hevc 10-bit, vp8, vp9 p0, vp9 p2, av1 8-bit, av1 10-bit) already copied next to the exe by CMake's existing asset glob.
- `EngineCore/src/rendering/renderer_context.cpp` — current renderer uses OpenGL via WGL/GLAD. The DXGI factory is independent of the GL context: it just needs COM init on a worker thread.

## Layout — where new code goes

```
EngineCore/include/gpu/dxgi_factory.h               (NEW)
EngineCore/src/gpu/dxgi_factory.cpp                 (NEW)
EngineCore/include/io/media/hardware_caps_types.h   (NEW)
EngineCore/include/io/media/codec_capability_probe.h (NEW)
EngineCore/src/io/media/codec_capability_probe.cpp   (NEW)
EngineCore/include/io/media/hardware_caps_prober.h  (NEW)
EngineCore/src/io/media/hardware_caps_prober.cpp    (NEW)
EngineCore/include/io/media/hardware_caps_store.h   (NEW)
EngineCore/src/io/media/hardware_caps_store.cpp     (NEW)
```

`hardware_caps_types.h` = data model only (no FFmpeg/DXGI). Other headers depend on it.

`dxgi_factory.h/cpp` lives under `gpu/` (not `io/media/`) — it's a pure GPU/Windows concern, no media knowledge.

## Final ABI surface (preview, phases fill it in)

- Native C++ API: `animation::media::probe_hardware_caps(...)` returns a `HardwareCapsSnapshot`. `animation::media::load_cached_hardware_caps()` returns last persisted snapshot or empty. `animation::media::clear_hardware_caps_cache()` deletes the file.
- C ABI: `engine_get_hardware_caps_json(size_t* out_size)` returns pointer to engine-owned UTF-8 JSON blob (stable until next call). `engine_clear_hardware_caps_cache()`.
- Flutter: route through existing `engine_post_command` (`EngineCommandType::GET_HARDWARE_CAPS` and `CLEAR_HARDWARE_CAPS`) — reuses the zpp serializer envelope from `engine_command_handler.cpp` so the bridge doesn't grow a new method channel. Result is JSON-in-JSON (`{ "payload_json": "<caps json>" }`) so the existing `kCommandPayloadVersion1` envelope stays untouched.
- Cache file: `%APPDATA%\AnimationAPP\hardware_caps.json`. Atomic write via temp file + `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` + `_commit()` for fsync.

---

## Phase 1 — DXGI factory + GPU enumeration

**Goal:** standalone Win32 helper that returns the list of physical GPUs on the box. No FFmpeg. No GL. Pure Windows desktop, single-threaded.

**Files (NEW):**
- `EngineCore/include/gpu/dxgi_factory.h`
- `EngineCore/src/gpu/dxgi_factory.cpp`

**Public surface:**
```cpp
namespace animation::gpu {

struct GpuAdapter {
  std::wstring name;
  UINT vendor_id = 0;
  UINT device_id = 0;
  UINT subsys_id = 0;
  UINT revision = 0;
  SIZE_T dedicated_video_memory = 0;
  LUID adapter_luid{};
  bool d3d11_device_created = false;
  D3D_FEATURE_LEVEL feature_level{};
  std::string driver_version; // empty if query fails
};

// Tries CreateDXGIFactory6 with HIGH_PERFORMANCE preference, falls back to
// IDXGIFactory1. Skips software adapters (DXGI_ADAPTER_FLAG_SOFTWARE).
// For each adapter also tries D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, ...)
// to record whether a real D3D11 device is creatable. Skips the dummy device
// creation if it would cost too much — feature_level stays None in that case.
std::vector<GpuAdapter> enumerate_gpu_adapters();

// Stable string fingerprint of a single adapter, used in the cache key
// (VendorId:DeviceId:SubSysId:Revision:VRAM:LUID).
std::string adapter_fingerprint(const GpuAdapter& adapter);

}  // namespace animation::gpu
```

**Behavior contract:**
- COM init: `CoInitializeEx(COINIT_MULTITHREADED)` inside, `CoUninitialize` on exit. Caller's `RPC_E_CHANGED_MODE` is non-fatal — skip CoInit if it fails with that code, never throw.
- D3D11 device creation uses `D3D_DRIVER_TYPE_UNKNOWN` and feature levels 12_1 → 11_0. Skip if the adapter is software (already filtered).
- `IDXGIAdapter::CheckInterfaceSupport` deliberately NOT used (Microsoft warns against it for D3D11+).
- Driver version: best-effort `IDXGIAdapter4::GetDesc1` if available, else empty. Don't fail the enum if it errors.

**Test (NEW):**
- `EngineCore/tests/dxgi_factory_test.cpp` (lands in `engine_gl_tests` since it uses `<d3d11.h>` + `<dxgi.h>`; add to `tests/CMakeLists.txt` exclude list for `engine_core_tests` if it pulls in heavy deps — keep it minimal so it stays in `engine_core_tests`).
- Cases: at least one adapter returned, all have non-empty `name`, `d3d11_device_created == true` for at least one, software adapter is filtered, `adapter_fingerprint()` is stable across two calls (same `std::string` bytes).

**Done when:** `engine_core_tests --gtest_filter=dxgi_factory_*` passes on the dev box. Zero FFmpeg calls. Zero GL calls.

---

## Phase 2 — Static FFmpeg capability scan + result data model

**Goal:** data model + a fast static-only prober that uses `avcodec_find_*`, `avcodec_get_hw_config`, `avcodec_get_supported_config`. No HW device creation, no frame I/O. Establishes the JSON contract that the rest of the system reads.

**Files (NEW):**
- `EngineCore/include/io/media/hardware_caps_types.h` — pure data structs, no FFmpeg include (only enums for the AVPixelFormat/AVHWDeviceType string labels).
- `EngineCore/src/io/media/codec_capability_probe.cpp` (header in same dir) — only the **static** scan in this phase.

**Data model (`hardware_caps_types.h`):**
```cpp
namespace animation::media {

enum class ProbeBackend { None, D3D11VA, D3D12VA, DXVA2, QSV, CUDA, Vulkan };

enum class ProbeStage {
  None,
  CodecFound,
  HwConfigAdvertised,
  HwDeviceCreated,
  CodecOpened,
  HwFrameReceived,   // decode only
  EncodedPacketProduced, // encode only
};

struct DecodeCapability {
  std::string codec_id;       // e.g. "h264", "hevc", "av1"
  ProbeBackend backend = ProbeBackend::None;
  bool supported = false;
  ProbeStage last_successful_stage = ProbeStage::None;
  std::string failure_reason;
  std::string hw_pix_fmt;     // e.g. "d3d11", "cuda"
  std::string sample_asset;   // filename in assets/test_media used to test
};

struct EncodeCapability {
  std::string encoder_id;     // e.g. "h264_nvenc", "libsvtav1"
  std::string codec_id;
  bool supported = false;
  ProbeStage last_successful_stage = ProbeStage::None;
  std::string failure_reason;
  std::string chosen_pix_fmt; // e.g. "nv12"
};

struct GpuIdentity {
  std::string adapter_luid;
  std::string name;
  std::uint32_t vendor_id = 0;
  std::uint32_t device_id = 0;
  std::uint32_t subsys_id = 0;
  std::uint32_t revision = 0;
  std::uint64_t dedicated_vram = 0;
  std::string driver_version;
  bool d3d11_device_created = false;
};

struct HardwareCapsSnapshot {
  std::uint32_t schema_version = 0;
  std::string app_version;
  std::string ffmpeg_avcodec_version;
  std::string ffmpeg_avformat_version;
  std::string ffmpeg_avutil_version;
  std::string ffmpeg_configuration_hash; // SHA-256 of avformat_configuration()
  std::string os_name;            // "windows"
  std::string os_version;
  std::string cpu_arch;           // "x86_64"
  std::string probe_assets_hash;  // hash of the 8 test files
  std::vector<GpuIdentity> gpus;
  std::vector<DecodeCapability> decode;
  std::vector<EncodeCapability> encode;
  std::int64_t captured_at_unix_ms = 0;
};

// JSON serialization. Stable key order. Uses nlohmann::json internally.
std::string to_json(const HardwareCapsSnapshot& snap);
bool from_json(const std::string& text, HardwareCapsSnapshot* out);

}  // namespace animation::media
```

**Static scan (`codec_capability_probe.cpp`):**

```cpp
// Returns the list of candidates the dynamic test would run.
// This phase: only fills `ffmpeg_decoder_exists`, `ffmpeg_hw_config_exists`,
// and `hw_pix_fmt` — never opens a device, never reads a frame.

std::vector<DecodeCapability> run_decode_static_pass();
std::vector<EncodeCapability> run_encode_static_pass();
```

Decode matrix (decode_candidate × backend):
```
h264     × D3D11VA, CUDA, QSV, DXVA2
hevc     × D3D11VA, CUDA, QSV, DXVA2
vp8      × D3D11VA, CUDA
vp9_p0   × D3D11VA, CUDA, QSV
vp9_p2   × D3D11VA, CUDA
av1_8bit × D3D11VA, CUDA, QSV
av1_10bit× D3D11VA, CUDA
```
Each `DecodeCapability` carries the `sample_asset` filename (one of the 8 in `assets/test_media/`) chosen for the dynamic test in phase 3.

Encode candidate list (per guidance):
```
h264_nvenc, h264_qsv, h264_amf, h264_mf, libopenh264
hevc_nvenc, hevc_qsv, hevc_amf, hevc_mf
av1_nvenc, av1_qsv, av1_amf, libsvtav1, libaom-av1
vp8_mf, libvpx
vp9_qsv, libvpx-vp9
```
Each candidate's `chosen_pix_fmt` is set to the first entry of the candidate's preferred list (NV12 for `_nvenc`, YUV420P for everything else) — phase 3 confirms.

**FFmpeg config hash:** `SHA-256(avformat_configuration() + avcodec_configuration() + avutil_configuration())` (avutil may not have a `_configuration`, fall back to `LIBAVUTIL_VERSION` string). Hash with a tiny standalone SHA-256 in `common/sha256.h` (NEW, no external dep — ~80 lines of public-domain code, keep it in `animation::common`).

**Probe assets hash:** `SHA-256` of the 8 file contents concatenated in a fixed order, computed lazily once per process.

**JSON shape (this phase's contract; later phases only add fields, never rename):**
```json
{
  "schema_version": 1,
  "app_version": "0.4.0",
  "ffmpeg": {
    "avcodec_version": 4020836,
    "avformat_version": 3994212,
    "avutil_version": 3868004,
    "configuration_hash": "..."
  },
  "system": {
    "os": "windows",
    "os_version": "10.0.26200",
    "arch": "x86_64"
  },
  "probe_assets_hash": "...",
  "gpus": [
    {
      "adapter_luid": "00000000:00013abc",
      "name": "NVIDIA GeForce RTX 4060 Ti",
      "vendor_id": "0x10de",
      "device_id": "0x2803",
      "subsys_id": "...",
      "revision": "...",
      "dedicated_vram": 17171480576,
      "driver_version": "32.0.15.xxxx",
      "d3d11_device_created": true
    }
  ],
  "results": {
    "decode": [
      { "codec_id": "h264", "backend": "d3d11va", "supported": null,
        "last_successful_stage": "hw_config_advertised",
        "hw_pix_fmt": "d3d11",
        "sample_asset": "probe_h264_8bit_420.mp4",
        "failure_reason": "" }
    ],
    "encode": [
      { "encoder_id": "h264_nvenc", "codec_id": "h264", "supported": null,
        "last_successful_stage": "codec_found",
        "chosen_pix_fmt": "nv12",
        "failure_reason": "" }
    ]
  },
  "captured_at_unix_ms": 1730000000000
}
```
`supported: null` marks a result that the static pass couldn't decide; phase 3 fills it. **Never reuse `null` for a real verdict in later phases — keep it as the explicit "untested" sentinel.**

**Tests (NEW):**
- `EngineCore/tests/hardware_caps_types_test.cpp` — round-trip JSON serialization preserves all fields, missing optional fields default sensibly, key order stable.
- `EngineCore/tests/codec_capability_probe_test.cpp` — `run_decode_static_pass()` returns at least 7 entries (one per codec, with D3D11VA), each with a non-empty `sample_asset` that exists in `assets/test_media/`. `run_encode_static_pass()` returns at least 5 candidates. `chosen_pix_fmt` is non-empty for every entry. `failure_reason` is empty for entries where `last_successful_stage >= CodecOpened`.

**Done when:** `engine_core_tests --gtest_filter=*caps*:*probe*` passes. Snapshot is JSON-stable across two runs (no field name or order drift).

---

## Phase 3 — Dynamic decode/encode frame tests + DXGI integration

**Goal:** the static matrix from phase 2 is the *candidates list*; this phase runs the real tests that decide which candidates actually work on this machine. Counts the probe as **supported** only when the success condition in `ffmpeg_prober_guidance.md` is met (HW frame produced for decode, AVPacket produced for encode).

**Files (MODIFIED + NEW):**
- `EngineCore/include/io/media/codec_capability_probe.h` (NEW)
- `EngineCore/src/io/media/codec_capability_probe.cpp` (NEW) — reuses helpers from `media_decode_session.cpp` / `media_export_session.cpp`; do not duplicate the per-backend try loops.
- `EngineCore/src/io/media/hardware_caps_prober.cpp` (NEW) — top-level orchestrator. Pulls together: phase 1 DXGI adapters, phase 2 static matrix, phase 3 dynamic tests, fills the snapshot.

**Top-level orchestrator signature:**
```cpp
// Runs the full static+dynamic probe. Synchronous, may take several seconds.
// Throws nothing; returns an empty `decode`/`encode` on catastrophic FFmpeg
// init failure (caller treats that as "we don't know").
HardwareCapsSnapshot probe_hardware_caps(
    const std::filesystem::path& test_media_dir,
    const std::vector<GpuIdentity>& gpus);
```

**Dynamic decode success condition (locked in code, with a comment block citing the guidance):**
```cpp
// Per docs/ffmpeg_prober_guidance.md §3:
//   "Do not count 'decoded frame received' as hardware success.
//    Count success only if: frame->format == expected_hw_pix_fmt."
// If the decoder silently fell back to YUV420P, the test counts as failed
// even though frames were received.
```

Decode skeleton mirrors the guidance verbatim, using `FfmpegMemoryFormat` (already exists in `io/media/ffmpeg_memory_format.h`) to open the sample asset from a memory buffer so the asset is read once and reused across backends.

Decode test uses `get_format` callback pattern from `media_decode_session.cpp::Impl::get_hw_format` — copy/adapt that code into a free function in `codec_capability_probe.cpp` (the existing one is a method on `Impl`; lifting it out is fine, no behavior change).

**Dynamic encode success condition:**
```cpp
// Per docs/ffmpeg_prober_guidance.md §4:
// "encoder found + device created if required + avcodec_open2 succeeded
//  + at least N frames accepted + at least one packet received + flush
//  completed without fatal error. No muxing."
```
Reuse the existing `probe_encoder_candidate()` in `media_export_session.cpp` as the model. For each candidate, open with NV12 (or the candidate's preferred first format), push 4 synthetic NV12 frames, receive at least one packet, flush. Width/height = 256×144 (the guidance's recommended probe size), fps = 30.

Synthetic NV12 frame generation: gradient pattern from `(frame_index, x, y)` to make sure the encoder isn't getting a constant zero frame. Helper in `codec_capability_probe.cpp`:
```cpp
void fill_nv12_gradient(AVFrame* frame, int frame_index);
```

**Per-GPU scoping (locked in this phase):**
- Each `GpuIdentity` in the snapshot gets its own `decode`/`encode` sub-section if the static pass produced a backend that ties to a vendor. Mapping (best-effort, no vendor ring0 poking):
  - D3D11VA / D3D12VA / DXVA2 / Vulkan → use the *first* `GpuIdentity` that successfully created a D3D11 device (no adapter-name binding for these in FFmpeg 8.1.1 LGPL, so we attribute to the active D3D11 device's LUID).
  - CUDA → bind to the NVIDIA adapter (vendor 0x10DE).
  - QSV → bind to the Intel adapter (vendor 0x8086).
- For now the prober still runs all tests on the default FFmpeg device; the GPU scoping is just metadata on the result. Phase 5 decides whether to actually restrict the test to one adapter.

**Failure capture (critical — don't lose info):**
Every decode/encode result records `last_successful_stage` and `failure_reason`. Examples per guidance §6:
```json
{
  "encoder_id": "av1_nvenc",
  "supported": false,
  "last_successful_stage": "avcodec_open2",
  "failure_reason": "Function not implemented",
  "details": "encoder exists, device exists, open failed"
}
```

**Tests (NEW):**
- `EngineCore/tests/hardware_caps_prober_test.cpp` — runs the orchestrator against `EngineCore/assets/test_media/`. Asserts:
  - `snapshot.gpus` non-empty.
  - For every `DecodeCapability` with `sample_asset` ending in `h264_8bit_420.mp4`, at least one of (D3D11VA, software) is `supported == true`. (Soft assertion: the system *should* support at least software; the test would only fail on a catastrophically broken dev box.)
  - At least one `EncodeCapability` is `supported == true`.
  - For every entry that the prober marked `supported == false`, `failure_reason` is non-empty.
  - `captured_at_unix_ms` is within the last 60 seconds.
  - JSON round-trip: `from_json(to_json(snap))` yields equal `decode.size()` and `encode.size()`.
- `EngineCore/tests/codec_capability_probe_test.cpp` (extend) — add a case that runs only the decode dynamic pass for `h264 + d3d11va` against the test asset and asserts `last_successful_stage >= HwFrameReceived` OR a populated `failure_reason`. (Both outcomes are valid; the test just asserts the prober didn't silently no-op.)

**Done when:** `engine_gl_tests --gtest_filter=hardware_caps_prober*` passes. The prober returns a non-empty `decode` and `encode` section on the dev box, with at least one supported entry per direction.

---

## Phase 4 — Persistent cache (load/save/clear) + re-probe key

**Goal:** `hardware_caps.json` lives at `%APPDATA%\AnimationAPP\hardware_caps.json`. Load returns the snapshot if the re-probe key matches the current system; otherwise the caller re-probes. Atomic write. Manual clear API for the future "Reset cache" UI button.

**Files (NEW):**
- `EngineCore/include/io/media/hardware_caps_store.h`
- `EngineCore/src/io/media/hardware_caps_store.cpp`

**Public surface:**
```cpp
namespace animation::media {

// SHA-256-based fingerprint of the re-probe key inputs. Inputs:
//   schema_version, app_version, avcodec/avformat/avutil versions,
//   ffmpeg_configuration_hash, os_name/version, cpu_arch, gpu adapter LUID,
//   gpu vendor/device/subsys/revision, gpu dedicated_vram,
//   gpu driver_version, probe_assets_hash.
std::string compute_reprobe_key(const HardwareCapsSnapshot& snap);

// Read the cache file. Returns std::nullopt if missing, empty file, JSON
// parse error, schema_version mismatch, or re-probe key mismatch. Never
// throws. Caches the parsed snapshot in-process for the lifetime of the
// process; subsequent loads return the same struct without disk I/O.
std::optional<HardwareCapsSnapshot> load_cached_hardware_caps();

// Atomic write to %APPDATA%\AnimationAPP\hardware_caps.json. Writes
// hardware_caps.json.tmp, fsyncs, renames to hardware_caps.json via
// MoveFileExW(MOVEFILE_REPLACE_EXISTING). Returns false on disk I/O error.
bool save_hardware_caps(const HardwareCapsSnapshot& snap);

// Deletes the cache file and the in-process cached copy.
void clear_hardware_caps_cache();

// %APPDATA%\AnimationAPP\hardware_caps.json. Exposed for the "show file"
// UI button later.
std::filesystem::path hardware_caps_cache_path();

}  // namespace animation::media
```

**Atomic write details (Windows-specific):**
- Open `hardware_caps.json.tmp` with `_O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY`.
- Write the full JSON, call `_commit()` for fsync.
- `MoveFileExW(tmp, final, MOVEFILE_REPLACE_EXISTING)`.
- On `MoveFileExW` failure, attempt `DeleteFileW(final)` and retry once. If it still fails, surface the error.

**Appdata resolution:** call `SHGetKnownFolderPath(FOLDERID_RoamingAppData, ...)` on Windows. Fall back to `getenv("APPDATA")` if COM/KnownFolders fails. Free the path with `CoTaskMemFree` or just `free()` per the FOLDERID docs.

**Schema versioning:** `schema_version` is the file's schema. `compute_reprobe_key` includes the schema version. Bumping it forces a re-probe.

**Tests (NEW):**
- `EngineCore/tests/hardware_caps_store_test.cpp`:
  - Write a snapshot, read it back, assert deep equality via JSON round-trip.
  - Mutate one byte of the JSON file, reload, assert `std::nullopt`.
  - `clear_hardware_caps_cache()` removes the file.
  - `compute_reprobe_key` is stable for two snapshots with identical identity fields, differs when the adapter LUID differs.
  - Corrupt JSON (truncated file) → `std::nullopt`, no throw.
- The store should override the test cache path via a small `set_hardware_caps_cache_path_for_testing(path)` injection point (gated by `#ifndef NDEBUG` or a separate test-only header). Do not leak the test path into production.

**Done when:** `engine_core_tests --gtest_filter=hardware_caps_store*` passes. The store survives a normal `save → load → clear` round-trip and refuses to return a snapshot whose identity doesn't match the running machine.

---

## Phase 5 — Engine ABI + Flutter bridge + backend selection consumers

**Goal:** expose the cache to Flutter, plumb a "force re-probe" path, and start consuming the cache from `MediaExportSession` / `MediaDecodeSession` so the UI's "Use hardware encoder" checkbox actually maps to a real, tested backend.

**Files (MODIFIED):**

1. **C ABI surface in `EngineCore/include/engine_api.h` + `EngineCore/src/engine_api.cpp`:**
   ```c
   // Returns a pointer to a UTF-8 JSON blob with the current
   // HardwareCapsSnapshot. The pointer is owned by the engine; it stays
   // valid until the next call to either getter on the same handle. The
   // caller MUST NOT free it. *out_size is set to the byte length.
   const char* engine_get_hardware_caps_json(void* handle, size_t* out_size);

   // Forces a fresh probe and rewrites the cache. Returns ENGINE_STATUS_OK
   // even if the probe produces no supported entries — callers check the
   // returned JSON to see the verdict.
   EngineStatus engine_refresh_hardware_caps(void* handle);

   // Deletes the cache file. The next engine_get_hardware_caps_json call
   // returns the result of an immediate fresh probe.
   EngineStatus engine_clear_hardware_caps_cache(void* handle);
   ```
   Implementations in `engine_api.cpp` forward to `EngineInstance` methods.

2. **`EngineCore/include/engine/engine_instance.h` + `src/engine/engine_instance.cpp`:**
   - Add `std::string getHardwareCapsJson() const`, `bool refreshHardwareCaps(std::string* out_error)`, `bool clearHardwareCapsCache() const`.
   - Hold the in-process cache string in a `std::string m_hardware_caps_json` + `std::mutex` (load on first call, refresh on explicit request).
   - On `EngineInstance::create()`, kick off a background-thread probe only if no valid cache exists on disk (per guidance §6 startup flow: "Load persisted hardware_caps.json. Compute current system hash. If hash matches, use cached. Otherwise show 'Testing system video capabilities...'"). The "show progress" UI lives in Flutter — the engine just exposes a synchronous getter and the refresh command.

3. **`EngineCore/src/engine/engine_command_handler.cpp`:**
   - Add `EngineCommandType::GET_HARDWARE_CAPS = 51` and `CLEAR_HARDWARE_CAPS = 52` to `EngineCore/include/engine_api.h`'s `EngineCommandType` enum (next number after `RELOAD_SHADERS = 50`).
   - Both classify as non-mutating in `IsDocumentMutatingCommand`.
   - `GET_HARDWARE_CAPS` payload is empty (just the versioned envelope). Response payload: `EngineHardwareCapsCommandResponseV1 { version, json_blob }` serialized via the same zpp pattern as everything else in the file. JSON blob itself is the `HardwareCapsSnapshot` JSON from phase 2.
   - `CLEAR_HARDWARE_CAPS` payload empty, response empty (or status-only).

4. **Wire into `MediaExportSession::getCapabilities()`** (`EngineCore/src/io/media/media_export_session.cpp`):
   - Read the cached `HardwareCapsSnapshot`.
   - For each `kExportPairs` entry, instead of asking FFmpeg to open the candidate right there in `getCapabilities()`, consult the cache:
     - If `encode.h264_nvenc.supported == true` → hardware path is real.
     - If `encode.libopenh264.supported == true` → software fallback is real.
     - If neither → drop the pair from the capabilities list (the current behavior is to call `probe_encoder_candidate` every time, which is a hidden side effect on the engine's first export and is what we're explicitly fixing here).
   - Cache miss → fall back to the existing in-line `probe_capability_snapshots()` path and refresh the cache asynchronously.
   - **Keep `probe_encoder_candidate()` in `media_export_session.cpp` for now** — it's still the actual encoder the export session uses; the prober just becomes the *gate* that decides which pairs are advertised to the UI.

5. **Wire into `MediaDecodeSession::openVideoFile()`** (`EngineCore/src/io/media/media_decode_session.cpp`):
   - Replace the current `hw_backend_candidates()` iteration (D3D11VA → D3D12VA → DXVA2 → QSV → CUDA) with: query the cache for which backends are `supported` for the file's codec, try those first in priority order, fall back to the existing list if the cache is empty.
   - The `fallback_reason` string the session already builds gets a prefix like `"cache miss; legacy path: ..."` so we can tell cache vs cache-fallback apart in logs.

6. **Flutter side (`lib/shared/engine/` + `lib/features/editor_shell/`):**
   - New `EngineService.getHardwareCaps()` and `EngineService.refreshHardwareCaps()` methods that call `engine_post_command` with the new command types and decode the JSON response.
   - Add a "Hardware Capabilities" entry under the existing engine settings menu (look for the "Media export" submenu the docs reference — it should already exist for `EngineMediaExportCapability` UI). Renders the GPU list and a per-codec/per-backend matrix. Button: "Re-test now" → `refreshHardwareCaps`. Button: "Reset cache" → `clearHardwareCapsCache` (then auto re-probe).
   - Render only from JSON; no business logic in widgets.
   - This Flutter piece is intentionally the smallest possible: a single Riverpod provider that holds the parsed JSON, and a `CapabilitiesPanel` widget that renders it with `flutter-visual-review-checklist` discipline. No rebuild storms — the panel rebuilds only when the provider is replaced.

**Tests (NEW + MODIFIED):**
- `EngineCore/tests/engine_export_api_test.cpp` (extend) — call `engine_get_hardware_caps_json`, assert non-null pointer, `*out_size > 0`, JSON parses, contains `gpus` and `results.encode`. Call `engine_refresh_hardware_caps`, then `engine_clear_hardware_caps_cache`, then re-get — assert the snapshot is fresh.
- `EngineCore/tests/media_export_session_test.cpp` (modify) — the existing `CapabilityQueryOnlyReturnsUsablePairs` test should still pass; add a new case that seeds a synthetic `HardwareCapsSnapshot` (via a test-only `set_hardware_caps_for_testing(snap)` injection point in `EngineInstance` or `MediaExportSession`) where every `encode` entry is `supported == false`, and assert that `getCapabilities()` returns `capability_count == 0`. That single test proves the consumer path is wired.
- `EngineCore/tests/media_decode_session_test.cpp` (extend) — one test that verifies the decode session prefers a backend the cache says is supported over one it says isn't, when both are technically available on the box.

**Done when:** `engine_gl_tests --gtest_filter=*hardware*:*caps*:*export*` all pass. Calling `engine_get_hardware_caps_json` on a fresh install returns a complete snapshot. Disabling the cache file and calling `engine_get_hardware_caps_json` again returns a freshly-probed snapshot. The Flutter `CapabilitiesPanel` renders the GPU list and the codec/backend matrix.

---

## End-to-end verification (one-time, after Phase 5)

1. Delete `%APPDATA%\AnimationAPP\hardware_caps.json`.
2. Launch the editor, open the Capabilities panel. First render is the result of a fresh probe (logs show "probe duration ~3s").
3. Click "Re-test now". Render updates within ~3s. JSON file is rewritten atomically.
4. Open DevTools, verify no full-editor rebuild storm (per `flutter-visual-review-checklist`): only the `CapabilitiesPanel` widget repaints.
5. Trigger an MP4 H.264 export. Inspect the logs: backend selection log line should cite the cache, not call `probe_encoder_candidate()` from `getCapabilities()`.
6. Trigger an import of a 4K HEVC 10-bit clip. The decode session log should show the cached backend order, not the hardcoded D3D11VA → D3D12VA → DXVA2 → QSV → CUDA fallback chain.
7. On a box without an NVIDIA GPU, the capabilities panel shows CUDA/NVENC entries as `supported: false` with a real `failure_reason` like `"encoder not found"`. Software paths show `supported: true` with the software encoder name.

## Out of scope (do not touch in this plan)

- Caching the result across multiple engine instances / processes. Single-process cache is fine; `std::string` + mutex is enough.
- Multi-GPU routing at runtime. Phase 3 just records metadata per adapter; runtime GPU selection is a separate task.
- Flutter widget design beyond the `CapabilitiesPanel` placeholder. The existing visual-review / shadcn skills are the right tool when that work starts.
- Resize / pixel-format negotiation for D3D11VA→OpenGL interop. Out of scope until the renderer's D3D11 path is the active one (currently WGL/GL).
- macOS / Linux DXGI equivalents. The DXGI code is gated on `_WIN32` via the existing Win32 macro; non-Windows builds get an empty `enumerate_gpu_adapters()` returning `{}` and the prober records zero GPUs but still works for software paths.
