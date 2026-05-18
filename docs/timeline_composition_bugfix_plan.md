# Timeline And Composition Bugfix Plan

## Purpose

Fix the regressions left after `docs/flutter_ui_wiring_plan.md` landed:

- invisible active layers still accept paint input
- layer rename edit field is too small and rename does not start on double-click
- timeline layer area is a fixed row layout instead of a resizable table
- new composition creation is only discoverable through an existing composition row context menu
- active composition, root/default composition, viewport rendering, and timeline refresh are not using one clean rule

This is a bugfix plan, not another architecture pass. Keep the changes local to timeline UI, media/top menu commands, viewport input gating, and the existing native renderer/bridge functions.

## Current Facts From Code

- Timeline rows are currently built in `lib/features/timeline/presentation/track_names_panel.dart` as one fixed `Row` for the header and one fixed `Row` per layer.
- Inline layer rename already exists in `_TimelineLayerRow`, but only context-menu/create flows call `_startInlineRename()`.
- Viewport pointer forwarding in `lib/features/viewport/application/viewport_input_session.dart` gates on tool and project readiness, not active layer visibility/editability.
- Native rendering input and presentation disagree: `Renderer::renderActiveCompositionFrame()` renders `default_composition_id`, while pointer routing and timeline state use `active_composition_id`.
- `RasterLayerRuntimeTable::active()` resolves active raster payload without checking `Layer::visible`, so an already-created active runtime can still receive pointer events after the layer is hidden.
- `MediaPanelController.createComposition()` can create a composition without opening it, but only media-row context menus expose it.

## Planned New Types And Functions

Do not add C++ DTOs, mirrored structs, manager classes, factories, or generic bridge envelopes for this work.

Planned Dart additions:

- `TopMenuActionId.newComposition`: needed because top menu actions are enum-addressed. This is a UI command id, not a bridge schema.
- `Composition` top menu group in `buildTopMenuGroups(...)`: needed to expose `Composition -> New Composition` without requiring an existing media row.
- Private timeline table widgets in `track_names_panel.dart`:
  - `_TimelineLayerTable`: keeps header and rows using the same column widths.
  - `_TimelineLayerHeaderRow`: renders the upper table header.
  - `_TimelineLayerTableRow`: renders one layer row using the same cells.
  - `_TimelineColumnResizeHandle`: owns local drag state for a column separator.
  These are presentation widgets only. They remove repeated nontrivial layout math between header and rows.
- `ViewportInputContext.activeLayerAcceptsInput`: needed so the input session can reject paint before posting pointer batches when Flutter already knows the active layer is hidden or non-raster.
- Add an `activeLayerAcceptsInput` parameter to existing `canForwardEngineViewportPointer(...)`: the function enforces pointer forwarding rules, so this is an invariant, not a wrapper.

Planned native additions:

- No new native types.
- No new native bridge functions.
- Existing native functions will be changed in place:
  - `Renderer::renderActiveCompositionFrame()`
  - `Renderer::setActiveComposition(...)`
  - `Renderer::setActiveLayer(...)`
  - `Renderer::setLayerVisible(...)`
  - `resolve_active_raster_payload_id(...)`
  - `RasterLayerRuntimeTable::active(...)`

If implementation discovers that a new helper is needed, it must either remove repeated nontrivial logic or enforce one documented invariant. One-line aliases are not allowed.

## Phase 1: Native Truth For Active Composition And Hidden Layers

Goal: native must be correct even if Flutter UI state is stale.

Work:

- Change viewport presentation to render `active_composition_id`, not `default_composition_id`.
- Keep `default_composition_id` as the root/export target only. `Set As Root` must not change which composition is open in the viewport.
- Make active hidden raster layers non-editable:
  - `resolve_active_raster_payload_id(...)` should fail for hidden active raster layers, or callers must explicitly check visibility before returning an active paint runtime.
  - `routePointerToActiveRasterLayer(...)` should treat a hidden active layer like no editable runtime, clear preview/edit state, and return success without painting.
  - `setLayerVisible(..., false)` should reset paint edit session and brush preview when hiding the active layer.
- Do not make `setActiveComposition(...)` fail just because the remembered active layer in that composition is hidden. Opening a composition must stay cheap and reliable.
- Do not auto-select a different layer behind the user's back solely because the selected layer is hidden. Selection and editability are different states.

Tests:

- Native: hiding the active raster layer then posting down/move/up leaves pixels unchanged.
- Native: hiding the active raster layer does not make `engine_set_active_composition` fail when reopening that composition.
- Native: render frame displays active composition content, not root/default content.
- Native: `engine_set_default_composition` changes snapshot default id but does not change active composition id or viewport render target.

## Phase 2: Flutter Input Guard Mirrors Native Guard

Goal: UI stops sending obvious bad paint input before it crosses the bridge.

Work:

- Derive `activeLayerAcceptsInput` in `ViewportPanel` from the smallest available watch:
  - active layer id from `timelinePanelControllerProvider`
  - matching active layer snapshot visible flag and kind
  - project/engine readiness
- Pass `activeLayerAcceptsInput` into `ViewportInputContext`.
- Update `canForwardEngineViewportPointer(...)` so pointer down and hover require an editable active layer.
- If a layer is hidden during an active stroke, cancel the forwarded stroke and clear session state. Do not let the next move/up commit a stroke.
- Keep this as a UI fast-fail only. Native remains authoritative from Phase 1.

Tests:

- Flutter input session: hidden active layer rejects down/move/up and hover.
- Flutter input session: hiding a layer mid-stroke posts cancel once and no later move/up paint event.
- Viewport widget/controller test: visibility toggle causes only viewport input listener and target row leaves to rebuild, not the whole editor shell.

## Phase 3: Layer Rename Usability

Goal: layer rename is visible, properly sized, and starts on double-click.

Work:

- Add `onDoubleTap` on the layer name cell or row name region to call `_startInlineRename()`.
- Keep single-click row selection.
- Give inline layer `TextField` a stable minimum width, full row-safe height, compact text style, visible foreground, visible cursor, and dense padding.
- Do not write keystrokes to Riverpod or native. Commit only on Enter/focus loss; Escape cancels.
- Keep the draft controller local to `_TimelineLayerRowState` or the new row-table state.

Tests:

- Double-clicking a layer name shows `timeline-layer-name-input-<id>`.
- Rename input has nonzero width and a height that fits inside `AppDims.timelineTrackRowHeight`.
- Enter commits exactly one `renameLayer` call.
- Escape cancels and does not call native.

## Phase 4: Timeline Layer Table With Resizable Columns

Goal: timeline upper header and layer rows become one aligned table with user-adjustable column widths.

Work:

- Replace fixed header/row `Row` layout in `TrackNamesPanel` with a table-like layout that uses shared column widths.
- Columns:
  - visibility
  - sound placeholder
  - lock placeholder
  - order/index
  - layer name
  - delete action
  - FX placeholder
  - mode/kind
- Add resize handles between meaningful columns, especially visibility/index/name/mode.
- Store draft column widths as local widget state in the timeline panel/table. Do not add a Riverpod provider unless widths must persist across sessions.
- Enforce per-column min widths so icons and rename text never become invisible.
- The left timeline panel can remain one Flutter widget tree, but header and rows must share the same width source.
- Keep drag/drop row reorder behavior intact.

Tests:

- Header icon cells and row cells align after initial layout.
- Dragging a resize handle changes the name column width and preserves min widths.
- Narrow layout still shows visibility button and a usable rename field.
- Row hover, context menu, and resize drag do not dirty viewport, toolbar, or right panel.

## Phase 5: Composition Top Menu Command

Goal: creating a composition is available without clicking an existing composition.

Work:

- Add top menu group `Composition`.
- Add `Composition -> New Composition`.
- Enable it only when engine is initialized and a project is ready.
- Wire it to the existing `MediaPanelController.createComposition()` command.
- After creation, refresh project snapshot. Do not automatically set it active/root unless the command is later renamed to make that behavior explicit.
- Keep media-row context menu `New Composition`, but both entry points call the same controller command.

Tests:

- Top menu model includes `Composition -> New Composition`.
- Action is disabled without a ready project.
- Running the action creates one composition using active/default composition settings.
- Running the action does not call `setActiveComposition` or `setDefaultComposition`.

## Phase 6: Composition Open And Root Semantics Cleanup

Goal: switching comps, setting root, viewport title, media highlight, and timeline rows all agree.

Rules:

- `activeCompositionId` means open in viewport and timeline.
- `defaultCompositionId` means root/export composition.
- Opening a composition must never set root/default.
- Setting root/default must never open that composition.

Work:

- Prefer returning `projectSnapshot` from native/host `setActiveComposition` just like `setDefaultComposition` does. If host change is too large, immediately call `getProjectSnapshot()` after active switch, as `MediaPanelController.openComposition(...)` already does.
- Remove any Dart-only snapshot patching that can diverge from native truth after `setActiveComposition`.
- Update media highlight from snapshot active id.
- Update viewport title/size from snapshot active id.
- Refresh timeline rows only for the active composition after native open succeeds.
- Rename context label from `Set As Root` to `Set As Render Root` or similar if the product keeps this command visible, so users do not expect it to open the comp.

Tests:

- Open comp A, then comp B: viewport title, viewport size, active media highlight, and timeline rows all follow B.
- Set comp B as root while comp A is open: root badge moves to B, active highlight remains on A, timeline remains comp A.
- Save/load preserves both active and default ids without making them collapse to one id.
- Failed native open does not update viewport/timeline/media state optimistically.

## Phase 7: End-To-End Manual Check

Manual scenario after tests pass:

1. Create project.
2. Create two raster layers.
3. Hide the active layer.
4. Try drawing in viewport. No paint appears.
5. Double-click layer name. Rename field is visible and editable.
6. Resize timeline columns. Header and rows stay aligned.
7. Use `Composition -> New Composition`. New comp appears in Media without selecting/rooting it.
8. Open the new comp from Media. Viewport and timeline switch cleanly.
9. Set the new comp as render root while another comp is open. App does not freeze; root badge changes only.

## Validation Commands

Flutter:

```bash
dart run build_runner build --delete-conflicting-outputs
flutter analyze
flutter test -r compact test/features/timeline test/features/viewport test/features/right_panel test/features/editor_shell test/shared/engine
flutter test -r compact
flutter build windows --debug
```

Native:

```cmd
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
```

## Completion Criteria

- Invisible active layer cannot receive paint input from Flutter or native.
- Layer rename starts on double-click and the edit field is visible at current narrow timeline widths.
- Timeline layer list behaves like a resizable table with aligned header and rows.
- `Composition -> New Composition` exists and works without an existing composition row context menu.
- Viewport renders active composition.
- Root/default composition remains a separate render/export target concept.
- Setting another composition as root does not freeze the project.
- No duplicated schema structs, DTO/envelope layer, manager/factory class, or heap allocation-heavy serialization path is introduced.
