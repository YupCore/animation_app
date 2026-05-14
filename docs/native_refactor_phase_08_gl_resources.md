# Native Refactor Phase 08 Subplan: GL Resource Cleanup And Pass Utilities

Master reference: `docs/native_core_refactor_master_plan.md` (Phase 8).

## Phase Goal

Reduce repeated GL allocation/recreate boilerplate without hiding ownership, and clean up transitional `shared_ptr` resource ownership introduced or preserved in earlier phases.

This phase is resource hygiene after project IO is stable. It is not a render-graph phase and not a full rewrite of existing GL wrappers.

## Boundaries

- No manager/service/factory wrappers that only forward calls.
- No generic render graph.
- No string-keyed uniform lookup in hot pass code.
- No raw GL handle in durable project state.
- No context-loss behavior regression.
- No serialization changes except removing accidental GPU/runtime fields if found.

## Preconditions

Phase 8 assumes these are already true:

- Raster paint targets/programs/passes are split from `Canvas`.
- Composition renderer and present path are concrete pass owners.
- Project create/save/load is stable enough that GL resource cleanup does not change persistence semantics.

If an earlier phase left `shared_ptr` only for `GLResourceManager` compatibility, this phase must either replace that ownership with direct/move-only members or document the specific context-loss registration reason it cannot yet be removed.

## Files To Touch

Primary:

- `EngineCore/include/rendering/gl/texture_desc.h` (new, only if repeated texture/FBO arguments exist)
- `EngineCore/include/rendering/gl/framebuffer_desc.h` (new, only if repeated attachment setup exists)
- `EngineCore/include/rendering/gl/fullscreen_triangle.h` (new)
- `EngineCore/src/rendering/gl/fullscreen_triangle.cpp` (new)
- `EngineCore/include/rendering/readback_buffer.h` (new, only if readback allocation/repack is repeated)
- `EngineCore/src/rendering/readback_buffer.cpp` (new, only if needed)
- `EngineCore/include/rendering/gl/texture.h`
- `EngineCore/src/rendering/gl/texture.cpp`
- `EngineCore/include/rendering/gl/framebuffer.h`
- `EngineCore/src/rendering/gl/framebuffer.cpp`
- `EngineCore/include/rendering/gl/shader.h`
- `EngineCore/src/rendering/gl/shader.cpp`
- `EngineCore/include/rendering/raster_paint_targets.h`
- `EngineCore/src/rendering/raster_paint_targets.cpp`
- `EngineCore/include/rendering/brush_program_set.h`
- `EngineCore/src/rendering/brush_program_set.cpp`
- `EngineCore/include/rendering/composition_renderer.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/include/rendering/present_pass.h`
- `EngineCore/src/rendering/present_pass.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/tests/gl_resource_lifecycle_test.cpp` (new or extend `gl_integration_test.cpp`)
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/CMakeLists.txt`
- `EngineCore/tests/CMakeLists.txt`

## New Types And Functions

Add only the types/functions that remove repeated nontrivial setup in existing call sites.

1. `struct TextureDesc`
- Why needed: stores texture allocation contract (`target`, dimensions, internal format, upload format/type, filters, wrap) so recreation does not scatter format arguments.
- Constraint: plain descriptor only. No allocation behavior.

2. `struct FramebufferDesc`
- Why needed: stores framebuffer color/depth attachment allocation rules where multiple passes repeat identical FBO setup.
- Constraint: plain descriptor only. No factory behavior.

3. `class FullscreenTriangle`
- Why needed: OpenGL 3.3 core needs a bound VAO for fullscreen passes; composition/present/effect passes need the same invariant.
- Required functions:
  - `bool initialize()`
  - `void shutdown()`
  - `bool recreate()`
  - `void draw() const`
- Rule: move-only, owns one VAO, no heap allocation, no manager registration unless existing context-loss path requires it.

4. `struct ReadbackBuffer`
- Why needed: owns reusable CPU byte storage and stride repack rules for the Windows pixel-buffer readback boundary.
- Required functions:
  - `bool ensure_size(int width, int height, int bytes_per_pixel)`
  - `uint8_t* data()`
  - `std::size_t size_bytes() const`
- Add only if readback allocation/repack is currently repeated or hidden in renderer code.

5. Explicit uniform-location structs inside pass/program owners.
- Why needed: remove hot-path `unordered_map<string, GLint>` lookups from brush/composite/present/effect passes.
- Rule: keep these local to each pass, for example `LayerCompositeUniforms`; do not add a generic uniform manager.

6. `bool recreate_*` functions on existing pass owners if missing.
- Why needed: context-loss order must be explicit: targets, programs, static bindings, draw caches.
- Rule: functions must recreate real owned GL resources and report failure. Do not add aliases.

## Types/Functions To Delete Or Inline

- Remove transitional `shared_ptr` ownership from single-owner pass resources where `GLResourceManager` no longer requires it.
- Delete helper functions that only forward texture/FBO creation without enforcing a format/recreate invariant.
- Remove pass code that calls shader `set*` string-uniform helpers every draw when locations can be cached after link.
- Delete duplicated fullscreen quad/triangle VAO setup from present/composite/effect passes after `FullscreenTriangle` is adopted.

## Implementation Steps

1. Inventory GL ownership from phases 4, 6, and 7:
- target owner
- program owner
- recreate order
- context/thread requirement
- whether `shared_ptr` is still required

2. Add descriptors only where there is real duplicated allocation metadata.

3. Replace per-pass fullscreen VAO setup with `FullscreenTriangle`.

4. Cache explicit uniform locations in each pass/program owner after shader link.

5. Convert single-owner resources away from `shared_ptr` where practical:
- raster paint targets
- brush/composite/present shaders
- composition output targets
- temporary effect/cache targets if already present

6. Keep `GLResourceManager` only for resources still needing centralized context-loss tracking.

7. Make context-loss path explicit:
- destroy invalid resources
- recreate targets
- recreate programs and static sampler bindings
- invalidate draw caches
- restore CPU-backed content where available

8. Add GL lifecycle tests and run full native test suites.

## Required Invariants

- Every GL resource has one obvious owner.
- Descriptors contain enough data to recreate GPU objects without durable project state.
- FBO completeness is checked after create/recreate.
- Shader compile/link failure includes source/variant names.
- Static sampler/block bindings are restored after shader recreate.
- Draw caches are invalidated after program or target recreate.
- Viewport/output resize does not mutate document/composition dimensions.

## Tests To Add/Run

Add or extend:

- `gl_resource_lifecycle_test.cpp`
  - texture/FBO descriptor creates expected dimensions/formats
  - fullscreen triangle initializes, recreates, and shuts down without leaking invalid VAO state
  - pass uniform locations are cached after link
  - recreate order restores a paint/composition smoke path

- `gl_integration_test.cpp`
  - draw stroke after forced target/program recreate
  - present/readback still returns expected dimensions after viewport resize
  - context-loss callback path, if available, preserves or explicitly restores expected content

Run on Windows MSVC environment:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-gl-tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-gl-tests --output-on-failure"
```

Manual smoke:

- draw brush strokes
- resize viewport repeatedly
- save/load project
- verify presentation path still updates

## Expected Build/Compile Impact

- Low to moderate churn in GL and rendering pass files.
- `canvas.cpp` should not grow.
- No C ABI changes.
- Runtime behavior should be neutral or slightly cheaper in hot pass code due to explicit uniform locations.

## Migration Safety

- Convert ownership one pass at a time.
- If context-loss behavior becomes ambiguous, keep the existing ownership temporarily and document why.
- Do not add `RenderTargetPool` in this phase unless multiple real temporary targets already exist and repeated allocation is measurable.

## Handoff To Phase 9

Phase 9 should receive:

- explicit create/destroy/recreate GL ownership
- stable composition output ownership
- pass utilities that do not hide layer/frame policy

## Exit Criteria

- Raster/composition/present passes have clear create/destroy/recreate ownership.
- Hot pass code no longer depends on string uniform lookup.
- Single-owner GL resources are not held through `shared_ptr` unless a documented context-loss registration constraint remains.
- Core + GL tests pass on Windows.

## Simplification Check

- New forwarding-only classes added: `0`.
- New managers/factories/services added: `0`.
- Generic render graph added: `0`.
- Any descriptor added removes repeated real allocation metadata.
- `GLResourceManager` usage is smaller, clearer, or explicitly justified.
