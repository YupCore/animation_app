# Native Refactor Phase 09 Subplan: Onion Skin Foundation

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 9).

## Phase Goal

Add the minimum native frame/time and onion-skin rendering foundation for drawing animation frames, without rewriting the timeline or adding a cache/effects system yet.

This phase should keep current single-frame painting behavior as a strict subset.

## Boundaries

- No timeline manager or animation service.
- No virtual layer/frame hierarchy.
- No generic frame provider abstraction.
- No video decode/import architecture.
- No frame cache in this phase.
- No Flutter UI policy in native.
- Viewport resize remains presentation-only.
- No frame/exposure selection policy inside GL pass classes.

## Preconditions

Phase 9 assumes these are already true:

- Composition renderer can composite ordered raster layers.
- Raster layer runtime lookup is explicit.
- GL resource ownership/recreate paths are clear enough to add adjacent-frame render targets safely.

If phase 8 skipped a GL ownership cleanup due to context-loss constraints, document whether onion-skin targets use the old or new ownership model.

Phase 8+ completed the GL ownership cleanup. Onion-skin targets should use the descriptor-backed `Framebuffer` / `Texture2D` ownership model and the semantic helpers in `rendering/render_target_desc.h`.

## Policy / Pass Boundary

Keep frame selection separate from GL drawing:

- `Renderer`, `ProjectDocument`, `Composition`, or a small local helper may resolve which `FrameTime` / `RasterFrameExposure` entries should render.
- `CompositionRenderer` may sequence render calls, but it should not bury timeline policy or nearest-frame fallback rules inside GL plumbing.
- `OnionSkinPass` only composites already-resolved source targets into a destination with tint/opacity.
- Do not add a generic frame provider, frame cache, timeline manager, or render graph in this phase.
- Missing adjacent-frame exposures are skipped by the resolver before GL compositing; the pass should not substitute unrelated content.

## Files To Touch

Primary:

- `EngineCore/include/project/frame_time.h` (new)
- `EngineCore/include/project/frame_range.h` (new)
- `EngineCore/include/project/layer.h`
- `EngineCore/include/project/composition.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/include/rendering/onion_skin_pass.h` (new)
- `EngineCore/src/rendering/onion_skin_pass.cpp` (new)
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/tests/frame_time_test.cpp` (new)
- `EngineCore/tests/onion_skin_test.cpp` (new)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/CMakeLists.txt`

Optional:

- `EngineCore/include/project/raster_layer.h` if phase 1 split raster layer into its own header.

## New Types And Functions

Add only these phase-9 types/functions.

1. `struct FrameTime`
- Fields: `int64_t frame_index`.
- Why needed: avoids mixing seconds, frame numbers, and timeline samples in render code.
- Allowed helpers: `from_seconds(double seconds, uint32_t fps_num, uint32_t fps_den)` and `to_seconds(...)` only if immediately used and tested.

2. `struct FrameRange`
- Fields: `int64_t start_frame`, `int64_t end_frame_exclusive`.
- Why needed: direct layer visibility/exposure range for composition rendering and future cache keys.
- Rule: use half-open ranges; add `contains(FrameTime)` because it enforces the range invariant.

3. `struct RasterFrameExposure`
- Fields: `int64_t frame_index`, `uint32_t raster_payload_index`.
- Why needed: simplest durable mapping from animation frame to raster content for a raster layer.
- Constraint: no provider abstraction; this is not video/media decode.

4. `struct OnionSkinSettings`
- Fields: `bool enabled`, `uint32_t previous_count`, `uint32_t next_count`, `float previous_opacity`, `float next_opacity`, `float previous_tint_rgba[4]`, `float next_tint_rgba[4]`.
- Why needed: render-time settings for adjacent-frame overlays.
- Ownership: keep as composition/editor render state. Serialize only if product decision says onion-skin settings are project state.

5. `class OnionSkinPass`
- Why needed: owns tint/opacity compositing of adjacent frame targets over/under current frame.
- Required functions:
  - `bool initialize()`
  - `void shutdown()`
  - `bool recreate()`
  - `void compositeTinted(const Framebuffer& source, Framebuffer& target, const glm::vec4& tint, float opacity)`
- Rule: pass does GL only. It does not choose frames, find exposures, apply fallback policy, or mutate project state.

6. `bool Composition::set_active_frame(FrameTime frame)`
- Why needed: central invariant for active frame changes and future invalidation.
- Must clamp or reject invalid frame values using project/composition duration rules.

7. `const RasterFrameExposure* find_raster_exposure(const RasterLayer& layer, FrameTime frame)`
- Why needed: explicit lookup for frame-specific raster content without maps or hidden fallback.
- Rule: return current/default exposure only when layer contract says it exists; no silent nearest-frame behavior.

8. `bool Renderer::setActiveFrame(FrameTime frame)`
- Why needed: native frame change entrypoint for render orchestration and future bridge wiring.
- Responsibilities: update document frame state, rebuild/ensure active raster runtime if frame content changes, mark composition dirty.

## Types/Functions To Delete Or Inline

- Delete any ad-hoc `double timeSeconds` or raw `int frame` fields added in earlier phases for composition frame state.
- Inline helpers that only rename `frame_index` without enforcing FPS/range rules.
- Remove fallback rendering that displays an unrelated raster surface when requested frame exposure is missing.

## Implementation Steps

1. Add `FrameTime` and `FrameRange` with unit tests.

2. Add active frame state to `Composition` or `ProjectDocument`:
- keep one active frame for now
- no timeline UI policy
- no keyframe interpolation in this phase

3. Add `FrameRange` visibility to `Layer` if it is not already present.

4. Add minimal raster exposure storage to `RasterLayer`:
- current single-frame behavior maps active/default frame to existing raster payload
- do not allocate a surface for every frame up front

5. Add `OnionSkinSettings` as render state and wire defaults disabled.

6. Add `OnionSkinPass` and integrate it in composition rendering:
- resolve previous/current/next frame exposures before issuing GL pass calls
- render current frame normally
- when enabled, composite previous frames with previous tint/opacity
- composite next frames with next tint/opacity
- keep ordering documented and tested
- keep policy decisions out of `OnionSkinPass`

7. Route active frame changes through `Renderer::setActiveFrame`.

8. Add tests and smoke current drawing path.

## Required Invariants

- Active frame is an integer frame index, not seconds.
- Layer visibility uses half-open `FrameRange`.
- Current single-frame raster layer remains visible and editable.
- Onion skin does not write into raster layer paint targets.
- Missing adjacent frame exposure is skipped, not substituted with unrelated content.
- Onion-skin render settings do not mutate durable layer content.
- Viewport resize does not alter active frame or exposure ranges.
- GL pass classes receive resolved targets/settings; they do not resolve timeline policy.

## Tests To Add/Run

Add:

- `frame_time_test.cpp`
  - FPS conversion round-trips expected frame indices
  - `FrameRange::contains` handles start/end boundaries
  - invalid duration/range values are rejected or normalized as documented

- `onion_skin_test.cpp`
  - disabled onion skin renders current frame only
  - previous/next frame selection respects configured counts
  - missing exposure is skipped
  - tint/opacity math produces expected simple-color output

Update:

- `gl_integration_test.cpp`
  - current frame paint path still works
  - switching active frame does not resize viewport/present target
  - onion skin overlays previous/next raster frames in composed output

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- draw on current frame
- switch frames through native test path
- enable onion-skin defaults and verify current painting remains editable
- resize viewport and verify frame/document dimensions do not change

## Expected Build/Compile Impact

- Adds small project time headers and one rendering pass translation unit.
- Moderate composition renderer changes.
- No C ABI expansion required unless Flutter bridge is intentionally wired in this phase.

## Migration Safety

- Keep active-frame support internal first.
- Do not allocate per-frame raster targets eagerly.
- If onion-skin rendering destabilizes composition output, keep frame-time/range state and disable onion pass until GL tests pass.
- Do not start frame cache work until active frame and exposure rules are tested.
- Do not hide frame selection inside `CompositionRenderer` just because it is convenient for the first pass. Keep the selection logic small, explicit, and testable so phase 10 can add cache keys without untangling GL pass code.

## Handoff To Phase 10

Phase 10 should rely on:

- `FrameTime` and `FrameRange` as the only native frame primitives
- active frame state on composition/document
- onion-skin revision input for cache keys
- clear distinction between current frame content and adjacent-frame overlay rendering

## Exit Criteria

- Native renderer can represent and render current frame plus nearby raster frame overlays.
- Current single-frame painting still works.
- Frame state does not leak into viewport size or Flutter widget concepts.
- Core + GL tests pass on Windows.

## Simplification Check

- New forwarding-only classes added: `0`.
- New timeline manager/service added: `0`.
- New generic media provider added: `0`.
- Per-frame raster storage is lazy and explicit.
- Composition rendering remains direct: resolve frame/exposure inputs explicitly, render layers, apply onion tint, present.
