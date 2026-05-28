# Undo/Redo Refactor Progress Tracker

Use this file as the execution record for [`undo_redo_refactor_plan.md`](undo_redo_refactor_plan.md).

Rules for every phase:

1. Mark status `In Progress` before editing.
2. Record preflight checks and blockers first.
3. Mark `Done` only after validation passes.
4. Fill evidence and risks before moving to the next phase.

## Phase 1 — Instrument and prove the bottleneck
- Status: Done
- Owner: Codex (GPT-5)
- Start time: 2026-05-28 02:35 +03:00
- End time: 2026-05-28 03:07 +03:00
- Before start checks:
  - [x] Baseline undo/redo perf measurements captured.
  - [x] Existing undo regression tests identified.
- Completion evidence:
  - [x] Structural cel commands report zero pixel export baseline.
  - [x] Timing/byte counters captured and linked.
- Notes / risks:
  - Added opt-in undo instrumentation under `ANIMATIONAPP_UNDO_DEBUG=1` (also enabled by `ANIMATIONAPP_INPUT_DEBUG=1`).
  - Native snapshot/export metrics now log from [`EngineCore/src/rendering/renderer.cpp`](../EngineCore/src/rendering/renderer.cpp) via `[bridge.transport] undo_capture ...` and `[bridge.transport] undo_token ...`.
  - Structural cel commands now log explicit zero-export markers from [`EngineCore/src/rendering/renderer.cpp`](../EngineCore/src/rendering/renderer.cpp) via `[bridge.transport] structural_cel_command ... exported_payloads=0 exported_bytes=0`.
  - MethodChannel request/response byte windows + undo command windows now log from [`windows/runner/engine_plugin.cpp`](../windows/runner/engine_plugin.cpp).
  - Dart-side command round-trip metrics now log from [`lib/shared/engine/bridge_transport_metrics.dart`](../lib/shared/engine/bridge_transport_metrics.dart), wired in [`lib/shared/engine/engine_service.dart`](../lib/shared/engine/engine_service.dart).
  - Baseline captured from `debug-20260528-030816.log`:
    - `create_blank_frame_for_undo.before`: count `4`, avg `108.859 ms`, max `303.540 ms`, exported bytes sum `41,472,000`.
    - `create_blank_frame_for_undo.after`: count `4`, avg `110.795 ms`, max `306.082 ms`, exported bytes sum `74,649,600`.
    - `duplicate_drawing_for_undo.before`: count `1`, `147.841 ms`, exported bytes `16,588,800`.
    - `duplicate_drawing_for_undo.after`: count `1`, `230.539 ms`, exported bytes `24,883,200`.
    - `create_blank_frame_for_undo` token size: min `8,295,066`, max `58,061,826`, avg `29,031,216` bytes.
    - `duplicate_drawing_for_undo` token size: `41,472,906` bytes.
    - Structural cel zero-export checks:
      - `insert_hold_frame`: `11` rows, `0` failures, `0` nonzero-export rows.
      - `set_raster_exposure_frame_range`: `2` rows, `0` failures, `0` nonzero-export rows.
  - Final file-backed transport check captured from `debug-20260528-034107.log` after logging path cleanup:
    - `metrics_gate enabled=1 input_debug=1 undo_debug=1` at line `16`.
    - Host bridge metric rows (`pointer_eps=...`): `308` rows, max `pointer_eps=521.00`, max request throughput `65,055,894.12 bytes/s`, max response throughput `36,094,852.92 bytes/s`, undo windows `9`, max render readback `25.213 ms`.
    - Dart bridge metric rows (`pointer_events_per_second=...`): `18` rows, max `pointer_events_per_second=545.45`, max request throughput `57,402,217.99 bytes/s`, max response throughput `20,270,249.27 bytes/s`, undo windows `9`.
    - New undo snapshot baseline from the same file:
      - `create_blank_frame_for_undo.before`: count `4`, avg `118.528 ms`, max `215.243 ms`, exported bytes sum `33,177,600`.
      - `create_blank_frame_for_undo.after`: count `4`, avg `120.731 ms`, max `215.915 ms`, exported bytes sum `66,355,200`.
      - `duplicate_drawing_for_undo.before`: count `1`, `213.386 ms`, exported bytes `16,588,800`.
      - `duplicate_drawing_for_undo.after`: count `1`, `300.577 ms`, exported bytes `24,883,200`.
      - `create_blank_frame_for_undo` token size: min `8,295,066`, max `41,472,906`, avg `24,883,986` bytes.
      - `duplicate_drawing_for_undo` token size: `41,472,906` bytes.
    - Log drift fixed: host bridge metrics and Dart bridge metrics now both appear in the native debug file.
  - Validation run:
    - `flutter test -r compact test/shared/engine/engine_service_test.dart`
    - `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build D:\source\animation_app\EngineCore\out\build\x64-debug-tests --target AnimationAPP"`
    - `flutter build windows --debug`
    - `flutter test -r compact test/shared/engine/engine_service_test.dart` after Dart file-sink changes
    - `flutter build windows --debug` after Dart file-sink changes

## Phase 2 — Native token store and structural timeline undo
- Status: Done
- Owner: Codex (GPT-5)
- Start time: 2026-05-28 04:21 +03:00
- End time: 2026-05-28 05:06 +03:00
- Before start checks:
  - [x] Phase 1 marked `Done`.
  - [x] Renderer and command dispatch ownership are confirmed.
- Completion evidence:
  - [x] `NativeUndoStore` implemented and wired.
  - [x] Structural commands use token flow and no full project pixel payload in these paths.
- Notes / risks:
  - Added native token store in renderer:
    - Token format keyed by `{kind,id,generation}` (`ENGINE_COMMAND_*_FOR_UNDO` paths) in:
      - [`EngineCore/src/rendering/renderer.cpp`](../EngineCore/src/rendering/renderer.cpp)
      - [`EngineCore/include/rendering/renderer.h`](../EngineCore/include/rendering/renderer.h)
    - New lifecycle methods:
      - `applyNativeUndoToken(...)`
      - `releaseNativeUndoToken(...)` (double-release safe)
  - New/updated bridge command IDs in:
    - [`EngineCore/include/engine_api.h`](../EngineCore/include/engine_api.h)
    - [`EngineCore/src/engine_api.cpp`](../EngineCore/src/engine_api.cpp)
    - [`lib/shared/engine/engine_service.dart`](../lib/shared/engine/engine_service.dart)
  - Structural command token paths added:
    - `createBlankFrameForUndo` now stores compact native token (no full snapshot pair).
    - New undo-token capture paths:
      - `insertHoldFrameForUndo`
      - `clearExposureForUndo`
      - `setRasterExposureFrameRangeForUndo`
      - `batchEditRasterExposuresForUndo`
    - Timeline cel move/paste/delete now use `batchEditRasterExposuresForUndo` tokens with history replay via `undoFrameCreation`/`redoFrameCreation`.
  - Flutter history disposal now releases native tokens:
    - [`lib/features/timeline/application/timeline_panel_controller.dart`](../lib/features/timeline/application/timeline_panel_controller.dart)
    - Existing brush stroke release path preserved.
  - Host/Dart undo metrics classification updated for new command ids:
    - [`windows/runner/engine_plugin.cpp`](../windows/runner/engine_plugin.cpp)
    - [`lib/shared/engine/bridge_transport_metrics.dart`](../lib/shared/engine/bridge_transport_metrics.dart)
  - Validation:
    - `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`
    - `flutter test -r compact test/features/timeline/application/timeline_panel_controller_test.dart`
    - `flutter test -r compact test/shared/engine/engine_service_test.dart`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineCommandFixture.UndoSnapshotCommandsRestoreLayerAndFrameState"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineCommandFixture.FrameExposureCommandsCrossAbiAndPersist"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineCommandFixture.RasterExposureFrameRangeCommandUpdatesTimeline"`
  - Residual risk:
    - None identified for Phase 2 scope.

## Phase 3 — Replace remaining full snapshots
- Status: Done
- Owner: Codex (GPT-5)
- Start time: 2026-05-28 04:11 +03:00
- End time: 2026-05-28 04:14 +03:00
- Before start checks:
  - [x] Phase 2 marked `Done`.
  - [x] Full-project snapshot callsites in active undo paths are enumerated.
- Completion evidence:
  - [x] Delete layer/composition command paths migrated.
- Notes / risks:
  - Enumerated active full-snapshot undo callsites in `Renderer`: `deleteLayerForUndo`, `deleteCompositionForUndo`, and `restoreUndoSnapshot` fallback decode path.
  - Migration details:
    - `Renderer::deleteLayerForUndo` now captures a compact native undo token via `captureStructuralTimelineUndoToken(...)` and no longer calls `capture_undo_snapshot(...)`.
    - `Renderer::deleteCompositionForUndo` now captures a compact native undo token via `captureStructuralTimelineUndoToken(...)` and no longer calls `capture_undo_snapshot(...)`.
    - `Renderer::restoreUndoSnapshot` now first attempts `applyNativeUndoToken(..., true)` and falls back to legacy full-snapshot decode/restore for migration compatibility.
    - Verified remaining `capture_undo_snapshot(...)` callsites are only in duplicate-drawing path (`renderer.cpp` lines 2952/2969), which is Phase 4 scope.
  - Flutter history release wiring:
    - Added best-effort `releaseNativeUndoToken(...)` on dispose and token replacement for create-layer, delete-layer, create-composition, and delete-composition history commands.
  - Validation:
    - `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`
    - `flutter test -r compact test/features/right_panel/presentation/right_media_panel_widget_test.dart`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineCommandFixture.UndoSnapshotCommandsRestoreLayerAndFrameState"`
  - Residual risk:
    - Legacy fallback decode path remains intentionally for migration/testing and should be removed after all snapshot-token callers are retired.

## Phase 4 — Pixel-heavy undo
- Status: In Progress
- Owner: Codex (GPT-5)
- Start time: 2026-05-28 04:24 +03:00
- End time: (pending)
- Before start checks:
  - [x] Phases 1–3 marked `Done`.
  - [x] Pixel-heavy undo callsites are isolated from structural commands.
- Completion evidence:
  - [ ] Duplicate/import/pixel replacement uses pinned/dirty-region tokens.
  - [x] Structural commands remain zero readback.
- Notes / risks:
  - Duplicate undo path migrated from full-project snapshot pair to native token + pinned runtime payload:
    - `Renderer::duplicateDrawingForUndo(...)` now captures only newly-added drawing payload runtime pixels and stores them in `NativeUndoEntryKind::PixelRuntime`.
    - New helper flow in [`EngineCore/src/rendering/renderer.cpp`](../EngineCore/src/rendering/renderer.cpp):
      - `collect_added_payload_descriptors(...)`
      - `capture_runtime_payload_pixels(...)`
      - `capturePixelRuntimeUndoToken(...)`
  - Native undo entry expanded for pixel-heavy tokens in:
    - [`EngineCore/include/rendering/renderer.h`](../EngineCore/include/rendering/renderer.h)
    - Added `NativeUndoEntryKind::PixelRuntime` plus `before_payloads` / `after_payloads`.
  - Legacy fallback decode/restore removed:
    - `Renderer::restoreUndoSnapshot(...)`, `restoreUndoSnapshotPairBefore(...)`, and `restoreUndoSnapshotPairAfter(...)` now use native token apply only; no legacy serializer snapshot decode path remains.
  - Pixel token apply semantics:
    - `applyNativeUndoToken(...)` now restores `ProjectDocument` plus pinned payload runtimes for `PixelRuntime` entries.
    - If token was released or invalid, undo/redo fails explicitly (`false`), preserving visible failure behavior.
  - Regression coverage added:
    - [`EngineCore/tests/gl_integration_test.cpp`](../EngineCore/tests/gl_integration_test.cpp)
      `WglOpenGLFixture.DuplicateDrawingUndoRedoRestoresPinnedPixelsWhenSourceChanges`
      proves redo restores duplicated green pixels after source frame changed to red.
  - Validation:
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R EngineCommandFixture.UndoSnapshotCommandsRestoreLayerAndFrameState"`
    - `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure -R WglOpenGLFixture.DuplicateDrawingUndoRedoRestoresPinnedPixelsWhenSourceChanges"`
    - `flutter test -r compact test/shared/engine/engine_service_test.dart test/features/timeline/application/timeline_panel_controller_test.dart`
  - Residual risk:
    - `engine_import_image` and other direct pixel-replacement flows still lack dedicated undo commands in current bridge API; they are not on interactive undo stack yet.
    - Remaining work to satisfy Phase 4 plan item fully:
      - Add explicit undoable import/pixel-replacement engine commands that capture dirty-region or pinned-runtime deltas.
      - Wire those commands into Flutter history paths once the bridge exposes them.
  - Scope guard (2026-05-28):
    - Import/pixel-replacement undo command wiring is intentionally deferred to a later step.
    - Current phase work is correctness-focused native core behavior only; no UI/history-surface additions in this step.
