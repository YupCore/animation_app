# Native Composition Viewport Progress Tracker

Last updated: 2026-05-18

This file tracks implementation status for `docs/native_composition_viewport_completion_plan.md`.

Use this tracker first before starting a phase, so agents do not re-discover already-landed work.

## Phase Status

- Phase 1: Completed
- Phase 2: Completed
- Phase 3: Completed
- Phase 4: Completed
- Phase 5: Completed
- Phase 6: Completed
- Phase 7: Completed
- Phase 8: Completed
- Phase 9: Completed

## Completed: Phase 1 (Make Compositions Empty And Self-Owned)

Status: Completed and verified by code + tests.

### Implemented

- Root project creation builds one empty root composition (id `1`), with:
  - `default_composition_id = 1`
  - `active_composition_id = 1`
  - no layers
  - no raster layers
  - `active_layer_id = 0`
- Active layer state is composition-local (`Composition::active_layer_id`).
- `ProjectDocument` no longer stores a global active layer id.
- Composition-owned fps/background fields exist and serialize in-place on runtime structs.
- `create_composition()` creates empty detached compositions from params.
- `create_raster_layer()` remains the only raster-layer creation path.
- `create_composition_layer()` remains the composition embedding path and still rejects cycles.
- `validate_raster_layer_schema()` accepts empty compositions and still rejects orphan raster metadata.

### Evidence Pointers

- `EngineCore/include/project/composition.h`
- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/tests/engine_project_document_test.cpp`
- `EngineCore/tests/project_io_test.cpp`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests`

Ran:

- `out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=EngineProjectDocumentTest.*:ProjectIoTest.*:EngineProjectCreateTest.*`

Result:

- 21/21 tests passed.

## Important: Not Part Of Phase 1

Known remaining work (belongs to later phases, not a regression of Phase 1 completion):

- Multi-viewport API still exists in renderer/C ABI (Phase 5 scope).

Resolved later:

- `updateProjectSettings()` no longer mutates active composition as of Phase 3.

## Completed: Phase 2 (Make Renderer Tolerate No Active Raster Layer)

Status: Completed and verified by code + tests.

### Implemented

- `Renderer::setActiveComposition()` accepts empty compositions and clears active layer to `0` when no raster layer exists.
- `Renderer::setActiveLayer()` accepts `0` as an explicit clear and still rejects non-raster layers for nonzero ids.
- `RasterLayerRuntimeTable::ensureActive()` treats active layer `0` as valid no-active-raster state.
- `Renderer::renderFrame()` renders empty compositions without requiring an active paint runtime.
- `Renderer::needsContinuousRendering()` allows dirty output frames even when no active paint runtime exists.
- Pointer routing no-ops successfully when no active raster layer exists and clears brush preview/session state.
- Brush settings commands report explicit no-active-runtime failures instead of creating a layer.
- GL/import tests that need raster payloads now create raster layers explicitly.

### Evidence Pointers

- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/rendering/raster_layer_runtime.cpp`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/image_import_test.cpp`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests`

Ran:

- `ctest --preset x64-debug-tests --output-on-failure`

Result:

- 205/205 tests passed.

## Completed: Phase 3 (Split Project Settings From Composition Settings)

Status: Completed and verified by code + tests.

### Implemented

- `ProjectSettings` now behaves as project defaults/preferences only after project creation.
- `make_project_document()` still seeds the root composition from project settings once.
- `Renderer::updateProjectSettings()` updates project defaults without mutating the active or default composition.
- Composition render truth now comes from `Composition::width`, `height`, `fps_num`, `fps_den`, `duration_frames`, and `bg_rgba`.
- `CompositionRenderer` clears each composition from `Composition::bg_rgba`, not project settings.
- Added explicit composition settings update path:
  - C ABI `EngineCompositionSettingsParams`
  - C ABI `engine_update_composition_settings`
  - Windows lifecycle method `updateCompositionSettings`
  - Dart `EngineService.updateCompositionSettings(...)`
- Composition settings validation rejects invalid params before document mutation.
- First-pass resize behavior rejects size changes for compositions that already have raster layers.
- Updating a composition invalidates that composition plus parent compositions that embed it.
- Existing raster payload/runtime state remains intact when only project defaults change.

### Evidence Pointers

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `test/shared/engine/engine_service_test.dart`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests`
- `flutter build windows --debug`

Ran:

- `ctest --preset x64-debug-tests --output-on-failure`
- `flutter analyze`
- `flutter test -r compact`

Result:

- Native: 211/211 tests passed.
- Flutter analyze: no issues found.
- Flutter tests: all tests passed.
- Windows debug app built successfully.

## Completed: Phase 4 (Project Snapshot For Media And Open-On-Load)

Status: Completed and verified by code + tests.

### Implemented

- Added a two-call native project snapshot query:
  - C ABI `EngineProjectSnapshot`
  - C ABI `EngineCompositionSummary`
  - C ABI `engine_get_project_snapshot`
- Snapshot reports:
  - default composition id
  - active composition id
  - composition count
  - composition id/name/settings/background per composition
- Added runtime-owned `Composition::name`, serialized in-place with `Composition`.
- New/root compositions receive direct default names such as `Composition 1`.
- Project load opens the default composition as active runtime state.
- Windows lifecycle channel exposes explicit `getProjectSnapshot`.
- Windows `createProject` and `load` responses include `projectSnapshot`.
- Dart `EngineService` parses/stores `EngineProjectSnapshot`.
- Viewport controller can apply native snapshot ids directly instead of guessing ids for create/load sync.

### Evidence Pointers

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/project/composition.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/src/rendering/renderer.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_project_snapshot.dart`
- `lib/shared/engine/engine_service.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/editor_shell/application/project_startup_controller.dart`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/engine_project_create_test.cpp`
- `test/shared/engine/engine_service_test.dart`
- `test/features/viewport/application/viewport_panel_controller_test.dart`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests`
- `cmake --build --preset x64-debug-tests --target engine_gl_tests`
- `flutter build windows --debug`

Ran:

- `engine_core_tests.exe --gtest_filter=EngineProjectCreateTest.*:ProjectIoTest.*`
- `engine_gl_tests.exe --gtest_filter=EngineCommandFixture.ProjectSnapshot*:EngineCommandFixture.LoadProjectSnapshotOpensDefaultComposition`
- `ctest --preset x64-debug-tests --output-on-failure`
- `flutter analyze`
- `flutter test -r compact`

Result:

- Native targeted project/IO tests: 13/13 passed.
- Native targeted GL snapshot tests: 3/3 passed.
- Native full CTest: 216/216 passed.
- Flutter analyze: no issues found.
- Flutter tests: all tests passed.
- Windows debug app built successfully.

## Completed: Phase 5 (Collapse To One Native Viewport)

Status: Completed and verified by code + tests.

### Implemented

- Removed native multi-viewport C ABI surface:
  - `EngineViewportRenderParams`
  - `engine_create_viewport`
  - `engine_resize_viewport`
  - `engine_set_viewport_composition`
  - `engine_render_viewport_frame`
  - `engine_render_viewport_frame_v2`
  - `engine_destroy_viewport`
- Removed renderer-side multi-viewport storage and APIs (`RenderViewport` and related methods).
- Windows host plugin now owns a single texture record/buffer pair instead of per-viewport record vectors.
- Windows render loop now renders via `engine_render_frame` into the single texture.
- Lifecycle channel removed viewport-texture methods (`createViewportTexture`, `resizeViewportTexture`, `setViewportComposition`, `destroyViewportTexture`).
- Dart `EngineService` no longer exposes multi-viewport texture APIs.
- Viewport Flutter UI now uses one native texture id and switches active composition via `setActiveComposition`.

### Evidence Pointers

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `windows/runner/engine_plugin.h`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/viewport/domain/viewport_panel_state.dart`
- `EngineCore/tests/engine_command_test.cpp`
- `test/shared/engine/engine_service_test.dart`
- `test/features/viewport/application/viewport_panel_controller_test.dart`
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_gl_tests`
- `flutter build windows --debug`

Ran:

- `out\\build\\x64-debug-tests\\tests\\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.RenderFrame*`
- `flutter analyze`
- `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/viewport/application/viewport_panel_controller_test.dart test/features/viewport/presentation/viewport_panel_widget_test.dart`

Result:

- Native targeted render command tests passed.
- Flutter analyze passed.
- Targeted Flutter tests passed.
- Windows debug app built successfully.

## Completed: Phase 6 (Media-Ready Commands Without Media UI)

Status: Completed and verified by code + tests.

### Implemented

- `createComposition` lifecycle command now returns:
  - `compositionId`
  - updated `projectSnapshot`
- `setDefaultComposition` lifecycle command now returns updated `projectSnapshot`.
- Added explicit composition rename command path:
  - native document/runtime mutation `rename_composition(...)`
  - renderer command `Renderer::renameComposition(...)`
  - C ABI `engine_rename_composition(...)`
  - Windows lifecycle method `renameComposition`
  - Dart `EngineService.renameComposition(...)`
- `createCompositionLayer` and `createRasterLayer` remain direct typed commands with explicit ids and no implicit layer creation.
- Service state now updates `projectSnapshot` immediately after create/default/rename composition commands.

### Evidence Pointers

- `EngineCore/include/project/project_document.h`
- `EngineCore/src/project/project_document.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `windows/runner/engine_plugin.cpp`
- `lib/shared/engine/engine_service.dart`
- `EngineCore/tests/engine_command_test.cpp`
- `test/shared/engine/engine_service_test.dart`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests`
- `cmake --build --preset x64-debug-tests --target engine_gl_tests`
- `flutter build windows --debug`

Ran:

- `out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.ProjectCompositionAndLayerCommandsCrossAbi:EngineCommandFixture.CreateCompositionLayerRejectsMissingCompositionIds:EngineCommandFixture.RenameCompositionUpdatesSnapshot:EngineCommandFixture.ChildCompositionSettingsInvalidateParentRender`
- `flutter test -r compact test/shared/engine/engine_service_test.dart`

Result:

- Native targeted command tests passed (including cycle rejection, missing-id rejection, empty-child render behavior via existing coverage, and rename snapshot sync).
- Dart typed command/snapshot tests passed.
- Windows debug app built successfully.

## Completed: Phase 7 (Save/Load And Cache Invalidation Audit)

Status: Completed and verified by code + tests.

### Implemented

- Project load now preserves serialized `active_composition_id` instead of forcing active to default composition.
- Save/load topology validation now rejects composition-layer cycles in serialized documents.
- Corrupt load rejection now covers cycle corruption in the document chunk, not only missing references.
- Frame cache key now includes explicit composition settings/background revision identity (`width/height/fps/duration/bg` hash), in addition to composition id, frame, composition revision, recursive layer stack revision, and onion skin revision.
- Parent invalidation on child composition changes remains explicit via `invalidateCompositionAndParents(...)` traversal; regression coverage retained.

### Evidence Pointers

- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/io/project_io.cpp`
- `EngineCore/include/rendering/frame_cache.h`
- `EngineCore/src/rendering/composition_renderer.cpp`
- `EngineCore/tests/project_io_test.cpp`
- `EngineCore/tests/engine_command_test.cpp`

### Verification Run (2026-05-18)

Built:

- `cmake --build --preset x64-debug-tests --target engine_core_tests`
- `cmake --build --preset x64-debug-tests --target engine_gl_tests`

Ran:

- `out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=ProjectIoTest.*`
- `out\build\x64-debug-tests\tests\engine_core_tests.exe --gtest_filter=CompositionRendererTest.*`
- `out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=EngineCommandFixture.LoadProjectSnapshotPreservesSavedActiveComposition:EngineCommandFixture.ChildCompositionSettingsInvalidateParentRender`

Result:

- Project IO suite: 8/8 passed.
- Composition renderer unit suite: 6/6 passed.
- Targeted GL command regression suite: 2/2 passed.

## Completed: Phase 8 (Deferred Flutter UI Wiring Plan)

Status: Completed and tracked in `docs/flutter_ui_wiring_progress.md`.

### Implemented

- Deferred Flutter UI wiring phases 1-9 are marked complete in the dedicated tracker.
- Timeline, media panel, viewport, top menu, Flutter engine service, Windows host glue, and native layer command wiring are covered by the Flutter UI wiring tracker.

### Evidence Pointers

- `docs/flutter_ui_wiring_plan.md`
- `docs/flutter_ui_wiring_progress.md`
- `lib/features/timeline`
- `lib/features/right_panel/presentation/right_media_panel.dart`
- `lib/features/viewport`
- `lib/shared/engine/engine_service.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/src/engine_api.cpp`

## Completed: Phase 9 (Simplification And Deletion Pass)

Status: Completed and verified by code + targeted tests.

### Implemented

- Removed the remaining fake Flutter viewport composition tab model:
  - `ViewportPanelState` now tracks one active native composition id/title/size.
  - `ViewportPanelController` no longer creates `comp-N` ids or local fake compositions.
  - `DockedEditorShell` builds one active viewport item instead of composition viewport tabs.
  - `ViewportPanel` no longer accepts a composition id override; it renders the active snapshot composition.
- Removed project-settings fallback resizing from viewport startup flow. Create/load now require the bridge project snapshot that Phase 4 introduced; project settings updates no longer resize viewport state.
- Removed the deprecated Dart `EngineService.resize(...)` forwarding wrapper; callers use `resizeOutput(...)` directly.
- Removed the native `rendering/canvas.h` compatibility alias. Tests now use `PaintLayerRuntime` directly.
- Renamed the stale explicit-frame GL test wording away from "two viewport outputs" while preserving explicit frame/output coverage.
- Updated Flutter guidance examples away from viewport-tab terminology.

### Evidence Pointers

- `lib/features/viewport/domain/viewport_panel_state.dart`
- `lib/features/viewport/application/viewport_panel_controller.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `lib/features/editor_shell/presentation/docked_editor_layout.dart`
- `lib/features/editor_shell/presentation/docked_editor_shell.dart`
- `lib/features/editor_shell/application/project_startup_controller.dart`
- `lib/shared/engine/engine_service.dart`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/gl_resource_lifecycle_test.cpp`
- `docs/flutter_guidance.md`
- `test/features/viewport/application/viewport_panel_controller_test.dart`
- `test/features/editor_shell/presentation/docked_editor_shell_widget_test.dart`

### Verification Run (2026-05-18)

Ran:

- `dart format ...`
- `flutter analyze`
- `flutter test -r compact test/features/viewport/application/viewport_panel_controller_test.dart test/features/viewport/presentation/viewport_panel_widget_test.dart test/features/editor_shell/application/project_startup_controller_test.dart test/features/editor_shell/presentation/docked_editor_shell_widget_test.dart test/shared/engine/engine_service_test.dart test/widget_test.dart`
- `cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests`
- `out\build\x64-debug-tests\tests\engine_gl_tests.exe --gtest_filter=WglOpenGLFixture.SameCompositionCanPresentExplicitFramesToSeparateOutputs:GlLifecycleFixture.PaintLayerRuntimeDirectContextRestoreKeepsPaintingUsable:GlLifecycleFixture.BrushSettingsRejectInvalidTextureWithoutChangingSettings`
- `ctest --preset x64-debug-tests --output-on-failure`
- `flutter build windows --debug`

Result:

- Flutter analyze: no issues found.
- Targeted Flutter tests: all tests passed.
- Native build: `engine_core_tests` and `engine_gl_tests` built successfully.
- Targeted native GL tests: 3/3 passed.
- Native CTest: 219/219 passed.
- Windows debug app built successfully.
