# Deferred Flutter UI Wiring Progress Tracker

Last updated: 2026-05-18

This file tracks implementation status for `docs/flutter_ui_wiring_plan.md`.

Use this tracker before starting a phase so agents do not re-discover already-landed work.

## Phase Status

- Phase 1: Complete
- Phase 2: Complete
- Phase 3: Complete
- Phase 4: Complete
- Phase 5: Complete
- Phase 6: Complete
- Phase 7: Complete
- Phase 8: Complete
- Phase 9: Complete

## Current Baseline

Already available from earlier native/bridge work:

- Project snapshot with composition summaries.
- Direct composition commands:
  - create composition
  - rename composition
  - set default composition
  - set active composition
- Direct layer creation commands:
  - create raster layer
  - create composition layer
  - set active layer
- Single active native viewport texture path.

Current UI cleanup baseline:

- Timeline renders native layer rows and surfaces layer-query/command errors.
- Media panel renders project compositions and honest empty-project state.
- Top menu includes an enabled/disabled `Layer -> New Layer` action.

## Phase 1 Notes: Bridge Layer List And Mutations

Status: Complete.

Planned evidence pointers:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/shared/engine/engine_layer_snapshot.dart`
- `test/shared/engine/engine_service_test.dart`

Verification to record after implementation:

- `flutter test -r compact test/shared/engine/engine_service_test.dart`
- `flutter test -r compact test/shared/engine`
- `flutter analyze`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests && out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.CompositionLayerListAndMutationsUseNativeDocument"`
- `flutter build windows --debug`

## Phase 2 Notes: Timeline Owns Active Composition Layers

Status: Complete.

Planned evidence pointers:

- `lib/features/timeline/domain/timeline_panel_state.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/timeline_panel.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `test/features/timeline/application/timeline_panel_controller_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Verification:

- `flutter test -r compact test/features/timeline`
- `flutter test -r compact test/shared/engine`
- `flutter analyze`
- `flutter test -r compact`

Implementation notes:

- Timeline state now stores active composition id, active layer id, and native `EngineLayerSnapshot` rows.
- Dead fake timeline domain models were deleted.
- Timeline rows refresh from `EngineService.getCompositionLayers(activeCompositionId)`.
- Row select calls `setActiveLayer`; visibility button calls `setLayerVisible` and refreshes.
- FX/sound/lock controls remain visible placeholders and absorb taps without mutating engine state.
- Fake `[WhiteSolid]` / `[BlackSolid]` production rows were removed.

## Phase 3 Notes: Layer Creation Entry Points

Status: Complete.

Planned evidence pointers:

- `lib/features/editor_shell/domain/top_menu_models.dart`
- `lib/features/editor_shell/application/top_menu_controller.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `test/features/editor_shell/application/top_menu_controller_test.dart`
- `test/features/editor_shell/domain/top_menu_models_test.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`

Verification to record after implementation:

- Top menu model/controller tests.
- Timeline context-menu tests.
- Inline create-name edit tests.

Verification run:

- `flutter test -r compact test/features/editor_shell/domain/top_menu_models_test.dart test/features/editor_shell/application/top_menu_controller_test.dart test/features/timeline/application/timeline_panel_controller_test.dart test/features/timeline/presentation/timeline_panel_widget_test.dart`

Implementation notes:

- Added `Layer` top menu with `New` action gated by engine initialized + project ready + active composition.
- Wired top-menu new layer and empty-layer-area RMB `New Layer` to one semantic command: `TimelinePanelController.createRasterLayerAndEditName()`.
- Layer creation now:
  - creates native raster layer in active composition
  - selects new native layer
  - refreshes active composition layer list
  - triggers one-shot inline rename on the created row.
- Inline rename draft stays local in row widget; commit calls `renameLayer`; Escape cancels without native rename.

## Phase 4 Notes: Rename, Delete, And Reorder Layers

Status: Complete.

Planned evidence pointers:

- Timeline controller/domain/presentation files.
- Engine layer mutation command files from Phase 1.
- Timeline widget tests.

Verification:

- Rename/delete/reorder controller tests.
- Drag/drop row widget tests.
- Native mutation tests from Phase 1 still cover direct native layer mutations.

Verification run:

- `flutter test -r compact test/features/timeline/application/timeline_panel_controller_test.dart test/features/timeline/presentation/timeline_panel_widget_test.dart`
- `flutter analyze`
- `flutter test -r compact`

Implementation notes:

- Added row RMB menu actions for `Rename` and `Delete`.
- Delete also has a row action button, both paths call `TimelinePanelController.deleteLayer(...)`.
- Rename stays inline and local until commit/cancel.
- Row drag/drop uses local drag/drop widget state and calls `moveLayerToIndex(...)` once on drop.
- `moveLayerToIndex(...)` computes native `beforeLayerId` from current ordered rows, then refreshes from native after success.

## Phase 5 Notes: Media Tab Composition List

Status: Complete.

Planned evidence pointers:

- `lib/features/right_panel/presentation/right_media_panel.dart`
- possible `lib/features/right_panel/application/media_panel_controller.dart`
- possible `lib/features/right_panel/domain/media_panel_state.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `test/features/right_panel/presentation/right_media_panel_widget_test.dart`

Verification to record after implementation:

- Media panel displays root/default composition.
- Double-click open tests.
- Root non-drag tests.

Verification run:

- `flutter test -r compact test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `flutter test -r compact test/features/right_panel test/features/timeline test/features/viewport/application/viewport_panel_controller_test.dart`
- `flutter analyze`

Implementation notes:

- Media panel now renders project compositions from `EngineProjectSnapshot`.
- Root/default composition is always visible, marked `ROOT`, renameable, and has no drag source.
- Composition rows show name, resolution, duration, and fps.
- Double-click/Open calls `setActiveComposition`, refreshes the project snapshot, applies viewport active composition metadata, and refreshes timeline layers.
- Row rename uses local inline text draft and commits through `renameComposition`.
- Context menu includes Open, Rename, disabled New Composition placeholder for Phase 6, and Set As Root for non-default compositions.

## Phase 6 Notes: Precomp Creation And Project Name

Status: Complete.

Planned evidence pointers:

- `lib/features/editor_shell/presentation/project_settings_form.dart`
- `lib/features/editor_shell/application/project_startup_controller.dart`
- `lib/shared/engine/engine_project_settings.dart`
- `lib/shared/engine/engine_service.dart`
- native/host project creation files if project name must cross bridge.

Verification to record after implementation:

- Create project with name test.
- Root rename/project title sync test.
- New composition appears in Media test.

Verification run:

- `flutter test -r compact test/features/editor_shell/application/project_startup_controller_test.dart test/features/editor_shell/presentation/project_settings_form_test.dart test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `flutter analyze`
- `flutter test -r compact`

Implementation notes:

- New Project UI now has an optional project name field.
- Project creation keeps the native default root name when the name field is blank.
- Named project creation renames the root/default composition after native project creation, then applies the refreshed snapshot to viewport state.
- Root composition rename remains the visible project-name edit path.
- Media context menu `New Composition` creates an empty composition from current active/default composition settings, refreshes the project snapshot, and does not open or root the new composition.

## Phase 7 Notes: Drag Composition Into Active Composition

Status: Complete.

Planned evidence pointers:

- Media panel drag source widgets.
- Timeline/viewport drop target widgets.
- `TimelinePanelController`.
- `ViewportPanel`.

Verification to record after implementation:

- Root drag disabled.
- Drop non-root comp creates composition layer.
- Self-drop rejected.
- Native cycle rejection surfaced.

Verification run:

- `flutter test -r compact test/features/timeline/application/timeline_panel_controller_test.dart test/features/right_panel/presentation/right_media_panel_widget_test.dart test/features/viewport/presentation/viewport_panel_widget_test.dart`
- `flutter analyze`

Implementation notes:

- Media rows now expose a drag source only for non-root compositions.
- Composition drag payloads use `EngineCompositionSnapshot`, not `int`, so they cannot collide with timeline layer reorder drags.
- Timeline and viewport are composition drop targets with local hover indicators.
- Drop handling rejects root/default, invalid, and active-composition/self drops before native calls.
- Successful drops call `createCompositionLayer(activeCompositionId, sourceCompositionId)`, select the created layer, and refresh active timeline rows.
- Native cycle rejection remains authoritative; controller catches the failure and exposes it through timeline state without refreshing as success.

## Phase 8 Notes: Open Different Compositions Cleanly

Status: Complete.

Planned evidence pointers:

- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/timeline/application/timeline_panel_controller.dart`
- Media panel controller/widgets.
- `lib/shared/engine/engine_service.dart`

Verification to record after implementation:

- Open different comps updates viewport and timeline.
- Default/root unchanged by open.
- Active media highlight test.

Verification run:

- `flutter test -r compact test/features/right_panel/presentation/right_media_panel_widget_test.dart test/features/viewport/presentation/viewport_panel_widget_test.dart test/features/timeline/application/timeline_panel_controller_test.dart test/shared/engine/engine_service_test.dart`
- `dart analyze lib/shared/engine/engine_service.dart lib/features/viewport/presentation/viewport_panel.dart lib/features/right_panel/presentation/right_media_panel.dart test/test_helpers/app_harness.dart test/features/right_panel/presentation/right_media_panel_widget_test.dart test/shared/engine/engine_service_test.dart`

Implementation notes:

- `setActiveComposition` now updates the cached project snapshot active id after native success when the composition exists locally, without changing the default/root id.
- Media open still performs the native open, refreshes project snapshot, applies viewport active composition metadata, and refreshes timeline rows.
- Viewport no longer re-sends `setActiveComposition` from a post-frame presentation sync; composition opens are driven by controller commands.
- Media rows expose a testable active marker while keeping the existing background highlight.
- Test harness layer queries are composition-local, so Phase 8 tests can catch stale timeline rows.

## Phase 9 Notes: UX Hardening And Cleanup

Status: Complete.

Planned evidence pointers:

- `lib/features/timeline/presentation/timeline_panel.dart`
- `lib/features/timeline/presentation/track_names_panel.dart`
- `lib/features/right_panel/presentation/right_media_panel.dart`
- `lib/features/editor_shell/domain/top_menu_models.dart`
- `test/features/timeline/presentation/timeline_panel_widget_test.dart`
- `test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `test/features/editor_shell/presentation/editor_rebuild_churn_test.dart`
- `test/test_helpers/rebuild_log.dart`

Verification to record after implementation:

- `dart run build_runner build --delete-conflicting-outputs`
- `flutter analyze`
- `flutter test -r compact`
- Native CTest if bridge/native changed.
- `flutter build windows --debug`

Verification run:

- `dart run build_runner build --delete-conflicting-outputs`
- `flutter analyze`
- `flutter test -r compact`
- `flutter build windows --debug`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`

Implementation notes:

- Timeline command/query errors now render through a compact timeline error banner.
- Timeline row/header layout switches to a compact narrow-width presentation so long names truncate instead of overflowing.
- Media panel no-project state no longer says placeholder media exists.
- Top menu action label is explicit: `Layer -> New Layer`.
- Added rebuild regression coverage for timeline row hover, media row hover, and top-menu layer creation.
- Added layout/drag hardening tests for narrow timeline rows and composition drag hover.
