# AnimationAPP Effect Package System — Implementation Plan

Phased migration from the current 2-builtin int pipeline (`EffectType::kColorMultiply`, `kFastBlur`, `param0..param3`) to the JSON-package system in [`docs/effect_spec.md`](effect_spec.md).

The plan is deliberately sequenced so each phase lands a self-contained slice, runs existing tests, and leaves the rest of the system untouched. Legacy shapes are deleted in the same phase that their live replacement actually lands, per `AGENTS.md` cleanup bias.

## Contract Reference

All phase deliverables are contract-bound to specific sections of `docs/effect_spec.md`. The reference shorthand used below:

- **S4** Discovery / shadowing
- **S6** Color contract (linear, straight alpha)
- **S7–8** Top-level manifest fields
- **S9–12** Parameter model + `enabledWhen`
- **S13** Assets
- **S14** Scratch buffers
- **S15** Programs
- **S16–20** Operations
- **S21–22** Shader ABI + includes
- **S23** Time uniforms
- **S24** Previous-frame semantics
- **S25** Project serialization
- **S26** Missing/changed effects
- **S27** Caching
- **S28** Validation
- **S29** Diagnostics
- **S30** Runtime data structures

## Up-Front Decisions

Two contract decisions to keep explicit before Phase 1:

### 1. User shadow root path

As per spec, user effects should live under `EngineCore/assets/effects/user/<package>/`. Should be created at startup if doesn't exist.
Built-in effects similar: bundled root stays `EngineCore/assets/effects/<package>/`.
Both already covered by `windows/runner/CMakeLists.txt:57-62` `copy_directory` rule.

### 2. Color contract alignment with current engine

Current engine behavior is straight alpha. Plan against that, not against the reverted premul migration:

- **Paint-layer and composition storage = straight linear RGBA.** `layer_composite.frag` and downstream composition passes read/write straight RGBA. Compositor accumulators stay straight too.
- **Brush outputs = straight.** Brush shaders and paint writeback stay in the engine's existing straight-alpha shape. No plan step should assume a mandatory straight->premul conversion boundary.
- **Effect chain = straight**, aligned with layer compositing. `input`, `output`, `backdrop`, `mask`, `previous`, and effect scratch buffers should all obey the same straight-alpha contract unless a local intermediate explicitly documents otherwise.
- **Blend math stays straight-core.** Existing layer composite behavior and `blend_modes.glsl` assumptions already match the current storage contract; effect work should reuse that instead of introducing a parallel premul path.
- **Shared alpha helpers should be neutral, not premul-branded.** If the effect system gets a shared alpha include, it should expose straight-alpha helpers under a generic file such as `<app/alpha.glsl>`, not a helper file named around a reverted premul pipeline.

Net result: the effect system should target the engine as it exists now: straight-alpha storage and straight-alpha composition, with any temporary premultiplied math kept local to the specific shader/pass that needs it.

## Phasing

| Phase | Title | Touches | Spec |
|---|---|---|---|
| 1 | Data model + manifest parser | native only | S7–S12, S28, S30 |
| 2 | Discovery, IO roots, diagnostics, package hash | native + Dart init | S4, S13, S28, S29 |
| 3 | Shader ABI v1 + include compiler | native only | S21–S23 |
| 4 | Effect runtime + ops (replaces EffectPass) | native only | S14, S16–S20, S24, S27 |
| 5 | Adjustment layer + mask reordering + backdrop | native only | S5.2, S24 |
| 6 | Project save/load + instance persistence | native only | S25, S26 |
| 7 | Bridge ABI v2 + Dart service + Right FX panel rewrite | bridge + Flutter | S9–S12, S25, S26 |
| 8 | First bundled packages + E2E tests | native + Flutter | end-to-end |

## Legacy Deletion Gates

Legacy pieces do **not** get deleted merely because an adjacent subsystem exists. They get deleted only when the new runtime path that replaces them is present and wired.

- `color_space.glsl` / `blend_modes.glsl` / `alpha_common.glsl` / `brush_noise.glsl` / `brush_sampling.glsl`
  - Delete in **Phase 3** when the `assets/shaders/app/*` tree is in place and every in-tree shader has moved to it.
- `EffectPass`
  - Delete in **Phase 4** when `EffectExecutor` owns live effect execution.
- `EngineCore/assets/shaders/effect_color_multiply.frag`
- `EngineCore/assets/shaders/effect_fast_blur.frag`
  - Delete in **Phase 3**. Preserve source under `docs/legacy/` as re-implementation reference only. Temporary loss of the old built-in runtime path is acceptable for this repo.
- `EffectType`, `param0..param3`, old layer-effect bridge structs/methods, and Flutter `EngineEffectType.*`
  - Delete in **Phase 7** when the bridge/UI/runtime all speak package IDs + parameter maps end-to-end.
- `EngineEffectType`, `EngineLayerEffectParams`, `EngineLayerEffectSummary`, `validate_layer_effect_params`, `MakeLegacyAbiEffect`, and any helper that translates package effects back into `effectType` / `param0..param3`
  - Delete in **Phase 7** when the public bridge ABI flips to package IDs + parameter maps and `engine_get_layer_effect_stack` stops returning the 4-float summary shape.
- `Effect::parameter_slots` and any native layer-effect animation/snapshot path that still addresses parameters by `(effect_index, component_index)`
  - Deleted early during the legacy teardown after **Phase 4**. Do not reintroduce positional parameter-slot animation; later phases must continue toward `(effect_id, parameter_id)` only.
- Temporary package-list / diagnostics / positional effect-mutation bridge wrappers that were only serving the torn-down legacy Flutter FX surface
  - Deleted early during the legacy teardown after **Phase 4**. Keep the native package index/runtime, but do not preserve dead bridge/API forwarding methods unless a new package-driven UI actually needs them.
- Positional effect-instance selection by `effect_index` (`update/remove/set-enabled` ABI calls and any runtime side table keyed by `(layer_id, effect_index)`)
  - This is temporary instance-selection only, not the final parameter-addressing contract.
  - Delete in the same phase that introduces stable effect instance ids. Do not preserve positional `effect_index` selection once a real instance-id contract exists.

---

## Phase 1 — Data Model + Manifest Parser

**Goal**: native data types + JSON parser, validated, no rendering change.

**Scope boundary**: parser only. No asset loading, no shader compile, no project integration. Output is a `std::vector<EffectPackage>` indexed in memory at engine init.

### Touches

- **NEW** `EngineCore/include/project/effect_package.h` — pure data types per S30:
  - `EffectPackage` — top-level fields. Single canonical type (no separate "manifest" type). Owns ADL `to_json` / `from_json` declared in the same header, same namespace. Single source of truth for both the in-memory form and the wire JSON shape.
  - `EffectParameterGroup`, `EffectParameter` (S9–S12), `EffectEnumChoice`
  - `EffectParameterValue` (variant: `bool`, `int`, `float`, `string`, `vec2`, `vec4`, `enum-int`, `percent-float`) — canonical runtime form of a parameter value. JSON is wire format per S11; GLSL uniform type is per `type` field. `angle` encodes degrees on the wire, radians in the variant — conversion happens at the JSON↔variant boundary. `color` is `[r,g,b,a]` linear on the wire, stored as `vec4` in the variant. Single source of truth: the C++ variant.
  - `EffectAsset` (S13), `EffectScratchBuffer` (S14) — `format` field is `EffectScratchFormat` enum, not a string
  - `enum class EffectScratchFormat { Rgba8, Rgba16f, R8, R16f }` with `from_string` / `to_string` (S14)
  - `EffectProgram` (S15), `EffectOperation` (S16)
  - `EffectDiagnostic` (S29)
  - All POD/strings/enums/variants. No GL. Includes `nlohmann/json.hpp` only for the ADL `to_json` / `from_json` declarations (the dependency is already linked). Includes `<filesystem>` for path-bearing fields; all effect-system path manipulation uses `std::filesystem::path` (C++17) end-to-end, no raw `std::string` paths, no platform separators.
  - `EffectPackage::from_json(const nlohmann::json&)` parses with `std::string_view` over JSON object keys (lifetime scoped to the parse, never stored).
  - `[[nodiscard]]` on all public loaders and parsers — silent-discard is a bug.
- **NEW** `EngineCore/src/project/effect_package.cpp` — defaults, type predicates, validation helpers (pure functions over the data types).
- **NEW** `EngineCore/include/project/effect_package_loader.h` + **NEW** `EngineCore/src/project/effect_package_loader.cpp`:
  - `[[nodiscard]] std::variant<EffectPackage, std::vector<EffectDiagnostic>> load_package_from_directory(const std::filesystem::path& package_root);`
  - JSON parsing via `nlohmann::json` (already linked, see `EngineCore/CMakeLists.txt:21,222,233`)
  - Path-safety checks (S28): reject absolute paths, reject `..`, require paths under package root
  - Field validation per S28: required fields, type enums, default-value type checks, enum choice uniqueness
  - Include cycle detection (S22) via DFS on package files
  - Returns `std::variant<EffectPackage, std::vector<EffectDiagnostic>>` (C++17) — either a fully validated `EffectPackage` or the diagnostics that prevented validation per S29. Callers handle both via `std::visit` / `std::get`; no silent "got something back" path. Constructed with `std::in_place_type<T>`:
    ```cpp
    if (validation_ok) {
        return {std::in_place_type<EffectPackage>, std::move(pkg)};
    }
    return {std::in_place_type<std::vector<EffectDiagnostic>>, std::move(diagnostics)};
    ```
- **NEW** `EngineCore/tests/effect_package_test.cpp` (non-GL, joins `engine_core_tests`):
  - `LoadValidGrungeSucceeds` — feed a fixture directory under `EngineCore/tests/test_assets/`
  - `LoadMissingManifestFails`
  - `LoadBadSchemaVersionFails`
  - `LoadDuplicateParameterIdFails`
  - `LoadPathEscapeFails` (S28)
  - `LoadIncludeCycleFails` (S22)
  - `LoadMissingShaderFileFails`
  - `LoadEnumDefaultMismatchFails`
  - `LoadUnknownParamRefFails` (S19 settings `$paramId` resolution)
  - `LoadUnknownAssetRefFails`
  - `LoadUnknownScratchRefFails`
  - `LoadUnknownOperationRefFails`
  - `LoadUniformNameCollisionFails`
  - Test fixture: a tiny `EngineCore/tests/test_assets/effect_packages/valid_minimal/` and `…/valid_grunge/` directory tree with `effect.json` and `shaders/main.frag`.

### Out of scope (deferred)

- Reading package assets from disk (`shaders/`, `include/`, `assets/`). Phase 1 only validates that the *paths* exist; the binary content is loaded by Phase 3.
- Engine asset root integration. Phase 2 owns.
- Engine ABI. No new ABI function in this phase.
- The legacy `Effect` / `EffectStack` / `EffectType` types are **untouched**. `Layer::effect_stack` still holds `Effect` records. Old `kColorMultiply` / `kFastBlur` rendering still runs.

### Success criteria

- `engine_core_tests` passes.
- One full parse of a minimal example package produces a `EffectPackage` with no diagnostics.
- Path escape, cycle, dup-ID, missing-field, and bad-schema cases all surface as `EffectDiagnostic` with the required 5 fields (S29).

---

## Phase 2 — Discovery, IO Roots, Diagnostics, Package Hash

**Goal**: bundled + user shadow index, diagnostics surface, `lastKnownPackageHash` (S25).

### Touches

- **NO new hashing file.** Reuse `EngineCore/include/common/numeric_utils.h` FNV-1a 64-bit helpers:
  - `hash_bytes(data, size, seed)` for raw file content
  - `hash_string(string_view, seed)` for relative paths
  - `hash_combine` / `hash_combine_string` to fold per-file hashes into one package digest
  - Result encoded as a 16-char lowercase hex string for `lastKnownPackageHash`
  - Non-cryptographic is fine here: package hash is a content fingerprint for cache invalidation, not a security token. Collision risk is negligible for the small N of files per package.
- **NEW** `EngineCore/src/project/effect_package_index.{h,cpp}`:
  - Owns `std::vector<EffectPackage> m_packages` + `std::vector<EffectDiagnostic> m_diagnostics`
  - `void rebuild(const std::filesystem::path& bundled_root, const std::filesystem::path& user_root)` — S4 order
  - `[[nodiscard]] const EffectPackage* find_by_id(std::string_view id) const` — returns `nullptr` if not present. `std::string_view` lookup key, no allocation.
  - C++ wrapper for `engine_get_effect_package_list` returns `std::optional<std::string>` — `std::nullopt` = "engine not initialized or no index built", non-empty = JSON payload (possibly `[]`). The C ABI writes to caller-supplied buffer; `std::optional` distinguishes "no JSON" from "empty JSON list" at the C++ layer.
  - Computes per-package `lastKnownPackageHash` (S25) from sorted-concat of `effect.json` + every `shaders/*` + every `include/*` (relative-path length-prefixed via `hash_combine_string` + file-content via `hash_bytes`). **`assets/*` (thumbnails, textures) are NOT hashed** — they don't affect shader cache and hashing them would force unnecessary cache invalidation on thumbnail edits.
  - Skip invalid user packages, keep bundled one (S4 step 4)
  - Thread-affine: rebuilt only on engine init, then read-only
- **MODIFY** `EngineCore/include/engine_api.h`:
  - `EngineInitParams`: add `const char* user_effects_path` (nullable) — the root dir for user-writable effect packages
  - New ABI: `engine_get_effect_package_list(EngineHandle, char* out_json, uint32_t json_capacity)` returning a JSON array of `{id, version, name, category, thumbnailRef}` for the bundled+shadowed set. JSON, not struct, because the list shape is editorial and will grow.
  - New ABI: `engine_get_effect_diagnostics(EngineHandle, char* out_json, uint32_t json_capacity)` returning `[{packagePath, effectId, category, fieldPath, message}, ...]` per S29.
- **MODIFY** `EngineCore/src/engine_api.cpp`:
  - New thin wrappers + version bump on the existing engine-handle version if needed; otherwise additive.
  - `engine_create` forwards `params->user_effects_path` to `EngineInstance::initEngine`.
- **MODIFY** `EngineCore/src/engine/engine_instance.cpp`:
  - `initEngine` stores `m_user_effects_path`
  - On first frame (or eagerly in `initEngine`), `EffectPackageIndex::rebuild(getAssetsBasePath() + "/effects", m_user_effects_path)`
  - Stores the index on the instance. **No `Utilities` static for the user effects root** — `EngineInstance` owns it; `EffectPackageIndex::rebuild` takes it as a parameter.
- **MODIFY** `EngineCore/CMakeLists.txt`: add the new `effect_package_index.cpp` to `target_sources`. No link change (numeric_utils.h is header-only, already on the include path).
- **MODIFY** `windows/runner/engine_plugin.cpp`:
  - `Init(...)` reads optional `userEffectsPath` from method args, passes to `engine_create`.
- **MODIFY** `lib/shared/engine/engine_service.dart`:
  - The init payload gains `'userEffectsPath': '<path>'` (the `effects/user/` directory inside the engine assets root, e.g. `<exeDir>/assets/effects/user/`).
  - Add `Future<List<EngineEffectPackageInfo>> getEffectPackageList()` calling the new lifecycle method.
  - Add `Future<List<EngineEffectDiagnostic>> getEffectDiagnostics()`.
- **NEW** `lib/shared/engine/engine_effect_package.dart`:
  - `EngineEffectPackageInfo` (id, version, name, category, tags, thumbnailRef, boundsExpansionPx, timeDependent, parameterGroupCount, programCount, operationCount)
  - `EngineEffectDiagnostic` (packagePath, effectId, category, fieldPath, message)
  - Factories from method-channel maps
- **NEW** `test/shared/engine/engine_effect_package_test.dart`:
  - JSON round-trip
  - `fromMethodChannelMap` rejects bad shapes
- **MODIFY** `EngineCore/tests/effect_package_index_test.cpp` (NEW, joins `engine_core_tests`):
  - `BundledOnly` — empty user root → only bundled
  - `UserShadowsBundled` — user dir contains a package with the same `id`; user version wins
  - `UserValidationFailureKeepsBundled` — user package fails validation; bundled remains; diagnostic recorded
  - `PackageHashStable` — same content, hash identical
  - `PackageHashChangesOnEdit` — modify one shader byte, hash changes
  - `EmptyDirsIgnored`

### Out of scope

- Loading any shader or asset content. Phase 2 reads `effect.json` and computes file hashes only.
- The index is reachable from native but not yet plumbed to any UI surface.

### Success criteria

- `engine_core_tests` + Flutter `test/shared/engine` pass.
- `engine_get_effect_package_list` returns the bundled list at runtime.
- Editing a bundled shader byte changes the hash; a user package with the same `id` overrides a bundled one; an invalid user package does not.

---

## Phase 3 — Shader ABI v1 + Include Compiler

**Goal**: GLSL v1 prelude, package-local includes, cycle/path-safety, time uniforms.

### Touches

- **MODIFY** `EngineCore/assets/shaders/`:
  - Move (rename) existing libs into a new sub-tree. The `<app/...>` includes are a new sub-directory of `assets/shaders/`:
    - `assets/shaders/app/common.glsl` — canonical owner of `app_uv`, `app_outColor`, `app_texelSize`, `app_resolution`, helper macros. No parallel injected fallback copy of those symbols.
    - `assets/shaders/app/color.glsl` — moves existing `color_space.glsl` srgb/linear helpers verbatim
    - `assets/shaders/app/blend_modes.glsl` — moves existing `blend_modes.glsl` verbatim
    - `assets/shaders/app/noise.glsl` — moves existing `brush_noise.glsl` verbatim
    - `assets/shaders/app/sampling.glsl` — moves existing `brush_sampling.glsl` verbatim
    - `assets/shaders/app/alpha.glsl` (new) — shared straight-alpha helpers and any explicitly local conversion helpers
    - `assets/shaders/app/masks.glsl` (new, may be empty stub for V1)
    - `assets/shaders/app/geometry.glsl` (new, may be empty stub for V1)
  - **DELETE** the now-redundant top-level `color_space.glsl` / `blend_modes.glsl` / `alpha_common.glsl` / `brush_noise.glsl` / `brush_sampling.glsl` files. The new `app/...` files own the symbols. No re-export indirection — files are physically moved.
  - **MODIFY** `layer_composite.frag` + `layer_mask_apply.frag` + `source_over.frag` to `#include <app/...>` instead of the old names.
- **NEW** `EngineCore/src/gpu/effect_shader_compiler.{h,cpp}`:
  - `compile_source(package_root, source_path, time_dependent) -> CompiledEffectProgram`
  - Wraps `Shader::compileShader` with package-specific preprocessing:
    1. Resolve `#include <app/...>` from `assets/shaders/app/` (engine root)
    2. Resolve `#include "include/..."` from package root with path-safety (S22) and cycle detection (DFS include-graph)
    3. Strip `#version` from package sources (S15)
    4. Inject engine prelude: time uniform block (gated on `timeDependent`), parameter uniforms, sampler `u_<key>` declarations, and the `app_main()` wrapper. **Do not silently inject `app/common.glsl` symbols in parallel**; package shaders that use `app_uv` / `app_outColor` / `app_texelSize` / `app_resolution` must include `<app/common.glsl>`.
    5. Wrap `app_main()` in a real `main()` that writes `gl_FragColor = app_outColor` (or `app_outColor` → location 0 for GL 330)
  - Preserves `#line` directives through includes for diagnostics (S29)
  - Returns shader source + line-offset map for error reporting
- **MODIFY** `EngineCore/src/gpu/shader.cpp`:
  - `Shader::expandIncludes` is **not** modified. Package includes go through `effect_shader_compiler`; legacy engine includes for `layer_composite.frag` etc. continue to use the existing path-based resolution.
- **NEW** `EngineCore/tests/effect_shader_compiler_test.cpp` (joins `engine_gl_low_level_tests` since it needs a GL context to compile):
  - `InjectsAppMainWrapper`
  - `InjectsTimeUniformsOnlyWhenTimeDependent`
  - `RejectsTimeUniformReferenceWhenNotTimeDependent` (S23)
  - `InjectsUniformPerSampleKey` (S18: `source` → `u_source`)
  - `DetectsIncludeCycle` (S22)
  - `RejectsPathEscape` (S22)
  - `RejectsVersionDirective` (S15)
  - `PreservesLineNumbers` (S29)
- **DELETE NOW**: `EngineCore/assets/shaders/effect_color_multiply.frag` and `effect_fast_blur.frag`.
  - Copy their source to `docs/legacy/effect_color_multiply.frag` and `docs/legacy/effect_fast_blur.frag`.
  - Treat those legacy files as rewrite targets for later package work, not live runtime assets.
  - Temporary runtime gap is acceptable here: old built-in effect rendering may fail until the new package/executor path lands.

### Out of scope

- Effect runtime dispatch. Phase 4.
- `EffectPass` still exists structurally for now, but its old asset-backed shader path is intentionally gone. Do not preserve that path with shims or replacement wrappers.
- The compiler only produces `CompiledEffectProgram` (GL handle + uniform-location table). It does not yet bind any effect.

### Success criteria

- A package fragment with `#include <app/common.glsl>` and `void app_main() { app_outColor = texture(u_source, app_uv); }` compiles and runs.
- Time-uniform absence is enforced (S23).
- A package with `#version 330` in source is rejected.
- A package with `#include "../../../etc/passwd"` is rejected.

---

## Phase 4 — Effect Runtime + Ops (replaces EffectPass)

**Goal**: generic `EffectPackage` runtime that drives the shader-op and builtin-blur ops per S16–S20, S24, S27. The hardcoded `EffectPass` is deleted.

### Touches

- **NEW** `EngineCore/include/effects/effect_package_runtime.h` + `src/effects/effect_package_runtime.cpp`:
  - Owns one `CompiledEffectProgram` per program-id in the package (Phase 3 output, cached by package id + source hash)
  - `CompiledProgram* program_handle(std::string_view program_id)` — `std::string_view` lookup key, no allocation. Returns `nullptr` if program id not declared.
  - `ensure_assets_loaded(const std::filesystem::path& package_root, const EffectPackage&)` — loads `assets[].file` into GL textures, applies `colorSpace` decode (S6), `wrap`/`filter`/`mipmaps` (S13)
  - `ensure_scratch_allocated(int width, int height, const std::vector<EffectScratchBuffer>&, std::unordered_map<scratch_id, Framebuffer>&)` (S14)
  - `release()` and `recreate()` follow existing GL context-loss pattern (see `Shader::recreate`)
- **NEW** `EngineCore/include/effects/effect_instance_state.h` + `src/effects/effect_instance_state.cpp`:
  - Per-`LoadedEffectInstance` CPU state:
    - `std::string effect_id, version`
    - `std::optional<std::string> package_hash` (S25) — `std::nullopt` = effect missing from index (S26 pass-through path); `has_value()` answers "did the loaded effect have a known package at last render?"
    - `std::unordered_map<parameter_id, EffectParameterValue>` (S9–S12)
    - `std::unordered_map<scratch_id, Framebuffer>` (S14)
    - `std::optional<Framebuffer> previous_frame_texture` (S24) — `std::nullopt` = first frame / seek / cache miss; executor substitutes transparent black fallback
    - `bool first_frame = true`
  - Bind/unbind helpers that produce a `FrameBinding` table for the executor (sample-key → texture-id + transform)
  - `fallback_image_for(reference)` per S18 fallbacks (mask→white, backdrop/previous→transparent black)
- **NEW** `EngineCore/include/effects/effect_executor.h` + `src/effects/effect_executor.cpp`:
  - `execute(const EffectPackage&, EffectInstanceState&, const EffectOperation&, const FrameBindingTable&, ...)` — runs one operation
  - Two operations in V1 (the `op` discriminator on `EffectOperation`, single source of truth in a `constexpr` set):
    - `EffectOperation::op == kEffectOpShader` (S18) — binds program, binds samplers, sets per-sample-key `u_<key>` uniforms + per-sampler transforms, sets parameter uniforms (S11 type mapping), draws `FullscreenTriangle` to target FBO
    - `EffectOperation::op == kEffectOpBuiltinGaussianBlur` (S19) — uses the existing 2-pass separable approach but driven by the package's own scratch buffer and the `radius` setting (which can be a literal or `$paramId`, resolved by `EffectOperation::resolve_settings(const EffectInstanceState&)` before dispatch)
  - Op names live in `EngineCore/include/effects/effect_ops.h` as `inline constexpr std::string_view kEffectOpShader = "shader";` and `kEffectOpBuiltinGaussianBlur = "builtin.gaussianBlur";` plus an `inline constexpr std::array kValidEffectOps = {kEffectOpShader, kEffectOpBuiltinGaussianBlur};`. The loader validates `op` against `kValidEffectOps`; the executor's switch keys off the same constants; tests iterate `kValidEffectOps` to assert coverage (no op dispatched, no op in the manifest, no orphan in the switch).
  - Time uniform injection per S23 happens at the executor when constructing the per-frame `FrameBindingTable`
- **MODIFY** `EngineCore/include/rendering/passes/effect_pass.h` + `src/rendering/passes/effect_pass.cpp`:
  - **DELETE** the file. The two methods (`applyColorMultiply`, `applyFastBlur`), the two shader fields, and the entire `EffectPass` class go away.
- **MODIFY** `EngineCore/include/rendering/composition/layer_post_processor.h` + `src/rendering/composition/layer_post_processor.cpp`:
  - Replace `m_effect_pass` member with `m_effect_executor` + `m_runtimes` (an `unordered_map<std::string, std::unique_ptr<EffectPackageRuntime>>`, lazy-allocate on first use). Hot-path lookup uses `if (init; cond)`:
    ```cpp
    if (auto it = m_runtimes.find(effect_id); it != m_runtimes.end()) {
        return it->second.get();
    }
    return m_runtimes
        .emplace(effect_id, std::make_unique<EffectPackageRuntime>(...))
        .first->second.get();
    ```
  - Replace `m_effect_output` / `m_effect_scratch` with a per-instance scratch FBO table
  - `executeEffectChain` (lines 402–484 of current cpp) is rewritten:
    - Resolve `Layer::effect_stack` instances to `EffectInstanceState` lookups (temporarily kept in a side table on the post-processor, keyed by `(layer_id, effect_index)`, rebuilt when `mark_layer_effect_stack_changed` fires; this positional key is explicitly temporary and must be deleted when stable effect instance ids land)
    - For each effect: ensure runtime + instance state, then walk `implementation.operations` in order, calling `m_effect_executor->execute(...)` with the right sample bindings
    - Apply `boundsExpansionPx` (S27) by inflating the working FBO allocation and the dirty-rect hint
    - Apply `timeDependent` (S23) by reading `app_timeSeconds`/`app_frameIndex`/`app_frameRate` from the composition timeline and exposing them
    - Apply `previous` semantics (S24) by binding the prior frame's `EffectInstanceState::m_previous_frame_texture` or a transparent-black fallback
  - `ensureEffectChainTargets` (lines 379–387) becomes a per-effect-scratch allocator using `make_effect_scratch_desc` (S14 format/scale)
- **MODIFY** `EngineCore/include/rendering/render_target_desc.h`:
  - Add `make_effect_scratch_desc(int w, int h, EffectScratchFormat)` covering `rgba8`, `rgba16f`, `r8`, `r16f` (S14). Sibling of existing `make_*_desc` functions in the same header.
- **MODIFY** `EngineCore/src/rendering/renderer.cpp`:
  - Stop constructing `EffectPass`. Construct `EffectExecutor` and pass to `CompositionRenderer`.
- **MODIFY** `EngineCore/src/rendering/composition/composition_renderer.cpp`:
  - Constructor signature change: takes `EffectExecutor*` instead of `EffectPass*`.
- **DELETE** at end of phase:
  - `EngineCore/include/rendering/passes/effect_pass.h` and its `.cpp`
- **REPLACE** at end of phase: `EngineCore/include/project/effect.h` and its `.cpp`. The `Effect` struct becomes a thin alias-free zone — it now stores `std::string effect_id, version, package_hash, std::map<parameter_id, EffectParameterValue>`. The old `EffectType` enum and 4-float `param0..param3` are gone. `EffectStack` keeps the `revision` counter and `add/remove/set_enabled/set_params/has_enabled_effects` API but `set_params` now takes a `(param_id, value)` map.
- **MODIFY** `EngineCore/src/project/renderer_project_session_project.cpp`:
  - `addLayerEffect/updateLayerEffect/removeLayerEffect/setLayerEffectEnabled` get new payload shapes. The legacy 4-float `set_params` is removed in this same phase — the only `set_params` left takes a `(param_id, value)` map; it still calls `mark_layer_effect_stack_changed` to bump `composition.render_revision`.
- **MODIFY** `EngineCore/src/project/project_document.cpp`:
  - `evaluate_layer_effects` (line 665 of current cpp) now returns resolved `EffectInstanceState`-shaped values keyed by parameter id, not 4-float slots.
- **MODIFY** `EngineCore/src/rendering/composition/frame_cache_key_builders.cpp`:
  - Cache key includes `effect_id`, `effect_version`, `package_hash`, `time_dependent` flag, `previous_sampled` flag per S27.
- **MODIFY** `EngineCore/include/project/layer.h`:
  - `EvaluatedEffectsCacheKey` (lines 1357–1370) extended with `package_hash` and `time_dependent` so the per-layer `evaluate_layer_effects_cached` invalidates when the package changes or the effect becomes time-dependent.
- **MODIFY** `EngineCore/include/project/layer.h`:
  - `evaluate_layer_effects` (lines 1225–1278) signature change: writes into `std::map<parameter_id, EffectParameterValue>`, not `param0..3` slots.
  - `AnimationChannel` for `PropertyDomain::LayerEffectParameter` now addresses `(effect_id, parameter_id)` not `(effect_index, component_index)`.
- **MODIFY** `EngineCore/src/rendering/renderer_project_session_brush_history.cpp` and anywhere else that calls `addLayerEffect` with the old shape.
- **NEW** `EngineCore/tests/effect_executor_test.cpp` (joins `engine_render_contract_tests`):
  - `ShaderOpBindsSamplesAndParameters`
  - `BuiltinBlurRoundTripsThroughScratch`
  - `MissingMaskFallbackIsWhite`
  - `MissingBackdropFallbackIsTransparentBlack`
  - `PreviousFrameFallbackFirstFrame`
  - `TimeUniformsInjectedWhenTimeDependent`
  - `TimeUniformsAbsentWhenNotTimeDependent`
  - `BoundsExpansionInflatesDirtyRect`
- **MODIFY** `EngineCore/tests/effect_pass_test.cpp`:
  - **DELETE** the file. The pass no longer exists; the new tests in `effect_executor_test.cpp` are the new contract.
- **MODIFY** `EngineCore/tests/effect_stack_test.cpp`:
  - Update assertions to the new `Effect` shape (no `param0..3`).

### Out of scope

- Adjustment-layer semantic. Phase 5.
- Backdrop capture. Phase 5.
- Mask reordering. Phase 5.
- Project save/load of new shape. Phase 6.
- New bridge ABI. Phase 7.

### Success criteria

- A layer with an `Effect` of `effect_id="app.effects.invert"`, `version="1.0.0"`, and parameter map renders through the new executor.
- The frame cache key changes when the package hash changes.
- `EffectPass` is deleted; the old `effect_*.frag` files were already removed in Phase 3 and remain only under `docs/legacy/` as historical rewrite references.
- `engine_core_tests` + `engine_render_contract_tests` + `engine_gl_low_level_tests` pass.

---

## Phase 5 — Adjustment Layer + Mask Reordering + Backdrop

**Goal**: spec S5.2 semantics — effects can sample `mask` (pre-effect mask bake) and `backdrop` (compositor `current_target` snapshot before this layer).

### Touches

- **MODIFY** `EngineCore/include/project/layer.h`:
  - `LayerKind` enum: add `Adjustment = 4`
  - No new `is_adjustment` bool — `kind == Adjustment` is the only source of truth. Helper `is_adjustment_layer(const Layer&) { return layer.kind == LayerKind::Adjustment; }` if call sites want a named predicate.
  - `is_supported_layer_kind` and `is_renderable_layer` extended
- **MODIFY** `EngineCore/src/rendering/composition/layer_post_processor.cpp`:
  - `process()` (lines 119–154): for adjustment layers, the order is `executeBackdropCaptureStage` (new) → `executeMaskStage` (existing, runs **before** effects) → `executeEffectStage` (existing). For non-adjustment layers, mask stays after effects (existing behavior).
  - `std::optional<Framebuffer> executeBackdropCaptureStage()` — returns `std::nullopt` for non-adjustment layers (no capture); returns the snapshot FBO for adjustment layers. `std::optional` makes the absent state explicit and avoids a sentinel `Framebuffer{}`.
  - `executeBackdropCaptureStage` snapshots the current compositor accumulator into a temporary FBO and threads it into the effect executor's `FrameBindingTable` as `backdrop`.
  - The mask stage's coverage FBO is exposed to the effect executor as `mask` in the same `FrameBindingTable`.
- **MODIFY** `EngineCore/src/rendering/composition/composition_renderer.cpp`:
  - Layer-kind switch (lines 542–602): add `LayerKind::Adjustment` branch between `Composition` and `Audio`. New branch:
    - Captures `composite_session.current_target` (snapshot) as the backdrop FBO
    - Calls `m_layer_post_processor.process(...)` with the adjustment-layer request, populating `backdrop` and `mask` inputs
    - Composites the resulting output as a regular layer (overwrite on the accumulator since adjustment is a replace semantic per S5.2)
- **MODIFY** `EngineCore/include/rendering/composition/layer_composite_pass.h` + `src/rendering/composition/layer_composite_pass.cpp`:
  - No new blend mode; adjustment layers composite with `BlendMode::Normal` and full opacity (overwrite).
- **MODIFY** `EngineCore/src/project/renderer_project_session_project.cpp`:
  - `addLayer` accepts `kind = Adjustment`
  - Timeline / UI hooks may need to be aware (handled in Phase 7)
- **NEW** `EngineCore/tests/adjustment_layer_test.cpp` (joins `engine_render_contract_tests`):
  - `AdjustmentLayerCapturesBackdrop`
  - `EffectOnAdjustmentLayerSeesCapturedBackdrop`
  - `MaskOnAdjustmentLayerIsSampledByEffect`
  - `AdjustmentLayerReplacesAccumulator`

### Out of scope

- New `LayerKind` UI in Flutter timeline. Phase 7.
- New project save/load. Phase 6.

### Success criteria

- An adjustment layer with a test-only effect (a placeholder effect in `EngineCore/tests/test_assets/effect_packages/`) inverts the captured backdrop. The shipped `app.effects.invert` is not available until Phase 8; this test does not depend on it.
- An effect on a non-adjustment layer still does **not** see the backdrop (it gets transparent black fallback per S18).
- A non-adjustment layer's effect can sample the layer's own mask as a new `u_mask` input.

---

## Phase 6 — Binary Project Save/Load + Effect Instance Persistence

**Goal**: S25 / S26 contract on disk through the engine's existing binary project archive. Projects survive effect-version changes and missing packages without introducing a parallel JSON save format.

### Touches

- **MODIFY** `EngineCore/include/project/effect.h`:
  - Extend the serialized `Effect` record itself with the persisted package-driven fields required by S25:
    - `effectId`
    - `effectVersion`
    - `lastKnownPackageHash`
    - `enabled`
    - `parameters`
  - Keep this as the single durable project-state owner for layer effect instances. Do not add a duplicate "saved effect DTO" beside the live model unless a real boundary requires it.
  - Per S26: preserve unknown parameter values verbatim in the serialized parameter map; do not strip fields the engine doesn't recognize.
- **MODIFY** `EngineCore/include/project/layer.h`:
  - Ensure `Layer::effect_stack` binary serialization writes and reads the new package-driven `Effect` shape directly via the existing `zpp::serializer` archive path.
- **MODIFY** `EngineCore/src/io/project/project_io.cpp`:
  - Persist the new `Effect` shape inside the existing binary project archive written by `save_project_to_file(...)` / read by `load_project_from_file(...)`.
  - Do not describe or add a project-level JSON object here; the canonical project format remains the native binary archive.
- **MODIFY** `EngineCore/src/io/project/project_runtime_payload_io.cpp`:
  - Keep runtime-only effect data out of the durable project archive. Texture cache keys, resolved shader programs, scratch allocation state, and other render-time artifacts stay in runtime payload IO only if they truly need persistence across a live session.
- **MODIFY** `EngineCore/src/project/renderer_project_session_io_payloads.cpp`:
  - On load, restore saved effect instances from the binary archive into the live layer model, then let the runtime lazily materialize textures / scratch / compiled programs on first render.
  - Unknown `effectId` keeps the raw `Effect` record and renders as pass-through (S26: `output = input`).
- **MODIFY** `EngineCore/src/project/project_document.cpp`:
  - The snapshot/apply path merges loaded effect instances with the currently available package set, applies defaults for newly introduced parameters, and keeps unknown saved parameters intact.
- **NEW** `EngineCore/tests/project_io_effects_test.cpp` (joins `engine_core_tests`):
  - `SaveLoadRoundTripPreservesEffects`
  - `LoadMissingEffectPackageKeepsRawInstance`
  - `LoadNewerEffectVersionAppliesDefaultsForNewParams`
  - `LoadOlderEffectVersionPreservesUnknownParams`

### Out of scope

- The bridge surface for save/load (`EngineService.save/load`) is unchanged. This phase only changes the binary project/archive contents, not the Flutter-facing method names.

### Success criteria

- Save + load round-trips a binary project file with `app.effects.invert` effects.
- Renaming a bundled package's directory while keeping its `id` does not break the loaded project (effects still apply).
- Removing a bundled package renders pass-through and keeps the raw serialized instance data.

---

## Phase 7 — Bridge ABI v2 + Dart Service + Right FX Panel Rewrite

**Goal**: surface the package system to Flutter. Delete the old int-bridge.

### Touches

- **MODIFY** `EngineCore/include/engine_api.h`:
  - New struct `EngineAddLayerEffectParams` carrying `composition_id, layer_id, package_id, version, parameters_map` (JSON-encoded parameter map)
  - New struct `EngineUpdateLayerEffectParams` carrying `composition_id, layer_id, effect_index, parameters_map`
  - No `EngineEffectPackageSummary` struct in the C ABI — the public surface for package lists is JSON-only via `engine_get_effect_package_list`. If an internal typed summary is ever needed, it belongs in a non-ABI header (e.g. `EngineCore/include/effects/effect_package_summary.h`), not the C ABI.
  - New functions (no `_v2` suffix — old int shape is deleted in this phase, so the canonical name carries the new shape):
    - `engine_add_layer_effect` (replaces int+4-float variant)
    - `engine_update_layer_effect` (replaces int+4-float variant)
    - `engine_remove_layer_effect` (shape unchanged, no rename needed)
    - `engine_set_layer_effect_enabled` (shape unchanged, no rename needed)
    - `engine_get_layer_effect_stack` returning JSON parameter maps per effect (replaces the 4-float-summary variant)
    - `engine_get_effect_package_list` (added in Phase 2, threaded here)
    - `engine_get_effect_diagnostics` (added in Phase 2)
  - **DELETE** `EngineEffectType`, `EngineLayerEffectParams`, `EngineLayerEffectSummary`, their `*_defaults_v1()` helpers, and any validation path that exists only for the int + 4-float ABI.
- **MODIFY** `EngineCore/src/engine_api.cpp`:
  - New thin wrappers + validation. JSON parsing of the parameter map.
  - **DELETE** `MakeLegacyAbiEffect` and any old-shape effect translation branch.
- **MODIFY** `EngineCore/src/engine/engine_instance.cpp`:
  - `add_layer_effect` resolves `package_id` against the `EffectPackageIndex`, instantiates an `EffectInstanceState`, pushes it onto the `Layer::effect_stack`.
  - `update_layer_effect` updates parameter values on the existing instance.
- **MODIFY** `EngineCore/src/engine/engine_command_handler.cpp`:
  - If effect-parameter keyframing returns, it must land directly as `(effect_id, parameter_id)`. The old `PropertyDomain::LayerEffectParameter` path was deleted during the early legacy teardown and must not be restored.
- **MODIFY** `EngineCore/include/project/effect.h`, `EngineCore/include/project/layer.h`, `EngineCore/src/project/project_document.cpp`, `EngineCore/src/project/renderer_project_session_project.cpp`, and `EngineCore/src/project/renderer_project_session_snapshot.cpp`:
  - `Effect::parameter_slots` and all native `(effect_index, component_index)` effect-parameter addressing were already deleted during the early legacy teardown.
  - Do not add any new snapshot/helper path that translates package effects back into legacy `effectType` / `param0..param3` summaries.
- **MODIFY** `windows/runner/engine_plugin.cpp`:
  - Add 2 new method-channel methods: `addLayerEffect`, `updateLayerEffect` (the new shape). `getEffectPackageList` and `getEffectDiagnostics` were added in Phase 2.
  - **DELETE** the old `addLayerEffect` and `updateLayerEffect` parser branches (int + 4-float variants) — `AGENTS.md` cleanup bias. The legacy `removeLayerEffect` and `setLayerEffectEnabled` parser branches keep their existing shape (they don't carry effect data, no rename needed).
- **BOUNDARY NOTE**:
  - `effect_index` is still used here only as temporary positional instance selection for mutate/remove/enable flows.
  - When a stable effect instance-id contract lands, delete `effect_index` from the bridge/API in that same phase rather than keeping both paths.
- **MODIFY** `lib/shared/engine/engine_service.dart`:
  - **DELETE** `addLayerEffect` and `updateLayerEffect` (int + 4-float variants).
  - **ADD** `addLayerEffect(String packageId, String? version, Map<String, dynamic> parameters, {bool enabled = true})` returning the new `effectIndex`.
  - **ADD** `updateLayerEffect(int compositionId, int layerId, int effectIndex, Map<String, dynamic> parameters)`.
  - **ADD** `getEffectPackageList()` and `getEffectDiagnostics()`.
- **MODIFY** `lib/shared/engine/engine_layer_effect_snapshot.dart`:
  - `EngineLayerEffectSnapshot` now carries `effectId: String`, `effectVersion: String`, `packageHash: String?`, `parameters: Map<String, dynamic>` instead of `effectType: int, param0..3`.
- **REWRITE** `lib/features/right_panel/presentation/right_fx_panel.dart`:
  - Header no longer hard-codes `_kFastBlurParameters`. Reads `EffectPackage` from the registry, builds parameter rows from the manifest.
  - New `EffectsBrowser` widget at the top of the panel: list of `EngineEffectPackageInfo` with category, search by tag/description, "Add" button that calls `addLayerEffect`. Lives in `lib/features/right_panel/presentation/effects_browser.dart` (sibling of `right_fx_panel.dart`).
  - Parameter rows are dispatched by `type`:
    - `float` → `DragInputField` + slider
    - `int` → `DragInputField` (no slider)
    - `bool` → `EditorSwitch`
    - `enum` → shadcn `Select` with `choices[].label`
    - `color` → color swatch button that opens a shadcn `ColorPicker` popover (canonical color-picker pattern; not `EyeDropperButton`, which is for canvas-pick, not field-edit)
    - `vec2` → two `DragInputField` rows
    - `angle` → `DragInputField` with degrees label, server converts to radians
    - `percent` → `DragInputField` with percent display
  - `enabledWhen` support: read the S12 condition tree, evaluate against the live parameter map, disable/hide rows accordingly
  - Per-row `reset-to-default` button per S10
  - Effect thumbnail/icon: render the package's declared `thumbnail` path (resolved relative to the package root, not a hard-coded relative path) — static `Image` widget reading from the engine assets root
  - Effect-parameter keyframe buttons are **not restored in Phase 7**. The old `(effect_index, component_index)` animation backend was deleted during legacy teardown; do not add a fake UI button or compatibility shim. When effect-parameter animation returns, it must land with a real `(effect_id, parameter_id)` contract and add the keyframe affordance in that same phase.
- **DELETE** `lib/shared/engine/engine_layer_effect_snapshot.dart`'s `parameterValue(int parameterIndex)` helper.
- **MODIFY** `lib/features/right_panel/application/...` (any controller that touches effects): update to the new payload.
- **MODIFY** `test/features/right_panel/presentation/right_fx_panel_widget_test.dart`:
  - Rewrite against manifest-driven parameters.
  - Add test: add `app.effects.invert` (mocked), see parameter row "Amount" appear.
  - Add test: `enabledWhen` hides a row.
  - Add test: enum dropdown works.
- **MODIFY** `test/shared/engine/engine_service_test.dart`:
  - New `addLayerEffect` / `updateLayerEffect` payload shape tests.
- **MODIFY** `EngineCore/tests/bridge_serialization_test.cpp`:
  - JSON parameter map round-trip.

### Out of scope

- Bundled packages still missing — Phase 8.

### Success criteria

- Flutter can list all bundled effects, add one to a layer, see manifest-driven parameters in the inspector, edit a parameter and see the render change, save and reload the project with the effect intact.
- All references to `effectType: int`, `param0..param3`, `EngineEffectType.colorMultiply/fastBlur` are gone from Flutter.
- Native code no longer contains `EngineEffectType`, `EngineLayerEffectParams`, `EngineLayerEffectSummary`, `MakeLegacyAbiEffect`, `legacy_effect_type_from_id`, `legacy_effect_slot_value`, or `Effect::parameter_slots`.
- The only remaining layer-effect parameter addressing path is `(effect_id, parameter_id)`; no `(effect_index, component_index)` fallback remains for effects.

---

## Phase 8 — First Bundled Packages + E2E Tests

**Goal**: ship a real V1 package and an end-to-end regression.

### Touches

- **NEW** `EngineCore/assets/effects/app.effects.color_multiply/`:
  - package replacement for the legacy color-multiply built-in
  - `effect.json`
  - `shaders/main.frag`
  - `assets/thumb.webp`
  - implementation should be informed by `docs/legacy/effect_color_multiply.frag`, but not constrained to copy its structure
- **NEW** `EngineCore/assets/effects/app.effects.fast_blur/`:
  - package replacement for the legacy fast-blur built-in
  - `effect.json`
  - `shaders/blur.frag`
  - `shaders/composite.frag`
  - `assets/thumb.webp`
  - implementation should be informed by `docs/legacy/effect_fast_blur.frag`, but not constrained to copy its structure
- **NEW** `EngineCore/assets/effects/app.effects.invert/`:
  - `effect.json` matching S31 example
  - `shaders/main.frag` (straight-alpha aware per S31 hint about preserving `src.a`)
  - `assets/thumb.webp` (small 64×64)
- **NEW** `EngineCore/assets/effects/app.effects.soft_glow/`:
  - `effect.json` matching S32 example
  - `shaders/blur.frag` (single program with a `uTexelStep` direction uniform — the `builtin.gaussianBlur` op applies it twice, once horizontal once vertical, by setting `uTexelStep = (texel.w, 0)` then `(0, texel.h)`)
  - `shaders/composite.frag`
  - `assets/thumb.webp`
- No asset deletion in this phase for those old built-in shaders; they were already removed in Phase 3.
- **NEW** `test/features/effect_packages/e2e_test.dart`:
  - Boots a real engine harness (existing test harness), loads a project with `app.effects.invert` on one layer, asserts rendered pixels differ from raw input in the expected way.
- **NEW** `EngineCore/tests/effect_packages_e2e_test.cpp` (joins `engine_render_contract_tests`):
  - Same as above for the native path: load a project, render frame N at frame index 0, render frame N+1 after a parameter change, assert output cache is invalidated.
- **NEW** `EngineCore/tests/test_assets/effect_packages/app.effects.invert/` and `…/app.effects.soft_glow/`:
  - Test-only copies of the bundled packages, for tests that need a deterministic fixture (no need to ship a separate dev fixture — reuse the shipped ones via `Utilities::getAssetsBasePath() + "/effects/..."` in tests).

### Out of scope

- Authoring tooling. V1 has no `app.effects.invert` generator or visual editor.
- More builtin ops beyond `gaussianBlur`. S19 explicitly says do not add many.

### Success criteria

- `app.effects.color_multiply`, `app.effects.fast_blur`, `app.effects.invert`, and `app.effects.soft_glow` show up in the Effects Browser at app launch.
- Adding `app.effects.invert` to a layer with `amount=1.0` produces visible inversion in the viewport within one frame.
- The existing `engine_render_contract_tests` and Flutter `test/features/right_panel/` tests still pass.
- `flutter build windows --debug` builds clean.

---

## Risks and Open Questions

- **JSON ABI for parameter map**: passes through the C ABI as a JSON string. Larger parameter sets mean more copies. Acceptable for V1; revisit if profiling shows hot path.
- **Per-effect scratch FBO lifetime**: scratch buffers live for the duration of the layer render. For temporal effects that read their own previous scratch across frames, this is wrong — but S24 says `previous` is the only cross-frame input, not scratch. Phase 4 honors that.
- **Hash function choice**: FNV-1a-64 from `numeric_utils.h`. Non-cryptographic, ~no cost, runs once per engine init. Adequate for content-fingerprint cache invalidation; not a security boundary.
- **Engine vs Flutter thumbnail path**: spec doesn't mandate which side renders the effect-browser thumbnails. Plan renders them in Flutter (existing `EngineRasterPayloadThumbnailHandle` pattern is the precedent). No new engine ABI for effect thumbnails.
- **Multi-pass blur as two ops vs one op with two passes**: spec S20 keeps the operation list as the unit of execution, so `app.effects.soft_glow` is two ops (`builtin.gaussianBlur` + `shader`). The builtin encapsulates the two-pass separable blur internally.
- **Migration of any in-flight projects**: there are no in-flight user projects (early-stage). No migration tooling required.

## What This Plan Intentionally Does Not Add

- No `EffectManager`, `EffectRegistry`, `EffectBridgeService`, or similar wrapper classes. The `EffectPackageIndex` and `EffectExecutor` are the only two new long-lived owners, both with concrete jobs (scanned-package lookup and per-op draw submission, respectively).
- No `Future` shape on the JSON ABI. Plain JSON strings.
- No compat shim that translates old int+4-float params to the new shape. Old shape is deleted in Phase 7.
- No `EffectThumbnailService` — the existing raster-thumbnail pipeline in `RendererThumbnail` is raster-only by design (per `cpp_flutter_bridge.md`). Effect-browser thumbnails are static `Image` widgets reading `assets/effects/<pkg>/assets/thumb.webp`.
