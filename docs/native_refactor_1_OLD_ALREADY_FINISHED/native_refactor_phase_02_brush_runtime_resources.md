# Native Refactor Phase 02: Brush Data Versus Brush GPU Resources

This subplan implements Phase 2 from `docs/native_core_refactor_master_plan.md` without editing the master file.

## Phase Intent

- Keep `BrushSettings` as durable/serializable runtime data only.
- Move resolved GPU brush resources and texture-selection runtime counters out of `BrushSettings`.
- Preserve current brush preset load/list/set/get behavior and payload round-trip behavior.

Non-goals:

- No stroke-sampler extraction yet (Phase 3).
- No raster pass extraction yet (Phase 4).
- No new ABI commands.

## New Types/Functions Planned In This Phase

List below is exhaustive for this phase. Do not add one-line aliases.

### New Types

1. `BrushRuntimeResources` (new plain struct, `EngineCore/include/brush_engine/brush_runtime_resources.h`)
- Why needed: separates derived GPU ownership/counters from durable brush settings.
- Invariant boundary: durable state (`BrushSettings`) must serialize; GPU/runtime state must never serialize.
- Ownership note: `shared_ptr` is allowed here only because current `Texture2D`/`Texture2DArray` context-loss registration expects shared ownership. Do not spread this model into new hot-path APIs; phase 8 owns cleanup toward direct/move-only resource ownership where practical.
- Planned fields (direct, no wrappers):
  - `std::shared_ptr<Texture2D> brushTexture`
  - `std::shared_ptr<Texture2DArray> brushTextureArray`
  - `LayerSelectionMode layerSelection`
  - `int stampCounter`
  - `std::vector<GIHDimensionInfo> gihDimensions`
  - `std::vector<int> dimensionCounters`
  - `BrushTextureLayout textureLayout` (plain width/height/layers)
  - `std::shared_ptr<Texture2D> maskTexture`
  - `std::shared_ptr<Texture2DArray> maskTextureArray`
  - `LayerSelectionMode maskLayerSelection`

2. `BrushTextureLayout` (new plain struct, same header)
- Why needed: keeps runtime texture dimensions in one POD struct after removal from `BrushSettings`.
- No behavior, no virtuals, no allocation policy.

### New Functions

1. `bool load_main_brush_runtime_resources(const BrushSettings& settings, BrushRuntimeResources& runtime)`
- Location: `EngineCore/src/brush_engine/brush_runtime_resources.cpp` (+ declaration header).
- Why needed: existing URI parse/resolve/PNG-vs-ABTT/GIH logic is nontrivial and duplicated by preset/apply flows.
- Invariant: if URI is empty, clear main runtime resources; if URI invalid/unresolved, fail without mutating unrelated state.

2. `bool load_mask_brush_runtime_resources(const BrushSettings& settings, BrushRuntimeResources& runtime)`
- Location: same file.
- Why needed: mask loading has similar flow but different fields and invariants; avoid `bool is_mask` branch flags.
- Invariant: same failure/clear semantics as main loader, scoped to mask fields.

3. `std::shared_ptr<Texture2D> load_brush_texture_2d(const std::string& resolved_path)`
- Same source/header as above.
- Why needed: image decode + GL texture creation + parameter setup is nontrivial repeated logic.
- Constraint: keep direct return of owned `Texture2D`; no manager/factory object.

4. `void clear_main_brush_runtime_resources(BrushRuntimeResources& runtime)` and `void clear_mask_brush_runtime_resources(BrushRuntimeResources& runtime)`
- Same source/header as above.
- Why needed: centralize multi-field reset rules (texture ptrs + counters/layout) so `apply` and preset load stay consistent.
- Not one-line alias: each clears multiple coupled fields to maintain runtime invariants.

No other production types/functions in this phase.

## Types/Functions To Remove Or Inline

1. Remove GPU/resource fields from durable structs:
- `BrushSettings::brushTexture`
- `BrushSettings::brushTextureArray`
- `BrushSettings::layerSelection`
- `BrushSettings::stampCounter`
- `BrushSettings::gihDimensions`
- `BrushSettings::dimensionCounters`
- `BrushSettings::textureLayout`
- `MaskingBrushSettings::maskTexture`
- `MaskingBrushSettings::maskTextureArray`
- `MaskingBrushSettings::maskLayerSelection`

2. Remove/inline Canvas-specific resource loading helpers once replacement is wired:
- `Canvas::getBrushTexture(...)`
- `Canvas::loadTextureFromURI(...)`

## Files To Touch

Primary production files:

- `EngineCore/include/brush_engine/brush.h`
- `EngineCore/include/brush_engine/brush_runtime_resources.h` (new)
- `EngineCore/src/brush_engine/brush_runtime_resources.cpp` (new)
- `EngineCore/include/rendering/canvas.h`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/tests/bridge_serialization_test.cpp`

Likely build file updates:

- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/CMakeLists.txt` (only if new unit test TU is added)

Optional focused test file:

- `EngineCore/tests/brush_runtime_resources_test.cpp` (new, if existing tests cannot cleanly cover URI/resource transitions)

## Implementation Steps

1. Introduce runtime resource structs
- Add `BrushTextureLayout` + `BrushRuntimeResources`.
- Keep structs plain, direct, POD-like ownership semantics.
- No serialization functions on these structs.

2. Strip derived GPU/runtime fields from serializable brush structs
- Update `brush.h` definitions only.
- Keep `BrushSettings::serialize()` and `MaskingBrushSettings::serialize()` on durable fields only.
- Confirm wire payload compatibility remains valid for intentionally serialized fields.

3. Add brush runtime resource loader functions
- Move URI parse/resolve + GIH/ABTT/PNG handling out of `Canvas`.
- Keep direct use of `AssetURI`, `AssetResolver`, `AnimatedBrushTipLoader`, `stb_image`, and `Texture2D`.
- Preserve current texture parameter setup and logging fidelity.

4. Rewire `Canvas` to own `BrushRuntimeResources`
- Add `BrushRuntimeResources m_brushRuntimeResources;`.
- Replace all `m_brushSettings.*texture*` / selection / dimension-counter reads with runtime struct reads.
- Rewire `renderBrushInstances`, stamp layer selection logic, preset load/apply paths.

5. Preserve preset and apply behavior
- `loadBrushPreset(...)` and `applyBrushSettings(...)` must still:
  - preserve prior color behavior,
  - short-circuit and reuse resources when URI unchanged,
  - clear runtime resources when URI cleared,
  - reload resources when URI changes.
  - keep previous runtime resources intact when a new URI fails to load.

6. Remove obsolete Canvas helpers and dead fields
- Delete old helper declarations/definitions.
- Ensure compile has zero references to removed fields.

## Tests To Add/Update

Required:

1. `EngineCore/tests/bridge_serialization_test.cpp`
- Assert round-trip still preserves durable fields (`brushTipURI`, `maskURI`, dynamics, mask flags, color, fades).
- Assert no runtime GPU-only field exists in serialized contract.

2. `EngineCore/tests/engine_status_test.cpp` or focused runtime-resource test
- Add/extend failure-path checks for invalid brush URI handling if exposed through existing command paths.

Optional but recommended:

3. `EngineCore/tests/brush_runtime_resources_test.cpp`
- URI unchanged -> runtime resources reused.
- URI changed -> old resources replaced and counters/layout reset correctly.
- URI cleared -> runtime resources cleared.
- ABTT/GIH load path populates layer count/layout and dimension counters baseline.

Manual smoke:

- Draw with default brushes.
- Load texture brush presets (`.abtt`, `.png`) and verify visible brush output.
- Save/load preset and confirm texture behavior survives.

## Build/Test Commands

From repo root:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R bridge_serialization"
```

If GL-facing behavior changed:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

## Expected Compile/Runtime Impact

- Compile impact: low-medium (`brush.h` field removals affect `canvas.cpp` and tests).
- Runtime impact: neutral in hot draw path; only ownership location changes.
- Serialization performance: unchanged or slightly better (fewer irrelevant runtime members in struct).

## Migration Safety Rules

- Do not add DTO/mirror brush schema.
- Do not serialize `Texture2D` / `Texture2DArray` / counters/layout runtime state.
- Do not allocate heap buffers during serialization.
- Do not add manager/factory/service wrappers around brush resources.
- Keep drawing output behavior stable for same input/preset.
- Keep pointer ownership type aligned with existing render resource wrappers in this phase; defer ownership-model cleanup to phase 8.

## Exit Criteria

- `BrushSettings` and `MaskingBrushSettings` contain only durable data + URI references (no GPU handles).
- Canvas painting and preset workflows still work.
- Brush settings payload round-trip still passes.
- Runtime texture resources and counters live in `BrushRuntimeResources`.
- No duplicated brush schema introduced.

## Simplification Check

- New abstraction count: `2` structs + `5` nontrivial functions.
- Forwarding-only class count: `0`.
- Serialization mirror structs added: `0`.
- Hot-path dynamic polymorphism added: `0`.

## Handoff To Phase 3

Phase 3 should consume brush runtime state from exactly one place:

- `Canvas` stroke sampling code reads GPU/runtime brush state only through `BrushRuntimeResources`.
- `BrushSettings` remains durable-only and serialization-stable.
