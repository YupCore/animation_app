# Native Refactor Phase 04 Subplan: Extract Raster Paint GPU Passes

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 4).

## Phase Goal

Move raster painting GL passes and per-layer render targets out of `Canvas` into direct rendering types, while keeping current brush drawing behavior and Windows present path unchanged.
Ordering constraint: move targets first, then programs, then pass functions. Do not interleave all moves at once.

## Boundaries

- No DTO/envelope/mirrored schema structs.
- No manager/factory/service wrapper classes.
- No virtual dispatch for raster paint path.
- No serialization changes in this phase.
- No heap allocation in serialization paths.
- Keep GL ownership explicit: create/destroy/recreate responsibilities must stay visible.
- Keep `Canvas` as temporary compatibility owner for call sites not yet migrated.

## Files To Touch

- `EngineCore/include/rendering/raster_paint_targets.h` (new)
- `EngineCore/src/rendering/raster_paint_targets.cpp` (new)
- `EngineCore/include/rendering/brush_program_set.h` (new)
- `EngineCore/src/rendering/brush_program_set.cpp` (new)
- `EngineCore/include/rendering/raster_paint_pass.h` (new)
- `EngineCore/src/rendering/raster_paint_pass.cpp` (new)
- `EngineCore/include/rendering/canvas.h`
- `EngineCore/src/rendering/canvas.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/gl_integration_test.cpp`

Optional if unit-level coverage is needed and clean:

- `EngineCore/tests/raster_paint_pass_test.cpp` (new, only if pass setup can be made deterministic)

## New Types And Functions (Must Add)

Before production edits, add only these phase types/functions.

1. `struct RasterPaintTargets`
- Why needed: groups scratch/clean/live ping-pong and smudge FBO ownership for one raster layer, replacing global-canvas-only surface ownership.
- Ownership rule:
  - Prefer direct `Framebuffer` members when existing wrapper move/recreate behavior supports it.
  - Use `std::shared_ptr<Framebuffer>` only as a transitional compatibility choice for current `GLResourceManager` registration, and document that phase 8 must revisit it.
- Required fields:
  - `scratch`
  - `buffer_a`
  - `buffer_b`
  - `Framebuffer* clean_source`
  - `Framebuffer* work_dest`
  - `smudge_state_a`
  - `smudge_state_b`
  - `Framebuffer* smudge_state_read`
  - `Framebuffer* smudge_state_write`
  - `int width`, `int height`
  - `bool scratch_stores_color`
- Required functions:
  - `bool initialize(int width, int height)`
  - `bool resize(int width, int height)`
  - `bool recreate(int width, int height)` (explicit shutdown + initialize for context loss/recovery)
  - `void shutdown()`
  - `bool ensureScratchFormat(bool storesColor)`
  - `bool ensureSmudgeStateTargets()`
  - `void clearSmudgeStateTargets()`
  - `void swapCanvasPingPong()`
  - `void swapSmudgePingPong()`
- Why functions needed: each function enforces resource invariants and prevents repeated nontrivial target wiring logic.

2. `enum class BrushShaderVariant : int`
- Why needed: explicit brush program selection contract used by pass code; keep same concrete variants currently in `Canvas`.

3. `struct BrushProgramSet`
- Why needed: owns brush/composite/smudge shader lifetime and static sampler/UBO bindings independent from layer target ownership.
- Ownership rule:
  - Prefer direct `Shader` members if current shader recreation can be preserved.
  - Use `shared_ptr<Shader>` only as a transitional context-loss compatibility choice, not as a new ownership pattern.
- Required fields:
  - `brush_shaders`
  - `composite_shader`
  - `smudge_state_shader`
- Required functions:
  - `bool initialize()`
  - `bool recreate()` (recompile and rebind static uniforms after context loss)
  - `void shutdown()`
  - `Shader* currentBrushShader(const BrushSettings& settings, bool scratchStoresColor) const`
  - `void bindBrushShaderStaticUniforms(Shader& shader)`
- Why functions needed: encapsulates real shader compile/bind rules; not forwarding aliases.

4. `struct BrushDrawCache`
- Why needed: moves cached GL state (`m_cached*` + `m_lastBrushDrawShader`) out of `Canvas` so pass code can reset/invalidate deterministically.
- Required fields: cached shader pointer and all current cached integer flags used by draw path.
- Required functions:
  - `void invalidate()`
- Why function needed: one place to restore all sentinel values and prevent partial stale cache states.

5. `class RasterPaintPass`
- Why needed: centralizes brush instance draw, soft mask segment draw, scratch composition, smudge update, and scratch clear logic that currently lives in `Canvas`.
- Required fields:
  - references/pointers to `RasterPaintTargets`, `BrushProgramSet`, `BrushDrawCache`
  - required meshes (`quad`, `color_quad`, `soft_mask_segment`)
- Required functions:
  - `bool initialize(BrushProgramSet* programs, RasterPaintTargets* targets)`
  - `void shutdown()`
  - `void resetDrawCache()`
  - `void renderBrushInstances(const uint32_t* words, std::size_t wordCount, int instanceCount, const glm::mat4& projection, const BrushSettings& settings)`
  - `void renderSoftMaskSegments(const uint32_t* words, std::size_t wordCount, int instanceCount, const glm::mat4& projection, const BrushSettings& settings)`
  - `void compositeToCanvas(int scX, int scY, int scW, int scH, const BrushSettings& settings)`
  - `void compositeScratchOverLive(int scX, int scY, int scW, int scH, const BrushSettings& settings)`
  - `void clearScratchRect(int scX, int scY, int scW, int scH)`
  - `void updateMyPaintSmudgeBucket(const uint32_t* instanceWords, const BrushSettings& settings)`
- Why functions needed: each one hosts nontrivial GL state programming and draw logic already present in monolith code.
- Scope rule: pass functions consume already-selected layer targets and validated input buffers; they do not select project/layer ids.

6. `bool Canvas::initializeRasterPaintPassResources()`
- Why needed: compatibility-phase bootstrap that wires `Canvas` to `RasterPaintTargets`, `BrushProgramSet`, and `RasterPaintPass` with invariant checks.
- Must enforce: valid dimensions, successful shader compile, valid target create, valid mesh state.

## Functions/Types To Delete Or Inline In This Phase

Move these out of `Canvas` into new phase-4 owners:

- `Canvas::loadBrushShaderVariant` -> `BrushProgramSet::initialize` internals.
- `Canvas::bindBrushShaderStaticUniforms` -> `BrushProgramSet::bindBrushShaderStaticUniforms`.
- `Canvas::currentBrushShader` -> `BrushProgramSet::currentBrushShader`.
- `Canvas::renderBrushInstances` -> `RasterPaintPass::renderBrushInstances`.
- `Canvas::renderSoftMaskSegments` -> `RasterPaintPass::renderSoftMaskSegments`.
- `Canvas::compositeToCanvas` -> `RasterPaintPass::compositeToCanvas`.
- `Canvas::compositeScratchOverLive` -> `RasterPaintPass::compositeScratchOverLive`.
- `Canvas::clearScratchRect` -> `RasterPaintPass::clearScratchRect`.
- `Canvas::updateMyPaintSmudgeBucket` -> `RasterPaintPass::updateMyPaintSmudgeBucket`.
- `Canvas` members `m_brushShaders`, `m_compositeShader`, `m_smudgeStateShader` -> `BrushProgramSet`.
- `Canvas` cached draw fields `m_lastBrushDrawShader`, `m_cached*` -> `BrushDrawCache`.
- `Canvas` raster target members `m_scratch`, `m_bufferA`, `m_bufferB`, `m_cleanSource`, `m_workDest`, `m_smudgeState*` -> `RasterPaintTargets`.

Keep in `Canvas` for this phase:

- Stroke lifecycle entrypoints (`beginStroke`, `continueStroke`, `endStroke`, `update`) as compatibility call surface.
- Brush CPU sampling state moved in phase 3 remains owned where phase 3 placed it.
- PNG save/load behavior.

## Implementation Steps

1. Add `RasterPaintTargets` and move framebuffer allocation/resize/swap/clear logic from `Canvas`.
2. Add `BrushProgramSet` and move shader variant compile + static uniform binding from `Canvas`.
3. Add `BrushDrawCache` and migrate all cached draw fields + invalidation logic.
4. Add `RasterPaintPass` and move draw/composite/clear/smudge GL pass functions from `Canvas`.
5. Update `Canvas` to own these phase-4 objects and delegate through direct calls (no forwarding-only extra class).
6. Keep existing call order and GL state behavior unchanged during move.
7. Validate resource recreate/context-loss path still rebinds UBOs and restores backup pixels.
8. Add one recreate smoke: force shutdown/recreate then render one stroke and verify present path.

## Invariants To Enforce

- `RasterPaintTargets::initialize` succeeds only when all required FBOs/textures are valid.
- `clean_source` and `work_dest` always point to different valid ping-pong targets after init/resize.
- Scratch format toggles only through `ensureScratchFormat`; no ad-hoc scratch recreate logic elsewhere.
- `BrushProgramSet::currentBrushShader` never returns null for valid brush mode combinations.
- `BrushDrawCache::invalidate` called on resize, shader reload, and context recreation.
- `RasterPaintPass` functions must not mutate project/composition document state.
- Context-loss recovery order is explicit: targets recreate -> programs recreate -> cache invalidate -> first draw.

## Tests To Add/Run

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-gl-tests --target engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Target behavior checks:

- Brush stroke rendering visually equivalent.
- Smudge and soft-mask modes still render and accumulate correctly.
- PNG save/load still works.
- Viewport resize still affects presentation path only.

## Expected Build/Compile Impact

- Adds three rendering translation units and headers.
- `canvas.cpp` shrinks; compile dependency graph for rendering becomes clearer.
- No C ABI changes in `engine_api.h` in this phase.

## Migration Notes

- Keep `Canvas` alive as compatibility owner until phase 5 migrates active raster layer ownership.
- Avoid touching bridge payload formats or project serialization in this phase.
- If GL resource recreation behavior regresses, fix recreate ownership in new types before continuing.

## Handoff To Phase 5

Phase 5 should only solve layer routing, not pass internals. Leave these stable:

- Raster paint API can paint into any `RasterPaintTargets` instance.
- Recreate APIs are explicit and callable per layer runtime.

## Exit Criteria

- Painting pipeline still functional with existing tools.
- Shader variant logic no longer implemented inside `Canvas`.
- Raster paint target ownership moved into `RasterPaintTargets` and reused by pass code.
- GL tests and core tests pass on Windows.

## Simplification Check (Required Before Merge)

- New abstractions are direct data/pass owners, not forwarding wrappers.
- No serialization mirror structs added.
- No new manager/factory/service class introduced.
- `Canvas` surface area smaller and focused on compatibility orchestration only.
- Each moved function contains real invariant/state logic, not one-line aliases.
