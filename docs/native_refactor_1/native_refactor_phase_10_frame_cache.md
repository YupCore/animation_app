# Native Refactor Phase 10 Subplan: Frame Cache Foundation

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 10).

## Phase Goal

Add explicit frame cache keys and invalidation rules for composition preview rendering, so unchanged frames can reuse GPU results before effects/video increase render cost.

This phase adds only a bounded composition-preview cache. It does not add video decode caching, generic render graphs, or policy-heavy cache managers.

## Boundaries

- No DTO/envelope/mirrored schema structs.
- No manager/service/factory wrapper classes.
- No virtual cache hierarchy.
- No hash map keyed by strings in hot render path.
- No unbounded cache growth.
- No asset/video decode cache in this phase.
- Keep brush painting behavior and Windows present path unchanged.

## Preconditions

Phase 10 assumes these are already true from earlier phases:

- Phase 6 composition renderer exists and can composite ordered layers.
- Phase 8 made render-target ownership and recreate paths explicit.
- Phase 9 introduced frame/time state used by composition rendering.

If a precondition is missing, add a mechanical shim first. Do not branch into a second architecture.

## Files To Touch

Primary:

- `EngineCore/include/rendering/frame_cache.h` (new)
- `EngineCore/src/rendering/frame_cache.cpp` (new)
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/project/project_document.h`
- `EngineCore/include/project/composition.h`
- `EngineCore/include/project/layer.h`
- `EngineCore/tests/frame_cache_test.cpp` (new)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `EngineCore/CMakeLists.txt`

Optional:

- `EngineCore/include/project/frame_time.h` and `EngineCore/include/project/frame_range.h` if phase 9 left these in temporary locations.

## New Types And Functions (Phase 10 Additions Only)

Add only these in this phase.

1. `struct FrameCacheKey`
- Fields:
  - `uint32_t composition_id`
  - `int64_t frame_index`
  - `uint32_t output_width`
  - `uint32_t output_height`
  - `uint32_t quality_tier`
  - `uint64_t composition_revision`
  - `uint64_t layer_stack_revision`
  - `uint64_t onion_skin_revision`
- Why needed: cache reuse must be tied to frame identity, output size, and all edits that affect composed pixels. Without this explicit key, stale frame reuse is guaranteed.

2. `struct FrameCacheEntry`
- Fields:
  - `FrameCacheKey key`
  - `Framebuffer target`
  - `uint64_t last_use_tick`
  - `bool valid`
- Why needed: cache storage must keep key+target+recency together so bounded eviction is deterministic and direct.
- Ownership rule: cache owns each target slot directly after phase 8 cleanup. Use `shared_ptr` only if the current context-loss registration contract still requires it, and document that exception in this phase.

3. `struct FrameCacheConfig`
- Fields:
  - `uint32_t max_entries`
  - `uint32_t max_megapixels_per_entry`
- Why needed: makes cache bounds explicit and testable; prevents accidental growth.

4. `class FrameCache`
- Why needed: one concrete owner for cache slots, lookup, allocation, and invalidation. This is real behavior, not a forwarding wrapper.
- Required functions:
  - `bool initialize(const FrameCacheConfig& config)`
  - `void shutdown()`
  - `Framebuffer* find(const FrameCacheKey& key)`
  - `Framebuffer* acquireWriteTarget(const FrameCacheKey& key, int width, int height)`
  - `void markFilled(const FrameCacheKey& key)`
  - `void invalidateComposition(uint32_t composition_id)`
  - `void invalidateLayer(uint32_t composition_id, uint32_t layer_id)`
  - `void invalidateAll()`
  - `void beginFrameTick()`
- Why functions needed: each function enforces nontrivial cache invariants (slot reuse, eviction, target lifecycle, invalidation).

5. `uint64_t Composition::render_revision`
- Why needed: cache invalidation needs a durable composition-level revision counter advanced by edits that affect composed output.

6. `uint64_t Layer::render_revision`
- Why needed: layer-local edits (visibility, opacity, transform, content updates, effect changes) must invalidate only affected keys.

7. `bool CompositionRenderer::renderWithCache(FrameCache* cache, const CompositionRenderRequest& request)`
- Why needed: composition renderer is the correct boundary for deciding cache hit/miss and doing render-to-cache target flow.

8. `void Renderer::invalidateActiveCompositionFrameCache()`
- Why needed: pointer-edit and document mutation paths need one explicit invalidation call site, not ad-hoc scattered invalidation writes.

Do not add one-line alias wrappers around existing functions.

## Types/Functions To Delete Or Inline In This Phase

- Delete any ad-hoc static cached render target variables used for preview shortcuts.
- Inline one-off cache booleans that duplicate key/revision truth.
- Remove fallback paths that silently reuse old composition textures when key mismatch is detected.

## Implementation Steps

1. Add revision fields to composition/layer state and increment at every edit that changes composed output.
2. Add `FrameCacheKey` build helper code in composition render path (no string conversion, no heap allocation).
3. Add bounded `FrameCache` slot storage using contiguous vector entries.
4. Wire `CompositionRenderer::renderWithCache`:
- hit: reuse cached target
- miss: render into acquired target, then mark slot filled
5. Call explicit invalidation on:
- raster content edit commit
- layer order/visibility/opacity/transform changes
- effect-setting changes (if effects already exist)
- composition size/frame state changes
6. Keep cache read-only for viewport changes that do not affect composition resolution.
7. Add tests and GL smoke checks.

## Required Invariants

- Cache key includes composition id, frame index, output size, and render revisions.
- Cache never returns a target when any key field differs.
- Cache entry dimensions always match key dimensions.
- Cache storage is bounded by `FrameCacheConfig`.
- Eviction is deterministic (least-recent-use tick among valid entries).
- Invalidation paths only clear affected entries where possible.
- Viewport resize does not mutate project/composition durable dimensions.

## Tests To Add/Run

Add:

- `EngineCore/tests/frame_cache_test.cpp`
  - exact-key hit returns cached target
  - frame index mismatch causes miss
  - composition revision bump causes miss
  - layer revision bump causes miss
  - bounded capacity evicts least-recently-used slot
  - `invalidateComposition` clears only matching composition entries

Update:

- `EngineCore/tests/gl_integration_test.cpp`
  - repeated render of unchanged frame hits cache path
  - stroke edit invalidates cache and rerenders
  - present/readback remains valid with cached composition targets

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- drawing still responsive during repeated static frames
- brush preset commands unchanged
- viewport resize remains presentation-only behavior

## Expected Build/Compile Impact

- Adds one rendering translation unit (`frame_cache.cpp`) and one new test translation unit.
- Moderate churn in composition renderer and renderer orchestration.
- No C ABI expansion required in phase 10.

## Migration Safety

- Keep non-cache render path as fallback until cache hit/miss rules are verified by tests.
- If stale-frame behavior appears, disable cache use and fix key/invalidation logic before continuing.
- Do not add effect stack logic in this phase (phase 11 scope).

## Handoff To Phase 11

Phase 11 should rely on:

- stable cache key shape with revision counters
- deterministic invalidation entrypoints for effect and import edits
- explicit bounded cache storage behavior

## Exit Criteria

- Unchanged frame renders can reuse cached composition output.
- Dirty edits invalidate the correct cache entries.
- Cache behavior is bounded and deterministic.
- Core and GL tests pass on Windows.

## Simplification Check (Required)

- New forwarding-only classes added: `0`.
- New schema mirror structs added: `0`.
- New generic render-graph framework added: `0`.
- Cache logic uses explicit structs/functions and bounded contiguous storage.
- Renderer/composition code is smaller or more local after removing ad-hoc preview caching.
