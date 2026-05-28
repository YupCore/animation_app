# Native Viewport Cleanup Tracker

This tracker belongs to [native_viewport_cleanup_plan.md](native_viewport_cleanup_plan.md).

Update it at the start and end of each cleanup phase.

Status values:

- `Not started`
- `In progress`
- `Blocked`
- `Done`

## Current Production Path

Status: `Done`

Current known path:

```text
Flutter ViewportPanel
  -> computes viewport output size and hosts one full-viewport Texture
  -> posts viewport camera context, native camera commands, and output-space pointer input
  -> EngineService
  -> MethodChannel("engine/lifecycle") / MethodChannel("engine/input")
  -> windows/runner/engine_plugin.*
  -> EngineCore C ABI
  -> Renderer maps output->composition->layer, renders content + overlays into one output FBO
  -> engine_render_frame readback
  -> Windows PixelBufferTexture
  -> Flutter Texture
```

Known cleanup pressure:

- None. Cleanup phases 0-9 are complete.

## Phase Tracker

| Phase | Status | Owner | Started | Completed | Notes |
| --- | --- | --- | --- | --- | --- |
| 0. Baseline, inventory, and guardrails | Done | Codex | 2026-05-28 | 2026-05-28 | Inventory captured and baseline validation gates recorded green. |
| 1. Delete split presentation ABI and host compatibility | Done | Codex | 2026-05-28 | 2026-05-28 | Deleted split C ABI entrypoints and overlay-width/height compatibility parameters. |
| 2. Rename unified render metadata and dirty terms | Done | Codex | 2026-05-28 | 2026-05-28 | Renamed render metadata and dirty/result terms to unified content/overlay/presentation semantics. |
| 3. Remove parity snapshot API from Flutter and host | Done | Codex | 2026-05-28 | 2026-05-28 | Removed Dart/host snapshot surface and kept native camera snapshot coverage in native tests only. |
| 4. Move camera mutations to native commands | Done | Codex | 2026-05-28 | 2026-05-28 | Added typed native camera commands, routed wheel/pan/hotkeys through bridge commands, and replaced Dart camera parity sync with native camera context sync. |
| 5. Delete obsolete Flutter viewport math | Done | Codex | 2026-05-28 | 2026-05-28 | Deleted Flutter viewport transform math/types, moved output sizing helper into `viewport_output_size.dart`, and kept tests focused on logical-to-output scaling plus native command routing. |
| 6. Clarify input boundary and pointer scaling | Done | Codex | 2026-05-28 | 2026-05-28 | Renamed viewport input context fields, extracted pure logical-to-output pixel helper, and aligned docs/tests to output-space-only Flutter mapping. |
| 7. Split ViewportPanel by ownership | Done | Codex | 2026-05-28 | 2026-05-28 | Extracted `_ViewportEngineHost`, `_ViewportInputSurface`, and `_ViewportEmptyProjectSurface` so `ViewportPanel` is shell composition with ownership-specific widgets. |
| 8. Native renderer presentation boundary cleanup | Done | Codex | 2026-05-28 | 2026-05-28 | Simplified renderer dirty-state/presentation flow and removed legacy viewport camera-state setter ABI path. |
| 9. Tracker, docs, and structure freeze | Done | Codex | 2026-05-28 | 2026-05-28 | Refreshed guidance docs + tracker, marked the cleanup plan historical, rebuilt docs index, and ran full Flutter/native/windows validation. |

## Phase 0 Notes

Inventory checklist:

- Split C ABI helpers:
  - `EngineCore/include/engine_api.h`
  - `EngineCore/src/engine_api.cpp`
- Flutter camera math:
  - `lib/features/viewport/domain/viewport_transform.dart`
  - `lib/features/viewport/application/viewport_panel_controller.dart`
- Flutter input boundary:
  - `lib/features/viewport/application/viewport_input_session.dart`
- Viewport widget orchestration:
  - `lib/features/viewport/presentation/viewport_panel.dart`
- Dart bridge snapshot/debug surface:
  - `lib/shared/engine/engine_service.dart`
  - `windows/runner/engine_plugin.cpp`
- Native renderer dirty/presentation result terminology:
  - `EngineCore/include/rendering/renderer.h`
  - `EngineCore/src/rendering/renderer.cpp`
  - `EngineCore/include/engine_api.h`

Baseline validation:

- `flutter analyze` (pass).
- `flutter test -r compact test/features/viewport` (pass).
- `flutter test -r compact test/shared/engine` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R "ViewportCamera|EngineOutputPointer|IdleBrushHover|PresentPass" --output-on-failure"` (pass, 2 matching tests in current suite).

Handoff summary:

- Phase 0 complete. Remaining split-surface inventory identified in `engine_api.h/.cpp` and historical docs only; baseline Flutter and focused native tests are green before cleanup edits.

## Phase 1 Notes

Removed split presentation APIs:

- `engine_resize_split(...)` removed from public C ABI.
- `engine_render_frame_split(...)` removed from public C ABI.
- Overlay compatibility parameters (`overlay_width`, `overlay_height`, `overlay_canvas_origin_*`, `overlay_scale_*`) removed from resize path.

Callers migrated:

- `engine_resize(...)` now directly validates presentation size and calls `Renderer::setViewport(...)`.
- No production host callers required migration (Windows host already used `engine_resize`/`engine_render_frame`).

Validation:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"` (pass, 352/352).
- `flutter build windows --debug` (pass).

Handoff summary:

- Phase 1 complete. Split presentation compatibility ABI removed from native core while unified output render path stays green.

## Phase 2 Notes

Final render metadata terms:

- `EngineFrameInfo.content_rendered`
- `EngineFrameInfo.overlay_rendered`
- `EngineFrameInfo.presentation_published`
- `EngineFrameInfo.rendered` kept as top-level "fresh frame updated dst" bit for compatibility.

Dirty flags reviewed:

- `Renderer::m_frameDirty` -> `Renderer::m_contentDirty`
- `Renderer::m_presentationDirty` -> `Renderer::m_cameraDirty`
- `Renderer::m_brushPreviewDirty` -> `Renderer::m_overlayDirty`
- `RenderFrameResult::kRendered` -> `RenderFrameResult::kPublished`
- `RenderFrameResult::kOverlayRendered` -> `RenderFrameResult::kOverlayOnlyPublished`
- Added `RenderFrameResult::kCameraOnlyPublished` so camera-only publish does
  not report as content render.

Validation:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure && ctest --preset x64-debug-tests -R PresentPass --output-on-failure"` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (pass, 352/352).
- `flutter test -r compact test/features/viewport` (pass).

Handoff summary:

- Phase 2 complete. Public frame metadata no longer implies split canvas/overlay transport, host publish flow now keys off `presentation_published`, and renderer dirty/result terms are named by content/camera/overlay changes.
  Camera-only updates now publish without reporting content render.

## Phase 3 Notes

Snapshot surfaces removed:

- Dart `EngineViewportCameraSnapshot` class/parsing removed from `EngineService`.
- Windows lifecycle method handler `getViewportCameraSnapshot` removed.

Native camera tests retained:

- Existing native camera math tests and `EngineCommandFixture` viewport camera tests remain.
- C ABI `engine_get_viewport_camera_snapshot(...)` retained for native test coverage.

Validation:

- `rg "getViewportCameraSnapshot|EngineViewportCameraSnapshot|viewportCameraSnapshot" lib windows test -n` (pass, no hits).
- `flutter analyze` (pass).
- `flutter test -r compact test/shared/engine` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure"` (pass).

Handoff summary:

- Phase 3 complete. Public Dart and Windows host camera snapshot APIs are deleted; native snapshot ABI remains test-facing only until Phase 4 migration removes its last native test dependency.

## Phase 4 Notes

Native camera commands added:

- Added C ABI camera commands:
  - `engine_pan_viewport_by(output_dx, output_dy)`
  - `engine_zoom_viewport_at(anchor_output_x, anchor_output_y, zoom_factor)`
  - `engine_reset_viewport_camera()`
  - `engine_set_viewport_actual_size()`
- Added camera context sync command:
  - `engine_set_viewport_camera_context(...)` for viewport/composition size + DPR updates without resetting transform.

Flutter routing migrated:

- `ViewportPanel` now syncs camera context only (`setViewportCameraContext`) and no longer pushes full Dart parity transform each frame.
- Wheel zoom now calls native `zoomViewportAt`.
- Space/middle pan now calls native `panViewportBy`.
- Hotkeys for fit/actual-size now call native `resetViewportCamera` / `setViewportActualSize`.
- `ViewportPanelController` no longer computes cursor-anchored zoom or fit/manual scale math.

Validation:

- `flutter analyze` (pass).
- `flutter test -r compact test/features/viewport/application/viewport_panel_controller_test.dart` (pass).
- `flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart` (pass).
- `flutter test -r compact test/features/editor_shell/application/editor_hotkey_controller_test.dart` (pass).
- `flutter test -r compact test/shared/engine/engine_service_test.dart` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure"` (pass, includes new viewport camera command tests).

Handoff summary:

- Phase 4 complete. Camera ownership mutations now route through typed native commands, Flutter camera math/parity sync path is removed from runtime interaction flow, and native C ABI coverage includes command routing for pan/zoom/reset/actual-size + context validation.

## Phase 5 Notes

Deleted Dart math/helpers:

- Deleted `lib/features/viewport/domain/viewport_transform.dart`.
- Deleted `computeViewportDisplayMetrics(...)`.
- Deleted `mapViewportToCanvas(...)`.
- Deleted `ViewportDisplayMetrics`.
- Deleted `ViewportZoomMode`.
- Deleted `ViewportTransformState`.
- Removed `ViewportPanelState.transform` storage and reset path.
- Removed Flutter bridge camera-state types and method:
  `EngineViewportCameraZoomMode`, `EngineViewportCameraState`,
  `EngineService.setViewportCameraState(...)`.
- Removed Windows lifecycle method-channel handling for
  `setViewportCameraState`.
- Moved output sizing helper to
  `lib/features/viewport/domain/viewport_output_size.dart`:
  `computeViewportOutputSize(...)` + `ViewportOutputSize`.
- Replaced transform-domain tests with
  `test/features/viewport/domain/viewport_output_size_test.dart`.

Remaining Dart viewport math and reason:

- None in Flutter viewport transform space. Flutter only keeps logical-to-output
  sizing/scaling helpers.

Validation:

- `flutter analyze` (pass).
- `flutter test -r compact test/shared/engine/engine_service_test.dart` (pass).
- `flutter test -r compact test/features/viewport` (pass).
- `flutter test -r compact test/features/editor_shell/application/editor_hotkey_controller_test.dart` (pass).
- `python tools/rebuild_project_structure.py` (pass).

Handoff summary:

- Phase 5 complete. Flutter transform ownership remnants are removed, viewport
  domain now only contains output-size conversion helpers, and Flutter can no
  longer push fit/manual/pan camera state through lifecycle method channels.
  Viewport/hotkey behavior remains green.

## Phase 6 Notes

Input helper names changed:

- Renamed `ViewportInputContext.viewportSize` -> `viewportLogicalSize`.
- Renamed `ViewportInputContext.outputSize` -> `outputPixelSize`.
- Replaced `ViewportInputSession._mapOutputPoint(...)` with pure helper
  `logicalViewportToOutputPixel(...)`.
- Pointer conversion now reads as one explicit boundary:
  `flutterViewportLocal logical -> engineOutputPixels`.

Coordinate-space contract:

- Current production pointer payloads use `engineOutputPixels`.
- Flutter should only convert logical viewport coordinates to output pixels.
- Native owns output-to-composition-to-layer mapping.

Validation:

- `flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart` (pass).
- `flutter test -r compact test/features/viewport` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"` (pass).

Handoff summary:

- Phase 6 complete. Flutter input naming and helper boundaries now explicitly
  describe logical-viewport to output-pixel scaling only, with dedicated pure
  helper coverage and unchanged `engineOutputPixels` payload semantics.

## Phase 7 Notes

ViewportPanel ownership split:

- Extracted `_ViewportEngineHost` to own:
  - native init
  - output resize coalescing
  - viewport metrics capture
  - camera-context sync scheduling
  - texture ID + project-ready host state.
- Extracted `_ViewportInputSurface` to own:
  - `Focus` + key event forwarding to editor hotkeys and input session
  - pointer listener callbacks and wheel-zoom routing
  - `ViewportInputSession` lifecycle and cancel-on-focus/lifecycle-loss behavior
  - committed brush stroke undo finalization.
- Extracted `_ViewportEmptyProjectSurface` to keep startup action provider watches
  local to empty-project presentation state.
- `ViewportPanel` now reads as ownership shell composition:
  - host frame -> input surface -> drop target -> texture/empty project content.

Rebuild/watch boundaries:

- Kept startup action watches localized in `_ViewportEmptyProjectSurface`.
- Kept input state watches localized in `_ViewportInputSurface`.
- Removed broad panel-root watches from `ViewportPanel` shell.

Validation:

- `flutter analyze` (pass).
- `flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart` (pass).

Handoff summary:

- Phase 7 complete. Viewport ownership split is now explicit in widget
  structure, input/engine host responsibilities are isolated, and existing
  viewport widget behavior remains green.

## Phase 8 Notes

Renderer presentation cleanup:

- Removed legacy `engine_set_viewport_camera_state(...)` ABI route and native
  renderer setter path to keep production camera ownership command-driven.
- Removed `EngineViewportCameraState` from `engine_api.h` and removed
  `ValidateViewportCameraState(...)` / `engine_set_viewport_camera_state(...)`
  in `engine_api.cpp`.
- Updated native command tests to use `engine_set_viewport_camera_context(...)`
  plus pan/zoom/reset/actual-size commands.
- Refactored renderer presentation internals:
  - added `DirtyState` collector helper to centralize publish gating inputs
  - added `clearDirtyState()` to clear content/camera/input/overlay dirty flags
    consistently
  - added `resolveOutputScaleFromCameraContext(...)` and reused it across camera
    pan/zoom, present rect mapping, and overlay coordinate conversion
  - kept camera state owned directly by `Renderer` (no new forwarding manager).

Extraction decision:

- Kept camera state in `Renderer`. A separate camera controller type would add
  forwarding without reducing real complexity in this phase.

Validation:

- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure && ctest --preset x64-debug-tests -R PresentPass --output-on-failure"` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (pass, 353/353).

Handoff summary:

- Phase 8 complete. Renderer presentation dirty semantics are centralized and
  easier to reason about, output-space camera/input scaling now uses one helper,
  and the legacy camera-state setter ABI lane is deleted so native camera
  ownership is command-driven in production and tests.

## Phase 9 Notes

Docs updated:

- `docs/flutter_guidance.md` now states the viewport contract as post-cleanup production behavior.
- `docs/cpp_flutter_bridge.md` now states the bridge is command-driven for viewport camera mutations and has no Flutter-visible snapshot/state-push parity surface.
- `docs/native_core.md` now states renderer camera ownership and command-driven mutation flow explicitly.
- `docs/native_viewport_cleanup_plan.md` now has a historical/completed label.
- `docs/native_viewport_cleanup_tracker.md` moved to fully-complete state and records final validation.

Full validation:

- `python tools/rebuild_project_structure.py` (pass).
- `flutter analyze` (pass).
- `flutter test -r compact` (pass).
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"` (pass).
- `flutter build windows --debug` (pass).

Handoff summary:

- Phase 9 complete. Docs now describe native viewport ownership as the current production contract, structure index is rebuilt, and full validation gates are green.

## Validation Log

Append entries in this format:

```text
YYYY-MM-DD phase N:
- command:
- result:
- notes:
```

```text
2026-05-28 setup:
- command: not run
- result: n/a
- notes: initial cleanup plan and tracker created from code audit; implementation phases not started.

2026-05-28 phase 0:
- command: flutter analyze
- result: pass
- notes: no analyzer issues.

2026-05-28 phase 0:
- command: flutter test -r compact test/features/viewport
- result: pass
- notes: viewport wheel/pan/fit/resize and pointer gating suite remained green.

2026-05-28 phase 0:
- command: flutter test -r compact test/shared/engine
- result: pass
- notes: bridge snapshot/input/resize behavior stayed green.

2026-05-28 phase 0:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R "ViewportCamera|EngineOutputPointer|IdleBrushHover|PresentPass" --output-on-failure"
- result: pass
- notes: current suite exposes 2 matching tests; both passed.

2026-05-28 phase 1:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"
- result: pass
- notes: full native test suite 352/352 passed after split ABI deletion.

2026-05-28 phase 1:
- command: flutter build windows --debug
- result: pass
- notes: Windows host + EngineCore integration still builds with unified output ABI only.

2026-05-28 phase 2:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure && ctest --preset x64-debug-tests -R PresentPass --output-on-failure"
- result: pass
- notes: focused render metadata, viewport camera, and present pass suites stayed green after term renames.

2026-05-28 phase 2:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
- result: pass
- notes: full native suite 352/352 passed after dirty/result/metadata renames.

2026-05-28 phase 2:
- command: flutter test -r compact test/features/viewport
- result: pass
- notes: Flutter viewport behavior and bridge wiring tests stayed green.

2026-05-28 phase 2:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R ViewportCameraStateDirtiesPresentationOnly --output-on-failure && ctest --preset x64-debug-tests -R RenderFrameSeparatesRenderTickFromDirtyState --output-on-failure && ctest --preset x64-debug-tests -R PresentPass --output-on-failure"
- result: pass
- notes: verified camera-only publish semantics now report `content_rendered=0` while still publishing output.

2026-05-28 phase 3:
- command: rg "getViewportCameraSnapshot|EngineViewportCameraSnapshot|viewportCameraSnapshot" lib windows test -n
- result: pass
- notes: no Dart or Windows host production hits remain.

2026-05-28 phase 3:
- command: flutter analyze
- result: pass
- notes: no analyzer issues after removing snapshot bridge surface.

2026-05-28 phase 3:
- command: flutter test -r compact test/shared/engine
- result: pass
- notes: shared engine bridge tests remained green after Dart snapshot model deletion.

2026-05-28 phase 3:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure"
- result: pass
- notes: native C ABI command coverage (including viewport camera command/snapshot tests) remained green.

2026-05-28 phase 4:
- command: flutter analyze
- result: pass
- notes: no analyzer issues after camera-command routing refactor.

2026-05-28 phase 4:
- command: flutter test -r compact test/features/viewport/application/viewport_panel_controller_test.dart
- result: pass
- notes: controller now routes native viewport camera commands and camera context sync without Dart transform math.

2026-05-28 phase 4:
- command: flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart
- result: pass
- notes: widget flow now verifies context sync + zoom command routing and no output resize side effects.

2026-05-28 phase 4:
- command: flutter test -r compact test/features/editor_shell/application/editor_hotkey_controller_test.dart
- result: pass
- notes: viewport hotkeys now assert native camera command dispatch instead of Dart transform mutation.

2026-05-28 phase 4:
- command: flutter test -r compact test/shared/engine/engine_service_test.dart
- result: pass
- notes: added lifecycle bridge tests for `setViewportCameraContext`, `panViewportBy`, `zoomViewportAt`, `resetViewportCamera`, and `setViewportActualSize`.

2026-05-28 phase 4:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure"
- result: pass
- notes: native viewport command ABI and renderer routing tests pass, including new context + pan/zoom/reset/actual-size coverage (55/55).

2026-05-28 phase 5:
- command: flutter analyze
- result: pass
- notes: analyzer clean after deleting viewport transform domain and replacing it with output-size-only helper domain.

2026-05-28 phase 5:
- command: flutter test -r compact test/shared/engine/engine_service_test.dart
- result: pass
- notes: shared engine bridge tests remain green after removing Flutter `setViewportCameraState` API surface and tests.

2026-05-28 phase 5:
- command: flutter test -r compact test/features/viewport
- result: pass
- notes: viewport input/controller/widget coverage stays green with output-size helper rename and transform state removal.

2026-05-28 phase 5:
- command: flutter test -r compact test/features/editor_shell/application/editor_hotkey_controller_test.dart
- result: pass
- notes: viewport hotkeys still route native zoom/reset/actual-size commands after `ViewportOutputSize` migration.

2026-05-28 phase 5:
- command: python tools/rebuild_project_structure.py
- result: pass
- notes: refreshed `docs/index.md` after deleting `viewport_transform` files.

2026-05-28 phase 6:
- command: flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart
- result: pass
- notes: input session lifecycle and new pure `logicalViewportToOutputPixel(...)` mapping tests are green.

2026-05-28 phase 6:
- command: flutter test -r compact test/features/viewport
- result: pass
- notes: full viewport suite remains green after context field rename and mapping helper extraction.

2026-05-28 phase 6:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"
- result: pass
- notes: native output-space pointer rejection at composition bounds remains green.

2026-05-28 phase 7:
- command: flutter analyze
- result: pass
- notes: analyzer clean after splitting viewport host/input/empty-project ownership widgets.

2026-05-28 phase 7:
- command: flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart
- result: pass
- notes: viewport panel widget suite stayed green after ownership split; listener keys, resize coalescing, zoom routing, drop target, and stroke forwarding behavior unchanged.

2026-05-28 phase 8:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure && ctest --preset x64-debug-tests -R EngineCommand --output-on-failure && ctest --preset x64-debug-tests -R PresentPass --output-on-failure"
- result: pass
- notes: focused viewport camera, engine command, and present-pass native suites passed after renderer dirty-state cleanup and camera-state ABI removal.

2026-05-28 phase 8:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"
- result: pass
- notes: full native suite passed 353/353.

2026-05-28 phase 9:
- command: python tools/rebuild_project_structure.py
- result: pass
- notes: refreshed `docs/index.md` after final cleanup-doc updates.

2026-05-28 phase 9:
- command: flutter analyze
- result: pass
- notes: analyzer clean after phase 9 doc/structure freeze.

2026-05-28 phase 9:
- command: flutter test -r compact
- result: pass
- notes: full Flutter suite passed after phase 9 updates.

2026-05-28 phase 9:
- command: cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"
- result: pass
- notes: full native suite passed after docs/structure freeze.

2026-05-28 phase 9:
- command: flutter build windows --debug
- result: pass
- notes: integrated Flutter + Windows host + EngineCore debug build passed.
```

## Decisions

Append durable decisions here. Include date, phase, and reason.

```text
YYYY-MM-DD phase N:
- decision:
- reason:
```

```text
2026-05-28 setup:
- decision: Treat split presentation APIs and public camera snapshot APIs as cleanup targets, not long-term compatibility surfaces.
- reason: The app has no production compatibility requirement for obsolete viewport transport paths, and preserving them makes future ownership decisions ambiguous.

2026-05-28 setup:
- decision: Move pan/zoom/reset/actual-size camera mutations into native before deleting Dart camera math.
- reason: Native now owns presentation and pointer mapping, so Flutter-side cursor-anchored camera math is duplication unless retained only as temporary migration glue.

2026-05-28 phase 2:
- decision: Keep `EngineFrameInfo.rendered` while adding explicit `content_rendered` and `presentation_published`.
- reason: Keeps existing host/test boolean contract stable while making unified presentation semantics explicit and removing split-surface wording.

2026-05-28 phase 2:
- decision: Treat camera-only output updates as `kCameraOnlyPublished` and report `EngineFrameInfo.content_rendered = 0` for that path.
- reason: Camera/presentation changes must republish output without implying document/content re-render.

2026-05-28 phase 3:
- decision: Keep `engine_get_viewport_camera_snapshot(...)` in C ABI for now, but remove Dart and host method-channel exposure.
- reason: Phase 3 target is public Flutter/host parity API cleanup; native tests still use snapshot ABI coverage while camera command migration is in progress.

2026-05-28 phase 4:
- decision: Add `engine_set_viewport_camera_context(...)` alongside pan/zoom/reset/actual-size commands.
- reason: Flutter must keep sending viewport/composition size + DPR updates, but camera transform ownership stays native; context sync avoids resetting transform on every layout change.

2026-05-28 phase 5:
- decision: Delete Flutter `ViewportTransformState` from `ViewportPanelState` instead of keeping an unused mirror field.
- reason: Native owns runtime camera transform. Keeping dormant Dart transform state creates false ownership and future drift risk.

2026-05-28 phase 5:
- decision: Rename/move output sizing helper to `computeViewportOutputSize(...)` in `viewport_output_size.dart`.
- reason: Output sizing is host surface sizing, not viewport transform math; naming now matches ownership and avoids old fit/manual camera semantics.

2026-05-28 phase 5:
- decision: Remove public Flutter/Windows lifecycle route for `setViewportCameraState`.
- reason: Native owns camera transform state; Flutter should only issue native camera commands/context and must not submit fit/manual/pan snapshots.

2026-05-28 phase 6:
- decision: Keep logical-to-output scaling as a small pure helper (`logicalViewportToOutputPixel(...)`) used by `ViewportInputSession`.
- reason: Makes input boundary explicit and testable without coupling coordinate scaling checks to stroke lifecycle state.

2026-05-28 phase 6:
- decision: Rename `ViewportInputContext` size fields to `viewportLogicalSize` and `outputPixelSize`.
- reason: Removes ambiguous viewport/canvas wording and prevents future drift back toward Flutter-owned composition mapping.

2026-05-28 phase 7:
- decision: Keep the Phase 7 ownership split inside `viewport_panel.dart` with focused private widgets (`_ViewportEngineHost`, `_ViewportInputSurface`, `_ViewportEmptyProjectSurface`) instead of adding new forwarding controllers/services.
- reason: Removes monolithic panel responsibilities while honoring the simplicity rule and avoiding ceremony-only abstractions.

2026-05-28 phase 8:
- decision: Remove `engine_set_viewport_camera_state(...)` and `EngineViewportCameraState` from the C ABI and move camera snapshot tests to command/context-driven setup.
- reason: State-push camera API is legacy duplication that conflicts with native-owned camera mutation flow and invites accidental drift back to Flutter-style parity ownership.

2026-05-28 phase 8:
- decision: Keep camera ownership in `Renderer` and extract only small pure helpers (`collectDirtyState`, `clearDirtyState`, `resolveOutputScaleFromCameraContext`).
- reason: This reduces presentation/dirty duplication immediately without adding forwarding-only controller layers.

2026-05-28 phase 9:
- decision: Mark `native_viewport_cleanup_plan.md` as historical/completed and keep it as a reference document.
- reason: Avoids stale "future phase" reading while preserving the migration record for future agents.

2026-05-28 phase 9:
- decision: Treat viewport camera snapshot/state-push APIs as test/history-only concepts, not production bridge behavior.
- reason: Native camera ownership contract is now command/context-driven and docs should prevent accidental reintroduction of parity-mirror surfaces.
```

## Open Risks

- Native camera command routing may introduce input latency if implemented as
  synchronous UI-thread calls instead of render-thread tasks with prompt
  presentation invalidation.
- Splitting `ViewportPanel` could accidentally broaden Riverpod watches if the
  extraction is not done by rebuild ownership.
- Renderer extraction can make code worse if it creates a forwarding manager
  instead of a real camera/presentation owner.
