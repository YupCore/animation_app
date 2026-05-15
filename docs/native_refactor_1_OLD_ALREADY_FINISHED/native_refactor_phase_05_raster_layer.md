# Native Refactor Phase 05 Subplan: Replace Global Canvas With Raster Layer

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 5).

## Phase Goal

Replace the single global-canvas assumption with an explicit active `RasterLayer` edit target while preserving current brush behavior and Windows presentation behavior.

This phase keeps one active editable raster layer path. It does not add native policy for multi-layer editing UX.

## Boundaries

- No DTO/envelope/schema mirror structs.
- No manager/service/factory wrappers that only forward calls.
- No virtual layer polymorphism.
- No serialization copies of large runtime structs.
- No viewport resize mutation of project/composition/layer dimensions.
- Keep current public C ABI behavior stable in this phase.

## Preconditions

Phase 5 assumes these are already true from earlier phases:

- Durable `ProjectDocument`/`Composition`/`Layer`/`RasterLayer` CPU model exists.
- Brush CPU stroke sampler and stamp packing are no longer owned by monolithic `Canvas`.
- Raster paint GPU pass ownership exists (`RasterPaintTargets`, pass code split from canvas monolith).

If any precondition is missing, do a mechanical shim first, not a new architecture branch.

## Files To Touch

Primary:

- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/composition.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/rendering/canvas.cpp` (compatibility delete/shrink only; do not re-grow responsibilities)
- `EngineCore/tests/renderer_raster_layer_test.cpp` (new)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/CMakeLists.txt`

Optional:

- `EngineCore/src/engine_api.cpp` only if active-layer routing needs explicit validation/error reporting update.

## New Types And Functions (Phase 5 Additions Only)

Add only these in this phase.

1. `struct RasterLayerRuntimeState`
- Why needed: durable `RasterLayer` stores project data only; paint/edit runtime state (GPU targets, live stroke state, dirty flags) must stay derived and non-serialized.
- Ownership: renderer-owned contiguous storage keyed by raster layer identity.
- Serialization: none.

2. `struct RasterLayerBinding`
- Fields: `uint32_t composition_id`, `uint32_t layer_id`, `uint32_t runtime_index`.
- Why needed: explicit mapping from document layer identity to runtime state without hash maps, virtual dispatch, or pointer lifetime hazards.

3. `RasterLayer* findEditableRasterLayer(ProjectDocument&, uint32_t composition_id, uint32_t layer_id)`
- Why needed: central invariant check for layer existence/kind/editability; avoids duplicating fragile search+kind checks in pointer/stroke entrypoints.
- Nontrivial logic required: resolve composition, resolve ordered layer entry, confirm layer kind/visibility/editability contract.

4. `RasterLayerRuntimeState* findRasterRuntimeState(std::span<RasterLayerBinding>, std::span<RasterLayerRuntimeState>, uint32_t composition_id, uint32_t layer_id)`
- Why needed: invariant-protected runtime lookup; avoids hidden global-canvas fallback behavior.
- Nontrivial logic required: mapping lookup + bounds validation.

5. `bool Renderer::ensureRasterLayerRuntimeForActiveLayer()`
- Why needed: active-layer change and project bootstrap must guarantee runtime paint targets exist before stroke begin/update/end paths run.
- Nontrivial logic required: lazy create/recreate by layer dimensions, mismatch recovery, and explicit failure reporting.

6. `bool Renderer::routeStrokeToActiveRasterLayer(const EngineInputEventBatch&)`
- Why needed: removes hardwired global canvas stroke target assumption and binds stroke lifecycle to selected raster layer runtime.
- Nontrivial logic required: active layer resolve, runtime resolve/ensure, pass invocation with current stroke phase.

Do not add one-line alias wrappers around existing functions.

## Types/Functions To Delete Or Inline In This Phase

- Remove or inline renderer/canvas helpers that assume one global canvas document target.
- Delete fallback branches that silently paint into “default canvas” when active layer lookup fails.
- Keep temporary compatibility glue only when it enforces a migration invariant, and mark it with an explicit follow-up removal note.

## Implementation Steps

1. Confirm active document model invariants:
- default project has one composition and one raster layer
- active composition/layer ids are always valid after init/load

2. Introduce renderer-owned runtime storage:
- contiguous `std::vector<RasterLayerRuntimeState>`
- contiguous `std::vector<RasterLayerBinding>`
- no unordered maps/string keys
- keep bindings sorted by `(composition_id, layer_id)` if binary-search lookup is used

3. Bind default raster layer to runtime state on project bootstrap:
- runtime dimensions from composition/project, never viewport
- create paint targets for that layer

4. Rebuild runtime bindings after document replacement events:
- new project bootstrap
- project load
- composition/layer list mutation
- active composition switch

5. Route stroke lifecycle entrypoints (`begin/update/end/cancel`) through active-layer lookup:
- no direct call to a single global canvas target
- fail with explicit status/error if active layer/runtime is invalid

6. Keep presentation path unchanged:
- composition/layer dimensions drive paint targets
- viewport resize touches output/readback resources only

7. Shrink canvas compatibility surface:
- keep only minimal pass-through needed while older call sites migrate
- do not move new responsibilities back into `Canvas`

8. Add focused tests + GL smoke validation.

## Required Invariants

- Active composition id resolves to an existing composition.
- Active layer id resolves to a layer entry of kind `Raster`.
- Exactly one runtime state exists per editable raster layer instance.
- Runtime paint target dimensions match raster layer/composition dimensions.
- Viewport resize does not mutate `ProjectSettings`, composition size, or raster layer size.
- Stroke routing must not fallback to an unrelated raster layer.
- After load/replacement, stale runtime indices are not reused without rebinding.

## Tests To Add/Run

Add:

- `EngineCore/tests/renderer_raster_layer_test.cpp`
  - default project binds active raster layer runtime
  - stroke route fails loudly when active layer is invalid
  - adding second raster layer + switching active id reroutes edit target correctly
  - viewport resize leaves document/layer dimensions unchanged

Update:

- `EngineCore/tests/gl_integration_test.cpp`
  - draw smoke through active raster layer route
  - confirm present/readback path still valid after raster-layer routing

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- brush draw still works in editor viewport
- brush preset commands still work
- save/load behavior unchanged for current phase contract

## Expected Build/Compile Impact

- Moderate native compile churn in renderer and related tests.
- No C ABI surface expansion required by phase 5 itself.
- GL shader count unchanged in this phase.

## Migration Safety

- Keep current behavior first, layer-target routing second, cleanup third.
- If route changes break drawing, stop and restore known-good path before further cleanup.
- Do not start composition stack rendering work here (Phase 6 scope).

## Handoff To Phase 6

Phase 6 composition renderer should rely on:

- stable ordered layer list in document state
- per-raster-layer runtime target/state lookup that is independent from viewport size
- explicit route failures instead of implicit fallback painting

## Exit Criteria

- Brush pipeline paints through selected `RasterLayer` runtime, not implicit global canvas.
- Renderer no longer assumes single global canvas as document target.
- A second raster layer can be added in native state with mechanical routing support.
- Viewport resize remains presentation-only.
- Core + GL tests pass on Windows.

## Simplification Check (Required)

- New forwarding-only classes added: `0`.
- New schema mirror structs added: `0`.
- New hash-map/global singleton routing added: `0`.
- Any compatibility shim has explicit removal target phase.
- Total renderer responsibility surface reduced versus pre-phase global canvas model.
