# Native Refactor Phase 11 Subplan: Effect Stack And Import Readiness

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 11).

## Phase Goal

Add the minimum useful native effect stack and image import path on top of composition rendering and frame cache, so layers can run at least one real GPU effect and imported image pixels can become editable raster content.

This phase is not a generic media framework. Keep it direct and mechanical.

## Boundaries

- No DTO/envelope/mirrored schema structs.
- No virtual effect/plugin hierarchy.
- No manager/service/factory wrapper classes.
- No speculative video decode architecture.
- No import path that bypasses document/layer ownership invariants.
- No brush pipeline rewrite in this phase.

## Preconditions

Phase 11 assumes these are already true:

- Composition renderer and ordered layer stack are stable (phase 6).
- Project save/load path for document state exists (phase 7).
- GL pass ownership is explicit (phase 8).
- Frame state/onion skin foundation exists (phase 9).
- Frame cache keys and invalidation are in place (phase 10).

If any precondition is incomplete, land a small compatibility patch first.

## Files To Touch

Primary:

- `EngineCore/include/project/effect.h` (new)
- `EngineCore/include/project/layer.h`
- `EngineCore/include/rendering/effect_pass.h` (new)
- `EngineCore/src/rendering/effect_pass.cpp` (new)
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/io/png_io.h` (existing from phase 7; extend only if missing import-safe behavior)
- `EngineCore/src/io/png_io.cpp` (existing from phase 7; extend only if missing import-safe behavior)
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/engine_api.h` (only if new import entrypoint is added here)
- `EngineCore/tests/effect_pass_test.cpp` (new)
- `EngineCore/tests/image_import_test.cpp` (new)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/CMakeLists.txt`

Optional:

- `EngineCore/include/assets/asset_resolver.h`
- `EngineCore/src/assets/asset_resolver.cpp`

Use optional files only if path canonicalization or asset-root constraints are needed for import safety.

## New Types And Functions (Phase 11 Additions Only)

Add only these in this phase.

1. `enum class EffectType : uint8_t`
- Initial values:
  - `kColorMultiply`
- Why needed: explicit effect selection without virtual dispatch while only one real effect exists.

2. `struct Effect`
- Fields:
  - `EffectType type`
  - `bool enabled`
  - `float param0`
  - `float param1`
  - `float param2`
  - `float param3`
- Why needed: data-only runtime/persisted effect payload attached directly to layer state.

3. `struct EffectStack`
- Fields:
  - `std::vector<Effect> effects`
  - `uint64_t revision`
- Why needed: ordered effect execution and deterministic cache invalidation; revision increments on stack edits.

4. Reuse `ImageRgba8` from phase 7 PNG/project IO.
- Why needed: import and project payload IO must share one decoded image contract. Do not add an importer-specific duplicate.

5. `bool read_png_rgba8(ImageRgba8& out, const char* path)`
- Why needed: reuse existing central PNG decode contract with explicit row order and channel format; extend tests here only for import failure/active-layer mutation rules.

6. `bool write_png_rgba8(const ImageRgba8& image, const char* path)`
- Why needed: reuse existing PNG write contract for tests/debug export; do not create a second writer.

7. `class EffectPass`
- Why needed: owns real GPU effect draw logic (program compile, uniforms, fullscreen draw). This is nontrivial behavior, not forwarding.
- Required functions:
  - `bool initialize()`
  - `void shutdown()`
  - `bool recreate()`
  - `bool applyColorMultiply(const Framebuffer& src, Framebuffer& dst, const Effect& effect, const glm::mat4& uv_transform)`
- Scope rule: pass applies one effect over one source target into one destination target. No layer lookup or project policy.

8. `bool CompositionRenderer::applyLayerEffectStack(const Layer& layer, const Framebuffer& layer_source, Framebuffer& layer_output)`
- Why needed: composition renderer owns effect order and per-layer integration into final composite.

9. `bool Renderer::importImageToActiveRasterLayer(const char* path, bool fit_to_layer_bounds)`
- Why needed: single invariant-enforcing import entrypoint that resolves active raster layer, decodes PNG, uploads pixels, bumps revisions, and invalidates frame cache.

10. `EngineStatus engine_import_image(void* handle, const char* path, uint32_t flags)`
- Why needed: explicit C ABI entrypoint for image import command path used by Flutter bridge.

Do not add one-line alias wrappers around these.

## Types/Functions To Delete Or Inline In This Phase

- Delete any ad-hoc debug-only post-process path that duplicates effect application logic.
- Inline temporary helper branches that map effect ids through string tables.
- Remove direct renderer call sites that upload imported pixels without active-layer validation.

## Implementation Steps

1. Add `EffectType`, `Effect`, and `EffectStack` to layer durable state with in-place serialization.
2. Add one real effect implementation (`kColorMultiply`) in `EffectPass`.
3. Integrate `applyLayerEffectStack` into composition render order:
- no effects: use layer source directly
- effects: ping-pong through effect targets in stack order
4. Increment `EffectStack::revision` on add/remove/enable/param change.
5. Hook effect revision into frame-cache key invalidation paths.
6. Reuse phase-7 `ImageRgba8` + `read_png_rgba8`/`write_png_rgba8` IO functions; extend only for import-specific validation gaps.
7. Implement `Renderer::importImageToActiveRasterLayer`:
- validate active composition/layer ids
- require active layer kind `Raster`
- decode image to RGBA8
- upload/paint into raster layer content target
- bump raster/layer/composition revisions
- invalidate frame cache
8. Add C ABI import entrypoint and status/error plumbing.
9. Add tests and manual smoke checks.

## Required Invariants

- `EffectStack` order is stable and applied in stored order.
- Disabled effects do not execute.
- Effect parameter edits bump effect stack revision.
- Effect passes never mutate durable project state directly.
- Import path only writes into selected editable raster layer.
- Imported image decode must produce RGBA8 with explicit dimensions.
- Failed import leaves layer content unchanged.
- Import and effect edits invalidate relevant frame-cache entries.

## Tests To Add/Run

Add:

- `EngineCore/tests/effect_pass_test.cpp`
  - `kColorMultiply` output matches expected color math
  - disabled effect path is no-op
  - effect order is deterministic with two effects

- `EngineCore/tests/image_import_test.cpp`
  - valid PNG imports into active raster layer and updates revisions
  - invalid path returns explicit error and no layer mutation
  - non-raster active layer import fails with explicit status

Update:

- `EngineCore/tests/gl_integration_test.cpp`
  - layer effect visible in composed output
  - import then paint workflow still works
  - frame cache invalidates on import/effect edits

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- import PNG into active raster layer, verify visible content
- paint over imported pixels, verify editability preserved
- enable/disable effect and verify composed output changes without crash

## Expected Build/Compile Impact

- Adds one new rendering translation unit (`effect_pass.cpp`) and two new test translation units. `png_io.cpp` should already exist from phase 7; only touch it for missing import-specific validation.
- Moderate churn in composition renderer and renderer command plumbing.
- Small C ABI expansion if `engine_import_image` is added.

## Migration Safety

- Keep effect integration opt-in per layer until one-effect path is stable.
- Keep import path strict and fail-fast; do not add fallback import targets.
- If cache invalidation becomes inconsistent, disable cache reuse for effect/import edits until key/revision logic is corrected.

## Handoff Beyond Phase 11

After phase 11, architecture should accept:

- additional concrete effect passes without changing brush internals
- future image/video providers behind explicit asset APIs
- frame cache key extensions for effect/video revisions without schema duplication

## Exit Criteria

- At least one real native effect is applied in composition rendering.
- Imported PNG content can become editable raster layer content.
- Import/effect changes invalidate cache correctly.
- Brush drawing and Windows presentation path remain stable.
- Core and GL tests pass on Windows.

## Simplification Check (Required)

- New forwarding-only classes added: `0`.
- New schema mirror structs added: `0`.
- New virtual effect hierarchy added: `0`.
- Import path uses direct runtime structs and explicit invariant checks.
- Effect stack remains data-only in layer state, with GPU state kept runtime-only in pass code.
