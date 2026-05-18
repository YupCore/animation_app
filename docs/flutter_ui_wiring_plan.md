# Deferred Flutter UI Wiring Plan

## Purpose

Implement the deferred Phase 8 UI work from `docs/native_composition_viewport_completion_plan.md` as a concrete Flutter-first plan.

This plan wires the editor around the now-current native model:

- One active composition is shown in the viewport.
- Project snapshot owns the composition/media list.
- Native owns layer order, layer visibility, composition embedding, and render truth.
- Flutter owns timeline UI, media UI, top menus, local rename/create drafts, drag/drop gestures, and command intent.

This is not a plan for a full After Effects timeline. First target is a basic useful layer list and composition workflow: create, select, rename, show/hide, reorder, delete, drag compositions into the active comp, and open different project compositions.

## Non-Goals

- No keyframes, curves, clip trimming, masks, or layer transform UI.
- No real effects stack editor. FX buttons can be visible placeholders only.
- No generic command bus, project store, timeline repository, adapter layer, or manager class.
- No duplicated schema structs inside native runtime.
- No widget calling method channels directly.
- No root composition drag into another composition.
- No root composition delete.

## Progress Tracker

Execution status for this plan lives in:

- `docs/flutter_ui_wiring_progress.md`

Use this plan for scope and intended end-state. Use the progress tracker as the source of truth for what has landed.

## Current Baseline

Native/bridge work already landed from the composition viewport plan:

- `EngineService` exposes `getProjectSnapshot`, `createComposition`, `renameComposition`, `setDefaultComposition`, `setActiveComposition`, `createRasterLayer`, `createCompositionLayer`, and `setActiveLayer`.
- `EngineProjectSnapshot` contains default/active composition ids and composition summaries.
- Viewport uses one native texture and opens compositions through active composition id.
- Timeline UI currently has placeholder tracks in `lib/features/timeline`.
- Media panel currently exists as a scaffold in `lib/features/right_panel/presentation/right_media_panel.dart`.
- Top menu currently has `File` and `Windows`, but no `Layer` menu.

Known missing bridge/UI pieces for this plan:

- Flutter cannot query the active composition's layer list.
- Flutter cannot rename, delete, reorder, or toggle visibility for native layers.
- Project creation has no explicit project name/root composition name flow.
- Media panel does not list compositions.
- Timeline does not reflect native layers.

## Planned New Types And Functions

Before coding any phase, re-check whether the listed item is still needed. Do not add one-line wrappers or duplicate runtime schemas.

Bridge/read-model types allowed because they cross a real Flutter/native boundary:

- `EngineLayerSnapshot`: Dart read model for one native layer in one composition. Needed so Flutter can render the timeline without guessing native layer state. Not a runtime mirror.
- `EngineCompositionLayerList`: Dart read model for a composition id plus ordered layer summaries. Needed because the timeline watches one active composition's layers.
- `EngineLayerSummary`: C ABI summary element for id, kind, order, name, visibility, lock placeholder, fx count placeholder, and source composition id for composition layers. Justified only at the ABI boundary.
- `EngineCompositionLayerListHeader` or equivalent C ABI query result if the native side uses a two-call copy pattern. Needed to avoid unclear ownership.

Direct bridge/service functions likely needed:

- `EngineService.getCompositionLayers(compositionId)`: fetch ordered layer summaries for timeline state.
- `EngineService.renameLayer(compositionId, layerId, name)`: commit layer rename.
- `EngineService.setLayerVisible(compositionId, layerId, visible)`: commit visibility toggle.
- `EngineService.deleteLayer(compositionId, layerId)`: delete one layer.
- `EngineService.moveLayer(compositionId, layerId, beforeLayerId)` or `moveLayerToIndex(compositionId, layerId, index)`: reorder layers.
- `EngineService.createProject(..., projectName)`: if project naming is not already present when implementation starts.

Native direct functions likely needed:

- `engine_get_composition_layers`: query ordered layer summaries.
- `engine_rename_layer`: mutate layer name.
- `engine_set_layer_visible`: mutate layer visibility.
- `engine_delete_layer`: delete a layer and clear active layer if needed.
- `engine_move_layer`: reorder within one composition.

Flutter feature functions likely needed:

- `TimelinePanelController.applyActiveCompositionLayers(...)`: replace placeholder tracks with native layer rows for the active composition.
- `TimelinePanelController.refreshActiveCompositionLayers()`: read active composition id and fetch layer rows.
- `TimelinePanelController.createRasterLayerAndEditName()`: create a raster layer in the active comp and put that row into local rename/edit mode.
- `TimelinePanelController.renameLayer(...)`, `toggleLayerVisibility(...)`, `deleteLayer(...)`, `moveLayer(...)`, `selectLayer(...)`: semantic timeline commands.
- `MediaPanelController.createComposition(...)`, `renameComposition(...)`, `openComposition(...)`: semantic media commands.

Do not add:

- `LayerManager`, `CompositionManager`, `TimelineRepository`, `MediaRepository`, command envelope types, wrapper services, or serialization-only mirror structs unless a later phase proves a real boundary or repeated nontrivial policy.

## Phase 1: Bridge Layer List And Mutations

Boundary: `EngineCore`, Windows host glue, `lib/shared/engine`.

Work:

- Add a layer-list query for one composition id.
- Return layers in native render/timeline order with stable ids.
- Include enough fields for basic UI:
  - layer id
  - layer kind: raster or composition
  - display name
  - visible flag
  - lock flag if native already has it, otherwise false placeholder
  - fx count if native already has it, otherwise zero placeholder
  - source composition id for composition layers, otherwise zero
- Add direct layer mutation commands:
  - rename
  - set visible
  - delete
  - move/reorder
- After create/delete/reorder/rename/visibility changes, Flutter refreshes the active composition layer list.
- Keep command failure honest. Do not update Dart timeline state as if native succeeded.

Tests:

- Native layer-list query returns empty for an empty root comp.
- Creating a raster layer appears in layer-list query.
- Creating a composition layer reports source composition id.
- Rename, visibility, delete, and reorder mutate the native document and query result.
- Deleting active layer clears active layer or selects a valid remaining layer by explicit native rule.
- Dart `EngineService` parses valid layer lists and rejects malformed responses.

Completion criteria:

- Flutter has direct typed service methods for layer list and layer mutations.
- No timeline UI still depends on fake `timelineTracks` for real project state.

## Phase 2: Timeline Owns Active Composition Layers

Boundary: `lib/features/timeline`, `lib/features/viewport`, `EngineService`.

Work:

- Replace placeholder timeline tracks with rows from `getCompositionLayers(activeCompositionId)`.
- Keep active composition id sourced from engine snapshot/viewport state, not local fake timeline state.
- Timeline root should not watch broad engine state. Watch only:
  - active composition id
  - active layer id or selected row id if tracked in Flutter
  - ordered layer list state
- Empty timeline left placeholder area should still render the `Layers` affordance/header and accept RMB to create a layer.
- Selecting a row calls `setActiveLayer(compositionId, layerId)`.
- Layer row controls:
  - visibility toggle calls native visibility command
  - FX button visible but disabled/placeholder
  - other placeholder buttons render without fake behavior
- Add local row hover/context-menu/open state inside row widgets.

Tests:

- Empty active composition shows no fake layers.
- Creating a layer refreshes and displays one row.
- Row selection calls `setActiveLayer` with active composition id and layer id.
- Visibility toggle calls native command and updates only the target row after refresh.
- Placeholder FX button does not mutate engine state.
- Rebuild test: row hover or context menu open does not rebuild viewport, toolbar, or whole timeline shell.

Completion criteria:

- Timeline displays actual native layers for the active composition.
- Basic layer selection and visibility are wired.

## Phase 3: Layer Creation Entry Points

Boundary: timeline presentation plus top menu.

Work:

- Add `Layer` top-bar menu.
- Add `Layer -> New` action.
- Enable `Layer -> New` only when engine is initialized, project is ready, and there is an active composition.
- RMB on empty left timeline layer area opens a context menu with `New Layer`.
- Both entry points call the same semantic controller command that creates a raster layer in the active composition.
- After creation:
  - refresh active composition layer list
  - select the new layer
  - place the new row into inline rename mode with the generated name selected, if the row is visible
- Keep the inline name draft local to the row/editor widget until commit/cancel.

Tests:

- `Layer -> New` appears in top menu and enables only for a ready project.
- Top menu new layer creates a native raster layer for the active composition.
- RMB empty layer area new layer does the same.
- New row enters edit mode without writing every keystroke to Riverpod or native.
- Commit rename calls `renameLayer`; Escape/cancel leaves native name unchanged.

Completion criteria:

- User can create a basic layer from the timeline empty area or top menu.
- Created layer can be named immediately.

## Phase 4: Rename, Delete, And Reorder Layers

Boundary: timeline rows and native layer mutation commands.

Work:

- RMB row context menu:
  - `Rename`
  - `Delete`
- Delete button/icon on row or row action zone calls the same semantic delete command.
- Keyboard Delete may be added if focus ownership is clear; otherwise defer it.
- Rename uses inline text edit in the layer name cell.
- Reordering:
  - drag rows in the track-name panel
  - commit reorder only on drop
  - call native move/reorder command once per completed drop
  - refresh layer list after success
- Keep drag preview local to the drag widgets.
- Preserve root composition rules. These are composition/media rules, not layer rows.

Tests:

- RMB Rename opens inline editor for one row only.
- Rename commit refreshes row display from native.
- RMB Delete deletes one native layer and removes row after refresh.
- Delete of selected layer clears or moves selection according to native rule.
- Drag reorder commits one native reorder command on drop, not on every pointer move.
- Rebuild test: row drag preview does not rebuild unrelated editor panels.

Completion criteria:

- Timeline supports rename, delete, and reorder for native layers.

## Phase 5: Media Tab Composition List

Boundary: `lib/features/right_panel`, project snapshot state, viewport open command.

Work:

- Replace media scaffold with a composition list sourced from `EngineProjectSnapshot`.
- Root/default composition is always visible.
- Root composition has stable protected behavior:
  - cannot be deleted
  - can be renamed
  - cannot be dragged into another composition
- Composition item displays:
  - name
  - resolution
  - duration/fps compactly
  - root/default indicator for the default/root comp
- Double-click media composition calls `setActiveComposition(id)`, refreshes viewport active state, and refreshes timeline layer list.
- RMB media context menu:
  - `Open`
  - `Rename`
  - `New Composition`
  - `Set As Root/Default` only if the product decision still wants default render target switching
  - no delete until native delete composition exists and root/delete rules are designed
- Rename composition uses existing `renameComposition`.

Tests:

- Media panel shows root composition from snapshot.
- Root remains visible for a one-composition project.
- Root rename calls `renameComposition` and updates snapshot display.
- Double-click non-root composition opens it and refreshes timeline.
- Root item does not start drag.

Completion criteria:

- Media tab presence is real: project compositions are visible, openable, and renameable.

## Phase 6: Precomp Creation And Project Name

Boundary: project startup UI, media panel, engine project creation.

Work:

- Add project name field to new project/create project UI if missing.
- Project name seeds the root composition name on project creation.
- If no project name is supplied, use the existing native default name.
- Renaming the root composition is the project-name edit for now.
- Add `New Composition` command from Media panel and optionally from a top menu once there is a clear menu home.
- New precomp creation:
  - creates an empty composition with chosen/default settings
  - updates project snapshot
  - shows it in Media
  - does not open it unless the user explicitly chooses open or the creation dialog has an explicit open option
- Avoid separate project-name state that can diverge from root comp name.

Tests:

- Creating project with name `Demo` produces root composition named `Demo`.
- Creating project without name keeps current default root naming.
- Renaming root updates media display and any project title surface that reads root name.
- New composition appears in Media and does not become root/default unless explicitly requested.

Completion criteria:

- Project name and root composition name are one visible concept in Flutter.
- Precomp creation is available and shows in Media.

## Phase 7: Drag Composition Into Active Composition

Boundary: media drag source, viewport/timeline drop targets, native composition layer creation.

Work:

- Drag a non-root composition from Media.
- Drop onto active viewport or active timeline layer area.
- On drop:
  - reject if source composition id equals active composition id
  - reject root composition as source
  - call `createCompositionLayer(activeCompositionId, sourceCompositionId)`
  - refresh active composition layer list
  - select the created composition layer
- Let native cycle rejection remain authoritative for deeper cycles.
- Show a local drag preview/drop indicator only in widgets participating in the drag.
- Do not auto-open the dragged composition.

Tests:

- Dragging root comp is disabled.
- Dropping a non-root comp into active viewport creates one composition layer in active composition.
- Dropping source into itself is rejected before native call.
- Native cycle rejection surfaces as command failure and does not update timeline as success.
- Drop refreshes timeline and selects the new layer.

Completion criteria:

- Compositions can be embedded into the active composition from Media by drag/drop.

## Phase 8: Open Different Compositions Cleanly

Boundary: viewport active composition state, timeline refresh, media selection.

Work:

- Opening a composition updates native active composition via `setActiveComposition`.
- After open, query project snapshot or update active composition state directly from known id if native command remains status-only.
- Refresh timeline layers for the newly active composition.
- Media highlights active composition.
- Viewport title/state shows active composition name/size from project snapshot.
- Root/default composition remains visible even when another composition is active.
- Do not change default/root composition simply because a composition is opened.

Tests:

- Opening comp A then comp B updates viewport title and timeline rows independently.
- Layers are composition-local; selecting a layer in comp B does not fake-select stale comp A row.
- Default composition id is unchanged by open.
- Save/load preserves active/default composition behavior already established by native tests.

Completion criteria:

- User can move between project compositions without fake tabs or stale timeline state.

## Phase 9: UX Hardening And Cleanup

Boundary: Flutter UI polish and stale placeholder deletion.

Work:

- Delete fake `timelineTracks` or keep only for tests/story fixtures if explicitly isolated from production.
- Remove dead placeholder media text.
- Ensure top menu action names are honest and disabled when unavailable.
- Keep errors visible through controller state or test-observable failures; do not silently ignore command errors.
- Verify row text fits and truncates correctly at narrow timeline widths.
- Verify drag/drop targets do not shift layout.
- Add targeted widget tests for rebuild discipline around timeline rows, media rows, and top menu actions.

Validation:

```bash
dart run build_runner build --delete-conflicting-outputs
flutter analyze
flutter test -r compact
flutter build windows --debug
```

Native/bridge changes:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
```

Completion criteria:

- No production UI still shows fake layer/media placeholders as real state.
- Timeline and Media rebuild only the widgets whose state changed.
- Flutter/native ownership boundary remains narrow and explicit.

## Final Completion Criteria

- Basic timeline shows native layers for the active composition.
- User can create raster layers from `Layer -> New` and RMB empty layer area.
- User can toggle layer visibility.
- FX and other non-wired row controls are visible placeholders, not fake behavior.
- User can reorder layers.
- User can delete layers.
- User can rename layers through RMB rename or inline name edit after creation.
- Media tab lists project compositions.
- User can create precomps/compositions.
- User can drag a non-root composition into the active viewport/timeline to create a composition layer.
- User can open different project compositions.
- Project name is represented by root composition name.
- Root composition is always visible in Media, renameable, undeletable, and not draggable into other compositions.
- No DTO/envelope/manager/factory layer was introduced without a documented boundary reason.
