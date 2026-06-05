# Composition Export MVP Plan

Status: planned

## Goal

Implement one composition export flow, started from the composition context menu in the media panel.

MVP behavior:

- export any composition by `compositionId`
- open a dedicated floating export window
- use the composition's own width, height, FPS, and `durationFrames`
- write video only, no audio
- render frames through the native compositor
- prefer hardware encoders, fall back to software
- support one active export at a time

## Explicit Non-Goals

Do not add these in this pass:

- render queue
- batch export
- still-image export
- image sequence export
- per-export size or FPS override
- per-export duration override
- alpha export
- audio export
- project-startup-window reuse
- generic background job framework

## Current File Map

Existing seams this plan must use:

- Composition context menu UI: `lib/features/right_panel/presentation/right_media_panel.dart`
- Media-panel app logic: `lib/features/right_panel/application/media_panel_controller.dart`
- Floating window host stack: `lib/features/editor_shell/presentation/main_window.dart`
- Existing floating-window patterns:
  - `lib/features/editor_shell/presentation/project_window.dart`
  - `lib/features/editor_shell/presentation/editor_preferences_window.dart`
  - `lib/features/timeline/presentation/onion_skin_settings_window.dart`
- Project session orchestration: `lib/features/editor_shell/application/editor_project_session_controller.dart`
- Existing save/open picker pattern reference: `lib/features/editor_shell/application/project_file_dialog_client.dart`
- Engine bridge owner: `lib/shared/engine/engine_service.dart`
- Existing presentation event parsing pattern: `lib/shared/engine/engine_presentation_status.dart`
- Existing media model file: `lib/shared/engine/engine_media_models.dart`
- Windows bridge glue:
  - `windows/runner/engine_plugin.h`
  - `windows/runner/engine_plugin.cpp`
- Native ABI and instance owners:
  - `EngineCore/include/engine_api.h`
  - `EngineCore/src/engine_api.cpp`
  - `EngineCore/include/engine/engine_api_validation.h`
  - `EngineCore/src/engine/engine_api_validation.cpp`
  - `EngineCore/include/engine/engine_instance.h`
  - `EngineCore/src/engine/engine_instance.cpp`
  - `EngineCore/include/engine/engine_command_handler.h`
  - `EngineCore/src/engine/engine_command_handler.cpp`
- Project/native state owner: `EngineCore/include/project/renderer_project_session.h`
- Render/cache owners:
  - `EngineCore/include/rendering/composition/composition_renderer.h`
  - `EngineCore/src/rendering/composition/composition_renderer.cpp`
  - `EngineCore/include/rendering/composition/frame_cache.h`
  - `EngineCore/src/rendering/composition/frame_cache.cpp`
- Existing FFmpeg helpers and linkage:
  - `EngineCore/CMakeLists.txt`
  - `EngineCore/src/io/ffmpeg_utils.h`

## Locked Decisions

1. Keep export UI in a new export feature. Do not fold it into `ProjectStartupController`.
2. Keep draft form state local to the export window. Riverpod owns shared job state and explicit commands only.
3. Add explicit typed bridge methods on `EngineService`. Do not add a generic export command map.
4. Use a separate export event stream: `EventChannel("engine/export_events")`.
5. Run export on the native render thread as one focused job state. Do not block the Flutter UI thread.
6. Export must not mutate active composition, active layer, or active frame in editor state.
7. Use `FrameCacheTier::CompositionExport` for export renders. Do not reuse preview-only bypass behavior.
8. Flatten transparency with the composition background RGB. No alpha-preserving encode path in MVP.
9. Support `mp4` -> `h264`, `av1` and `webm` -> `vp8`, `vp9`, `av1` only.
10. Keep one export at a time. Starting another export returns a typed error immediately.

## Phase 1: Flutter Entry Point And Window Host

Purpose: wire the export command from the media panel and mount a dedicated floating window host.

Update:

- `lib/features/right_panel/presentation/right_media_panel.dart`
- `lib/features/right_panel/application/media_panel_controller.dart`
- `lib/features/editor_shell/presentation/main_window.dart`

Add:

- `lib/features/export/domain/composition_export_state.dart`
- `lib/features/export/application/composition_export_controller.dart`
- `lib/features/export/presentation/composition_export_window.dart`

Reference only, do not extend:

- `lib/features/editor_shell/application/project_startup_controller.dart`
- `lib/features/editor_shell/domain/project_startup_state.dart`

Implementation notes:

- Add `Export...` to the composition tile context menu beside `Open`, `Rename`, and `Composition Settings...`.
- `MediaPanelController` should forward only one semantic action: open export window for a specific `compositionId`.
- `MainWindow` must host the new export window beside existing floating hosts, not inside the docked shell.
- Export-window open/close state belongs to the new export controller, not project startup state.

Exit criteria:

- right-clicking a composition shows `Export...`
- choosing it opens one floating export window bound to the clicked composition
- no project-startup code changes are required to open or close export UI

## Phase 2: Export Draft UI And Save-Path Picker

Purpose: build the export form with local draft state and a dedicated save-file client.

Update:

- `lib/features/export/presentation/composition_export_window.dart`
- `lib/features/export/application/composition_export_controller.dart`

Add:

- `lib/features/export/domain/composition_export_models.dart`
- `lib/features/export/application/export_file_dialog_client.dart`
- `test/features/export/presentation/composition_export_window_test.dart`
- `test/features/export/application/composition_export_controller_test.dart`

Reference implementation only:

- `lib/features/editor_shell/application/project_file_dialog_client.dart`

Implementation notes:

- Keep field drafts, preset rewrites, validation text, and in-progress text editing local to the window widget.
- The controller should own:
  - selected `compositionId`
  - capability snapshot
  - current job state
  - submit/cancel commands
- The form should expose:
  - output path
  - `Browse...`
  - preset
  - container
  - codec
  - encoder mode
  - rate control
  - bitrate Mbps
  - read-only resolved encoder summary
- Add a dedicated export file dialog client instead of stuffing export-specific behavior into project save/open APIs.
- Default save name must be sanitized composition name plus container extension.

Exit criteria:

- preset selection rewrites form fields
- manual edits survive until the next preset pick
- changing container narrows codec choices
- start stays disabled until path and capability selection are valid

## Phase 3: Shared Dart Export Models And EngineService Contract

Purpose: add typed Dart-side export requests, capabilities, progress events, and lifecycle calls.

Update:

- `lib/shared/engine/engine_service.dart`
- `test/shared/engine/engine_service_test.dart`

Add:

- `lib/shared/engine/engine_export_models.dart`
- `test/shared/engine/engine_export_models_test.dart`

Reference pattern:

- `lib/shared/engine/engine_presentation_status.dart`

Implementation notes:

- Add typed Dart models for:
  - capability query result
  - container/codec/encoder families
  - export request
  - export progress event
  - export completion/failure payload
- `EngineService` must gain:
  - `Future<EngineMediaExportCapabilities> getMediaExportCapabilities()`
  - `Future<void> startMediaExport(EngineMediaExportRequest request)`
  - `Stream<EngineMediaExportEvent> get exportEvents`
- Keep export event parsing in a dedicated export model file, not mixed into presentation-event parsing.
- Do not use `engineCommand` for this flow. Export start and capability query should be explicit lifecycle methods.

Exit criteria:

- request serialization is fully typed
- capability parsing rejects malformed payloads
- export events parse `started`, `progress`, `completed`, and `failed`
- service tests cover success and malformed-response cases

## Phase 4: Windows Host Methods And Export Event Channel

Purpose: expose capability query, export start, and export progress across the Windows plugin.

Update:

- `windows/runner/engine_plugin.h`
- `windows/runner/engine_plugin.cpp`

Implementation notes:

- Add `EventChannel("engine/export_events")` parallel to `engine/presentation_events`.
- Parse two new lifecycle methods:
  - `getMediaExportCapabilities`
  - `startMediaExport`
- Keep method parsing and validation in `engine_plugin.cpp`. Do not pass raw `EncodableMap` deeper than the host parser.
- Reuse the existing render-thread task model:
  - capability query can stay sync if cheap
  - export start posts work and returns after job acceptance or typed rejection
- Track one export job state in the plugin so progress/completion can be emitted even while Flutter stays idle.
- Emit export events with:
  - `compositionId`
  - `outputPath`
  - `totalFrames`
  - `completedFrames`
  - `resolvedEncoderId`
  - `resolvedEncoderName`
  - `errorText`

Exit criteria:

- plugin accepts typed export requests
- plugin rejects a second export while one is active
- export event channel can stream progress until completion or failure

## Phase 5: Native ABI And EngineInstance Export Contract

Purpose: add stable C ABI structs and focused engine-instance entrypoints for export.

Update:

- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/engine/engine_api_validation.h`
- `EngineCore/src/engine/engine_api_validation.cpp`
- `EngineCore/include/engine/engine_instance.h`
- `EngineCore/src/engine/engine_instance.cpp`
- `EngineCore/include/engine/engine_command_handler.h`
- `EngineCore/src/engine/engine_command_handler.cpp`

Add:

- `EngineCore/tests/engine_export_api_test.cpp`

Implementation notes:

- Add plain versioned ABI structs for:
  - export capability query result
  - export request
  - export progress snapshot/event data
- Add explicit exported functions:
  - `engine_get_media_export_capabilities(...)`
  - `engine_start_media_export(...)`
  - `engine_poll_media_export(...)` or equivalent focused progress snapshot if the plugin needs native polling
- `EngineInstance` should own the export-session boundary, not the Windows plugin.
- Mutation gating belongs in `EngineCommandHandler` and typed lifecycle entrypoints:
  - reject document-mutating commands while export is active
  - allow read-only queries needed by UI
- Keep error propagation through normal `EngineStatus` and `engine_last_error`.

Exit criteria:

- ABI structs validate version/size correctly
- engine instance exposes explicit export methods
- mutating commands fail honestly while export is active

## Phase 6: EngineCore Export Session And Render Path

Purpose: implement the actual export subsystem, encoder selection, and frame rendering path.

Update:

- `EngineCore/CMakeLists.txt`
- `EngineCore/include/rendering/composition/composition_renderer.h`
- `EngineCore/src/rendering/composition/composition_renderer.cpp`
- `EngineCore/include/rendering/composition/frame_cache.h`
- `EngineCore/src/rendering/composition/frame_cache.cpp`
- `EngineCore/include/project/renderer_project_session.h`

Add:

- `EngineCore/include/io/media_export_session.h`
- `EngineCore/src/io/media_export_session.cpp`
- `EngineCore/tests/media_export_session_test.cpp`
- `EngineCore/tests/media_export_integration_test.cpp`
- `EngineCore/tests/CMakeLists.txt`

Implementation notes:

- Keep export logic focused in one export-session owner. Do not build a queue framework.
- Capability probe must test real encoder usability, not only codec-name presence.
- `Auto` encoder resolution order must match the brief exactly.
- Export rendering path should:
  - locate composition by `compositionId`
  - render frame `N` through `CompositionRenderer`
  - use `FrameCacheTier::CompositionExport`
  - read back RGBA top-to-bottom
  - convert with `swscale`
  - submit frames to libavcodec/libavformat
- The export path must not call `setActiveComposition` or `setActiveFrame` on the editor session.
- Use composition-owned format values exactly:
  - `width`
  - `height`
  - `fpsNumerator`
  - `fpsDenominator`
  - `durationFrames`
  - background RGB for alpha flattening
- Parent-directory creation belongs here, before muxer open.

Exit criteria:

- export can render any composition directly by `compositionId`
- export cache tier is used instead of preview bypass
- output file writes with the requested container/codec pair
- encoder selection falls back from hardware to software when needed

## Phase 7: End-To-End Tests And Verification

Purpose: lock the feature with widget, bridge, and native integration coverage.

Update:

- `test/features/right_panel/presentation/right_media_panel_widget_test.dart`
- `test/shared/engine/engine_service_test.dart`
- `EngineCore/tests/engine_command_test.cpp`

Add:

- `test/features/export/presentation/composition_export_window_test.dart`
- `test/features/export/application/composition_export_controller_test.dart`
- `EngineCore/tests/media_export_session_test.cpp`
- `EngineCore/tests/media_export_integration_test.cpp`
- `EngineCore/tests/engine_export_api_test.cpp`

Required coverage:

- Flutter:
  - composition context menu shows `Export...`
  - clicking `Export...` opens export window for clicked composition
  - presets rewrite fields
  - container change filters codecs
  - request payload matches UI selection
  - progress, failure, and completion states render correctly
- Dart bridge:
  - capability parsing
  - export request serialization
  - export event parsing
  - second-export rejection
- Native:
  - capability filtering to supported families only
  - hardware-first resolution fallback
  - export non-active composition without mutating active composition/frame
  - transparent compositions flatten to composition background RGB
  - reopened output reports expected frame count, dimensions, and codec
  - export path uses `CompositionExport` cache tier

Exit criteria:

- Flutter tests pass
- native tests pass
- one manual export succeeds for MP4/H.264
- one manual export succeeds for WebM or AV1 when encoder support exists

## Implementation Order

Land work in this order. Do not skip around:

1. Phase 1
2. Phase 2
3. Phase 3
4. Phase 4
5. Phase 5
6. Phase 6
7. Phase 7

Reason:

- Flutter UI can be built and tested against fake capabilities first.
- Bridge models must settle before plugin and ABI work.
- Native export session should not start until the Dart and Windows contracts are fixed.

## Verification Commands

Flutter:

```bash
dart run build_runner build --delete-conflicting-outputs
flutter analyze
flutter test
```

Native Windows:

```cmd
cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --fresh --preset x64-debug-tests -S EngineCore"
cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests"
```

## Final Guardrails

- Do not hand-edit generated `*.g.dart` files.
- Do not put file-picker UX into `EngineService`.
- Do not let random widgets call method channels directly.
- Do not move export policy into `windows/runner`.
- Do not move Flutter window-state policy into `EngineCore`.
- Do not mutate active editor selection/frame just to render export frames.
- Do not introduce a reusable job framework unless a second real job type exists.
