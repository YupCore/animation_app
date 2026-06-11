# Codec Capability Probe Integration Plan

Scope: integrate the existing `codec_capability_probe.cpp` decode/encode probing into startup, cache invalidation, Flutter UI, and runtime consumers without rewriting the current probe verdict logic.

## Goal

- Run a cheap fingerprint check on every startup.
- Reuse cached `hardware_caps.json` when nothing meaningful changed.
- Run a full re-probe only when required by explicit invalidators.
- Show Flutter UI only when a real re-probe is happening.
- Replace current ad hoc capability consumers with the cached probe result.
- Add runtime self-healing so stale cache rows do not keep lying after real failures.

## Non-goals

- Do not redesign the decode/encode probe matrix.
- Do not move probe logic into Flutter or `windows/runner`.
- Do not hide this behind `engineCommand` payload blobs.

## Current seams to reuse

- Native probe logic already lives in `EngineCore/src/io/media/codec_capability_probe.cpp`.
- GPU identity already lives in `EngineCore/src/gpu/dxgi_factory.cpp`.
- Native export capability query currently goes through `EngineInstance::getMediaExportCapabilities()` and `MediaExportSession::getCapabilities()`.
- Hardware decode fallback order currently lives in `EngineCore/src/io/media/media_decode_session.cpp`.
- Engine startup currently begins from `ViewportPanel` via `EngineService.init(...)`.
- Global top-bar actions already route through:
  - `lib/features/editor_shell/domain/top_menu_models.dart`
  - `lib/features/editor_shell/application/top_menu_controller.dart`
- Popup-style editor windows already use `FloatingEditorWindow` hosts from `MainWindow`.

## Key decisions

1. Native owns fingerprint capture, cache load/save, tier comparison, probe execution, and runtime stale-row updates.
2. Windows host glue owns async orchestration and event forwarding only. It must not own probe policy.
3. Flutter owns progress UI and the manual re-check command only.
4. Startup probing is triggered after `EngineService.init(...)` succeeds, not hidden inside `init()`. This lets Flutter show UI first.
5. Use `engineCommand` for capability control operations plus one dedicated event channel for capability-check progress.
6. Place the manual action in `Edit > Re-check Hardware Capabilities...`.
7. Initial integration fully implements Tier 0, Tier 1, Tier 2, and Tier 4.
8. Tier 3 reason detection is implemented immediately, but v1 execution only supports these scopes:
   - `none`
   - `decode_only`
   - `encode_only`
   - `full`
9. Vendor-specific targeted re-probes stay future-ready in the API, but v1 may collapse them to `full` where targeted execution would add too much branching.

## Tier model

### Tier 0

Always run on startup after engine init:

- enumerate GPUs
- query normalized GPU driver versions
- query normalized OS version
- query FFmpeg library versions
- query FFmpeg configuration hash
- query probe schema version
- query probe implementation version
- query probe asset hash
- query encoder list hash
- query decoder list hash
- query hwdevice list hash
- load cached `hardware_caps.json`
- compare current fingerprint against cached fingerprint

If fingerprints match, use cache and show no UI.

### Tier 1

Run a full probe and show the modal progress popup when any of these change:

- cache missing
- cache JSON invalid
- probe schema version changed
- probe implementation version changed
- FFmpeg `avcodec` / `avformat` / `avutil` version changed
- FFmpeg configuration hash changed
- GPU count changed
- GPU `vendor_id` / `device_id` / `subsys_id` / `revision` changed
- GPU driver version changed
- probe asset hash changed and v1 chooses not to narrow to decode-only
- manual reset requested

### Tier 2

Run a full probe and show the same modal popup when any of these change:

- Windows major/minor/build changed
- `d3d11_device_created` changed
- dedicated VRAM changed
- adapter name changed
- adapter ordering changed

Normalize Windows version to numeric `major.minor.build` only. Do not include localized service-pack text in the fingerprint.

### Tier 3

Reason detection is stored now so the cache contract is future-proof. Initial v1 actions:

- `probe_assets_hash` changed
  - action: `decode_only`
- FFmpeg encoder list hash changed
  - action: `encode_only`
- FFmpeg decoder list hash changed
  - action: `decode_only`
- FFmpeg hwdevice list hash changed
  - action: `decode_only`
- NVIDIA / Intel / AMD driver-only row targeting
  - v1 action: `full`
- `d3d11_device_created` changed for only one adapter
  - v1 action: `full`

This keeps the comparison logic clean now while avoiding a half-finished per-vendor execution matrix in the first cut.

### Tier 4

If real runtime use fails after cached support said yes:

- mark that row stale in memory immediately
- fall back to the next backend or software path immediately
- persist the stale row back to disk
- schedule a targeted re-probe if supported
- otherwise schedule a full probe

Tier 4 does not show the blocking startup/manual popup by default. It should self-heal silently unless the fallback also fails and user-facing work is blocked.

## Phase 1 — Refactor the probe contract around fingerprints and decisions

Primary files:

- `EngineCore/include/io/media/codec_capability_probe.h`
- `EngineCore/src/io/media/codec_capability_probe.cpp`
- `EngineCore/include/gpu/dxgi_factory.h`
- `EngineCore/src/gpu/dxgi_factory.cpp`

Changes:

- Keep the current decode/encode pass logic intact.
- Split environment capture from full probing.
- Add structured fingerprint types instead of relying on only a few top-level hash fields.
- Add decision helpers that explain why a cache entry is stale.

Recommended header shape:

```cpp
enum class ProbeTier : std::uint8_t {
  None,
  FullHard,
  FullSoft,
  Targeted,
  RuntimeSelfHeal,
};

enum class ProbeScope : std::uint8_t {
  None,
  DecodeOnly,
  EncodeOnly,
  Full,
};

enum class ProbeInvalidationKind : std::uint16_t {
  CacheMissing,
  CacheJsonInvalid,
  SchemaVersionChanged,
  ProbeVersionChanged,
  FfmpegVersionChanged,
  FfmpegConfigChanged,
  DecoderListChanged,
  EncoderListChanged,
  HwdeviceListChanged,
  OsVersionChanged,
  GpuCountChanged,
  GpuIdentityChanged,
  GpuDriverChanged,
  GpuNameChanged,
  GpuOrderChanged,
  DedicatedVramChanged,
  D3d11DeviceCreationChanged,
  ProbeAssetsChanged,
  ManualResetRequested,
  RuntimeFailure,
};

struct FfmpegFingerprint {
  std::uint32_t avcodec_version = 0;
  std::uint32_t avformat_version = 0;
  std::uint32_t avutil_version = 0;
  std::uint64_t configuration_hash = 0;
  std::uint64_t decoder_list_hash = 0;
  std::uint64_t encoder_list_hash = 0;
  std::uint64_t hwdevice_list_hash = 0;
};

struct ProbeFingerprint {
  std::uint32_t schema_version = 0;
  std::uint32_t probe_version = 0;
  std::string os_name;
  std::string os_version;
  std::string cpu_arch;
  std::uint64_t probe_assets_hash = 0;
  FfmpegFingerprint ffmpeg;
  std::vector<GpuIdentity> gpus;
  std::uint64_t startup_hash = 0;
  std::uint64_t decode_hash = 0;
  std::uint64_t encode_hash = 0;
};

struct ProbeDecision {
  ProbeTier tier = ProbeTier::None;
  ProbeScope scope = ProbeScope::None;
  std::vector<ProbeInvalidationKind> reasons;
  bool show_startup_ui = false;
};
```

Recommended functions:

- `ProbeFingerprint collect_probe_fingerprint(...)`
- `ProbeDecision compare_probe_fingerprints(const ProbeFingerprint& cached, const ProbeFingerprint& current, ProbeManualRequest request)`
- `HardwareCapabilities run_full_probe(...)`
- `HardwareCapabilities run_decode_probe_only(...)`
- `HardwareCapabilities run_encode_probe_only(...)`

Specific cleanup in `codec_capability_probe.cpp`:

- `query_windows_version()` must return only `major.minor.build`.
- Stop treating `av_version_info()` as a substitute for real library versions.
- Keep `run_decode_pass(...)` and `run_encode_pass()` as the reusable execution units for targeted decode-only / encode-only work.

Specific `dxgi_factory` changes:

- Keep adapter enumeration and D3D11 creation probe where they are.
- Ensure adapter order is preserved exactly as returned by DXGI so Tier 2 can detect ordering changes.
- Keep driver version normalized as one stable fingerprint string.
- Add one conversion helper from `gpu::GpuAdapter` to `media::GpuIdentity` if it removes duplicate field mapping elsewhere.

Tests to add or update:

- probe fingerprint equality / inequality by field
- Windows version normalization
- adapter order comparison
- decision mapping from reason list to tier + scope

## Phase 2 — Add cache file ownership and tiered startup evaluation

Primary files:

- `EngineCore/src/io/media/codec_capability_probe.cpp`
- one focused sibling for cache I/O if needed, for example:
  - `EngineCore/include/io/media/hardware_capability_cache.h`
  - `EngineCore/src/io/media/hardware_capability_cache.cpp`

Do not add a big manager hierarchy. One helper module for file I/O is enough if `codec_capability_probe.cpp` would otherwise become bloated.

Responsibilities:

- load cached `hardware_caps.json`
- parse JSON
- compare cached fingerprint vs current fingerprint
- classify Tier 0/1/2/3
- write updated JSON atomically
- patch stale runtime rows back to disk

Cache path:

- use `Utilities::getPrefDir()` so the file lands under `%APPDATA%/AnimationAPP/`
- canonical file name: `hardware_caps.json`

Atomic write:

- write `hardware_caps.json.tmp`
- flush
- rename over `hardware_caps.json`

Behavior:

- startup path always performs cheap fingerprint collection
- if cache matches, use cached data immediately
- if cache is invalid or stale, do not guess; return a concrete `ProbeDecision`
- cache parse failure is Tier 1, not a silent fallback

Important contract:

- store both structured fields and derived hashes
- use hashes only as fast equality short-circuits
- use field-level comparison for reason reporting and tier selection

Tests:

- valid save/load round-trip
- corrupt JSON -> Tier 1
- missing file -> Tier 1
- encoder-list-only change -> `encode_only`
- decoder/hwdevice-only change -> `decode_only`
- soft OS/GPU changes -> Tier 2 full probe

## Phase 3 — Bridge, async orchestration, and native consumer cutover

Primary files:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/engine/engine_instance.h`
- `EngineCore/src/engine/engine_instance.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `EngineCore/src/io/media/media_export_session.cpp`
- `EngineCore/include/io/media/media_export_session.h`
- `EngineCore/src/io/media/media_decode_session.cpp`

Bridge choice:

- use `engineCommand` for control operations
- add one dedicated event channel for progress/completion

Reason:

- this is app-global async work, not a project mutation command
- it needs progress and completion events
- it returns structured state plus a cached snapshot
- repo already treats `engineCommand` as the low-frequency native command lane
- control path and event path should stay separate

Recommended bridge surface:

- `engineCommand` command: `hardwareCapsGetStatus`
  - returns cached status, last decision, whether a probe is running, and optionally the current snapshot summary
- `engineCommand` command: `hardwareCapsGetSnapshot`
  - returns the current snapshot JSON or typed payload
- `engineCommand` command: `hardwareCapsStartReprobe`
  - starts a forced re-probe with requested scope
- `engineCommand` command: `hardwareCapsClearCache`
  - deletes cache and returns status
- event channel: `engine/hardware_capability_events`
  - event kinds: `started`, `completed`, `failed`

Native execution model:

- keep probing synchronous inside EngineCore helpers
- run that synchronous work on a dedicated worker owned by `engine_plugin.cpp`
- do not run full probing on the render thread
- do not block the Flutter UI thread

This is the clean split:

- EngineCore owns logic and persistence
- plugin owns background execution and event delivery

This keeps low-frequency control traffic on the repo's existing command lane without forcing progress events through a request/response payload.

Fallback behavior:

- if startup probe fails, retain current safe behavior:
  - export falls back to software-safe capability exposure
  - decode falls back to current backend iteration order
- still surface the failure to Flutter so the user sees that capabilities are unverified

### Native consumer cutover

Do this in the same phase, not later.

#### Export

Current problem:

- native `MediaExportSession::getCapabilities()` still probes live

Plan:

- make `MediaExportSession::getCapabilities()` read cached probe results
- remove the current static `capability_snapshots()` path from capability advertisement
- keep real verification during actual export start; the cache only decides what gets advertised and preferred
- if the probe cache is unavailable or invalid, use a conservative fallback path and report that status upstream

#### Decode

Current problem:

- `MediaDecodeSession::openVideoFile()` always tries a fixed backend order

Plan:

- consult cached decode rows for the file codec
- try cached-supported backends first
- if no valid cache exists, keep the current backend order
- log whether decode used:
  - verified cache order
  - stale-cache fallback
  - legacy fallback with no cache

This consumer cutover belongs here because it is part of the native contract change. Waiting for another phase only spreads one ownership change across two patches.

## Phase 4 — Flutter controller, startup hook, popup, and top-bar action

Primary files:

- `lib/features/editor_shell/application/`
  - new `hardware_capability_controller.dart`
- `lib/features/editor_shell/domain/`
  - new `hardware_capability_state.dart`
- `lib/features/editor_shell/presentation/`
  - new `hardware_capability_window.dart`
  - one tiny startup host widget
- `lib/features/editor_shell/presentation/main_window.dart`
- `lib/features/editor_shell/domain/top_menu_models.dart`
- `lib/features/editor_shell/application/top_menu_controller.dart`
- `lib/features/export/application/composition_export_controller.dart`
- `lib/features/export/domain/composition_export_models.dart`
- `lib/features/export/domain/composition_export_state.dart`
- optional hotkey files only if a shortcut is added

Startup hook:

- do not bury this inside `ViewportPanel`
- add a tiny app-global host mounted from `MainWindow`
- it listens for `engineService.initialized == true`
- it calls `HardwareCapabilityController.ensureStartupCheckRan()`

Riverpod shape:

- use one keep-alive notifier for shared app-level state
- keep only durable app-global state there:
  - `idle/checking/ready/failed`
  - last tier
  - reason list
  - whether the popup should be visible
  - last loaded snapshot summary
- keep transient widget animation state local to the popup widget

Popup design:

- modal overlay in the `MainWindow` stack
- reuse `FloatingEditorWindow` styling so it feels like the rest of the editor
- title: `Checking Hardware Capabilities`
- body text: `Testing system capabilities...`
- body also shows concise reasons when the probe was triggered by a mismatch
- first-startup and manual re-check popups are blocking
- Tier 4 self-heal is non-blocking by default

Top bar placement:

- add `Edit > Re-check Hardware Capabilities...`
- place it directly above `Preferences...`
- reason: this is app-level diagnostic/configuration behavior, not project/file behavior and not a panel toggle

Menu behavior:

- enabled when the engine is initialized
- disabled while a check is already running
- no default hotkey in v1
- if a shortcut is later wanted, route it through the existing hotkey system instead of adding local keyboard handlers

Tests:

- controller unit tests for:
  - startup check with cache hit
  - startup check with Tier 1 mismatch
  - manual re-check
  - failed probe
- widget tests for:
  - popup appears only while checking
  - top menu item dispatches the controller action
  - unrelated top-bar widgets do not rebuild when only popup state changes

### Export UI hookup

Current problem:

- Flutter export UI still relies on hardcoded `CompositionExportCapability.defaults`

Plan:

- fetch real `EngineMediaExportCapabilities` when the export window opens
- populate export state from native capability data
- remove hardcoded defaults as the real source of truth
- keep any local defaults only as temporary placeholder values before native data arrives

This belongs in the Flutter phase because it is a UI/data-flow cleanup after the native consumer contract is already in place.

## Optional follow-up — Tier 4 runtime self-healing

This is useful, but it does not need to block the main integration.

Primary native files:

- `EngineCore/src/io/media/media_export_session.cpp`
- `EngineCore/src/io/media/media_decode_session.cpp`
- cache helper module from Phase 2

Plan:

- export:
  - if cached `supported == true` but encoder open/send/flush fails, mark that encoder row stale
  - fall back immediately to next viable encoder
  - persist the stale mark
  - schedule `encode_only` re-probe if possible, otherwise `full`
- decode:
  - if cached backend opens but produces software frames or fails during open, mark that row stale
  - fall back immediately to next backend or software decode
  - persist the stale mark
  - schedule `decode_only` or `full`

Recommended cache metadata additions per row:

- `stale`
- `last_runtime_failure`
- `last_runtime_failure_at_unix_ms`

Recommended guard:

- debounce self-heal probes per row for the life of the process so one bad backend does not retrigger full probing repeatedly during the same session

## Verification and cutover rules

Native verification:

- fingerprint diff unit tests
- cache round-trip and corruption tests
- export capability tests seeded from cached probe data
- decode backend ordering tests seeded from cached probe data
- stale-row self-heal tests

Flutter verification:

- controller tests for cache hit vs re-probe
- menu dispatch tests
- popup visibility tests
- export window test proving it consumes native capabilities instead of hardcoded defaults

Manual verification checklist:

1. Delete `%APPDATA%/AnimationAPP/hardware_caps.json`.
2. Launch app.
3. After `EngineService.init(...)`, the controller runs Tier 0 fingerprint capture.
4. Because cache is missing, modal popup appears.
5. Probe completes, popup closes, cache file is written.
6. Relaunch app with no hardware/software changes.
7. No popup appears; cache is reused.
8. Change one Tier 2 input on a test build or synthetic test seam.
9. Relaunch app; popup appears and full probe reruns.
10. Trigger manual `Edit > Re-check Hardware Capabilities...`; popup appears immediately.
11. Force an export/backend runtime failure on a row marked supported.
12. App falls back, stale row is persisted, and a self-heal re-probe is scheduled without blocking the whole shell.

## Recommended implementation order

1. Phase 1 first. Get fingerprint capture and comparison right before touching bridge/UI.
2. Phase 2 second. The cache and tier rules are the core contract.
3. Phase 3 third. Add `engineCommand` control ops, async worker orchestration, and native consumer cutover together.
4. Phase 4 fourth. Add the controller, popup, menu action, and export UI hookup.
5. Optional follow-up: Tier 4 runtime self-heal.

This order is smaller and cleaner: infrastructure first, native cutover second, Flutter hookup third, runtime healing last if needed.
