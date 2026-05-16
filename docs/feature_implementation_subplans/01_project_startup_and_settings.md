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

- Add typed `createProject` method to `EngineService`.
- Add lifecycle method `createProject` in `windows/runner/engine_plugin.cpp`.
- Parse width/height/fps/duration/background once in Windows glue, fill `EngineProjectCreateParams`, call `engine_create_project`.
- Add Flutter bridge tests for success payload shape and failure propagation where practical.
- Add native/host argument validation tests if host parsing is made testable without WGL.

Exit:

- Dart can create a project after engine init.
- Native validation errors surface as `PlatformException`, not silent state updates.

## Phase 2: Startup Flow

- Stop treating `ViewportPanel` layout as the only project creation path.
- On app startup, initialize engine with viewport output size when viewport appears, but block editor interaction behind project state until user creates/opens project.
- Show startup dialog with New Project and Open Project.
- New Project opens settings form with presets and custom fields.
- Open Project reuses existing file picker and `EngineService.load`.
- After create/load, update Dart active project/composition state and viewport composition size.

Exit:

- Fresh app does not silently rely on default project state for real work.
- Tests cover create flow state transitions without launching native if possible through provider overrides.

## Phase 3: File Menu Project Settings

- Add File menu item `Project Settings...`.
- Open same settings dialog prefilled from current active project.
- Apply changes through a native project settings command, not by editing only Dart state.
- Keep viewport/output resize separate from document/canvas resize. Changing canvas size is a document command.

Implementation note:

- If native lacks edit-current-project settings API, add a direct C ABI function such as `engine_update_project_settings`. It is justified because changing durable document dimensions/fps is a real engine command and must validate/cache-invalidate in native.

Exit:

- File menu settings updates native document, Flutter project state, viewport composition size, timeline frame range, and frame cache invalidation.

## Phase 4: Project State Sync

- Add a minimal query command for active project settings if create/load/update cannot reliably maintain Dart state.
- Prefer returning settings from create/load/update methods if that is enough.
- Do not mirror the full native document into Dart yet. Dart only needs active composition settings, active frame, current file path, and later layer summaries.

Exit:

- After loading a project, UI shows correct size/fps/duration/background without guessing.

## Validation

- `flutter test -r compact test/shared/engine test/features/editor_shell test/features/viewport`
- Native tests if adding any C ABI/settings mutation.
- Manual Windows smoke: start app, create 1920x1080/60fps project, save, reopen, verify viewport size and background.
