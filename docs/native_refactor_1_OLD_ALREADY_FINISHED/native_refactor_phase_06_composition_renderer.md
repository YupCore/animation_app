# Native Refactor Phase 06 Subplan: Composition Renderer And Layer Stack

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 6).

## Phase Goal

Render an ordered composition layer stack into one composition output target, while preserving current raster painting/edit behavior and current Windows presentation path.

This phase adds composition-time layer visibility/order/opacity/transform behavior in native. It does not add effects, onion skin, timeline frame selection policy, or Flutter UI policy.

## Boundaries

- No DTO/envelope/schema mirror structs.
- No manager/service/factory wrappers that only forward calls.
- No virtual layer/effect hierarchy in this phase.
- No generic render-graph abstraction.
- No project save/load format changes in this phase.
- Keep viewport/output resize separate from document/composition size.
- Keep current active-layer paint routing from phase 5.

## Preconditions

Phase 6 assumes phase 5 invariants already hold:

- Project/composition/layer/raster-layer durable CPU model exists.
- Active editable raster layer routing is explicit and validated.
- Raster paint targets and paint pass are separated from canvas monolith.

If a precondition fails, patch that invariant first. Do not build composition rendering on unstable layer routing.

## Files To Touch

Primary:

- `EngineCore/include/rendering/composition_renderer.h` (new)
- `EngineCore/src/rendering/composition_renderer.cpp` (new)
- `EngineCore/include/rendering/layer_composite_pass.h` (new)
- `EngineCore/src/rendering/layer_composite_pass.cpp` (new)
- `EngineCore/include/rendering/present_pass.h` (new if phase 4 did not already introduce it)
- `EngineCore/src/rendering/present_pass.cpp` (new if phase 4 did not already introduce it)
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/composition.h`
- `EngineCore/tests/composition_renderer_test.cpp` (new)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/CMakeLists.txt`

Optional if existing test harness needs fixtures:

- `EngineCore/tests/wgl_test_context.h`
- `EngineCore/tests/wgl_test_context.cpp`

## New Types And Functions (Must Add)

Add only these phase-6 types/functions before implementation work.

1. `struct LayerCompositeState`
- Why needed: one compact CPU-side per-layer render packet (visibility, opacity, blend mode, transform matrix, source target handle reference) consumed by composition pass.
- Invariant: this packet is derived transient state for one frame; it is not serialized project state.

2. `class LayerCompositePass`
- Why needed: nontrivial GL pass for blending one raster layer source into composition target with explicit blend/opacity/transform rules.
- Required fields:
  - composite shader(s) and uniform locations (cached explicitly)
  - fullscreen/quad mesh or triangle VAO needed for layer draw
- Required functions:
  - `bool initialize()`
  - `bool recreate()`
  - `void shutdown()`
  - `void beginCompositionTarget(Framebuffer& target, const glm::vec4& background_rgba)`
  - `void compositeRasterLayer(const LayerCompositeState& state, const Framebuffer& source, Framebuffer& target)`
- Why functions needed: each function owns real GL setup/draw invariants, not aliases.

3. `class PresentPass`
- Why needed: output blit/present shader and fullscreen VAO are presentation concerns, not raster painting or composition traversal.
- Required functions:
  - `bool initialize()`
  - `bool recreate()`
  - `void shutdown()`
  - `bool presentToOutput(const Framebuffer& composition_output, Framebuffer& output_target)`
- Rule: only add here if not already created in phase 4. It must not own project/layer policy.

4. `class CompositionRenderer`
- Why needed: deterministic ordered traversal of composition layers and dispatch into `LayerCompositePass`.
- Required fields:
  - pointer/reference to `LayerCompositePass`
  - composition output target resources (`Framebuffer`, dimensions)
- Required functions:
  - `bool initialize()`
  - `void shutdown()`
  - `bool ensureOutputSize(int width, int height)`
  - `bool renderComposition(const ProjectDocument& document, uint32_t composition_id, const RasterLayerRuntimeLookup& runtime_lookup)`
  - `const Framebuffer* currentOutput() const`
- Why functions needed: renderer-level ownership of composition output and ordered layer traversal must be explicit and testable.

5. `struct RasterLayerRuntimeLookup`
- Why needed: direct, validated bridge from `(composition_id, layer_id)` to raster runtime surface without maps/virtual dispatch.
- Required function:
  - `const RasterLayerRuntimeState* find(uint32_t composition_id, uint32_t layer_id) const`
- Why needed: removes duplicate lookup loops and enforces runtime mapping checks in one place.

6. `bool Renderer::renderActiveCompositionFrame()`
- Why needed: top-level frame orchestration should switch from “present active raster target directly” to “compose layers then present composed output”.
- Must enforce order:
  - update/flush active paint state if needed
  - render composition in layer order
  - present composition output

7. `static bool buildLayerCompositeState(const Layer& layer, const Composition& composition, LayerCompositeState* out_state)`
- Why needed: nontrivial derivation of visibility/opacity/transform matrix and blend mode conversion from durable layer fields.
- Why not one-line alias: consolidates repeated math and clamping rules.

Do not add wrappers that only call one function with identical parameters.

## Types/Functions To Delete Or Inline In This Phase

- Remove renderer branches that present only a single implicit “global canvas” source.
- Inline/delete temporary composition draw helpers if they only pass through to `LayerCompositePass` without invariant logic.
- Keep compatibility-only helpers only when they enforce migration safety, and mark for removal in phase 8.

## Implementation Steps

1. Add `LayerCompositePass`:
- compile layer composite shader
- cache uniform locations explicitly
- implement clear/background + one-layer composite draw path

2. Add `CompositionRenderer`:
- own composition output FBO/texture
- resize strictly from composition/project dimensions
- traverse ordered layer list and submit visible raster layers

3. Add `RasterLayerRuntimeLookup` adapter over existing phase-5 runtime vectors:
- no hash maps
- explicit bounds + id checks

4. Update `Renderer` frame flow:
- keep stroke routing unchanged
- compose active composition each frame
- present composed output via `PresentPass` (creating it here if no earlier phase did)

5. Wire layer opacity + transform:
- apply opacity in composite shader
- apply transform matrix per layer draw
- keep blend mode support minimal to modes already represented in native layer enum

6. Preserve presentation invariants:
- viewport resize updates present/readback target size only
- composition size remains project/composition owned

7. Add tests and run GL/core suites.

## Required Invariants

- Layer traversal order equals composition order (back-to-front or documented fixed order; choose once and test it).
- Invisible layers do not composite.
- Opacity is clamped and applied consistently.
- Transform matrix path is deterministic and does not mutate durable layer state.
- Missing raster runtime for a visible raster layer reports explicit failure (no silent fallback to another layer).
- Composition output dimensions follow composition settings, not viewport.

## Tests To Add/Run

Add:

- `EngineCore/tests/composition_renderer_test.cpp`
  - layer order affects final pixel result deterministically
  - visibility flag skips compositing
  - opacity blends as expected (simple known-color fixtures)
  - transform translation/scale affects sampled output region
  - runtime lookup miss reports failure

Update:

- `EngineCore/tests/gl_integration_test.cpp`
  - two raster layers composited in expected order
  - active-layer painting still updates correct layer and appears in composed output
  - viewport resize preserves composition dimensions while present target resizes

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- paint on active raster layer still works
- changing layer visibility/opacity/order in native test setup changes composed output accordingly
- Windows texture presentation still updates correctly

## Expected Build/Compile Impact

- Adds two rendering translation units and new tests.
- `renderer.cpp` orchestration changes; `canvas.cpp` should not regrow.
- No new C ABI entrypoint in phase 6.

## Migration Safety

- Keep single-layer behavior as a strict subset of new composition path.
- If composition path regresses painting, temporarily gate with one composition-id path only; do not revert to global-canvas architecture.
- Do not start project file format work here (phase 7 scope).

## Handoff To Phase 7

Phase 7 can rely on:

- stable native composition renderer output
- explicit project/composition owned dimensions and settings
- renderer frame flow separated into paint -> compose -> present

## Exit Criteria

- One or more raster layers composite into composition output in native.
- Layer visibility/order/opacity/transform are honored during composition render.
- `Renderer` delegates painting/composition/presentation to concrete owners.
- Core + GL tests pass on Windows.

## Simplification Check (Required)

- New forwarding-only classes added: `0`.
- New schema mirror structs added: `0`.
- New virtual dispatch layers added: `0`.
- Composition logic moved out of `Renderer` monolith into direct pass owner with explicit invariants.
- Any temporary compatibility helper has explicit removal phase.
