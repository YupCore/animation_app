# Native Renderer Cleanup Plan

This is the second cleanup plan after the native monolith split. The first split
reduced the public `Renderer` API and introduced focused owners, but
`EngineCore/src/rendering/renderer.cpp` is still too large to audit in one pass.

## Goal

Move behavior out of `Renderer` wherever a real owner exists or can be created
without ceremony.

Do not treat this as a file-shuffle plan. The goal is ownership movement:

```text
Renderer
  -> render orchestration, GL pass lifecycle, presentation, readback, pointer
     routing coordination

RendererProjectSession
  -> document/session/timeline/undo/project IO/raster payload behavior

RendererBrushInput or equivalent focused owner
  -> active brush input routing, active-layer paint edit, brush preview, stroke
     undo capture

RendererPresentation or equivalent focused owner
  -> presentation FBO/readback/pass lifecycle, dirty-state publication, context
     restore/loss pass handling
```

If behavior cannot move to a real owner yet, then and only then split the parent
class implementation across focused `.cpp` files such as
`renderer_session_commands.cpp`, `renderer_undo.cpp`,
`renderer_brush_input.cpp`, and `renderer_presentation.cpp`. That fallback is
for auditability only and should be marked as temporary in the phase notes.

## Hard Rules

- Move code out of `Renderer` first. A same-class `.cpp` split is a fallback,
  not success by itself.
- Do not create another 2000 LoC monolith under a new name. If moving behavior
  into `RendererProjectSession` makes it large, split that owner too by
  responsibility.
- Prefer concrete owners and plain helper modules over vague managers,
  services, repositories, facades, registries, or command buses.
- Keep frame-cache invalidation and presentation dirtying explicit. Do not hide
  them behind a generic event system.
- Preserve public C ABI and Dart/Windows bridge behavior.
- Keep GL resource lifecycle on the context-owning path.
- Keep project/session state owned once. Do not duplicate durable state between
  `Renderer` and extracted owners.
- After each phase, run native tests and update the tracker or phase notes with
  what moved, what stayed, and why.

## Phase 1. Move Project And Session Behavior Out Of `Renderer`

Purpose:

- Remove document, composition, layer, timeline, raster payload, project IO, and
  undo behavior from `renderer.cpp`.
- Make `RendererProjectSession` the behavioral owner of the state it already
  owns.

Move out of `Renderer`:

- Project creation and snapshot methods.
- Composition create/update/rename/delete/default/active selection.
- Layer create/rename/visibility/frame range/properties/move/delete.
- Timeline and exposure commands.
- Raster payload library operations.
- Project save/load and active raster import/export.
- Native undo token creation, apply, release, and brush stroke history storage
  where the logic is not GL-specific.

Expected owner split:

- `renderer_project_session.cpp`: orchestration entrypoints and small glue.
- `renderer_project_session_project.cpp`: project/composition/layer mutations.
- `renderer_project_session_timeline.cpp`: frame/exposure/timeline edits.
- `renderer_project_session_undo.cpp`: structural/pixel undo token behavior.
- `renderer_project_session_io.cpp`: project/raster payload IO.
- `renderer_project_session_payloads.cpp`: raster payload library cleanup and
  lookup behavior.

If one of these files would be tiny, keep it folded into the closest session
file. If one grows past roughly 700-900 LoC, split by concrete subdomain before
continuing.

Renderer should keep:

- Frame-cache invalidation calls.
- Presentation dirtying.
- Calls that need live GL render resources.
- Narrow session callbacks or result structs that describe what to invalidate.

Suggested invalidation shape:

```cpp
struct SessionMutationResult {
    bool changed = false;
    bool active_composition_changed = false;
    std::vector<std::uint32_t> invalidated_composition_ids;
};
```

Use direct return values like this only if they reduce coupling. Do not add a
generic event bus.

Exit criteria:

- `renderer.cpp` no longer implements project/session/timeline/undo/IO
  commands except direct render invalidation glue.
- `RendererProjectSession` behavior is split by responsibility if it becomes
  large.
- Engine command tests, project IO tests, undo tests, and full native CTest
  pass.

## Phase 2. Extract Brush Input Routing

Purpose:

- Move active brush/pointer editing behavior out of `Renderer`.
- Keep render orchestration in `Renderer`, but move stroke lifecycle details to
  a focused owner.

Preferred owner:

- `RendererBrushInput`

Likely files:

- `EngineCore/include/rendering/renderer_brush_input.h`
- `EngineCore/src/rendering/renderer_brush_input.cpp`
- Split further only if needed:
  - `renderer_brush_input_preview.cpp`
  - `renderer_brush_input_underlay.cpp`
  - `renderer_brush_input_undo.cpp`

Move out of `Renderer`:

- Active raster pointer routing.
- Brush preview event handling and preview build logic.
- Active-layer brush underlay preparation.
- Active edit runtime preparation where it is brush-input-specific.
- Committed stroke undo capture if it still depends on paint session output.

Renderer should keep:

- Public `handlePointer(...)`.
- Decision to route overlay and brush input.
- Presentation dirty state.
- Calls into `PaintEditSession` only if they are true render orchestration.

Fallback:

- If `RendererBrushInput` would need too much private renderer state on day one,
  split same-class methods into `renderer_brush_input.cpp` first, then move the
  state access behind a small context struct in the next pass.

Exit criteria:

- `renderer.cpp` no longer contains the long active-raster pointer/stroke path.
- Brush GL tests and brush stroke undo tests pass.

## Phase 3. Extract Presentation And Render Lifecycle

Purpose:

- Move presentation/readback/context lifecycle details out of the remaining
  renderer core where doing so creates a real GL lifecycle owner.

Preferred owner:

- `RendererPresentation`

Likely files:

- `EngineCore/include/rendering/renderer_presentation.h`
- `EngineCore/src/rendering/renderer_presentation.cpp`
- Split further only if needed:
  - `renderer_presentation_context.cpp`
  - `renderer_presentation_readback.cpp`
  - `renderer_presentation_dirty_state.cpp`

Move out of `Renderer` where plausible:

- Presentation FBO/readback ownership.
- `setViewport` output FBO resize behavior.
- Readback helper behavior.
- Context loss/restore for presentation-owned GL resources.
- Dirty-state collection and clear logic if it can be expressed without hiding
  frame-cache invalidation.

Renderer should keep:

- High-level `renderFrame(...)` orchestration if it remains the clearest place
  to sequence paint flush, composition render, overlay render, present, and
  readback publication.
- Composition pass ordering unless a real render graph/resource owner emerges.

Fallback:

- If a new owner would only mirror every renderer field, split same-class
  implementation into `renderer_presentation.cpp` and `renderer_context.cpp`
  instead. Record why ownership could not move yet.

Exit criteria:

- Presentation GL resources and readback are not buried inside the main
  `renderer.cpp` body.
- Context-loss tests, render-frame tests, and full native CTest pass.

## Phase 4. Final Same-Class Split And Audit Pass

Purpose:

- Finish reducing source-file size for any behavior that legitimately remains
  in its parent class.
- This phase is for auditability, not ownership theater.

Allowed same-class implementation splits:

- `renderer.cpp`: constructor, destructor, high-level render orchestration, and
  truly central glue only.
- `renderer_context.cpp`: `initEngine`, shutdown, context loss/restore, GL
  initialization if not moved to a real owner.
- `renderer_camera.cpp`: camera wrappers only if they must remain on `Renderer`
  for ABI or test compatibility. Prefer `ViewportCameraController`.
- `renderer_session_commands.cpp`: temporary only for session behavior that
  cannot move in phase 1.
- `renderer_undo.cpp`: temporary only for undo behavior that cannot move in
  phase 1.
- `renderer_brush_input.cpp`: temporary only for brush behavior that cannot
  move in phase 2.
- `renderer_presentation.cpp`: temporary only for presentation behavior that
  cannot move in phase 3.

Apply the same rule to extracted owners:

- If `RendererProjectSession` grows too large, split by subdomain instead of
  accepting a new monolith.
- If `RendererBrushInput` grows too large, split preview, underlay, and undo
  support.
- If `RendererPresentation` grows too large, split readback/context/dirty state.

Exit criteria:

- No source file produced by this cleanup is large enough to become the next
  monolith. As a guideline, keep new files under roughly 700-900 LoC unless the
  file is mostly direct, cohesive rendering code.
- `renderer.cpp` is small enough to audit in one pass.
- Public C ABI and Dart/Windows bridge behavior remain unchanged.
- Full native CTest and `flutter build windows --debug` pass.

## Validation Gate

Run after each phase:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"
flutter build windows --debug
python tools/rebuild_project_structure.py
```

If a phase touches only non-GL session logic, still run the full native suite
before calling the phase done. Renderer cleanup has enough cross-cutting
invalidations that partial validation is easy to over-trust.

## Phase 1 Notes

Implemented:

- Moved project/session command behavior from `Renderer` into
  `RendererProjectSession`.
- Split session behavior by concrete subdomain:
  `renderer_project_session_project.cpp`,
  `renderer_project_session_snapshot.cpp`,
  `renderer_project_session_timeline.cpp`,
  `renderer_project_session_io_payloads.cpp`,
  `renderer_project_session_commands.cpp`, and
  `renderer_project_session_brush_history.cpp`.
- Initially kept `Renderer` command methods as thin compatibility wrappers so
  `EngineInstance`, tests, and bridge-facing code kept the same call surface;
  these wrappers were removed in phase 4.
- Left frame-cache invalidation, frame requests, edit-preview reset, and active
  paint edit rollback as explicit renderer glue passed into the session methods.

Stayed in `Renderer`:

- Render orchestration, presentation/readback, thumbnail rendering, viewport
  camera, overlay rendering, active brush pointer routing, and live paint edit
  GL flow. These belong to later cleanup phases.

Validation:

- `cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure`: 356/356 passed.
- `flutter build windows --debug`: passed.
- `python tools/rebuild_project_structure.py`: refreshed `docs/index.md`.

## Phase 2 Notes

Implemented:

- Added `RendererBrushInput` as the owner for active raster pointer routing,
  brush preview event state, paint edit session state, brush-specific underlay
  FBO lifetime, dirty flags, and committed stroke capture orchestration.
- Moved the long active-raster pointer path, brush tip preview build, and
  source-driven brush underlay preparation out of `Renderer`.
- Kept `Renderer::handlePointer(...)` as the public input entrypoint and left
  viewport overlay routing, presentation dirty collection, frame-cache
  invalidation, and render-frame sequencing in `Renderer`.
- Updated project/session rollback and brush history code to access the moved
  `PaintEditSession` through `RendererBrushInput`, without duplicating session
  state.

Stayed in `Renderer`:

- Public bridge-facing pointer entrypoint, viewport overlay event routing,
  global brush settings wrappers, frame-cache invalidation, presentation dirty
  collection, and render orchestration.

Validation:

- `cmake --build --preset x64-debug-tests --target AnimationAPP`: passed.
- `ctest --preset x64-debug-tests --output-on-failure`: 356/356 passed.
- `flutter build windows --debug`: passed.
- `python tools/rebuild_project_structure.py`: refreshed `docs/index.md`.

## Phase 3 Notes

Implemented:

- Added `RendererPresentation` as the owner for presentation output FBO
  lifetime, present pass lifecycle, viewport output resize behavior, and
  viewport readback scratch storage.
- Moved display-oriented RGBA8 readback out of `Renderer` into
  `RendererPresentation`, keeping the existing packed/strided row contract.
- Kept `Renderer` responsible for high-level frame orchestration, composition
  render/cache sequencing, camera math, overlay ordering, and explicit dirty
  state clearing.
- Routed brush preview/input output-size queries through renderer presentation
  accessors instead of reaching into the output FBO directly.

Stayed in `Renderer`:

- Context-loss sequencing for non-presentation GL owners, render pass ordering,
  viewport overlay rendering, composition presentation rectangle resolution, and
  frame-cache invalidation.

Validation:

- `cmake --build --preset x64-debug-tests --target AnimationAPP`: passed.
- `ctest --preset x64-debug-tests --output-on-failure`: 356/356 passed.
- `flutter build windows --debug`: passed.
- `python tools/rebuild_project_structure.py`: refreshed `docs/index.md`.

## Phase 4 Notes

Implemented:

- Reduced `renderer.cpp` to constructor/destructor, high-level render-frame
  orchestration, dirty-state collection, frame-cache invalidation, and overlay
  presentation sequencing.
- Split same-class `Renderer` glue by concrete remaining responsibility:
  `renderer_context.cpp` for engine/context lifecycle,
  `renderer_camera.cpp` for viewport/camera/output mapping wrappers, and
  `renderer_thumbnail.cpp` for thumbnail bridge glue.
- Kept remaining brush settings, active paint runtime, and public pointer
  entrypoints beside `RendererBrushInput` in `renderer_brush_input.cpp`, where
  the actual pointer/stroke owner already lives.
- Removed the phase-1 `Renderer` session-command compatibility wrappers and
  deleted `renderer_session_commands.cpp`; `EngineInstance` now routes directly
  to `RendererProjectSession` for document/session/timeline/undo/IO commands.
- Did not add new owners or APIs; this phase is compile-unit auditability only.

Validation:

- `cmake --build --preset x64-debug-tests --target AnimationAPP`: passed.
- `ctest --preset x64-debug-tests --output-on-failure`: 356/356 passed.
- `flutter build windows --debug`: passed.
