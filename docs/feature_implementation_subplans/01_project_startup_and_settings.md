# Subplan 01: Project Startup And Settings

## Scope

Add a startup project creation/open flow and a File menu settings window for editing current project/composition properties: canvas size, frame rate, duration, and background color. This is the base for later settings categories.

## Current Anchors

- Native durable state: `ProjectSettings`, `ProjectDocument`, `Composition`.
- Native C ABI: `engine_create_project`.
- Existing Flutter bridge: `EngineService.init`, `save`, `load`, `resizeOutput`.
- Existing File menu: open/save/save-as only.
- Viewport currently initializes engine automatically from layout and uses `ViewportPanelState.activeComposition` as a Dart-only placeholder.

## Proposed Additions And Why

- `EngineProjectSettings` Dart value: one small app-owned settings value for dialog state and typed bridge calls. Needed because UI cannot depend on C structs or untyped maps.
- `EngineService.createProject(...)`: explicit typed bridge command. Needed to reach existing `engine_create_project`.
- `EngineService.projectSettings` or active-project provider field: shared UI state for viewport/timeline/settings. Needed so viewport does not keep stale composition size after native project creation.
- `EngineProjectCreateParams` C ABI already exists; extend only if new fields are required.
- Windows plugin `createProject` method: direct method-channel handler. Needed because Dart cannot call C ABI directly.
- `ProjectStartupController`: owns startup choice state and create/open orchestration. Needed because startup dialog lifecycle spans engine init, file picker, and bridge calls; it is not a forwarding wrapper and must enforce "no editable document, no editor commands".
- `ProjectSettingsDialog` widget: production Flutter UI, not ImGui. Needed for create/edit settings.

Do not add a project repository. File picker and engine bridge are already concrete boundaries.

## Handoff To Later Tracks

Track 01 must leave one authoritative Dart-side active project state that later panels can watch narrowly:

- Project readiness: no editable commands until create/load succeeds.
- Current file path: nullable until saved or loaded.
- Composition settings: width, height, fps, duration frames, background color.
- Viewport output size: separate from document/canvas size.
- Active frame range: initial range for timeline ruler and scrub bounds.

All state updates must happen after native success. Failed create/load/update commands should surface as UI errors and must not update active project state.

## Phase 1: Bridge Create Project

Status: Complete.

- Add typed `createProject` method to `EngineService`.
- Add lifecycle method `createProject` in `windows/runner/engine_plugin.cpp`.
- Parse width/height/fps/duration/background once in Windows glue, fill `EngineProjectCreateParams`, call `engine_create_project`.
- Add Flutter bridge tests for success payload shape and failure propagation where practical.
- Add native/host argument validation tests if host parsing is made testable without WGL.

Exit:

- Dart can create a project after engine init.
- Native validation errors surface as `PlatformException`, not silent state updates.

Completed notes:

- `EngineProjectSettings` is the single Dart-side settings value for startup dialogs and bridge payloads.
- Windows host glue parses create-project arguments strictly, calls `engine_create_project`, then returns the native settings snapshot.
- `engine_get_project_settings` reuses the existing `EngineProjectCreateParams` ABI struct so native does not gain a duplicate settings schema.
- Dart bridge tests cover create-project payloads, native failures, and returned settings state.

## Phase 2: Startup Flow

Status: Complete.

- Stop treating `ViewportPanel` layout as the only project creation path.
- On app startup, initialize engine with viewport output size when viewport appears, but block editor interaction behind project state until user creates/opens project.
- Show startup dialog with New Project and Open Project.
- New Project opens settings form with presets and custom fields.
- Open Project reuses existing file picker and `EngineService.load`.
- After create/load, update Dart active project/composition state and viewport composition size.

Exit:

- Fresh app does not silently rely on default project state for real work.
- Tests cover create flow state transitions without launching native if possible through provider overrides.

Completed notes:

- `ProjectStartupOverlay` blocks editor work until `EngineState.projectReady` is true.
- `ProjectStartupController` updates viewport composition size only after native create/load succeeds.
- `ViewportPanel` now keeps viewport output resize separate from document canvas size and gates input forwarding on project readiness.
- `EngineService.load` now accepts returned project settings, which completes the minimal load-sync need from Phase 4 early without mirroring the full native document.
- Top menu save actions are disabled until an active project exists; Open remains available after engine initialization.

## Phase 3: File Menu Project Settings

Status: Complete.

- Add File menu item `Project Settings...`.
- Open same settings dialog prefilled from current active project.
- Apply changes through a native project settings command, not by editing only Dart state.
- Keep viewport/output resize separate from document/canvas resize. Changing canvas size is a document command.

Implementation note:

- If native lacks edit-current-project settings API, add a direct C ABI function such as `engine_update_project_settings`. It is justified because changing durable document dimensions/fps is a real engine command and must validate/cache-invalidate in native.

Exit:

- File menu settings updates native document, Flutter project state, viewport composition size, timeline frame range, and frame cache invalidation.

Completed notes:

- File menu now exposes `Project Settings...` only after a project is active.
- The settings modal reuses the same `ProjectSettingsForm` field/preset validation path as startup creation.
- `EngineService.updateProjectSettings` calls the Windows lifecycle method `updateProjectSettings`, which calls `engine_update_project_settings`.
- `Renderer::updateProjectSettings` mutates the durable `ProjectDocument`, clamps active frame/ranges/exposures to the new duration, resizes raster runtimes for canvas changes, invalidates the frame cache, and marks the frame dirty.
- Dart viewport composition state updates only after native update success.

## Phase 4: Project State Sync

Status: Complete.

- Add a minimal query command for active project settings if create/load/update cannot reliably maintain Dart state.
- Prefer returning settings from create/load/update methods if that is enough.
- Do not mirror the full native document into Dart yet. Dart only needs active composition settings, active frame, current file path, and later layer summaries.

Exit:

- After loading a project, UI shows correct size/fps/duration/background without guessing.

Completed notes:

- Create, load, and update all return the native settings snapshot to Dart.
- `engine_get_project_settings` remains the minimal snapshot command for host glue; Dart does not mirror the full native document.
- Dart authoritative project UI state is `EngineState.projectSettings`, `projectReady`, and `currentFilePath`.

## Validation

- `flutter test -r compact test/shared/engine test/features/editor_shell test/features/viewport`
- Native tests if adding any C ABI/settings mutation.
- Manual Windows smoke: start app, create 1920x1080/60fps project, save, reopen, verify viewport size and background.

Completed validation:

- `dart run build_runner build --delete-conflicting-outputs`
- `flutter analyze`
- `flutter test -r compact`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
- `flutter build windows --debug`
