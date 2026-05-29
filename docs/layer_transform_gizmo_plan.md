# Layer Transform Gizmo Plan

This plan turns existing layer transform storage into real viewport editing. It
keeps Flutter in charge of editor UI and project policy, keeps native in charge
of in-viewport overlays, and avoids a single giant transform rewrite.

## Product Decisions

- Opening the transform tool uses the last used transform mode for the current
  project.
- Initial modes are Rect, Translate, Rotate, and Scale.
- Rect is the AE-style layer box with edge/corner handles and a visible pivot.
- Translate, Rotate, and Scale are game-engine-style gizmos.
- Content bounds mean current active-frame alpha pixels only.
- Empty content bounds fall back to full source/layer bounds.
- Bounds policy is per project.
- First implementation supports one active layer only.
- Transform controls use `FloatingEditorWindow` and only appear while the
  transform tool is selected.
- Moving the pivot compensates position by default so the visible layer stays
  in place.

Reference behavior:

- After Effects exposes Anchor Point, Position, Scale, Rotation, and Opacity,
  and selected layers can be transformed directly in the Composition panel with
  handles.
- After Effects anchor-point movement can compensate Position so the visible
  layer does not jump.
- Unity separates Move, Rotate, Scale, and RectTransform-style tools, with
  Pivot/Center and Local/Global handle options.

## Current Code Shape

Already present:

- Dart transform UI: `lib/shared/ui/layer_transform_editor.dart`
- Right properties panel: `lib/features/right_panel/presentation/right_layer_properties_panel.dart`
- Timeline transform commands and history: `lib/features/timeline/application/timeline_panel_controller.dart`
- Dart layer snapshots: `lib/shared/engine/engine_layer_snapshot.dart`
- Native layer transform data: `EngineCore/include/project/layer.h`
- Native transform math: `EngineCore/include/rendering/layer_transform_math.h`
- Native viewport overlay path: `EngineCore/include/rendering/viewport_overlay.h`
- Native ImGui/ImGuizmo shell: `EngineCore/include/rendering/gizmo_overlay.h`
- GPU alpha-bounds reduction in thumbnail renderer:
  `EngineCore/src/rendering/thumbnail_renderer.cpp`

Main gaps:

- No shared transform-tool mode model.
- No per-project viewport transform settings.
- No Flutter floating transform controls.
- No bridge command for transform overlay state.
- No native selected-layer gizmo context.
- No hit-tested rect handles.
- ImGuizmo is initialized but not wired to layer transforms.
- Alpha-bounds reduction is private to thumbnails and not cached for live layer
  editing.

## Target Architecture

```text
Toolbar tool selection
  -> transform tool selected
  -> viewport FloatingEditorWindow for mode/pivot/bounds/snap
  -> viewport transform controller stores per-project policy
  -> EngineService syncs overlay state
  -> windows engine_plugin validates method call
  -> EngineCore overlay state
  -> ViewportOverlay/GizmoOverlay draws and handles layer controls
  -> native transform edits use existing layer transform command path
  -> Dart history records one command on commit
```

Flutter owns:

- Floating transform controls.
- Per-project transform tool settings.
- Hotkey dispatch.
- History grouping and commit semantics.
- User-visible errors.

Native owns:

- Viewport-space hit testing.
- Rect/gizmo drawing.
- Mapping output pixels to composition/layer space.
- GPU content bounds.
- Live preview transform application.

The bridge stays explicit. Do not add a generic command bus.

## Tool Modes

### Rect

Rect mode is default AE-style editing behavior once selected:

- Draw transformed layer bounds.
- Draw eight resize handles.
- Draw a center move region.
- Draw pivot cross.
- Corner handles scale X/Y.
- Side handles scale one axis.
- Drag inside bounds moves position.
- Drag pivot changes anchor and compensates position.
- Shift constrains proportions for corner scaling.
- Alt/Option can be reserved for scale-from-pivot or anchor-only behavior.

### Translate

Translate mode uses game-engine arrows:

- X and Y arrows in local or global orientation.
- Center plane handle moves both axes.
- Ctrl snaps to per-project translation increment.

### Rotate

Rotate mode uses a 2D rotate ring:

- Z/screen-space rotation only for phase 1.
- Pivot is center of rotation.
- Shift snaps to per-project angle increment.

### Scale

Scale mode uses game-engine scale handles:

- X and Y scale handles.
- Center handle uniform scale.
- Shift keeps proportions.
- Negative scale remains allowed because current layer model already stores
  signed scale values.

## Bounds Policy

Per-project setting:

- `contentBounds`: current active-frame alpha pixels.
- `sourceBounds`: full raster/source composition bounds.

Fallback:

- If content alpha is empty, missing, or GPU bounds fails, use source bounds.
- Surface a debug log, not a user-facing error, when fallback is expected.

Content bounds v1:

- Raster layers: active drawing texture alpha at active frame.
- Composition layers: rendered source composition at current frame.
- Effects/masks are not included in v1 unless already present in the rendered
  source path being queried.

Cache key:

- Project id/version when available.
- Composition id.
- Layer id.
- Frame index.
- Layer content/render/effect revision values.
- Source size.
- Bounds policy.

## Pivot Policy

Pivot is stored as layer-local anchor.

Default pivot drag behavior:

1. Read old anchor and old layer-to-composition matrix.
2. Compute old anchor world/composition point.
3. Set new anchor.
4. Adjust position so the old anchor world point remains fixed.
5. Commit changed anchor and position together.

This matches artist expectation: moving pivot should not visually move the layer
unless the user chooses an anchor-only modifier later.

## Hotkeys

Current `W/E/R/T` cannot be copied directly because `E` is eraser and `T` is text.
Use viewport-scoped transform hotkeys that only fire while the transform tool is
active:

- `1`: Rect
- `2`: Translate
- `3`: Rotate
- `4`: Scale
- `Shift+1`: source bounds
- `Shift+2`: content bounds
- `Backquote`: cycle mode
- `P`: pivot drag/quick pivot action only while transform tool is active

If these collide with text input, existing hotkey text guards must win.

## Phase Tracker

Keep each phase between roughly 6 and 18 touched files. If a phase starts
approaching 25 files, split it before implementation.

| Phase | Status | Expected File Count | Scope |
| --- | --- | ---: | --- |
| 1. Tool State + Floating Controls | Completed | 8-14 | Add transform mode/domain models, per-project settings in Flutter state, hotkeys, and `FloatingEditorWindow` controls shown only for transform tool. |
| 2. Overlay Bridge Contract | Completed | 9-16 | Add typed Dart service method, Windows method-channel parsing, native ABI/command state, and tests for syncing active transform overlay settings. |
| 3. Native Rect Overlay MVP | Completed | 10-18 | Draw selected layer rect, handles, pivot, hover states, and route pointer capture for one active layer without ImGuizmo. |
| 4. Rect Editing + History Commit | Completed | 10-18 | Implement move/scale/pivot drag math, preview while dragging, one history command on release, cancel on tool switch or focus loss. |
| 5. ImGuizmo Translate/Rotate/Scale | Completed | 8-16 | Wire ImGuizmo to selected layer matrix, local/global mode, translate/rotate/scale operations, snapping, and 2D constraints. |
| 6. Content Bounds Cache | Completed | 10-18 | Extract reusable GPU alpha-bounds reducer from thumbnail code, cache active-frame bounds, add source-bounds fallback and native tests. |
| 7. Polish + Regression Pass | Completed | 8-18 | Add rebuild tests, GL overlay tests, locked/hidden behavior, cursor polish, docs update, and issue cleanup. |

## Phase Details

### Phase 1. Tool State + Floating Controls

Goal: make transform mode a real editor state with visible controls.

Likely files:

- `lib/features/viewport/domain/viewport_panel_state.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `lib/features/toolbar/domain/toolbar_models.dart`
- `lib/features/editor_shell/domain/hotkey_models.dart`
- `lib/features/editor_shell/application/editor_hotkey_controller.dart`
- `lib/shared/ui/floating_editor_window.dart` only if small API additions are needed
- tests under `test/features/viewport` and `test/features/editor_shell`

Deliverables:

- Transform tool opens floating controls.
- Last-used mode is restored per project.
- Mode and bounds policy controls are visible.
- No whole-editor rebuild on mode hover/open changes.

Validation:

- `flutter test -r compact test/features/viewport test/features/editor_shell`
- `flutter analyze`

### Phase 2. Overlay Bridge Contract

Goal: sync enough transform overlay state into native without generic payloads.

Likely files:

- `lib/shared/engine/engine_service.dart`
- `windows/runner/engine_plugin.cpp`
- `windows/runner/engine_plugin.h`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/engine/engine_instance.h`
- `EngineCore/src/engine/engine_instance.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer_camera.cpp` or a focused renderer overlay file
- tests under `test/shared/engine` and `EngineCore/tests`

Deliverables:

- Explicit overlay settings call.
- Native stores mode, bounds policy, project active composition/layer ids.
- Overlay can be enabled/disabled independent from brush preview.
- Pointer routing can know whether transform overlay wants capture.

Validation:

- `flutter test -r compact test/shared/engine`
- Native engine command/ABI tests.

### Phase 3. Native Rect Overlay MVP

Goal: draw selected bounds and controls with correct camera mapping.

Likely files:

- `EngineCore/include/rendering/gizmo_overlay.h`
- `EngineCore/src/rendering/gizmo_overlay.cpp`
- `EngineCore/include/rendering/viewport_overlay.h`
- `EngineCore/src/rendering/viewport_overlay.cpp`
- `EngineCore/include/rendering/layer_transform_math.h`
- `EngineCore/include/rendering/viewport_camera_controller.h`
- `EngineCore/src/rendering/viewport_camera_controller.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- GL/native tests

Deliverables:

- Active layer rect visible in the viewport.
- Pivot cross visible.
- Handles scale with viewport DPI/zoom enough to remain clickable.
- Hidden, locked, or no active layer shows no edit handles.

Validation:

- Native non-GL math tests for rect and camera mapping.
- GL smoke test that final overlay pixels are nonblank when active.

### Phase 4. Rect Editing + History Commit

Goal: make Rect mode useful and undoable.

Likely files:

- Native overlay files from phase 3.
- `EngineCore/src/project/renderer_project_session_project.cpp`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/viewport/application/viewport_input_session.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/viewport/application/viewport_input_session_test.dart`

Deliverables:

- Drag inside bounds moves position.
- Drag corner/edge handles scales.
- Drag pivot compensates position.
- Esc/cancel restores starting transform.
- Mouse-up records one `Layer Transform` history entry.
- Transform drag does not create brush stroke history.

Validation:

- Timeline controller tests for one history command.
- Viewport input tests for transform capture vs brush routing.
- Native tests for pivot compensation math.

### Phase 5. ImGuizmo Translate/Rotate/Scale

Goal: add game-engine transform modes with ImGuizmo.

Likely files:

- `EngineCore/include/rendering/gizmo_overlay.h`
- `EngineCore/src/rendering/gizmo_overlay.cpp`
- `EngineCore/include/rendering/layer_transform_math.h`
- `EngineCore/include/rendering/viewport_camera_controller.h`
- `EngineCore/src/rendering/viewport_camera_controller.cpp`
- `EngineCore/vendor/imguizmo` only if build integration requires a tiny include fix
- Flutter transform controls and tests if mode options expand

Deliverables:

- Translate mode edits X/Y position.
- Rotate mode edits 2D rotation around pivot.
- Scale mode edits X/Y/uniform scale.
- Local/global affects translate/scale handle orientation where meaningful.
- Snap settings apply during drag.

Validation:

- Native matrix decomposition/recomposition tests.
- Manual Windows viewport check with selected raster layer.

### Phase 6. Content Bounds Cache

Goal: make content bounds fast enough for normal transform editing.

Likely files:

- New focused native helper under `EngineCore/include/rendering` and `EngineCore/src/rendering`
- `EngineCore/include/rendering/thumbnail_renderer.h`
- `EngineCore/src/rendering/thumbnail_renderer.cpp`
- `EngineCore/include/rendering/gizmo_overlay.h`
- `EngineCore/src/rendering/gizmo_overlay.cpp`
- `EngineCore/include/rendering/raster_layer_runtime.h`
- `EngineCore/src/rendering/renderer_thumbnail.cpp`
- GL tests

Deliverables:

- Alpha-bounds reduction reused by thumbnails and transform overlay.
- Bounds cache invalidates on active frame/content/effect/source revision change.
- Empty alpha falls back to full source/layer bounds.
- No per-mouse-move readback.

Validation:

- GL tests for empty, partial, and full-alpha layer bounds.
- Thumbnail alpha-bounds regression still passes.

### Phase 7. Polish + Regression Pass

Goal: make feature stable enough for daily use.

Likely files:

- Focused Flutter presentation/tests touched by prior phases.
- Focused native overlay/tests touched by prior phases.
- `docs/feature_checklist.md`
- `docs/index.md`

Deliverables:

- Rebuild regression test for transform floating controls.
- Locked/hidden/inactive layer behavior verified.
- Cursor/hover states polished.
- Docs/checklist updated.
- Known limitations listed.

Validation:

- `flutter analyze`
- `flutter test -r compact`
- Native `engine_core_tests` and `engine_gl_tests`
- `flutter build windows --debug`

## Current limitations (post phase 7)

- Single active-layer transform only; no multi-layer box/gizmo editing.
- Rect mode content-bounds scaling uses active-frame alpha bounds for raster layers only.
- Composition-layer content-bounds currently fall back to source bounds.
- No lock-toggle command in Flutter UI yet, so transform lock behavior is native-only.
- No cross-layer/guide snapping; only per-mode increment snapping.

## Non-Goals For This Plan

- Multi-layer transform.
- Layer parenting.
- Keyframe authoring while dragging.
- Full snapping system to other layers/guides.
- Text/shape-specific intrinsic bounds.
- 3D transforms.
- Replacing existing right-panel transform editor.

## Implementation Rules

- Do not let Flutter widgets call platform channels directly.
- Do not build production transform controls in ImGui.
- Keep `FloatingEditorWindow` for controls and native overlay for handles.
- Use existing timeline/history transform command path instead of inventing a
  second undo model.
- Keep hover/open/drag drafts local until a transform preview or commit matters.
- Do not refresh timeline layer snapshots on every pointer move if a cheaper
  preview path is available.
- Do not duplicate viewport camera math in Dart.
- Do not use CPU full-texture scans for content bounds in interactive paths.
- Do not change more than one ownership boundary in a phase.
