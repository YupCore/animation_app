# Codec Capability Cache Integration Plan — Simplified Native v1

## Goal

Integrate `hardware_caps.json` caching around the existing codec capability probe.

The first implementation should be native-side only:

* collect a cheap startup fingerprint;
* reuse cached `HardwareCapabilities` when hard invalidators match;
* run a full re-probe only when required;
* save/load `hardware_caps.json`;
* expose a minimal manual re-probe command;
* let native decode/export consumers start reading cached results.

Do **not** implement Flutter progress UI, event channels, targeted re-probes, or runtime self-healing in v1.

## Explicit policy decision

Windows version changes are **not** hard re-probe invalidators.

Use the new structure:

```cpp
struct WinVerInfo {
	std::uint32_t major;
	std::uint32_t minor;
	std::uint32_t build;
	std::string szCSDVersion;
};
```

Store `major`, `minor`, `build`, and optionally `szCSDVersion` in the cache for diagnostics, but do not re-probe just because Windows version changed.

Hard re-probe should be driven by GPU identity, GPU driver version, FFmpeg build/config, probe assets, schema/probe version, or manual reset.

---

## Phase 1 — Add cache load/save

### Files

Preferred new helper files:

* `EngineCore/include/io/media/hardware_capability_cache.h`
* `EngineCore/src/io/media/hardware_capability_cache.cpp`

Existing files touched:

* `EngineCore/src/io/media/codec_capability_probe.cpp`
* `EngineCore/include/io/media/codec_capability_probe.h`
* `common/utilities.h` only if needed for `Utilities::getPrefDir()`

### Tasks

* Save `HardwareCapabilities` to:

```text
Utilities::getPrefDir() / hardware_caps.json
```

* Load `hardware_caps.json` on startup.
* Treat missing file as cache miss.
* Treat corrupt/invalid JSON as cache miss.
* Write atomically:

  * write `hardware_caps.json.tmp`;
  * flush/close;
  * rename/replace as `hardware_caps.json`.

### Suggested API

```cpp
struct HardwareCapsCacheLoadResult {
	bool loaded = false;
	HardwareCapabilities caps;
	std::string error;
};

std::filesystem::path hardware_caps_cache_path();

HardwareCapsCacheLoadResult load_hardware_caps_cache();

bool save_hardware_caps_cache(
	const HardwareCapabilities& caps,
	std::string* out_error);

bool delete_hardware_caps_cache(std::string* out_error);
```

Keep this helper simple. Do not create a manager hierarchy.

---

## Phase 2 — Add current fingerprint collection

### Files

* `EngineCore/include/io/media/codec_capability_probe.h`
* `EngineCore/src/io/media/codec_capability_probe.cpp`
* `EngineCore/include/gpu/dxgi_factory.h`
* `EngineCore/src/gpu/dxgi_factory.cpp`

### Tasks

Add a cheap “fingerprint only” collection path.

It should collect:

* `schema_version`;
* optional `probe_version`;
* `ffmpeg_configuration_hash`;
* `probe_assets_hash`;
* GPU identities;
* `WinVerInfo`;
* OS name;
* CPU arch.

It must **not** run:

* `run_decode_pass(...)`;
* `run_encode_pass()`.

### Suggested type

```cpp
struct HardwareCapsFingerprint {
	std::uint32_t schema_version = 1;
	std::uint32_t probe_version = 1;

	std::uint64_t ffmpeg_configuration_hash = 0;
	std::uint64_t probe_assets_hash = 0;

	std::string os_name;
	WinVerInfo windows_version;
	std::string cpu_arch;

	std::vector<GpuIdentity> gpus;
};
```

### Suggested function

```cpp
HardwareCapsFingerprint collect_hardware_caps_fingerprint(
	const std::string& test_media_dir,
	const std::vector<GpuIdentity>& gpus);
```

### GPU identity rule

For hard invalidation, compare:

```text
vendor_id
device_id
subsys_id
revision
driver_version
```

Do **not** hard-invalidate on these alone:

```text
adapter_luid
adapter name
adapter order
dedicated_vram
```

Those can be logged as soft differences.

---

## Phase 3 — Add simple cache decision

### Files

* `EngineCore/include/io/media/codec_capability_probe.h`
* `EngineCore/src/io/media/codec_capability_probe.cpp`
* or `EngineCore/include/io/media/hardware_capability_cache.h`
* or `EngineCore/src/io/media/hardware_capability_cache.cpp`

### Tasks

Implement a dumb v1 decision, not a tier system.

### Suggested types

```cpp
enum class HardwareCapsCacheDecisionKind : std::uint8_t {
	UseCache,
	Reprobe,
};

struct HardwareCapsCacheDecision {
	HardwareCapsCacheDecisionKind kind = HardwareCapsCacheDecisionKind::Reprobe;
	std::string reason;
};
```

### Re-probe if

* cache missing;
* JSON invalid;
* manual reset requested;
* `schema_version` changed;
* `probe_version` changed, if added;
* `ffmpeg_configuration_hash` changed;
* `probe_assets_hash` changed;
* GPU count changed;
* GPU `vendor_id/device_id/subsys_id/revision` changed;
* GPU `driver_version` changed.

### Do not re-probe only because

* Windows `major/minor/build` changed;
* Windows `szCSDVersion` changed;
* GPU `adapter_luid` changed;
* GPU display name changed;
* adapter order changed;
* dedicated VRAM changed.

### Suggested function

```cpp
HardwareCapsCacheDecision decide_hardware_caps_cache(
	const HardwareCapabilities* cached_caps,
	const HardwareCapsFingerprint& current,
	bool manual_reset_requested);
```

Keep the result to one reason string for now. Do not add a giant invalidation enum in v1.

---

## Phase 4 — Wire native startup cache flow

### Files

* `EngineCore/include/engine/engine_instance.h`
* `EngineCore/src/engine/engine_instance.cpp`
* `EngineCore/include/engine_api.h`
* `EngineCore/src/engine_api.cpp`
* `windows/runner/engine_plugin.cpp`
* `EngineCore/include/io/media/codec_capability_probe.h`
* `EngineCore/src/io/media/codec_capability_probe.cpp`
* `EngineCore/include/io/media/hardware_capability_cache.h`
* `EngineCore/src/io/media/hardware_capability_cache.cpp`

### Tasks

Add one native startup function that does:

```text
1. collect fingerprint
2. load hardware_caps.json
3. decide UseCache/Reprobe
4. if UseCache:
     store cached caps in EngineInstance
5. if Reprobe:
     run full probe
     save hardware_caps.json
     store fresh caps in EngineInstance
```

### Suggested API

```cpp
struct HardwareCapsStartupResult {
	bool cache_used = false;
	bool reprobed = false;
	bool success = false;
	std::string reason;
	HardwareCapabilities caps;
};

HardwareCapsStartupResult load_or_probe_hardware_caps(
	const std::string& test_media_dir,
	const std::vector<GpuIdentity>& gpus,
	bool manual_reset_requested);
```

### EngineInstance storage

Add:

```cpp
std::optional<media::HardwareCapabilities> m_hardwareCaps;
```

or equivalent.

Add accessors:

```cpp
const media::HardwareCapabilities* hardwareCapabilities() const;
void setHardwareCapabilities(media::HardwareCapabilities caps);
```

Do not touch Flutter UI yet.

---

## Phase 5 — Minimal manual reset command

### Files

* `EngineCore/include/engine_api.h`
* `EngineCore/src/engine_api.cpp`
* `windows/runner/engine_plugin.cpp`
* `lib/shared/engine/engine_service.dart`

### Tasks

Add one control command:

```text
hardwareCapsReprobe
```

Behavior:

* ignore/delete existing cache;
* run full probe;
* save fresh `hardware_caps.json`;
* update `EngineInstance` cached capabilities;
* return success/failure and reason.

Do not add a dedicated event channel in v1.

Acceptable v1 behavior:

* command blocks native worker, not render thread;
* Flutter can call it manually later;
* no popup/progress UI yet.

---

## Phase 6 — Native consumer cutover

### Export capability consumer

#### Files

* `EngineCore/src/io/media/media_export_session.cpp`
* `EngineCore/include/io/media/media_export_session.h`
* `EngineCore/src/engine/engine_instance.cpp`
* `EngineCore/include/engine/engine_instance.h`

#### Tasks

* Make export capability query read from cached `HardwareCapabilities.encode`.
* Advertise encoders where `supported == true`.
* If cache is missing/unavailable, return conservative software/default capabilities.
* Keep real export-time error handling. The cache is not a guarantee that every export setting will work.

### Decode backend consumer

#### Files

* `EngineCore/src/io/media/media_decode_session.cpp`
* `EngineCore/include/io/media/media_decode_session.h`
* `EngineCore/src/engine/engine_instance.cpp`
* `EngineCore/include/engine/engine_instance.h`

#### Tasks

* When opening media, detect codec.
* If cached decode rows exist for that codec:

  * try `supported == true` backends first;
  * keep current fallback order after cached-supported backends.
* If cache is missing/unavailable:

  * keep current backend order.
* If real decode fails:

  * log and continue fallback.
* Do not implement stale-row persistence/self-healing in v1.

---

## Phase 7 — Flutter hook later, not first

### Files for later

* `lib/shared/engine/engine_service.dart`
* `lib/features/editor_shell/application/top_menu_controller.dart`
* `lib/features/editor_shell/domain/top_menu_models.dart`
* optional future:

  * `lib/features/editor_shell/application/hardware_capability_controller.dart`
  * `lib/features/editor_shell/presentation/hardware_capability_window.dart`

### v1 limit

For now, Flutter only needs a minimal command surface for manual re-probe later.

Do not implement:

* modal popup;
* progress window;
* event stream;
* Riverpod capability controller;
* export UI migration.

Those belong after native cache behavior is proven stable.

---

## Out of scope for v1

* Tier 3 targeted re-probes.
* Tier 4 runtime self-healing.
* Dedicated Flutter progress UI.
* Event channel.
* Vendor-specific row targeting.
* Encoder/decoder/hwdevice list hashes.
* Large `ProbeTier` / `ProbeScope` / `ProbeInvalidationKind` enum system.
* Full test matrix.
* Export UI rewrite.
* Flutter popup/controller.

---

## Manual verification checklist

1. Delete `hardware_caps.json`.
2. Launch app.
3. Native startup detects cache miss.
4. Full probe runs.
5. `hardware_caps.json` is written.
6. Relaunch app.
7. Cache is reused; no full probe runs.
8. Change FFmpeg config/hash in a test seam.
9. Relaunch; full probe reruns.
10. Change GPU driver version in a test seam.
11. Relaunch; full probe reruns.
12. Change only `WinVerInfo.major/minor/build` in a test seam.
13. Relaunch; cache is reused.
14. Trigger manual `hardwareCapsReprobe`.
15. Cache is refreshed.
16. Export capability query reads cached encode rows.
17. Decode session prefers cached-supported decode backends.
18. If cache is unavailable, export/decode still use conservative fallback behavior.
