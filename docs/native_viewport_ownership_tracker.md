# Native Viewport Ownership Tracker

This tracker belongs to [native_viewport_ownership_plan.md](native_viewport_ownership_plan.md).
Update it at the start and end of each viewport ownership phase.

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
  -> computes viewport-sized native output size and hosts one full-viewport Texture
  -> posts `setViewportCameraState` snapshots to native
  -> ViewportInputSession maps pointers to engineOutputPixels
  -> EngineService pointerBatch / resize / render
  -> Windows engine plugin
  -> EngineCore Renderer maps output->composition->layer, composites canvas + overlays in one output FBO
  -> `renderActiveCompositionFrame` + `PresentPass` destination rect + single readback texture
```

Update this section whenever the active production path changes.

## Phase Tracker

| Phase | Status | Owner | Started | Completed | Notes |
| --- | --- | --- | --- | --- | --- |
| 0. Baseline and parity targets | Done | Codex | 2026-05-28 | 2026-05-28 | Baseline viewport/shared-engine tests recorded; parity guard added for invalid native presentation dimensions. |
| 1. Native viewport camera math, no behavior flip | Done | Codex | 2026-05-28 | 2026-05-28 | Added pure native viewport camera math module and parity tests; Flutter remains source of viewport behavior. |
| 2. Bridge native camera commands behind existing rendering | Done | Codex | 2026-05-28 | 2026-05-28 | Added typed viewport camera lifecycle methods and C ABI structs/functions; hooked Flutter parity sync; production rendering/input path unchanged. |
| 3. Full-viewport native canvas presentation | Done | Codex | 2026-05-28 | 2026-05-28 | Canvas output now uses viewport-sized native surface and full-viewport Flutter texture; native camera controls destination rect in present pass while split overlay path remains. |
| 4. Output-space pointer input | Done | Codex | 2026-05-28 | 2026-05-28 | Flutter now posts engineOutputPixels pointers; native owns output->composition mapping and retains composition->layer mapping/clamp rules. |
| 5. Unified native overlay presentation | Done | Codex | 2026-05-28 | 2026-05-28 | Production viewport now uses a single native output texture; overlays are rendered into the same FBO path and split overlay transport was removed from Flutter/Windows host flow. |
| 6. Flutter cleanup and contract freeze | Done | Codex | 2026-05-28 | 2026-05-28 | Removed obsolete Flutter viewport helper math, refreshed bridge/native/Flutter docs to final contract, rebuilt structure index, aligned timeline widget harness calls with the undo-aware exposure API, pruned obsolete non-undo/test-only EngineService APIs, and restored full automated suite green. |

## Phase 0 Notes

Baseline tests run:

- `flutter test -r compact test/features/viewport`
- `flutter test -r compact test/shared/engine`

Known failures:

- None.

Behavior snapshots or screenshots:

- None recorded.

Handoff summary:

- Baseline parity targets captured and validated without changing production viewport ownership or bridge behavior.

## Phase 1 Notes

Native camera type/location:

- `AnimationAPP::ViewportTransformState` and related pure math helpers in:
  - `EngineCore/include/rendering/viewport_camera_math.h`
  - `EngineCore/src/rendering/viewport_camera_math.cpp`

Parity cases covered:

- Fit centers composition in wide/tall viewports.
- Manual pan preserves viewport-to-composition point mapping.
- Cursor-anchored zoom preserves composition point under cursor.
- Fit snap threshold and actual-size snap threshold match current Dart behavior.
- Native presentation size clamps to composition bounds.
- Invalid dimensions return safe `1x1` output.
- `requireInside` mapping behavior rejects outside points.

Files changed:

- `EngineCore/include/rendering/viewport_camera_math.h`
- `EngineCore/src/rendering/viewport_camera_math.cpp`
- `EngineCore/tests/viewport_camera_math_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `test/features/viewport/domain/viewport_transform_test.dart`

Validation:

- `flutter test -r compact test/features/viewport` (pass)
- `flutter test -r compact test/shared/engine` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R ViewportCameraMathTest --output-on-failure"` (pass)

Handoff summary:

- Native viewport camera math parity module exists and is test-covered; production path still uses Flutter `ViewportPanelController` and `viewport_transform.dart` as source of behavior.

## Phase 2 Notes

New bridge methods:

- Lifecycle channel:
  - `setViewportCameraState`
  - `getViewportCameraSnapshot`
- Dart `EngineService` typed methods:
  - `setViewportCameraState(EngineViewportCameraState)`
  - Removed after contract freeze: public `getViewportCameraSnapshot()` was test/debug-only and is no longer exposed through `EngineService`.

New C ABI structs/functions:

- Structs:
  - `EngineViewportCameraState` (`struct_size` + `version`)
  - `EngineViewportCameraSnapshot` (`struct_size` + `version`)
- Functions:
  - `engine_set_viewport_camera_state(...)`
  - `engine_get_viewport_camera_snapshot(...)`

Production-active or parity-only:

- `setViewportCameraState`: parity-only mirror of Flutter-owned camera state.
- `getViewportCameraSnapshot`: native/host debug parity hook only; not part of the public Dart `EngineService` surface after contract freeze.
- Canvas presentation, overlay presentation, and pointer routing remain production-active in existing split-texture path.
- Parity sync failures are now surfaced via `FlutterError.reportError` (throttled to first repeated failure) rather than being fully silent.

Files changed:

- `lib/shared/engine/engine_service.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/include/engine_api.h`
- `EngineCore/src/engine_api.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/tests/engine_command_test.cpp`
- `EngineCore/tests/CMakeLists.txt`
- `test/shared/engine/engine_service_test.dart`
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`
- `test/test_helpers/app_harness.dart`

Validation:

- `flutter analyze` (warning-only non-phase pre-existing issue in `timeline_panel_controller.dart`: unused private method)
- `flutter test -r compact test/shared/engine` (pass)
- `flutter test -r compact test/features/viewport` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"` (pass)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"` (initially failed on `EngineCommandFixture.IdleBrushHoverRendersPreviewWithoutStartingStroke`; follow-up fix landed and full suite now passes)
- `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R ViewportCamera --output-on-failure"` (pass)

Handoff summary:

- Phase 2 bridge/API plumbing is complete: Flutter now mirrors camera state through typed lifecycle/ABI methods for parity/debug, while production rendering and pointer coordinate ownership remain unchanged and Flutter-owned as required.

## Phase 3 Notes

Canvas presentation path:

- Native canvas output is now viewport-sized (`viewport logical size * DPR`) and Flutter presents it as a full-viewport texture (`Positioned.fill`).
- Native camera state drives composition placement via present-pass destination rect sampling/clamp.

Old canvas-rect texture positioning remains:

- No.

Reason if still present:

- N/A. The canvas-rect-positioned texture path was removed after required Phase 3 validation passed.
- Overlay split texture path is intentionally retained for Phase 3 risk control and will be handled in Phase 5.

Files changed:

- `lib/features/viewport/domain/viewport_transform.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `test/features/viewport/domain/viewport_transform_test.dart`
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`
- `EngineCore/include/rendering/present_pass.h`
- `EngineCore/src/rendering/present_pass.cpp`
- `EngineCore/assets/shaders/present.frag`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/rendering/viewport_camera_math.h`
- `EngineCore/src/rendering/viewport_camera_math.cpp`
- `EngineCore/tests/gl_integration_test.cpp`
- `EngineCore/tests/viewport_camera_math_test.cpp`

Validation:

- `flutter analyze` (pass)
- `flutter test -r compact test/shared/engine` (pass)
- `flutter test -r compact test/features/viewport` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests engine_core_tests"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (pass, 347/347)
- `flutter build windows --debug` (pass)

Handoff summary:

- Phase 3 behavior flip is complete: native now owns visible composition placement for canvas presentation, output is viewport-sized, and Flutter no longer positions/scales the canvas texture by zoomed canvas rect. Pointer coordinate ownership remains Flutter/canvas-space until Phase 4, and split overlay presentation remains active by design until Phase 5.

## Phase 4 Notes

Active pointer coordinate space:

- `engineOutputPixels`

Remaining canvas-space callers:

- None in production viewport pointer forwarding.
- Compatibility support for `canvasDocumentPixels` remains in native routing for tests/backward bridge tolerance.
- `EnginePointerEvent` default coordinate space was also switched to `engineOutputPixels` to reduce accidental canvas-space event construction.

Files changed:

- `lib/features/viewport/application/viewport_input_session.dart`
- `lib/features/viewport/presentation/viewport_panel.dart`
- `lib/shared/engine/engine_input.dart`
- `test/features/viewport/application/viewport_input_session_test.dart`
- `test/shared/engine/engine_input_test.dart`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/include/rendering/viewport_camera_math.h`
- `EngineCore/src/rendering/viewport_camera_math.cpp`
- `EngineCore/tests/viewport_camera_math_test.cpp`
- `EngineCore/tests/engine_command_test.cpp`

Validation:

- `flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart` (pass)
- `flutter test -r compact test/shared/engine/engine_input_test.dart` (pass)
- `flutter test -r compact test/features/viewport` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"` (pass)
- `flutter analyze` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (pass, 351/351)

Handoff summary:

- Phase 4 ownership flip is complete: Flutter no longer maps pointer events to composition pixels and instead sends viewport output-space coordinates. Native now maps output-space pointers through camera/display math into composition space before existing composition->layer routing, preserving down-outside rejection and move/up/cancel clamp behavior.
- Overlay routing now ignores output-space events that cannot be mapped through camera state, avoiding mis-scaled fallback coordinates in split-overlay mode.

## Phase 5 Notes

Overlay presentation path:

- Production path now uses one texture/readback (`engine_render_frame`) and renders overlays directly into `m_renderFBO`.

Removed overlay fields/APIs:

- `EngineState.overlayTextureId`.
- `EngineService.init/resizeOutput` overlay arguments and payload fields.
- `ViewportPanel` overlay texture widget/computed overlay metrics usage.
- `windows/runner/engine_plugin.*` overlay texture record/default overlay texture id and split resize/render loop flow.
- Native renderer split overlay presentation resources (`m_overlayFBO`, `m_overlayReadbackBuffer`, overlay size/origin/scale fields, overlay readback API).

Remaining overlay fields/APIs and reason:

- `engine_resize_split` / `engine_render_frame_split`: intentionally kept as compatibility wrappers; current production host path does not call them.

Files changed:

- `lib/features/viewport/presentation/viewport_panel.dart`
- `lib/shared/engine/engine_service.dart`
- `test/test_helpers/app_harness.dart`
- `test/features/viewport/presentation/viewport_panel_widget_test.dart`
- `windows/runner/engine_plugin.h`
- `windows/runner/engine_plugin.cpp`
- `EngineCore/include/rendering/renderer.h`
- `EngineCore/src/rendering/renderer.cpp`
- `EngineCore/src/engine_api.cpp`

Validation:

- `flutter test -r compact test/shared/engine/engine_service_test.dart`
- `flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart`
- `flutter analyze`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"`
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`

Handoff summary:

- Phase 5 is complete: split overlay transport was removed from the production Flutter->Windows host path, and native overlay rendering now composites directly into the main viewport output texture.
- Overlay-only refresh behavior remains intact through `RenderFrameResult::kOverlayRendered` with single-output readback.
- Pointer-to-layer mapping bug fixed in native input routing (`mapped_event` is now used for composition->layer transform when output-space mapping is active).
- Follow-up fix: overlay-only preview redraw now re-presents cached composition underlay before drawing the cursor/overlay, preventing stale hover ghosting in unified-output mode.

## Phase 6 Notes

Stale docs removed:

- Updated viewport ownership contract in:
  - `docs/cpp_flutter_bridge.md`
  - `docs/flutter_guidance.md`
  - `docs/native_core.md`
- Rebuilt structure index: `docs/index.md` via `python tools/rebuild_project_structure.py`.

Deleted obsolete Flutter math:

- Removed `NativeOverlayPresentationMetrics`.
- Removed `computeNativeOverlayPresentationMetrics(...)`.
- Removed `snapViewportDisplayMetricsToDevicePixels(...)`.
- Removed `smoothZoomedOutCanvasPoint(...)`.
- Removed obsolete zoom-smoothing and device-pixel-snap tests from `viewport_transform_test.dart`.

Final validation:

- `flutter test -r compact test/features/viewport/domain/viewport_transform_test.dart` (pass)
- `flutter test -r compact test/features/viewport` (pass)
- `flutter analyze` (pass)
- `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"` (pass, 351/351)
- `flutter test -r compact` (pass)
- `flutter build windows --debug` (pass)
- Manual smoke checklist from Phase 3/4 was not run in this headless agent session.

Handoff summary:

- Phase 6 contract freeze is complete: Flutter now only owns viewport layout/input capture while native owns viewport camera mapping and unified output composition.
- The production path is single-texture native presentation with output-space pointer input and native output->composition->layer mapping.
- Shared widget-test harness now mirrors the controller's undo-aware exposure resize API, keeping timeline resize widget tests aligned with the production command path.
- Public `EngineService` no longer exposes obsolete non-undo raster frame/exposure edits or test-only helpers; production UI paths use undo-token variants where history is required.
- Timeline exposure resize UI now calls `resizeRasterExposureFrameRange`, so the removed status-only exposure-range setter is not left as a callable Dart API.
- Follow-up fix: native viewport camera updates now dirty presentation output, so fit/manual pan/zoom changes re-present immediately instead of waiting for a content edit or playback tick to dirty the frame.
- Follow-up fix: the idle brush hover test now establishes production-equivalent viewport camera state before preview projection; it was related to native viewport ownership, not an unrelated failure.

## Validation Log

Append entries in this format:

```text
YYYY-MM-DD phase N:
- command:
- result:
- notes:
```

```text
2026-05-28 phase 0:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: includes new invalid-dimension native presentation baseline test.

2026-05-28 phase 0:
- command: `flutter test -r compact test/shared/engine`
- result: pass
- notes: baseline shared engine bridge tests green.

2026-05-28 phase 1:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"`
- result: pass
- notes: configured native test build with MSVC environment.

2026-05-28 phase 1:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
- result: pass
- notes: compiled new viewport camera math sources and tests.

2026-05-28 phase 1:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R ViewportCameraMathTest --output-on-failure"`
- result: pass
- notes: 9/9 viewport camera parity tests passed.

2026-05-28 phase 2:
- command: `flutter analyze`
- result: pass
- notes: analyzer warning in `timeline_panel_controller.dart` (`_runActiveRasterFrameCommand` unused) resolved; no analyzer issues remain.

2026-05-28 phase 2:
- command: `flutter test -r compact test/shared/engine`
- result: pass
- notes: includes new viewport camera service lifecycle tests.

2026-05-28 phase 2:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: includes new viewport parity-sync widget test.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --preset x64-debug-tests -S EngineCore"`
- result: pass
- notes: native test configuration refreshed.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_core_tests"`
- result: pass
- notes: core native tests target builds with new viewport camera ABI.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build EngineCore/out/build/x64-debug-tests --target engine_gl_tests"`
- result: pass
- notes: added `viewport_camera_math.cpp` to GL test target to satisfy new renderer linkage.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
- result: fail
- notes: failure surfaced `EngineCommandFixture.IdleBrushHoverRendersPreviewWithoutStartingStroke`; fixed in follow-up and full suite was rerun green.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R ViewportCamera --output-on-failure"`
- result: pass
- notes: parity/ABI tests `ViewportCameraMath*` + new `EngineCommandFixture.ViewportCamera*` all pass.

2026-05-28 phase 2:
- command: `flutter test -r compact test/shared/engine`
- result: pass
- notes: rerun after parity-sync error reporting fix; no regressions.

2026-05-28 phase 2:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: rerun after parity-sync error reporting fix; parity widget test still green.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R ViewportCamera --output-on-failure"`
- result: pass
- notes: rerun of native parity/ABI tests after follow-up audit/fix.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- result: pass
- notes: fixed legacy `engine_render_frame` overlay-only handling so hover preview sets `rendered=1` and composite output changes as expected.

2026-05-28 phase 2:
- command: `cmd /c "call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --test-dir EngineCore/out/build/x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite now green (346/346); previous hover-preview failure resolved.

2026-05-28 phase 3:
- command: `flutter analyze`
- result: pass
- notes: no analyzer issues after Phase 3 viewport-sized presentation changes.

2026-05-28 phase 3:
- command: `flutter test -r compact test/shared/engine`
- result: pass
- notes: shared engine bridge tests remain stable with Phase 3 behavior flip.

2026-05-28 phase 3:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: includes updated widget assertion "zoomed-in viewport requests viewport-sized native output."

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests engine_core_tests"`
- result: pass
- notes: no rebuild errors after present-pass and renderer changes.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- result: pass
- notes: hover-preview regression test remains green in Phase 3 state.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"`
- result: pass
- notes: viewport camera math + command tests pass with viewport-sized presentation semantics.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"`
- result: pass
- notes: present shader/pipeline tests pass with destination-rect sampling path, including explicit clipping regression (`PresentPassDestRectLimitsCanvasToRequestedOutputRegion`).

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite green (347/347).

2026-05-28 phase 3:
- command: `flutter build windows --debug`
- result: pass
- notes: debug Windows runner builds successfully after Phase 3.

2026-05-28 phase 3:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: rerun during Phase 3 audit against plan; all viewport tests green.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests"`
- result: pass
- notes: includes new present-pass destination-rect GL regression test build.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"`
- result: pass
- notes: 3/3 pass including `PresentPassDestRectLimitsCanvasToRequestedOutputRegion`.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- result: pass
- notes: viewport camera parity and hover-preview regression remained green in post-audit run.

2026-05-28 phase 3:
- command: `flutter analyze`
- result: pass
- notes: audit rerun confirms no analyzer warnings/errors.

2026-05-28 phase 3:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite rerun after audit and test addition green (348/348).

2026-05-28 phase 4:
- command: `flutter test -r compact test/features/viewport/application/viewport_input_session_test.dart`
- result: pass
- notes: session now posts output-space coordinates and preserves stroke lifecycle gating.

2026-05-28 phase 4:
- command: `flutter test -r compact test/shared/engine/engine_input_test.dart`
- result: pass
- notes: pointer batch ABI v2 payload remains stable.

2026-05-28 phase 4:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: viewport widget/application/domain suite remains green after output-space migration.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_core_tests engine_gl_tests"`
- result: pass
- notes: rebuilt native targets after renderer pointer-routing and camera math changes.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"`
- result: pass
- notes: output-space down outside visible composition is rejected and does not start a stroke.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"`
- result: pass
- notes: includes new unit coverage for output->composition mapping (inside/clamp + DPR scaling).

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- result: pass
- notes: hover-preview regression remains green with output-space pointer path enabled.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"`
- result: pass
- notes: present-path regression coverage remains green after pointer routing migration.

2026-05-28 phase 4:
- command: `flutter analyze`
- result: pass
- notes: no analyzer warnings/errors after phase changes.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite green with phase 4 changes (351/351).

2026-05-28 phase 4:
- command: `flutter test -r compact test/shared/engine/engine_input_test.dart`
- result: pass
- notes: rerun after default coordinate-space change to `engineOutputPixels`.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"`
- result: pass
- notes: rerun after overlay-map fallback guard; output-space outside-down rejection still green.

2026-05-28 phase 4:
- command: `flutter analyze`
- result: pass
- notes: rerun after phase-4 audit fixes; no warnings/errors.

2026-05-28 phase 4:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite rerun after phase-4 audit fixes still green (351/351).

2026-05-28 phase 5:
- command: `flutter test -r compact test/shared/engine/engine_service_test.dart`
- result: pass
- notes: engine lifecycle service contract still green after removing overlay init/resize fields from production path.

2026-05-28 phase 5:
- command: `flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart`
- result: pass
- notes: viewport panel now hosts a single native texture; widget tests updated for no zoom-driven resize in unified-output mode.

2026-05-28 phase 5:
- command: `flutter analyze`
- result: pass
- notes: no warnings/errors after phase-5 overlay unification edits.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R EngineOutputPointer --output-on-failure"`
- result: pass
- notes: output-space pointer rejection behavior still correct with unified overlay rendering.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R ViewportCamera --output-on-failure"`
- result: pass
- notes: native camera mapping math remains green after composition->output overlay routing updates.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R IdleBrushHoverRendersPreviewWithoutStartingStroke --output-on-failure"`
- result: pass
- notes: hover preview still renders without starting stroke after single-FBO overlay composition.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.Present --output-on-failure"`
- result: pass
- notes: present-path tests remain green with overlay drawn into main render target.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite green after phase-5 cutover (351/351).

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests -R WglOpenGLFixture.BrushTipPreview --output-on-failure"`
- result: pass
- notes: rerun after overlay-only underlay refresh fix; brush preview rendering remains stable in unified-output mode.

2026-05-28 phase 5:
- command: `flutter test -r compact test/features/viewport/presentation/viewport_panel_widget_test.dart`
- result: pass
- notes: rerun after native overlay-only refresh fix; single-texture viewport contract still green.

2026-05-28 phase 5:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite rerun remains green after gap fix (351/351).

2026-05-28 phase 6:
- command: `python tools/rebuild_project_structure.py`
- result: pass
- notes: regenerated `docs/index.md` after phase cleanup/doc edits.

2026-05-28 phase 6:
- command: `flutter test -r compact test/features/viewport/domain/viewport_transform_test.dart`
- result: pass
- notes: viewport transform helper cleanup kept fit/pan/mapping and presentation-size coverage green.

2026-05-28 phase 6:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: full viewport application/domain/presentation suites remained green after phase-6 cleanup.

2026-05-28 phase 6:
- command: `flutter analyze`
- result: pass
- notes: analyzer reports no warnings/errors after Flutter cleanup and docs updates.

2026-05-28 phase 6:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite green (351/351), including viewport camera/pointer/present/hover coverage.

2026-05-28 phase 6:
- command: `flutter test -r compact`
- result: fail
- notes: same timeline widget failures observed earlier (`dragging exposure handles commits exposure range resize`, `narrow exposure start and end handles resize independently`, `cel handle works away from layer boundary`).

2026-05-28 phase 6:
- command: `flutter build windows --debug`
- result: pass
- notes: Windows runner builds successfully after phase 6 changes.

2026-05-28 phase 6:
- command: `flutter analyze`
- result: pass
- notes: rerun after timeline widget harness fix; still no warnings/errors.

2026-05-28 phase 6:
- command: `flutter test -r compact`
- result: pass
- notes: full Flutter suite green after aligning `readyEngineServiceOverride` with `setRasterExposureFrameRangeForUndo`.

2026-05-28 phase 6:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite rerun remains green after harness-only test change (351/351).

2026-05-28 phase 6 cleanup:
- command: `flutter analyze`
- result: pass
- notes: analyzer clean after removing obsolete public `EngineService` APIs and the now-unused `_invokeFrameCommand` helper.

2026-05-28 phase 6 cleanup:
- command: `flutter test -r compact test/shared/engine/engine_service_test.dart`
- result: pass
- notes: focused EngineService suite green after pruning non-undo/test-only API coverage and expanding undo-token payload coverage.

2026-05-28 phase 6 cleanup:
- command: `flutter test -r compact test/features/timeline/application/timeline_panel_controller_test.dart`
- result: pass
- notes: timeline controller suite green with only undo-aware raster frame/exposure service calls.

2026-05-28 phase 6 cleanup:
- command: `flutter test -r compact test/features/timeline/presentation/timeline_panel_widget_test.dart`
- result: pass
- notes: timeline widget suite green after harness alignment; exposure-handle resize tests use undo-aware path.

2026-05-28 phase 6 cleanup:
- command: `flutter test -r compact`
- result: pass
- notes: full Flutter suite green after stale EngineService surface removal and timeline controller API rename.

2026-05-28 phase 6 cleanup:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: native build had no work; full native suite green (351/351), including `EngineCommandFixture.IdleBrushHoverRendersPreviewWithoutStartingStroke`.

2026-05-28 phase 6 follow-up:
- command: `flutter test -r compact test/features/viewport`
- result: pass
- notes: viewport application/domain/presentation suites remain green after native presentation dirty-state fix.

2026-05-28 phase 6 follow-up:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests --target engine_gl_tests && ctest --preset x64-debug-tests -R ""ViewportCameraState|RenderFrameSeparatesRenderTickFromDirtyState|SetActiveFrameDoesNotDirtyUnchangedFrame|IdleBrushHoverRendersPreviewWithoutStartingStroke"" --output-on-failure"`
- result: pass
- notes: focused native coverage verifies camera-state presentation invalidation, idle dirty-state behavior, unchanged-frame behavior, and hover preview rendering.

2026-05-28 phase 6 follow-up:
- command: `flutter analyze`
- result: pass
- notes: analyzer clean after native presentation dirty-state fix and tracker update.

2026-05-28 phase 6 follow-up:
- command: `cmd /c "cd /d D:\source\animation_app\EngineCore && call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat && cmake --build --preset x64-debug-tests && ctest --preset x64-debug-tests --output-on-failure"`
- result: pass
- notes: full native suite green after adding `ViewportCameraStateDirtiesPresentationOnly` (352/352).

2026-05-28 phase 6 follow-up:
- command: `flutter test -r compact`
- result: pass
- notes: full Flutter suite remains green after viewport presentation invalidation fix.
```

## Decisions

Append durable decisions here. Include date, phase, and reason.

```text
YYYY-MM-DD phase N:
- decision:
- reason:
```

```text
2026-05-28 phase 1:
- decision: Keep native viewport camera math parity-only and disconnected from runtime behavior.
- reason: Phase 1 guardrail requires Flutter to remain production source while parity confidence builds through native tests.

2026-05-28 phase 2:
- decision: Mirror Flutter camera state to native through one typed `setViewportCameraState` method plus one typed `getViewportCameraSnapshot` method.
- reason: Matches Phase 2 bridge requirement with explicit ABI/versioning while avoiding command bus and avoiding production behavior flip.

2026-05-28 phase 6:
- decision: Keep only `computeViewportDisplayMetrics`, `mapViewportToCanvas`, and `computeNativePresentationSize` in `viewport_transform.dart`; delete obsolete split-overlay/smoothing helpers.
- reason: Native now owns output mapping and unified overlay presentation, so retaining dead Flutter math would keep stale ownership contracts alive.

2026-05-28 phase 6 cleanup:
- decision: Remove obsolete public `EngineService` non-undo raster frame/exposure APIs and test-only helpers, while keeping undo-token variants as the production editing surface.
- reason: Raster edits should flow through history-aware commands; keeping status-only public Dart variants invited future agents to bypass undo and duplicate behavior.
```

## Open Risks

- Native camera math must not mix viewport/output dimensions with composition/layer dimensions.
- Output-space pointer routing must continue awaiting terminal events so stroke undo snapshots stay correct.
- No known failing Flutter or native suites after the 2026-05-28 phase-6 cleanup validation.
